#include "Utils.h"
#include <algorithm>
#include <vector>
#include "ecs/system/scene/SceneSystem.h"
#include "ecs/system/System.h"
#include "ecs/system/transform/TransformSystem.h"
#include "ecs/system/animation/AnimationSystem.h"
#include "events/Events.h"
#include "futuretask/FutureTask.h"
#include "ecs/Ecs.h"
#include "ecs/system/lua/LuaSystem.h"
#include "ecs/system/sound/SoundSystem.h"
#include "ecs/system/window/WindowSystem.h"
#include "ecs/system/physics/PhysicsSystem.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/light/LightSystem.h"
#include "ecs/system/mesh/MeshSystem.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include "renderer/Renderer.h"
#include "perf/FrameLog.h"
#include "timer/Timer.h"

namespace engine {
struct Ecs ecs;

void ecsInit(System* gameSystem) {
    utils::info("ecs: initializing");
    static Scene scene = {};
    ecs.defaultScene   = &scene;
    utils::stringPrintf(&ecs.defaultScene->name, "defaultScene");

    /*
     * System order matters.
     *
     * Update phase:
     * - window/lua/sound handle platform and auxiliary work
     * - game/physics/animation/transform update world state
     * - camera/light finalize render-facing state from the updated world
     *
     * Post-update phase:
     * - sceneSystem performs coarse culling for the current frame
     * - renderSystem runs last and performs the actual backend render
     *
     * Scene/terrain culling must not happen before transforms and camera are final,
     * and rendering must remain the last step of the ECS frame.
     */
    systemAddNow(1, &windowSystem);
    systemAddNow(2, &luaSystem);
    systemAddNow(3, &soundSystem);
    systemAddNow(1000, gameSystem);
    systemAddNow(2000, &pyhsicsSystem);
    systemAddNow(3000, &animationSystem);
    systemAddNow(4000, &transformSystem);
    systemAddNow(5000, &cameraSystem);
    systemAddNow(6000, &sceneSystem);
    systemAddNow(6500, &heightmapTerrainSystem);
    systemAddNow(8000, &lightSystem);
    systemAddNow(9000, &meshSystem);
    systemAddNow(10000, &renderSystem);

    utils::signalEmit("ecsInitialized", nullptr);
}

void ecsDestroy(void) {
    // Destroy systems in reverse order so the renderer shuts down before
    // the window system (SDL_Quit closes the X11 display, which the AMD
    // Vulkan driver needs for swapchain destruction).
    for (i32 i = (i32)static_cast<i32>(ecs.systems.size()) - 1; i >= 0; i--) {
        System* system = ecs.systems[i];
        utils::warn("remove system: %s", system->name);
        system->removed();
    }

    // Free CPU-side scene data after all systems have cleaned up.
    // GPU scene resources are already freed by the renderer's removed().
    for (i32 i = (i32)static_cast<i32>(ecs.scenes.size()) - 1; i >= 0; i--) {
        sceneDestroy(ecs.scenes[i]);
    }

    // The default scene is statically allocated and never added to
    // ecs.scenes, so free only its owned contents (component sets, entities,
    // extras).  Systems that used it (camera, transform db, ...) are already
    // destroyed above.
    sceneCleanupContents(ecs.defaultScene);
}

void ecsPreUpdate(void) {  // runs every frame
    double now              = utils::nanos();
    ecs.totalCpuElapsed     = ecs.totalCpuElapsedTemp;
    ecs.totalCpuElapsedTemp = now;
    /* Index-based iteration: system callbacks may call systemAddNow(), which
     * can reallocate ecs.systems' internal buffer. Range-for iterators would
     * dangle after that reallocation (heap-use-after-free). Index access always
     * resolves through the current storage, so it is safe. Snapshotting the
     * size means systems added mid-frame start running next frame. */
    const i32 n = static_cast<i32>(ecs.systems.size());
    for (i32 i = 0; i < n; i++) {
        systemPreUpdate(ecs.systems[i]);
    }
}

/* Key edges (input.pressed / input.released) are raised once per *render*
 * frame, but this loop runs on a fixed 60 Hz tick: at a higher render rate
 * most frames drain no substep at all (measured ~83% at ~320 fps), and the
 * next frame's sdlInputReset() clears the edge. Any system sampling
 * input.pressed in update() — the pause-menu ESC key among them — therefore
 * never sees most presses, so the key has to be pressed several times.
 * heldPressed/heldReleased keep an edge until one substep has read it. */
static i32 heldPressed  = -1;
static i32 heldReleased = -1;

static void ecsUpdateForTimer(void) {
    frameLogUpdateSubstep();
    // Feed the substeps the edge held over from an earlier frame when this
    // frame polled none: the skipped frames queued it up for this one.
    if (input.pressed == -1)  input.pressed  = heldPressed;
    if (input.released == -1) input.released = heldReleased;

    const i32 n = static_cast<i32>(ecs.systems.size());
    for (i32 i = 0; i < n; i++) {
        systemUpdate(ecs.systems[i]);
    }

    // Consumed. Later substeps of this frame must not act on the same press
    // again (a hitch frame runs many substeps and used to handle one ESC key
    // as many times), and nothing may carry over past this frame.
    heldPressed  = -1;
    heldReleased = -1;
    input.pressed  = -1;
    input.released = -1;
}

void ecsUpdate(void) {  // might not run every frame, might run multiple times per frame
    // Queue this frame's edges for the substeps, then hand them back so the
    // once-per-frame readers (preUpdate/postUpdate: player actions, flying
    // camera, physics/sound/RMLUI hotkeys) keep seeing exactly their own edge.
    const i32 framePressed  = input.pressed;
    const i32 frameReleased = input.released;
    if (framePressed != -1)  heldPressed  = framePressed;
    if (frameReleased != -1) heldReleased = frameReleased;

    utils::timerUpdate(ecsUpdateForTimer);

    input.pressed  = framePressed;
    input.released = frameReleased;
}

void ecsPostUpdate(void) {  // runs every frame
    /* Same rationale as ecsPreUpdate: stay safe against mid-loop
     * systemAddNow()/systemRemove() calls from system callbacks. */
    const i32 n = static_cast<i32>(ecs.systems.size());
    for (i32 i = 0; i < n; i++) {
        systemPostUpdate(ecs.systems[i]);
    }
    ecs.totalCpuElapsedTemp = utils::nanos() - ecs.totalCpuElapsedTemp;
}

/*
------------------------------------------
SYSTEM
------------------------------------------
*/

static void systemRemoveLater(void* pSystem) {
    System* system = static_cast<System*>(pSystem);
    for (i32 i = 0, si = static_cast<i32>(ecs.systems.size()); i < si; i++) {
        if (ecs.systems[i] == system) {
            ecs.systems.erase(ecs.systems.begin() + i);
            system->removed();
            break;
        }
    }
}

void systemRemove(System* system) {
    utils::futureTaskAdd(0, systemRemoveLater, system);
}

static bool systemIsRegistered(System* system) {
    for (i32 i = 0, si = static_cast<i32>(ecs.systems.size()); i < si; i++) {
        if (ecs.systems[i] == system) return true;
    }
    return false;
}

static void systemAddDelayed(void* pSystem) {
    System* system = static_cast<System*>(pSystem);
    // Idempotent add: re-entering a state that adds the same systems would
    // otherwise duplicate the entry (double added()/update()/removed()
    // lifetimes — a classic crash source).
    if (systemIsRegistered(system)) {
        utils::warn("ecs: system %s already registered, skipping duplicate add", system->name);
        return;
    }
    utils::info("ecs: adding system %s", system->name);
    ecs.systems.push_back(system);
    std::sort(ecs.systems.begin(), ecs.systems.end(), [](const System* a, const System* b) { return a->priority < b->priority; });
    system->added();
}

void systemAdd(int priority, System* system) {
    system->priority = priority;
    utils::futureTaskAdd(0, systemAddDelayed, system);
}

void systemAddNow(int priority, System* system) {
    system->priority = priority;
    // See systemAddDelayed: never register the same System twice.
    if (systemIsRegistered(system)) {
        utils::warn("ecs: system %s already registered, skipping duplicate add", system->name);
        return;
    }
    utils::info("ecs: adding system %s", system->name);
    ecs.systems.push_back(system);
    std::sort(ecs.systems.begin(), ecs.systems.end(), [](const System* a, const System* b) { return a->priority < b->priority; });
    system->added();
}
}  // namespace engine

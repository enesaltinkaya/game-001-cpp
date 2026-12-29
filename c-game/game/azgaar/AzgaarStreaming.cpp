#include "AzgaarStreaming.h"
#include "azgaar/AzgaarStreaming.h"
#include "azgaar/AzgaarWorld.h"
#include "azgaar/AzgaarProps.h"
#include "azgaar/AzgaarRivers.h"
#include "loadingAzgaar/LoadingAzgaar.h"
#include "logger/Logger.h"
#include "ecs/Ecs.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/transform/TransformComponent.h"
#include "ecs/system/window/WindowSystem.h"
#include "renderer/vulkan/pass/grass/VulkanGrassPass.h"
#include "renderer/vulkan/pass/heightmap_terrain/VulkanHeightmapTerrainPass.h"

namespace game {

AzgaarStreamingSystem azgaarStreamingSystem;

AzgaarStreamingSystem::AzgaarStreamingSystem() : engine::System("azgaarStreaming") {}

static const AzgaarWorld* streamWorld;

void AzgaarStreamingSystem::added() {
    streamWorld = loadingAzgaarGetWorld();
    if (!streamWorld) {
        utils::warn("azgaarStreaming: no retained world available; streaming disabled");
        return;
    }
    // Build the vegetation / landmark system (merged species meshes, road hash,
    // scatter pool).  Tiles scatter lazily as the active heightmap fills.
    azgaarPropsInit(streamWorld);
    utils::info("azgaarStreaming: started");
}

void AzgaarStreamingSystem::removed() {
    azgaarPropsDestroy();
    streamWorld = nullptr;
}

void AzgaarStreamingSystem::update() {
    // Drive the props scatter (polls the active heightmap for READY tiles,
    // enqueues deterministic scatter jobs, pushes wind each frame).
    azgaarPropsUpdate();

    // Terrain debug toggles for the heightmap pass.
    //   Ctrl+Shift+W : wireframe overlay
    //   Ctrl+Shift+E : debug height ramp (E for elevation; Ctrl+Shift+H is the
    //                  physics/navmesh debug viz toggle)
    if (engine::input.pressed == KEY_W && engine::input.ctrl && engine::input.shift) {
        engine::vulkanHeightmapTerrainSetWireFrameEnabled(!engine::vulkanHeightmapTerrainIsWireFrameEnabled());
        utils::info("terrain wireframe toggled (heightmap)");
    }

    if (engine::input.pressed == KEY_E && engine::input.ctrl && engine::input.shift) {
        bool enabled = !engine::vulkanHeightmapTerrainIsDebugHeightRampEnabled();
        engine::vulkanHeightmapTerrainSetDebugHeightRampEnabled(enabled);
        utils::info("heightmap debug height ramp %s", enabled ? "enabled" : "disabled");
    }

    if (!streamWorld) return;

    // Keep the near-camera high-resolution river-bed corridor centred on the
    // active camera.  azgaarRiverBedUpdate is a no-op until the camera has
    // moved AZGAAR_RIVER_BED_REBUILD_M, so this is cheap per frame.
    engine::Entity* camEntity = engine::cameraGetEntity();
    if (camEntity) {
        engine::Transform* t = getComponent(camEntity->scene, engine::Transform, camEntity->id);
        if (t) {
            azgaarRiverBedUpdate(t->pos[0], t->pos[2]);
            // Re-centre the grass river-channel mask on the grass field (the
            // player), falling back to the camera before the field exists.
            float centerX = t->pos[0];
            float centerZ = t->pos[2];
            float grassCenter[2];
            if (engine::vulkanGrassFieldCenter(grassCenter)) {
                centerX = grassCenter[0];
                centerZ = grassCenter[1];
            }
            azgaarRiverGrassMaskUpdate(centerX, centerZ,
                                       engine::vulkanGrassFieldRadius());
        }
    }
}}  // namespace game

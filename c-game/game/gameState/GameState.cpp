#include <stdlib.h>
#include <algorithm>
#include "gameState/GameState.h"
#include "Game.h"
#include "ecs/Ecs.h"
#include "ecs/system/System.h"
#include "ecs/system/scene/SceneSystem.h"
#include "ecs/system/animation/AnimatorComponent.h"
#include "ecs/system/window/WindowSystem.h"
#include "ecs/system/camera/flyingCamera/FlyingCamera.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include "renderer/Renderer.h"
#include "player/Player.h"
#include "character/CharacterSystem.h"
#include "combat/Combat.h"
#include "enemy/EnemySystem.h"
#include "navmesh/NavMeshSystem.h"
#include "debugMarker/DebugMarker.h"
#include "hud/Hud.h"
#include "compassGui/CompassGui.h"
#include "zoneGui/ZoneGui.h"
#include "cameraGui/CameraGui.h"
#include "playerGui/PlayerGui.h"
#include "playerActionsGui/PlayerActionsGui.h"
#include "azgaar/AzgaarCellTracker.h"
#include "azgaar/AzgaarWater.h"
#include "mainMenu/MainMenu.h"
#include "mainMenu/MainMenuGui.h"
#include "loadingAzgaar/LoadingAzgaar.h"
#include "azgaar/AzgaarStreaming.h"
#include "azgaar/AzgaarAgents.h"
#include "pauseMenu/PauseMenuGui.h"
#include "settingsGui/SettingsGui.h"
#include "settingsGui/graphics/SettingsGraphicsGui.h"
#include "renderer/gui/rmlui/GuiManagerRmlUi.h"
#include "events/Events.h"
#include "futuretask/FutureTask.h"
#include "timer/Timer.h"
#include <stdio.h>
#include <string.h>

namespace game {
static GameState currentState;
static GameState prevState;
static float transitionProgress;
// TEMP DEBUG: ENGINE_TEST_REENTRY drives an unattended
// main menu -> loading -> gameplay -> main menu -> loading ... cycle.
static bool testReentryActive;
static double testStateEnterTime;
// ENGINE_HIDE_GUI: drop all in-world UI overlays (HUD, compass, zone,
// camera/player debug GUIs) once gameplay starts — for clean automated
// screenshots/logs.
static bool hideGameplayGui;

// timer.timeSinceStart is in nanoseconds.
#define TEST_REENTRY_MENU_WAIT_NS     (2.0 * BILLION)  // wait in the main menu (first start and after re-entry)
#define TEST_REENTRY_GAMEPLAY_WAIT_NS (2.0 * BILLION)  // wait after entering the world completes

#define STATE_TABLE_SIZE 8
static StateCallbacks stateTable[STATE_TABLE_SIZE];

static GameplayLoadState gameplayLoadState;

// Assets transferred from Loading state
static engine::Scene* gameplayScene;
static engine::Scene* gameplayAnimationsScene;
static engine::Scene* gameplayPlayerScene;

static void gameStateRendererInitialized(void*);

// ── Asset transfer setters (called by the loading state) ───────────────────

void gameStateSetLoadedScene(engine::Scene* scene) {
    gameplayScene = scene;
}

void gameStateSetLoadedAnimationsScene(engine::Scene* scene) {
    gameplayAnimationsScene = scene;
}

// ── Registration ─────────────────────────────────────────────────────────────

void gameStateRegisterInternal(GameState state, StateCallbacks callbacks) {
    if (static_cast<int>(state) >= STATE_TABLE_SIZE) {
        utils::error("gameStateRegisterInternal: state %d out of bounds (max %d)",
              static_cast<int>(state),
              STATE_TABLE_SIZE - 1);
        return;
    }
    stateTable[state] = callbacks;
}

// ── Init ─────────────────────────────────────────────────────────────────────

void gameStateInit(void) {
    transitionProgress      = 1.0f;
    gameplayLoadState       = GAMEPLAY_LOADED_NONE;
    gameplayScene           = nullptr;
    gameplayAnimationsScene = nullptr;
    gameplayPlayerScene     = nullptr;

    gameStateRegisterInternal(STATE_MAIN_MENU,
                              StateCallbacks{
                                  .enter     = gameStateMainMenuEnter,
                                  .exit      = gameStateMainMenuExit,
                                  .preUpdate = nullptr,
                                  .update    = gameStateMainMenuUpdate,
                              });

    gameStateRegisterInternal(STATE_LOADING_AZGAAR,
                              StateCallbacks{
                                  .enter     = gameStateLoadingAzgaarEnter,
                                  .exit      = gameStateLoadingAzgaarExit,
                                  .preUpdate = nullptr,
                                  .update    = gameStateLoadingAzgaarUpdate,
                              });

    gameStateRegisterInternal(STATE_GAMEPLAY,
                              StateCallbacks{
                                  .enter     = gameStateGameplayEnter,
                                  .exit      = gameStateGameplayExit,
                                  .preUpdate = gameStateGameplayPreUpdate,
                                  .update    = gameStateGameplayUpdate,
                              });

    testReentryActive = getenv("ENGINE_TEST_REENTRY") != nullptr;
    hideGameplayGui   = getenv("ENGINE_HIDE_GUI") != nullptr;

    utils::signalSubscribe("rendererInitialized", gameStateRendererInitialized);
}

static void gameStateSkipToLoading(void) {
    gameStateTransition(STATE_LOADING_AZGAAR);
}

static void gameStateRendererInitialized(void* _) {
    static_cast<void>(_);
    // Auto-skip main menu for automated testing (screenshots, logs, etc.)
    if (getenv("ENGINE_SKIP_MAIN_MENU")) {
        utils::futureTaskAddNoParam(500, gameStateSkipToLoading);
    }
    gameStateTransition(STATE_MAIN_MENU);
}

// ── Transition ───────────────────────────────────────────────────────────────

void gameStateTransition(GameState target) {
    // Ignore requests to enter the state we are already in — including while
    // a transition into it is still in progress.  A double click on "Enter
    // World" used to re-run the loading state's enter() mid-transition:
    // systems were added to the ECS twice and the in-flight world load was
    // torn down while async workers were still using it static_cast<SIGSEGV>(.)
    if (target == currentState) return;

    prevState          = currentState;
    transitionProgress = 0.0f;

    if (currentState != target && stateTable[currentState].exit) {
        stateTable[currentState].exit();
    }

    currentState = target;
    testStateEnterTime = utils::timer.timeSinceStart;  // TEMP DEBUG: ENGINE_TEST_REENTRY

    if (stateTable[currentState].enter) {
        stateTable[currentState].enter();
    }
}

// ── Update ───────────────────────────────────────────────────────────────────

/* Runs once per render frame, right after the window system polled the input.
 * Used for the keys a RMLUI document also reacts to, so that both sides read
 * the same GUI state within the same frame (see StateCallbacks::preUpdate). */
void gameStatePreUpdate(void) {
    if (stateTable[currentState].preUpdate) {
        stateTable[currentState].preUpdate();
    }
}

void gameStateUpdate(void) {
    // TEMP DEBUG: ENGINE_TEST_REENTRY drives the crash repro without input:
    // main menu (3 s) -> loading -> gameplay (3 s after world entry completes)
    // -> main menu (3 s) -> re-enter world.
    if (testReentryActive) {
        double elapsed = utils::timer.timeSinceStart - testStateEnterTime;
        if (currentState == STATE_MAIN_MENU && elapsed >= TEST_REENTRY_MENU_WAIT_NS) {
            utils::info("testReentry: main menu -> loading");
            gameStateTransition(STATE_LOADING_AZGAAR);
        } else if (currentState == STATE_GAMEPLAY && elapsed >= TEST_REENTRY_GAMEPLAY_WAIT_NS) {
            utils::info("testReentry: gameplay -> main menu");
            gameStateTransition(STATE_MAIN_MENU);
        }
    }

    if (transitionProgress < 1.0f) {
        transitionProgress += utils::timer.dt;
        if (transitionProgress > 1.0f) transitionProgress = 1.0f;
    }

    if (stateTable[currentState].update) {
        stateTable[currentState].update();
    }
}

GameState gameStateCurrent(void) {
    return currentState;
}

GameplayLoadState gameStateGameplayLoadState(void) {
    return gameplayLoadState;
}

/* ── Main Menu callbacks ─────────────────────────────────────────────────── */

void gameStateMainMenuEnter(void) {
    engine::systemAdd(gameSystem.priority + 1, &mainMenu);
}

void gameStateMainMenuExit(void) {
    engine::systemRemove(&mainMenu);
}

void gameStateMainMenuUpdate(void) {
    // F8 debug shortcut to skip straight to gameplay (hides the menu first,
    // same as the button press).
    if (engine::input.pressed == KEY_F8) {
        game::playGame();
    }
}

/* ── Azgaar loading callbacks ─────────────────────────────────────────────── */

void gameStateLoadingAzgaarEnter(void) {
    // Reuse the normal player bootstrap, but keep Azgaar loading isolated from
    // the existing .dat terrain/scene loader.
    engine::systemAddNow(gameSystem.priority + 2, &playerSystem);
    engine::systemAddNow(gameSystem.priority + 1, &loadingAzgaarSystem);
    // OnEnter is light: it shows the loading screen and defers the heavy sync
    // world init to the next frame (future task), so the menu-hide transition
    // frame gets presented before the load work blocks the main thread.
    loadingAzgaarOnEnter();
}

void gameStateLoadingAzgaarExit(void) {
    loadingAzgaarOnExit();
    engine::systemRemove(&loadingAzgaarSystem);
}

void gameStateLoadingAzgaarUpdate(void) {
    // Input is handled inside loadingAzgaarSystem.update()
}

/* ── Gameplay callbacks ──────────────────────────────────────────────────── */

/* ── Debug: headless settings GUI ───────────────────────────────────────────
 * ENGINE_OPEN_SETTINGS_GUI opens the settings GUI a moment after gameplay
 * starts, so the GUI can be screenshot-verified without input: "graphics"
 * opens the graphics tab directly, any other value the main settings page. */
static char headlessSettingsEnv[32];
static char headlessSettingsLoaded = 0;
static char headlessSettingsOpened = 0;

static void headlessSettingsGraphicsSwitch(void) {
    /* settingsGui is added (and its main document shown) by now — hide it
     * and open the graphics tab (mirrors showGraphicsSettings). */
    settingsGuiHide();
    engine::guiManagerAddGuiNextFrame(&settingsGraphicsGui);
}

static void headlessSettingsOpen(void) {
    if (!settingsGuiIsShowing()) {
        engine::guiManagerAddGuiNextFrame(&settingsGui);
    }
    if (strcmp(headlessSettingsEnv, "graphics") == 0) {
        utils::futureTaskAddNoParam(50, headlessSettingsGraphicsSwitch);
    }
}

/* Debug hook: ENGINE_OPEN_PLAYER_GUI=1 opens the player debug panel a moment
 * after gameplay starts, so its Azgaar readouts can be screenshot-verified
 * without input. */
static bool headlessPlayerGuiOpened;

static void headlessPlayerGuiOpen(void) {
    engine::guiManagerAddGuiNextFrame(&playerGui);
}

static bool gameStateFindFastFlyStart(const AzgaarWorld* world,
                                      float* outX,
                                      float* outZ,
                                      float* outYaw) {
    if (!world || world->cells.empty() || world->metersPerPixel <= 0.0) return false;

    // Find the land cell closest to any map edge. This keeps the debug flight
    // on an edge without making the player wait through a long ocean crossing.
    float bestDistance = 0.0f;
    float bestMapX = 0.0f;
    float bestMapY = 0.0f;
    int bestEdge = -1;
    for (const AzgaarCell& cell : world->cells) {
        if (cell.height < AZGAAR_SEA_LEVEL_HEIGHT) continue;

        const float edgeDistances[4] = {
            cell.x,
            static_cast<float>(world->widthPx) - cell.x,
            cell.y,
            static_cast<float>(world->heightPx) - cell.y,
        };
        for (int edge = 0; edge < 4; ++edge) {
            if (bestEdge < 0 || edgeDistances[edge] < bestDistance) {
                bestDistance = edgeDistances[edge];
                bestEdge = edge;
                bestMapX = cell.x;
                bestMapY = cell.y;
            }
        }
    }
    if (bestEdge < 0) return false;

    const float metersPerPixel = static_cast<float>(world->metersPerPixel);
    const float insetX = std::min(100.0f / metersPerPixel,
                                  static_cast<float>(world->widthPx) * 0.5f);
    const float insetY = std::min(100.0f / metersPerPixel,
                                  static_cast<float>(world->heightPx) * 0.5f);
    float startMapX = bestMapX;
    float startMapY = bestMapY;
    float yaw = 0.0f;

    switch (bestEdge) {
        case 0:  // map left: enter from world +X, fly toward world -X
            startMapX = insetX;
            yaw = GLM_PIf * 0.5f;
            break;
        case 1:  // map right: enter from world -X, fly toward world +X
            startMapX = static_cast<float>(world->widthPx) - insetX;
            yaw = -GLM_PIf * 0.5f;
            break;
        case 2:  // map top: enter from world +Z, fly toward world -Z
            startMapY = insetY;
            yaw = 0.0f;
            break;
        default:  // map bottom: enter from world -Z, fly toward world +Z
            startMapY = static_cast<float>(world->heightPx) - insetY;
            yaw = GLM_PIf;
            break;
    }

    azgaarMapToWorld(world, startMapX, startMapY, outX, outZ);
    *outYaw = yaw;
    utils::info("FAST_FLY: edge %d has nearest land %.1f m inland",
                bestEdge, bestDistance * metersPerPixel);
    return true;
}

static void gameStateApplyFastFlyCellOverride(const AzgaarWorld* world, float* outX, float* outZ) {
    const char* env = getenv("FAST_FLY_CELL");
    if (!env || !*env) return;
    if (!world || world->cells.empty() || world->cellCount == 0u) {
        utils::warn("FAST_FLY_CELL: world has no cells");
        return;
    }

    char* end = nullptr;
    const unsigned long id = strtoul(env, &end, 10);
    if (end == env || *end != '\0' || id >= world->cellCount) {
        utils::warn("FAST_FLY_CELL: invalid cell '%s' (expected 0..%u); using automatic start",
                    env, world->cellCount - 1u);
        return;
    }

    const AzgaarCell& cell = world->cells[id];
    azgaarMapToWorld(world, cell.x, cell.y, outX, outZ);
    utils::info("FAST_FLY: cell %lu start map=(%.2f, %.2f) world=(%.1f, %.1f)",
                id, cell.x, cell.y, *outX, *outZ);
}

static void gameStateStartFastFly(void) {
    if (!engine::flyingCameraFastFlyEnabled()) return;

    const AzgaarWorld* world = loadingAzgaarGetWorld();
    engine::HeightmapTerrain* terrain = engine::heightmapTerrainGetActive();
    if (!world || !terrain || world->widthPx <= 0.0 || world->heightPx <= 0.0 ||
        world->metersPerPixel <= 0.0) {
        utils::warn("FAST_FLY: Azgaar terrain is not ready");
        return;
    }

    // The saved player transform is deliberately not consulted for this debug run.
    float startX, startZ, yaw;
    if (!gameStateFindFastFlyStart(world, &startX, &startZ, &yaw)) {
        utils::warn("FAST_FLY: no land cells found; using the western edge");
        const float halfWidth = static_cast<float>(world->widthPx * world->metersPerPixel * 0.5);
        const float inset = std::min(100.0f, halfWidth * 0.5f);
        startX = -halfWidth + inset;
        startZ = 0.0f;
        yaw = -GLM_PIf * 0.5f;
    }

    gameStateApplyFastFlyCellOverride(world, &startX, &startZ);

    const float ground = engine::heightmapTerrainSamplePhysics(terrain, startX, startZ);
    const float waterLevel = azgaarSeaLevelMeters(world) + AZGAAR_WATER_SURFACE_OFFSET;
    const float surface = fmaxf(ground, waterLevel);

    vec3 cameraPos = {startX, surface + engine::FAST_FLY_ALTITUDE_M, startZ};
    vec3 playerPos = {cameraPos[0], cameraPos[1], cameraPos[2]};
    // Match playerFollowFlyingCamera's foot offset from the flying camera.
    playerPos[1] -= 3.0f;
    if (!playerTeleportTo(playerPos)) {
        utils::warn("FAST_FLY: player is not ready");
        return;
    }

    if (!engine::flyingCameraStartFastFly(cameraPos, yaw, waterLevel)) {
        utils::warn("FAST_FLY: could not start flying camera");
        return;
    }
    utils::info("FAST_FLY: player teleported to (%.1f, %.1f, %.1f)",
                playerPos[0], playerPos[1], playerPos[2]);
}

void gameStateGameplayEnter(void) {
    gameplayLoadState = GAMEPLAY_LOADED_READY;
    engine::flyingCameraLoadForGameplay();
    gameStateStartFastFly();
    utils::signalEmit("gameLoaded", nullptr);
    // playerSystem was already added during STATE_LOADING
    engine::systemAdd(gameSystem.priority + 1, &characterSystem);
    engine::systemAdd(gameSystem.priority + 1, &combatSystem);
    engine::systemAdd(gameSystem.priority + 1, &enemySystem);
    engine::systemAdd(gameSystem.priority + 1, &debugMarkerSystem);
    engine::systemAdd(gameSystem.priority + 1, &navMeshSystem);
    engine::systemAdd(gameSystem.priority + 1, &azgaarStreamingSystem);
    engine::systemAdd(gameSystem.priority + 1, &azgaarAgentsSystem);
    engine::systemAdd(gameSystem.priority + 1, &azgaarCellTrackerSystem);
    if (hideGameplayGui) {
        // Automated runs: keep frames free of UI overlays. The always-on
        // debug GUIs registered earlier (renderer init) are removed;
        // hud/compass/zone simply aren't added. The camera, player and
        // player-actions panels are off by default, so nothing to drop here.
        engine::guiManagerRemoveGuiNextFrame(&azgaarAgentGui);
        engine::guiManagerRemoveGuiNextFrame(&engine::rmluiShowFpsGui);
    } else {
        engine::guiManagerAddGuiNextFrame(&hud);
        engine::guiManagerAddGuiNextFrame(&compassGui);
        engine::guiManagerAddGuiNextFrame(&zoneGui);
        engine::guiManagerAddGuiNextFrame(&azgaarAgentGui);
    }
    /* Debug hook: open the settings GUI headlessly (see the header comment
     * above). Fires once, after the world has settled. */
    if (!headlessSettingsLoaded) {
        headlessSettingsLoaded = 1;
        const char* v = getenv("ENGINE_OPEN_SETTINGS_GUI");
        if (v) snprintf(headlessSettingsEnv, sizeof(headlessSettingsEnv), "%s", v);
    }
    if (headlessSettingsEnv[0] && !headlessSettingsOpened && !hideGameplayGui) {
        headlessSettingsOpened = 1;
        utils::futureTaskAddNoParam(2000, headlessSettingsOpen);
    }
    if (getenv("ENGINE_OPEN_PLAYER_GUI") && !headlessPlayerGuiOpened && !hideGameplayGui) {
        headlessPlayerGuiOpened = true;
        utils::futureTaskAddNoParam(2000, headlessPlayerGuiOpen);
    }
}

void gameStateGameplayExit(void) {
    engine::flyingCameraStopFastFly();
    engine::systemRemove(&characterSystem);
    engine::systemRemove(&combatSystem);
    engine::systemRemove(&enemySystem);
    engine::systemRemove(&debugMarkerSystem);
    engine::systemRemove(&navMeshSystem);
    engine::systemRemove(&azgaarAgentsSystem);
    engine::systemRemove(&azgaarStreamingSystem);
    engine::systemRemove(&azgaarCellTrackerSystem);
    engine::systemRemove(&playerSystem);
    engine::guiManagerRemoveGuiNextFrame(&hud);
    engine::guiManagerRemoveGuiNextFrame(&compassGui);
    engine::guiManagerRemoveGuiNextFrame(&zoneGui);
    engine::guiManagerRemoveGuiNextFrame(&azgaarAgentGui);

    // Destroy Vulkan backends + free CPU data for each scene.
    // (playerScene is destroyed by playerSystem.removed())
    if (gameplayAnimationsScene) {
        engine::rendererSceneDestroy(gameplayAnimationsScene);
        engine::sceneDestroy(gameplayAnimationsScene);
        gameplayAnimationsScene = nullptr;
    }
    if (gameplayScene) {
        engine::rendererSceneDestroy(gameplayScene);
        engine::sceneDestroy(gameplayScene);
        gameplayScene = nullptr;
    }
    // gameplayPlayerScene is owned by playerSystem; it cleans up itself.
    gameplayPlayerScene = nullptr;

    // Free the world data retained for streaming during gameplay (also
    // detaches the heightmap and destroys grass/water/roads).
    loadingAzgaarReleaseWorld();

    gameplayLoadState = GAMEPLAY_LOADED_NONE;
}

void gameStateGameplayPreUpdate(void) {
    // Camera, player and player-actions panels are hidden by default;
    // Ctrl+Shift+P shows or hides all three of them together.
    if (engine::input.ctrl && engine::input.shift && engine::input.pressed == KEY_P) {
        cameraGuiToggle();
        playerGuiToggle();
        playerActionsGuiToggle();
    }

    if (engine::input.pressed == KEY_ESCAPE) {
        // Only add if no menu is showing: while the pause menu or the settings
        // chain is open (settingsGui stays registered — sub-pages only hide its
        // document), ESC is handled by the focused RMLUI document
        // (pauseKeyDown / settingsKeyDown / *SettingsKeyDown -> *Close).
        // Re-adding here would race the removal and pop the game menu on top
        // of settings (addGui does not dedupe).
        // This must stay in preUpdate, not the fixed-timestep update(): the
        // RMLUI handlers run once per render frame and queue the removal as a
        // future task, which is drained at the top of the next frame. An ESC
        // edge reaching this side later would then see the menu already gone
        // and open it again.
        if (!pauseMenuGuiIsShowing() && !settingsGuiIsShowing()) {
            engine::guiManagerAddGuiNextFrame(&pauseMenuGui);
        }
    }
}

void gameStateGameplayUpdate(void) {
    // Track the player scene once it becomes available (loaded async)
    if (!gameplayPlayerScene) {
        gameplayPlayerScene = getPlayerScene();
    }
}
}  // namespace game

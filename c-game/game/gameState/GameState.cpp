#include <stdlib.h>
#include "gameState/GameState.h"
#include "Game.h"
#include "ecs/Ecs.h"
#include "ecs/system/System.h"
#include "ecs/system/scene/SceneSystem.h"
#include "ecs/system/animation/AnimatorComponent.h"
#include "ecs/system/window/WindowSystem.h"
#include "ecs/system/camera/flyingCamera/FlyingCamera.h"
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
#include "mainMenu/MainMenu.h"
#include "mainMenu/MainMenuGui.h"
#include "loadingAzgaar/LoadingAzgaar.h"
#include "azgaar/AzgaarStreaming.h"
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

void gameStateGameplayEnter(void) {
    gameplayLoadState = GAMEPLAY_LOADED_READY;
    engine::flyingCameraLoadForGameplay();
    utils::signalEmit("gameLoaded", nullptr);
    // playerSystem was already added during STATE_LOADING
    engine::systemAdd(gameSystem.priority + 1, &characterSystem);
    engine::systemAdd(gameSystem.priority + 1, &combatSystem);
    engine::systemAdd(gameSystem.priority + 1, &enemySystem);
    engine::systemAdd(gameSystem.priority + 1, &debugMarkerSystem);
    engine::systemAdd(gameSystem.priority + 1, &navMeshSystem);
    engine::systemAdd(gameSystem.priority + 1, &azgaarStreamingSystem);
    engine::systemAdd(gameSystem.priority + 1, &azgaarCellTrackerSystem);
    if (hideGameplayGui) {
        // Automated runs: keep frames free of UI overlays. The always-on
        // debug GUIs registered earlier (renderer init) are removed;
        // hud/compass/zone simply aren't added. The camera, player and
        // player-actions panels are off by default, so nothing to drop here.
        engine::guiManagerRemoveGuiNextFrame(&engine::rmluiShowFpsGui);
    } else {
        engine::guiManagerAddGuiNextFrame(&hud);
        engine::guiManagerAddGuiNextFrame(&compassGui);
        engine::guiManagerAddGuiNextFrame(&zoneGui);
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
    engine::systemRemove(&characterSystem);
    engine::systemRemove(&combatSystem);
    engine::systemRemove(&enemySystem);
    engine::systemRemove(&debugMarkerSystem);
    engine::systemRemove(&navMeshSystem);
    engine::systemRemove(&azgaarStreamingSystem);
    engine::systemRemove(&azgaarCellTrackerSystem);
    engine::systemRemove(&playerSystem);
    engine::guiManagerRemoveGuiNextFrame(&hud);
    engine::guiManagerRemoveGuiNextFrame(&compassGui);
    engine::guiManagerRemoveGuiNextFrame(&zoneGui);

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

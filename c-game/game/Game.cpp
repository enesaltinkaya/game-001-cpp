#include "Game.h"
#include "Game.h"
#include "ecs/Ecs.h"
#include "ecs/system/System.h"
#include "events/Events.h"
#include "c-game/game/loadingAzgaar/LoadingAzgaar.h"

namespace game {

GameSystem gameSystem;

GameSystem::GameSystem() : engine::System("game") {}

[[maybe_unused]]
static void autoEnter(void*) {
    gameStateTransition(STATE_LOADING_AZGAAR);
}

static void gameRendererInitialized(void* _) {
    static_cast<void>(_);
    // futureTaskAdd(500, autoEnter, nullptr);
    // The camera, player and player-actions panels are hidden by default;
    // Ctrl+Shift+P toggles all three during gameplay (see
    // gameStateGameplayPreUpdate).
}

// The retained Azgaar world is only released through the loading state's exit
// path — which a plain shutdown during gameplay never goes through — leaving
// its climate GPU textures alive when the renderer destroys the device.
// Release it at teardown instead. Higher priority than the render system
// (10000), so ecsDestroy() (reverse order) runs this before the renderer
// disposes Vulkan.

class AzgaarWorldCleanupSystem : public engine::System {
public:
    AzgaarWorldCleanupSystem();
    void removed() override;
};

AzgaarWorldCleanupSystem azgaarWorldCleanupSystem;

AzgaarWorldCleanupSystem::AzgaarWorldCleanupSystem() : engine::System("azgaarWorldCleanup") {}

void AzgaarWorldCleanupSystem::removed() {
    loadingAzgaarReleaseWorld();
}

void GameSystem::added() {
    gameStateInit();
    utils::signalSubscribe("rendererInitialized", gameRendererInitialized);
    engine::systemAddNow(10500, &azgaarWorldCleanupSystem);
}

void GameSystem::removed() {}

void GameSystem::preUpdate() {
    gameStatePreUpdate();
}

void GameSystem::update() {
    gameStateUpdate();
}

void GameSystem::postUpdate() {}
}  // namespace game

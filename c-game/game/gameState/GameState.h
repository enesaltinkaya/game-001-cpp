#pragma once

#include <stddef.h>
#include "ecs/system/scene/Scene.h"  // IWYU pragma: keep

/* ── Forward declarations ─────────────────────────────────────────────────── */

/* ── States ────────────────────────────────────────────────────────────────── */

namespace game {
enum GameState {
    STATE_NONE,
    STATE_MAIN_MENU,
    STATE_LOADING_AZGAAR,
    STATE_GAMEPLAY,
};

/* ── Callbacks per state ───────────────────────────────────────────────────── */

struct StateCallbacks {
    void (*enter)(void);
    void (*exit)(void);
    /* preUpdate runs once per render frame, before the fixed-timestep update().
     * Put key handling here: a GUI's own key handling (RMLUI document handlers)
     * also runs once per render frame, so the two stay in step. */
    void (*preUpdate)(void);
    void (*update)(void);
};

/* ── Public API ────────────────────────────────────────────────────────────── */

void gameStateInit(void);
void gameStateTransition(GameState target);
void gameStatePreUpdate(void);
void gameStateUpdate(void);
GameState gameStateCurrent(void);

/* ── Helpers for state callbacks ───────────────────────────────────────────── */

static inline void gameStateRegister(GameState state, StateCallbacks callbacks) {
    extern void gameStateRegisterInternal(GameState, StateCallbacks);
    gameStateRegisterInternal(state, callbacks);
}

/* ── Callback declarations (implemented in GameState.c) ────────────────────── */

void gameStateMainMenuEnter(void);
void gameStateMainMenuExit(void);
void gameStateMainMenuUpdate(void);

void gameStateLoadingAzgaarEnter(void);
void gameStateLoadingAzgaarExit(void);
void gameStateLoadingAzgaarUpdate(void);

void gameStateGameplayEnter(void);
void gameStateGameplayExit(void);
void gameStateGameplayPreUpdate(void);
void gameStateGameplayUpdate(void);

/* ── Load state for async transitions ──────────────────────────────────────── */

enum GameplayLoadState {
    GAMEPLAY_LOADED_NONE,
    GAMEPLAY_LOADED_ANIMATIONS,
    GAMEPLAY_LOADED_READY,
};

GameplayLoadState gameStateGameplayLoadState(void);

/* ── Asset transfer from Loading state to Gameplay state ─────────────────── */

void gameStateSetLoadedScene(engine::Scene* scene);
void gameStateSetLoadedAnimationsScene(engine::Scene* scene);
}  // namespace game

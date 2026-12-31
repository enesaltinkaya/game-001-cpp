# Reentry crash fixing plan

Status: **proposed; no crash fix implemented yet.**

Companion notes: [`enter-world-loading-profile.md`](enter-world-loading-profile.md) (the separately noticed reentry failure) and [`enter-world-loading-optimization-plan.md`](enter-world-loading-optimization-plan.md) (Stage 8 lifecycle verification).

## Known evidence

- `ENGINE_TEST_REENTRY` drives an unattended `main menu -> loading -> gameplay -> main menu -> loading` cycle in `c-game/game/gameState/GameState.cpp`.
- Gdb previously traced the crash through:
  `azgaarAnimationsLoaded` -> `animationPlayBlendedByName` -> `animationGet` -> `strequals`, with a null string.
- `azgaarAnimationsLoaded` calls `animationPlayBlendedByName("eve_animator", "female_walk", ...)` in `c-game/game/loadingAzgaar/LoadingAzgaar.cpp`.
- `animationGet` in `c-engine/ecs/system/animation/AnimationSystem.cpp` iterates the process-global `animationLibrary.clips` and passes each `clip->name.data` and the requested name to `utils::strequals`.
- `utils::strequals` is a direct `strcmp` wrapper and does not accept null pointers.
- `parseAnimation` in `c-engine/ecs/system/scene/SceneParser.cpp` passes `cgltfAnim->name` to `animationGetOrCreate` without first validating it. Repeated scene loads also reuse the global animation library.

The exact null operand and its lifetime are not yet established. Do not treat the backtrace alone as proof of the root cause.

## Approach

Fix the invalid name or ownership/lifetime at its source. A null-safe `strequals` may be useful secondary hardening, but it is not an acceptable substitute for finding why an invalid clip, scene, or callback reaches animation lookup.

## Stages

### 1. Reproduce and identify the null operand

1. Run the existing hidden repro and save the output under `/tmp2`:

   ```bash
   TERM=xterm ENGINE_TEST_REENTRY=1 ./scripts/run.sh hidden log 15000 \
     > /tmp2/reentry-before.console 2>&1
   ```

2. Capture a fresh gdb backtrace through the normal run wrapper, using follow-exec mode so the wrapper's `c-game` exec is followed. Record the values of:
   - the `name` argument to `animationGet`;
   - each `clip->name.data` in `animationLibrary.clips`;
   - `cgltfAnim->name` in `parseAnimation`;
   - the scene/entity pointers involved in the callback.
3. If necessary, add temporary probes at `parseAnimation`, `animationGetOrCreate`, `animationGet`, and `azgaarAnimationsLoaded`. Remove all probes before the final verification.

### 2. Audit async scene and animation ownership

Trace the complete lifecycle before choosing a fix:

- `sceneLoadCb` request creation, worker parsing, `sceneLoadMainThread`, and the `destroyRequested` discard path.
- `LoadingAzgaar` cancellation, `loadedAnimationsScene`, `animationsSignalEmitted`, `keepAssetsOnExit`, and exit/removal ordering.
- `PlayerSystem` addition/removal and the `animationsLoaded` signal subscription.
- `gameplayAnimationsScene` transfer and destruction in `gameStateGameplayExit`.
- Animation clip creation, name storage, scene teardown, and the global animation library's intended lifetime across repeated loads.

Preserve the Stage 5 river-worker join/publication behavior while auditing these paths.

### 3. Implement the smallest root-cause fix

Choose the fix from the evidence:

- **Unnamed/invalid glTF animation:** validate the name at the parser/library boundary and skip or assign a deterministic valid name; never store a null `String` as a clip name.
- **Stale clip or scene lifetime:** define clip/scene ownership and synchronization so teardown cannot leave animation lookup with dangling or invalid entries. Do not clear a global library while animators still reference its clips.
- **Callback after cancellation/reentry:** use the existing cancellation state or a load-generation token to reject stale callbacks, and ensure each scene is destroyed exactly once.

Keep any defensive null checks narrow and covered by tests; they should supplement, not replace, the root fix.

### 4. Verify repeated entry and normal loading

1. Build with `./scripts/build.sh` and resolve any new warnings.
2. Repeat the hidden reentry repro for at least two complete cycles, with no crash or null dereference:

   ```bash
   TERM=xterm ENGINE_TEST_REENTRY=1 ./scripts/run.sh hidden log 15000 \
     > /tmp2/reentry-after.console 2>&1
   ```

3. Run a normal hidden gameplay load and inspect animation/player readiness:

   ```bash
   TERM=xterm ./scripts/run.sh play hidden log 8000
   ```

4. Exercise exit during an async scene load if the repro does not cover it, then re-enter. Check for duplicate scenes, duplicate signal subscriptions, stale callbacks, and use-after-free reports.
5. Capture a hidden screenshot if scene/animation changes affect rendering. Restore the parked player/camera transforms if verification changes them.

## Acceptance criteria

- Repeated `ENGINE_TEST_REENTRY` cycles complete without a crash and exit cleanly.
- `female_walk` and the player scene load correctly on first and subsequent entries.
- No stale animation callback, duplicate scene/subscription, or animation-library lifetime regression remains.
- Normal single-load gameplay and rendering remain unchanged.
- `./scripts/build.sh` succeeds without new warnings; temporary instrumentation is removed and raw logs stay under `/tmp2`.

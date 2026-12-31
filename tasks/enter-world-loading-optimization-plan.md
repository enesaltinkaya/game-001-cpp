# Enter World loading optimization plan

Companion to [`enter-world-loading-profile.md`](enter-world-loading-profile.md).

## Continuation status

**Stages 7 and 8 are complete.** Stages 0–8 are recorded in [`enter-world-loading-profile.md`](enter-world-loading-profile.md), including the readiness map, measured road-hash/parse changes, river and terrain/player overlap results, secondary props optimization, and final verification.

Stage 3 is deliberately **not** the next first-present optimization. The Stage 0 baseline showed that `azgaarPropsInit()` already starts after `first_terrain_present` and `first_world_present`, so moving more props work cannot improve those milestones under the current ordering. Revisit Stage 3 only for a separately measured, bounded later-frame hitch after a readiness/cancellation design exists.

No further optimization stages remain in this plan. The separately noticed reentry investigation remains tracked in [`reentry-crash-plan.md`](reentry-crash-plan.md).

## Goal

Minimize the time from **Enter World** to the first presented frame containing the playable world, while keeping terrain, player readiness, and later content correct.

Track these milestones separately:

- `first_terrain_present`: first presented frame with heightmap terrain visible.
- `first_world_present`: first presented frame with terrain and the player/world content required for gameplay visible.
- `gameplay_entry`: existing `STATE_GAMEPLAY` transition.
- `props_ready`: all deferred vegetation/props initialization complete.

`STATE_GAMEPLAY` alone is not the primary success metric: the profile shows a large warmup after that transition. If terrain and player become visible in different frames, report both milestones rather than hiding the difference in one number.

## Baseline to preserve

The two detailed runs measured **1.697–1.711 s** to gameplay-state entry. The largest loading-phase cost was `.map` read + parse at **1.094 s**, including rasterization (**490 ms**), Voronoi/spatial hash (**241 ms**), and climate/biome blur (**186 ms**). River initialization added **239 ms**, and player scene readiness waited **135 ms**.

The post-transition warmup is also material: `AzgaarStreamingSystem::added()` took **554–571 ms**, including `roadHashBuild()` at **312 ms**. The road hash currently allocates approximately **739 MiB** across its bucket/cursor arrays for the current map. The observed roughly **2.5 s** to a fully visible world therefore cannot be optimized by looking only at the loading-state timer.

The profile's rows overlap; do not add them together or treat them as a single critical path.

## Working rules

1. Change one stage at a time and record before/after measurements for every kept change.
2. Optimize the first-presented-world path, not merely the time until a loading state changes. Moving a large stall into another frame is not a win unless it is explicitly scheduled and bounded.
3. Preserve the terrain determinism contract: `heightAt` remains a pure function of the source and world position, and evicted tiles regenerate bit-identically. Do not persist tile data to disk as a shortcut.
4. Keep Vulkan uploads and other main-thread/GPU work serialized unless the existing engine provides a safe mechanism for asynchronous work.
5. Use temporary instrumentation only during a deep dive and remove it afterward. Keep raw profiling output under `/tmp2`.
6. Run the game only through `scripts/run.sh` or `scripts/dev_run.sh`, with `hidden`, `TERM=xterm`, and a timeout of at least 8000 ms for `play` runs.

## Stage 0 — Establish the first-visible-world baseline

**Deep dive:** add temporary timestamps/probes around Enter World, map completion, terrain-center readiness, player readiness, `gameLoaded`, `AzgaarStreamingSystem::added()`, the first frame submitted/presented with terrain, and completion of deferred props work. Use the existing frame/GPU recorders where possible.

**Deliverables:**

- A reproducible baseline for `first_terrain_present`, `first_world_present`, `gameplay_entry`, and `props_ready`.
- CPU frame/hitch data and peak initialization memory, especially for `roadHashBuild()`.
- A dependency list showing which stages overlap and which stages actually block the first terrain/player frame.

**Exit check:** at least three comparable hidden runs produce consistent milestone ordering and timings. No profiling instrumentation remains in the source tree.

## Stage 1 — Map the critical path and readiness contract

**Deep dive:** inspect `LoadingAzgaar.cpp`, `AzgaarWorld.cpp`, `AzgaarStreaming.cpp`, `AzgaarProps.cpp`, ECS system addition, future-task scheduling, and scene/player readiness.

Classify each initialization step as:

- required before the first terrain frame;
- required before the player can be shown/controlled;
- required before props/scatter can run;
- safely deferrable until after the first presented world frame.

Document cancellation and reentry ownership for deferred work. In particular, determine which parts of `azgaarPropsInit()` are prerequisites for the road hash, vegetation mask, merged meshes, and lazy tile scatter rather than assuming all of them are optional.

**Deliverable:** a stage dependency/readiness map with explicit gates for any later scheduling change.

**Exit check:** every proposed deferral has a named prerequisite and a defined failure/cancellation path.

## Stage 2 — Reduce `roadHashBuild()` cost and memory

**Deep dive:** inspect `roadHashBuild()` in `AzgaarProps.cpp`, all of its query call sites, bucket padding, and the scatter/road-rejection behavior that depends on it.

Compare the viable representations before choosing one:

- sparse hash/map storage proportional to actual road content;
- a coarser world bucket grid;
- a local/lazy grid built only around required queries.

Evaluate build time, peak memory, lookup/scatter cost, and output equivalence. Do not choose a representation solely because it reduces allocation size if it makes the hot queries substantially slower.

**Acceptance:** identical road rejection/scatter results, lower measured build cost or memory, and no regression in subsequent scatter/update frames. Record before/after build time, peak memory, and lookup cost.

## Stage 3 — Move nonessential props initialization off the first-world critical path

**Deep dive:** split `azgaarPropsInit()` using the Stage 1 dependency map. Keep required readiness gates intact and schedule only genuinely nonessential CPU/GPU work after the first terrain/world frame is presented, using the engine's existing task/frame-budget mechanisms.

**Implementation constraints:**

- Do not defer a dependency that tile scatter or the first frame actually needs.
- Do not issue unsynchronized Vulkan uploads from worker threads.
- Handle state exit, reentry, and partial initialization explicitly; no sleeps or retry-based synchronization.
- Measure any later hitch caused by deferred work.

**Acceptance:** `first_terrain_present` or `first_world_present` improves without missing terrain/player content, and props eventually reach the same ready state. Report the remaining deferred-work hitch separately.

## Stage 4 — Optimize the dominant `.map` parse stages

**Deep dive:** profile `azgaarWorldLoadMap()` and its helpers in `AzgaarWorld.cpp`, concentrating on:

1. height/biome/climate rasterization (**490 ms**);
2. spatial hash + Voronoi construction (**241 ms**);
3. parallel climate/biome blur (**186 ms**).

Look for algorithmic improvements, fewer allocations/copies, and safe parallelism between independent grids or jobs. Re-check the terrain documentation and shader consumers before changing grid encoding or sampling semantics.

**Acceptance:** lower parse time with equivalent height, biome, climate, and derived grids/textures. Verify deterministic terrain regeneration and compare terrain screenshots/logs, not just parse timings.

## Stage 5 — Reduce river initialization without changing terrain behavior

**Deep dive:** break the **239 ms** river initialization into metadata, SVG parsing, indexing, and carving work. Identify which results are required before the first terrain/physics tile and which can be lazy or deferred.

**Acceptance:** lower critical-path time or a bounded later cost, with river geometry, heightfield collision, and rendered terrain remaining consistent. Preserve deterministic carving and eviction behavior.

## Stage 6 — Overlap terrain and player readiness safely

**Deep dive:** examine the **76 ms** initial terrain-center wait and **135 ms** player scene load/readiness wait. Determine whether independent loading can overlap more effectively and which readiness flag actually gates the first world frame.

**Acceptance:** no unnecessary serial wait on the first-present path, while the player is not made visible or controllable before its required assets are ready. Check fixed-timestep catch-up and first-frame CPU/GPU logs for regressions.

## Stage 7 — Secondary props work after the critical path is fixed

**Deep dive:** revisit vegetation-mask build/upload (**76 ms**) and merged mesh construction (**168 ms**, including nested grass-card textures, variant generation, and bark/leaf uploads).

Consider only visible/needed variants, parallel CPU generation, fewer allocations, and lazy GPU/resource work where the existing pass supports it. Read `docs/vegetation-map.md` before changing placement and `docs/tree-impostors.md` before changing card/atlas tiers.

**Acceptance:** preserve deterministic placement and visual output; measure both first-world time and subsequent scatter/frame cost so work is not merely shifted into gameplay.

## Stage 8 — Final verification

1. Run `./scripts/build.sh` and resolve any warnings introduced by the change.
2. Repeat comparable hidden runs, for example:

   ```bash
   TERM=xterm ./scripts/run.sh play hidden log 8000
   TERM=xterm ENGINE_FRAME_TIMES_LOG=/tmp2/load-frames.csv \
     ENGINE_HITCH_DEBUG=1 ./scripts/dev_run.sh play hidden log 8000
   TERM=xterm ENGINE_GPULOG=/tmp2/load-gpu.csv \
     ENGINE_GPULOG_SECONDS=3 ./scripts/dev_run.sh play hidden log 8000
   ```

3. Compare first-terrain, first-world, gameplay-entry, and props-ready milestones across repeated runs; inspect frame hitches and peak memory.
4. For rendering changes, capture hidden screenshots, optionally with `ENGINE_HIDE_GUI=1`, and check terrain/player/props appearance.
5. Exercise state exit/reentry if scheduling or lifetime code changed. The separately noticed `ENGINE_TEST_REENTRY` null-string crash is not part of this optimization plan unless it blocks a required lifecycle fix.
6. If verification changes the parked player/camera transforms, restore their original locations when finished.

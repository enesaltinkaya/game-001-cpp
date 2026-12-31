# Enter World loading profile

## Summary

Two detailed headless runs measured **1.711 s and 1.697 s** from `loadingAzgaarOnEnter` (the Enter World/loading-state transition) to `STATE_GAMEPLAY` entry: approximately **1.70 s** total.

That measurement does **not** include the subsequent rendered-frame warmup. The frame logs show another substantial initialization cost after `gameLoaded`, primarily in deferred gameplay-system setup. This is consistent with the observed ~2.5 s from pressing Enter World until terrain and the player are fully visible.

The largest post-transition hotspot is `AzgaarStreamingSystem::added()` -> `azgaarPropsInit()`, especially `roadHashBuild()`.

## Loading-phase measurements

Values below are averages of the two detailed runs; ranges are included where useful. Rows are measured intervals and should not all be summed because animation, terrain generation, and player-scene loading overlap asynchronously.

| Stage | Average | Range |
|---|---:|---:|
| Deferred load start | 1.7 ms | 1.7 ms |
| `.map` file read + parse | **1,094 ms** | 1,088–1,100 ms |
| Settlement building initialization | 56 ms | 55–57 ms |
| Climate texture upload | 79 ms | 78–79 ms |
| Road corridor + road decals | 19 ms | 19 ms |
| Initial terrain-center wait | 76 ms | 74–78 ms |
| River initialization | **239 ms** | 239 ms |
| Player scene load/readiness wait | **135 ms** | 133–137 ms |
| Gameplay-state transition | <1 ms | <1 ms |
| **Total to gameplay-state entry** | **1,704 ms** | **1,697–1,711 ms** |

The animation scene callback arrived about 9 ms after its asynchronous dispatch. Heightmap host initialization, weather initialization, and the gameplay transition were effectively zero at this timer resolution.

### `.map` parse breakdown

| Parse stage | Average |
|---|---:|
| Map file read | 2 ms |
| Initial JSON + cells + biomes | 51 ms |
| Spatial hash + Voronoi | **241 ms** |
| Height/biome/climate rasterization | **490 ms** |
| Parallel climate blur + biome blur | **186 ms** |
| Regions + routes | 21 ms |
| River metadata + SVG parse | 33 ms |
| River carve index | 52 ms |
| Settlements + markers parse | 17 ms |
| **Total map read + parse** | **1,094 ms** |

The dominant loading-phase costs are therefore rasterization, Voronoi construction, and blur, followed by river initialization later in the load sequence.

## Post-transition / rendered-frame warmup

`ENGINE_FRAME_TIMES_LOG` and `ENGINE_GPULOG` start recording at the `gameLoaded` signal. The detailed `ENGINE_GPULOG` run showed:

| Frame/measurement | Result |
|---|---:|
| First recorded frame CPU work | 67 ms |
| Next recorded frame CPU work | **702 ms** |
| Future-task time in that frame | **584 ms** |
| ECS update time in that frame | 53 ms |
| ECS post-update time in that frame | 65 ms |
| Fixed update substeps in that frame | 4 |
| Following frames | Approximately 36–48 ms each |

A separate clean run distributed the warmup differently: approximately **582 ms** for the first recorded frame and **750 ms** for the next, followed by approximately 36–49 ms frames. The distribution varies with deferred-task timing and fixed-timestep catch-up, but the large initialization cost is consistent.

### Deferred system initialization

Temporary slow-`added()` instrumentation identified `azgaarStreaming` as the expensive deferred system:

- `AzgaarStreamingSystem::added()`: **554–571 ms** across runs.
- Its `azgaarPropsInit()` breakdown in the detailed run:

| `azgaarPropsInit()` stage | Time |
|---|---:|
| Biome species precompute | 0.0 ms |
| **Road hash build** | **312 ms** |
| Vegetation mask + GPU mask upload | **76 ms** |
| Build all meshes | **168 ms** |
| GPU mesh + variant upload | 14 ms |
| Impostor table | 0.1 ms |
| Tile Y bounds | 0.0 ms |
| Scatter thread-pool initialization | 0.1 ms |

The mesh-building 168 ms includes the nested texture work: grass card textures took approximately 56 ms, `generatePropVariants()` took approximately 35 ms total, and generated bark/leaf texture uploads took approximately 30 ms. These nested rows are already included in the mesh-building total.

### Road-hash size calculation

For the current map (1920×993 px at 100 m/px), with a 20 m road-hash bucket and 512 m padding, `roadHashBuild()` creates a **9652×5017 grid**:

- **48,424,084 buckets**
- One `u32` array: approximately **184.7 MiB**
- `starts`, `counts`, and `cursor` together: approximately **554.2 MiB**

This makes the road hash both the largest measured post-transition CPU cost and a significant initialization-memory cost.

## Optimization targets

1. **Reduce or restructure `roadHashBuild()`**: use a coarser bucket, a sparse/hash representation, or avoid allocating a full world-sized bucket grid. This is the largest single measured post-transition cost.
2. **Move nonessential `azgaarPropsInit()` work out of the first gameplay frame**: initialize it during loading or schedule it after the first terrain/player frame is presented, while preserving required terrain and player readiness.
3. **Secondary targets**: vegetation-mask rasterization and merged mesh construction.
4. **Loading-phase targets if further optimization is wanted**: dense terrain rasterization, Voronoi construction, and climate/biome blur.

## Method and verification

Profiling used temporary millisecond instrumentation plus the existing frame recorders. The temporary probes were removed afterward; no profiling changes remain in the source tree.

Representative commands included:

```bash
TERM=xterm ./scripts/run.sh play hidden log 8000
TERM=xterm ENGINE_FRAME_TIMES_LOG=/tmp2/load-frames.csv \
  ENGINE_HITCH_DEBUG=1 ./scripts/dev_run.sh play hidden log 8000
TERM=xterm ENGINE_GPULOG=/tmp2/load-gpu.csv \
  ENGINE_GPULOG_SECONDS=3 ./scripts/dev_run.sh play hidden log 8000
```

Raw logs include:

- `/tmp2/load-profile-run3.console`
- `/tmp2/load-profile-run4.console`
- `/tmp2/post-transition-run2.console`
- `/tmp2/load-gpu.csv`
- `/tmp2/post-transition-run5.console`
- `/tmp2/post-transition-final-run.console`
- `/tmp2/post-transition-final-frames.csv`

Final verification: `./scripts/build.sh` succeeded, the final hidden single-load run exited 0, and `git status --short` was clean.

## Stage 0 — first-visible-world baseline

Three identical hidden `dev_run.sh play hidden log 8000` runs were made with temporary `ENGINE_LOAD_PROBE=1`, `ENGINE_HITCH_DEBUG=1`, frame-time and GPU recorders. Raw output is in `/tmp2/stage0-run{1,2,3}.console`, with CSVs beside them. Times below are milliseconds from `loadingAzgaarOnEnter`; “present” means draw submission followed by `vkQueuePresentKHR`, not a display-refresh wait.

| Milestone | Run 1 | Run 2 | Run 3 | Mean |
|---|---:|---:|---:|---:|
| `first_terrain_present` | 1789.730 | 1801.868 | 1782.814 | **1791.471** |
| `first_world_present` | 1789.738 | 1801.874 | 1782.822 | **1791.478** |
| `gameplay_entry` | 1723.403 | 1730.821 | 1720.068 | **1724.764** |
| `props_ready` | 2341.309 | 2348.622 | 2333.704 | **2341.212** |

Supporting milestones averaged 1119.321 ms for map completion, 1345.865 ms for terrain-center readiness, and 1724.699 ms for player-scene readiness. Terrain and player draw submission occurred in the same frame as the first world present in all three runs, about 66.7 ms after gameplay entry. `AzgaarStreamingSystem::added()` ran in the following frame, and props became ready about 549.7 ms after the first world present. Thus deferred props initialization does **not** currently block the first terrain/player frame, although it causes the following frame's large hitch and delays scatter/full props readiness.

`roadHashBuild()` took 290.173, 287.821, and 289.780 ms (mean 289.258 ms). Process peak RSS rose from 646.4/636.6/642.3 MiB to 1204.9/1195.0/1200.1 MiB across the call (mean increase about 558 MiB); this is a high-water RSS measurement, not a direct allocation total. The maximum post-`gameLoaded` CPU frame times were 673.024, 666.175, and 670.751 ms. The CSVs contain the per-frame CPU/GPU breakdown.

### Initial dependency map

1. Map read/parse completes before terrain-center generation and before the animation/player scene chain can finish.
2. Terrain-center readiness gates `animationsLoaded`; river/landmark initialization runs in that same loading update before the player scene is requested.
3. Player-scene readiness gates `STATE_GAMEPLAY`; the first terrain and player draws are submitted in that transition frame and presented together.
4. Heightmap GPU upload/first terrain draw adds the roughly 65 ms between gameplay entry and first present.
5. `azgaarPropsInit()` starts after that first present. Its road hash, vegetation mask, meshes, and scatter are therefore later-frame work in the current schedule, not prerequisites for the first terrain/player frame. Stage 1 must still prove which of those are needed before later scatter/update frames and define cancellation/reentry ownership.

The temporary probe source changes were removed after these runs; no profiling instrumentation remains in the source tree.

## Stage 1 — readiness and cancellation map

| Initialization work | First terrain/player frame | Props/scatter prerequisite | Current disposition |
|---|---|---|---|
| `.map` grids, height source, climate textures | Required for terrain and player placement | Required by terrain sampling and biome scatter | Keep in loading |
| Settlement/landmark registration | Required for the corresponding world content | Global sets are registered before props init | Keep in loading |
| Water, weather, rivers, landmarks | Required for the corresponding first-world content | River/forest queries feed scatter | Keep in loading until their individual gates are proven otherwise |
| Biome species precompute, road hash | Not required by the measured first terrain/player frame | Required before every `roadNear` scatter query | Keep synchronous for now |
| Vegetation clear mask + GPU mask upload | Not required by the measured first terrain/player frame | Required by `vegetationMaskAllows` and grass clear-mask sampling | Keep synchronous for now |
| Merged meshes, variant table/base counts, GPU mesh upload | Not required by the measured first terrain/player frame | Required before scatter can place instances or build colliders | Keep synchronous for now |
| Impostor table/config and tile Y bounds | Not required by the measured first terrain/player frame | Required before impostor polling/culling | Keep synchronous for now |
| Scatter pool and final `g_initialized` gate | Not required by the measured first terrain/player frame | Required before `azgaarPropsUpdate` can enqueue jobs | Keep synchronous for now |

No independent props deferral is approved by this map. In particular, road hash, vegetation mask, merged meshes, and impostor metadata cannot be treated as interchangeable optional work: each has a named consumer in `azgaarPropsUpdate`/scatter. The Stage 0 result also means moving this work is not presently a first-present optimization; it is a later-frame hitch/memory optimization unless a new readiness design changes that ordering.

Current ownership is split as follows: `loadingAzgaarOnExit` cancels the pending heavy-load future task and releases the loading world; animation callbacks check `cancelled`; `PlayerSystem::removed` owns player-scene teardown; `AzgaarStreamingSystem::removed` calls `azgaarPropsDestroy`, which waits for the props pool and clears tile/hash/mask state. ECS system addition/removal is itself deferred through future tasks. Any future deferred props stage must therefore be owned and cancelled by the streaming system, must not retain a destroyed world pointer, and must leave `g_initialized` false on failure/cancellation so updates cannot enqueue work. Worker jobs currently have world/tile-stamp checks, but there is no general deferred-stage cancellation token; that must be designed before adding one. The separately known reentry crash is not changed by this plan.

## Stage 2 — road hash representation

The dense 20 m baseline had 48,424,084 buckets, a 289.258 ms mean build, and about 558 MiB of peak-RSS growth. A temporary sparse `unordered_map` representation was also tested and rejected: it made scatter take roughly 225–235 ms per tile instead of the original ~90–100 ms, so its lookup cost was not acceptable despite the smaller storage.

The kept change uses the existing dense representation with **80 m buckets** instead of 20 m. The current map becomes a 2413×1255 grid (3,028,315 buckets), reducing the three `u32` bucket/count/cursor arrays from about 554.2 MiB to 34.7 MiB. The 80 m bucket is larger than `roadNear`'s maximum 20 m query radius, so the existing 3×3 neighborhood remains conservative; point coordinates, clamping, and distance tests are unchanged.

Direct measurement of the kept build was **20.753 ms**, with process peak RSS moving from **642.1 to 672.8 MiB** (+30.7 MiB). Three final hidden runs had maximum post-`gameLoaded` CPU frame times of **378.207, 380.725, and 375.619 ms**, versus **673.024, 666.175, and 670.751 ms** in the Stage 0 baseline. All 25 tile total-instance and per-species counts matched the dense baseline, and scatter remained approximately 84–103 ms per tile. Raw logs are `/tmp2/roadhash-80m-profile.console` and `/tmp2/roadhash-final-run{1,2,3}.console`; the temporary build/RSS counter was removed afterward. This improves later initialization cost and memory; it does not claim a first-present improvement, since props init already follows that frame.

## Stage 4 — parallel Voronoi and dense rasterization

Temporary `ENGINE_AZGAAR_PARSE_PROFILE` probes measured the serial parser and then the kept changes one at a time. The probes were removed afterward. The two optimized runs used disjoint cell/row ranges on the existing default thread pool; each cell or texel retains its original operation order.

| Parse interval | Serial baseline | Voronoi jobs only | + raster jobs |
|---|---:|---:|---:|
| Initial JSON/cells/biomes | 57.945 ms | 56.517 ms | 56.882 ms |
| Spatial hash + Voronoi | **244.105 ms** | **43.930 ms** | **43.524 ms** |
| Height/biome/climate rasterization | **489.111 ms** | 495.269 ms | **74.879 ms** |
| Total `.map` read + parse | **1114.400 ms** | **920.722 ms** | **491.755 ms** |

The height/climate blur was already concurrent and was left unchanged (80.390 ms serial-baseline interval versus 80.050 ms with both jobs); the biome-colour blur likewise remained unchanged within run noise. The loaded map retained the same dimensions and counts in every run: 79,779 cells, 477,906 vertices, 1,089 routes, 280 rivers, and 1,095 settlements.

Hidden before/after screenshots (`/tmp2/stage4-before.jpg` and `/tmp2/stage4-final.jpg`) were inspected; terrain, river, player, and props framing/content remained visually consistent. Raw paired runs are `/tmp2/stage4-baseline-probes.console`, `/tmp2/stage4-voronoi-parallel.console`, and `/tmp2/stage4-raster-parallel.console`.

Final clean verification passed: `./scripts/build.sh`, an 8000 ms hidden `play` run, and a hidden screenshot run. Logs are `/tmp2/stage4-final-build.console`, `/tmp2/stage4-final-run.console`, and `/tmp2/stage4-final-screenshot.console`.

## Stage 5 — river initialization overlap

Temporary probes divided the post-Stage-4 river work into metadata/SVG parse (35.2 ms), carve index (53.3 ms), and river init (249.1 ms). The init breakdown was centerline cache 6.6 ms, resampling 195.0 ms, assembly 18.5 ms, hash 24.9 ms, pending mesh upload 2.2 ms, and grass mask 1.9 ms. Resampling accounted for 2,692.6 ms of 2,931.8 ms CPU time (92%); natural-height/carve evaluation dominated it. Chunking independent samples into 256-sample jobs balanced long rivers (1,172 jobs, 9.1 ms maximum job) but did not reduce total CPU or wall time by itself.

The kept changes are:

- Build river CPU data in a joinable worker while heightmap tiles generate, then publish the mesh and grass mask on the main thread. A build-world pointer and acquire/release readiness flag prevent queries from observing partial hash/mask state; all loading exit/removal paths join before world teardown.
- Split resampling into disjoint sample ranges with the original tangent/smoothing pass preserved in river order.
- Cache the invariant coast `powf` baseline and reuse an already-computed natural height only when a projected river sample is exactly the query point.

Three paired hidden A/B runs used temporary loading probes (removed afterward). Gameplay entry was **1,047.053 / 1,042.257 / 1,040.285 ms** with overlap versus **1,111.677 / 1,097.859 / 1,091.279 ms** synchronous: means **1,043.198 ms vs 1,100.272 ms**, a **57.074 ms** improvement. River publication improved from a 960.152 ms mean to 898.122 ms; the center tile became ready later under overlap, so the net gameplay gain is the relevant result. First-terrain/first-world present milestones remain a Stage 8 comparison.

Final `SKIP_NAVMESH=1 ./scripts/build.sh`, hidden 8000 ms load, frame recorder, and hidden screenshot runs exited 0. `/tmp2/stage5-final2.jpg` was inspected against `/tmp2/stage4-final.jpg`; terrain, river, player, and props framing/content remained consistent, with no seam or runtime errors in the logs. Raw A/B output is under `/tmp2/stage5-ab-*.console`; final logs are `/tmp2/stage5-final-run.console` and `/tmp2/stage5-final2-screenshot.console`.

## Stage 6 — terrain/player readiness overlap

The kept change starts `models/eve.dat` from `azgaarAnimationsLoaded`, as soon as the animation assets are available, while terrain, river, and landmark readiness continue. `PlayerSystem` owns the in-flight and pending scene. A scene that finishes before `playerSceneActivate()` is marked `Scene::hidden` and is not initialized; the existing terrain-ready `animationsLoaded` signal activates it. `SceneSystem` excludes hidden scenes from rendering. `playerSceneCancel()` covers in-flight, pending, and initialized scenes on loading exit/removal and player teardown.

Three paired hidden runs used the same binary with a temporary prefetch-disable switch, removed afterward. The first recorded post-`gameLoaded` frame (absolute `timeSinceStart`) was:

| Run | Prefetch disabled | Prefetch enabled |
|---|---:|---:|
| 1 | 1.718 s | 1.607 s |
| 2 | 1.731 s | 1.611 s |
| 3 | 1.735 s | 1.621 s |
| **Mean** | **1.728 s** | **1.613 s** |

The first recorded frame moved **115 ms earlier** on average. Maximum post-`gameLoaded` CPU frame time was 370.674 ms mean with prefetch disabled versus 371.141 ms with it enabled, so there was no material maximum-CPU regression. The later approximately 370 ms props warmup remains a separate initialization cost; this change does not claim to remove it. The fixed-timestep GPU log retained the existing 0/4/15-substep warmup pattern seen in the Stage 0 and road-hash baseline logs. Exact first-terrain/first-world milestone probes remain a Stage 8 comparison.

Multiple `ENGINE_TEST_REENTRY` cycles exited 0. A forced exit immediately after prefetch also exited 0 and discarded the in-flight player scene cleanly. The hidden screenshot `/tmp2/stage6-after.jpg` was inspected against `/tmp2/stage4-final.jpg`; terrain, river, player, and props framing/content remained consistent. Final `./scripts/build.sh`, hidden 8000 ms runs, and frame/GPU recorders passed; temporary prefetch and cancellation hooks were removed. Raw paired output is `/tmp2/stage6-ab-{before,after}{1,2,3}.console` with CSVs beside them; final logs are `/tmp2/stage6-final-build2.console`, `/tmp2/stage6-final-verification2.console`, `/tmp2/stage6-reentry.console`, and `/tmp2/stage6-cancel.console`.

## Stage 7 — secondary props work

The kept change parallelizes the independent CPU work for the seven grass card PNGs: pak decode, bottom-band measurement, and cutout RGB padding run as jobs on the existing default thread pool. File-existence checks and all Vulkan texture creation/uploads remain on the main thread, in the original order. Each image keeps its own output slot, so the pixel operations and texture order are unchanged.

A temporary opt-in timer measured the following paired runs. The parallel CPU column is wall time for the pool phase; the serial column is the sum of the per-image CPU intervals.

| Grass texture loading | Total | CPU phase | Upload phase | Max post-`gameLoaded` CPU frame |
|---|---:|---:|---:|---:|
| Serial baseline | 56.693 ms | 53.082 ms | 3.552 ms | 373.781 ms |
| Parallel CPU jobs | **14.643 ms** | **11.248 ms** | 3.344 ms | **324.862 ms** |

The mask and merged-mesh paths were left unchanged. Generated variant CPU work was already parallel (88 cached variants in 3.4–4.7 ms in these runs); visible-only or lazy variant generation would require a new later-tile readiness design and was not introduced. Raw A/B output is `/tmp2/stage7-baseline-run.console` and `/tmp2/stage7-parallel-run.console`, with frame CSVs beside them.

## Stage 8 — final verification

Three hidden runs used temporary `ENGINE_LOAD_PROBE=1` timestamps around Enter World, terrain/player readiness, gameplay entry, props readiness, and `vkQueuePresentKHR`. Times below are milliseconds from `loadingAzgaarOnEnter`; the first terrain and world presents coincide because the first post-readiness present contains both.

| Run | Terrain ready | Player ready | Gameplay entry | First terrain present | First world present | Props ready |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 765.456 | 919.290 | 922.565 | 983.556 | 983.556 | 1219.791 |
| 2 | 757.681 | 912.530 | 915.847 | 983.362 | 983.362 | 1221.033 |
| 3 | 752.890 | 905.616 | 908.880 | 966.733 | 966.733 | 1206.653 |
| **Mean** | **758.676** | **912.479** | **915.764** | **977.884** | **977.884** | **1215.826** |

Raw milestone output is `/tmp2/stage7-milestone2-run{1,2,3}.console`. The probes were removed afterward; no `ENGINE_LOAD_PROBE` or grass profiling instrumentation remains in the source tree.

Final clean verification passed:

- `./scripts/build.sh` succeeded (`/tmp2/stage7-clean-final-build.console`). It emitted the pre-existing `prevState` unused-variable warning at `c-game/game/gameState/GameState.cpp:40`; that file was not changed by this work.
- Three clean hidden 8000 ms runs exited 0. Their maximum post-`gameLoaded` CPU frames were **328.888, 325.543, and 326.500 ms** (mean **326.977 ms**), with 150 variant rows and stable scatter instance counts. Logs/CSVs are `/tmp2/stage7-final-run{1,2,3}.console` and `.csv`.
- A final hidden clean screenshot was captured at `/tmp2/stage7-final.jpg` and inspected; terrain, river, player, and props framing/content remained consistent.
- The existing `ENGINE_TEST_REENTRY=1` repro completed its menu/loading/gameplay cycles and exited 0 (`/tmp2/stage7-reentry.console`). No parked player/camera transform code was changed.

## Separate issue noticed

An `ENGINE_TEST_REENTRY` run also reproduced a reentry crash. Gdb traced it through `azgaarAnimationsLoaded` -> `animationPlayBlendedByName` -> `animationGet`/`strequals` with a null string. This was not changed as part of the profiling work.

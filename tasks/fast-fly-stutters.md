# Fast-fly stutter investigation

## Context

Investigate intermittent slowdowns during automatic camera flight with:

```bash
FAST_FLY=1 FAST_FLY_SPEED=500 FAST_FLY_CELL=72111
```

The current `scripts/run.sh` also exports those exact fast-fly settings. Runs used the hidden, silent headless path through `scripts/run.sh`, with `ENGINE_GPULOG` and `ENGINE_FRAME_TIMES_LOG` for per-system CPU and per-pass GPU timings.

The initial investigation made no source changes; the Jolt streaming and prop-culling fixes are recorded below.

## Result

The initial investigation found that recurring stutters were primarily **CPU-side streaming, prop culling, and terrain resource upload work**, not GPU execution. The camera update itself is cheap (about **0.004 ms median** in the frame log).

The initial load/warm-up hitch is separate from the recurring in-flight stutters.

## Measurements

Steady-state rows below exclude the first two seconds of recording to avoid the initialization/catch-up spike.

| Measurement | Normal props | `ENGINE_AZGAAR_PROPS_DISABLED=1` |
|---|---:|---:|
| Median CPU frame | **4.853 ms** | **3.858 ms** |
| p99 CPU frame | **13.610 ms** | **7.286 ms** |
| Frames over 10 ms CPU | **60 / 3,502** | **24 / 3,478** |
| Frames over 15 ms CPU | **30** | **6** |
| Median GPU time | 3.718 ms | 3.837 ms |
| `azgaar_props_cpu` median | 1.220 ms | 0.041 ms |
| `azgaar_props_cpu` p99 | 2.055 ms | 0.059 ms |

The props-disabled run is a diagnostic A/B comparison, not a visual-quality benchmark. It shows that the props pipeline accounts for a substantial part of the CPU cost, while large terrain-related spikes remain after props are disabled.

## Causes and source references

### 1. Prop re-culling is triggered continuously at 500 m/s — fixed

- `c-game/game/azgaar/AzgaarProps.cpp:4490` defines `PROPS_CULL_MOVE` as **8 m**.
- `propsCullUpdate()` checks that threshold at `AzgaarProps.cpp:5050-5060`.
- The ECS fixed update is 60 Hz (`c-utils/timer/Timer.cpp:5,26-28,49-55`). At 500 m/s, the camera travels **8.333 m per fixed tick**, just above the threshold, so the dirty check can trigger on every update.
- Per-tile scatter/cull jobs are queued from `azgaarPropsUpdate()` (`AzgaarProps.cpp:6893-7047`) and compacted by `propsCullJob()` (`AzgaarProps.cpp:4876-5032`).
- Whole-map settlement/landmark sets use `PROPS_CULL_GLOBAL_MOVE = 64 m` (`AzgaarProps.cpp:4491-4496`). At 500 m/s that is still about **7.8 re-culls per second**. The source notes that full-map compaction can cost approximately **50 ms** and can saturate a pool worker (`AzgaarProps.cpp:4491-4496,5227-5234`).
- The A/B measurement above supports this as a major variable-cost contributor.
- **Fixed:** Cull jobs now use immutable shared source snapshots, one active job per set with pose-checked stale-result suppression, and speed-aware tile/global travel thresholds with matching cap/LOD margins. Tile regeneration is deferred while an older hand-off is active.
- Post-fix fast-fly A/B (steady rows after two seconds): median CPU **4.761 ms** (was **4.853 ms**), p99 **7.622 ms** (was **13.610 ms**), frames over 10 ms **0** (was **60**), and frames over 15 ms **0** (was **30**). Hidden screenshot verification also passed.
- **GPU culling remains a follow-up, not part of this fix:** the renderer still performs tile/range culling on the CPU and uploads compacted instance sets. A future GPU path would upload uncompact source sets once and use compute-generated visibility/indirect-draw data.

### 2. Terrain tile generation and Jolt heightfield streaming — Jolt streaming fixed

- Terrain tiles are **2048 m** with a **5×5** streaming window (`c-engine/ecs/system/heightmap/HeightmapTerrain.h:30-43`). At 500 m/s, a tile boundary is crossed every **4.096 s**; moving one tile along an axis brings five new tiles into the window and evicts five old ones.
- `heightmapTerrainGenerateGrids()` evaluates a 512×512 height grid and derives the physics grid (`HeightmapTerrain.cpp:219-264`). Generation runs on one shared builder thread (`HeightmapTerrain.cpp:329-404`). Observed generation times were approximately **70–190 ms per tile**, creating bursts and, after the fast-fly teleport, a large queued backlog.
- **Fixed:** Jolt heightfield creation and destruction now run on a dedicated physics worker. The wrapper uses Jolt's locking `BodyInterface`; the main thread only queues bounded work. Retired tiles remain allocated until their jobs finish, and teardown drains the worker before `joltDestroy()`.
- Before the fix, `heightmapTerrainSyncPhysics()` created bodies on the main thread (about **5 ms per body**), and eviction destroyed them there as well.
- Before the fix, these terrain spikes persisted with props disabled: the steady `heightmapTerrain` maximum was **5.252 ms**, and **24** frames still exceeded 10 ms CPU time. The post-fix profile reduced the main-thread `heightmapTerrain` maximum to **0.076 ms** in the saved A/B run.

### 3. Terrain GPU resource creation/upload is CPU-heavy — fixed

- `VulkanHeightmapTerrainPass.cpp:69` budgets **three tile uploads per frame**.
- `heightmapPassUploadTile()` (`VulkanHeightmapTerrainPass.cpp:422-505`) creates the R32F height image, VBO and descriptor, and records image/buffer copies.
- Before that, `latticeBuildCorners()` generates **512² corner vertices**, including bilinear height sampling and border-aware normal calculation (`VulkanHeightmapTerrainPass.cpp:157-199` and following).
- Steady `heightmap_terrain_cpu` spikes reached **12.293 ms** with props and **11.537 ms** without props; the startup maximum was **33.961 ms**. Renderer post-update spikes reached roughly **15–19 ms**.
- The terrain GPU pass itself had a median of only about **0.745 ms**, so the large spikes are primarily CPU resource generation/recording rather than GPU execution.
- **Fixed:** Per-tile corner generation and Vulkan resource creation/upload now run on a bounded worker using transient command buffers; the render thread adopts completed uploads after fence signaling. The final fast-fly A/B run reduced steady `heightmap_terrain_cpu` maximum to **0.653 ms** and CPU p99 to **7.980 ms**.

### 4. Initial warm-up/catch-up is a separate issue

The clean run recorded an initial **690 ms CPU frame**, followed by a **250 ms wall-frame** with **15 fixed-update substeps**. That is initialization/deferred-work catch-up, not the recurring flight pattern. Future sessions should keep warm-up rows separate when calculating steady-state p99 and hitch counts.

## Suggested continuation targets

Items 1, 2, and 3 are fixed. Item 4 remains an investigation target; item 5 applies to subsequent fixes:

1. **Speed-aware prop culling — fixed:** immutable snapshots, latest-pose/stale-result handling, and speed-aware dirty thresholds with conservative sweep margins are implemented and measured.
2. **Bound terrain physics work — fixed:** Jolt body creation/destruction now runs off the main thread with bounded scheduling, locking wrapper access, safe tile retirement, and teardown draining.
3. **Terrain upload critical-path work — fixed:** per-tile CPU generation and Vulkan creation/upload now run off the main thread with bounded scheduling, owned snapshots, and fence-based adoption.
4. **Inspect the single terrain builder and grid duplication:** the render and physics grids are both 512², and the current generation path copies the height grid when their dimensions match (`HeightmapTerrain.cpp:243-251`). Measure whether sharing/avoiding that copy or adding bounded parallelism helps without changing deterministic terrain output.
5. For each fix, repeat the same route and compare median, p99, frames over 10/15 ms, tile-transition behavior, collision correctness, and visuals—not just the median.
6. **GPU culling (follow-up):** evaluate a compute-based per-instance visibility pass with compacted instance/indirect-draw output. This is a larger renderer change and is not implemented by the CPU culling fix above.

## Reproduction

Representative clean run:

```bash
TERM=xterm \
ENGINE_GPULOG=/tmp2/fastfly-clean-frame.csv \
ENGINE_GPULOG_SECONDS=20 \
ENGINE_FRAME_TIMES_LOG=/tmp2/fastfly-clean-times.txt \
./scripts/run.sh play hidden log 35000
```

Diagnostic props-disabled run:

```bash
TERM=xterm \
ENGINE_AZGAAR_PROPS_DISABLED=1 \
ENGINE_GPULOG=/tmp2/fastfly-noprops-frame.csv \
ENGINE_GPULOG_SECONDS=16 \
ENGINE_FRAME_TIMES_LOG=/tmp2/fastfly-noprops-times.txt \
./scripts/run.sh play hidden log 32000
```

Raw CSVs from the investigation:

- `/tmp2/fastfly-clean-frame.csv`
- `/tmp2/fastfly-clean-times.txt`
- `/tmp2/fastfly-noprops-frame.csv`
- `/tmp2/fastfly-noprops-times.txt`
- `/tmp2/fastfly-final3-frame.csv`
- `/tmp2/fastfly-final3-times.txt`

`ENGINE_HITCH_DEBUG=1` was used in an earlier detailed trace for event timings, but it produces substantial logging and can perturb frame timing; the clean A/B runs omitted it.

## State and constraints

- Hidden/`FAST_FLY` transform-save guards are present in `c-engine/ecs/system/transform/TransformDb.cpp:13-17` and `c-game/game/player/Player.cpp:302-306`; the investigation did not intentionally overwrite the parked player/camera.
- Before this note was added, `git status --short` was clean and no source diff existed.
- Read `docs/azgaar-terrain.md`, `docs/vegetation-map.md`, and `docs/grass-blades.md` before changing those systems. Read `docs/renderdoc-capture.md` first if GPU/RenderDoc debugging becomes necessary.

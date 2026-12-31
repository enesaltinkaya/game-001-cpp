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

## Separate issue noticed

An `ENGINE_TEST_REENTRY` run also reproduced a reentry crash. Gdb traced it through `azgaarAnimationsLoaded` -> `animationPlayBlendedByName` -> `animationGet`/`strequals` with a null string. This was not changed as part of the profiling work.

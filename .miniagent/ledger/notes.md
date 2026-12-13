# notes

## brainstorm

### Core difficulty

The plan's replay route works, but the timing data is not where the plan assumed: in this
v1.46-dev SWIG build, `ActionDescription` exposes **no** `timerStart`/`timerEnd` fields (verified
by introspection — fields end at `vertexOffset`). Per-event GPU time must instead be obtained
through RenderDoc's generic performance counters (`EnumerateCounters` → the counter with
`.counter == rd.GPUCounter.EventGPUDuration` (value 1), whose doc says "Time taken for this
event on the GPU, as measured by delta between two GPU timestamps"), then aggregated per pass.
Whether that counter is actually servable by the AMD driver in headless replay must be verified
at runtime before any full-frame fetch.

### Reductions / key lemmas

- **Pass-time reduces to a sum over labeled leaves.** The engine pushes vk debug-label
  PushMarker groups per pass (`scene_depth_prepass`, `heightmap_terrain`, `azgaar_props`,
  `oit_*`, `FFX_*` sub-passes, etc.), and draws/dispatches nest under them in the action tree.
  So "which render pass costs the most GPU" = (1) capture one gameplay frame, (2) replay and
  walk the tree (recurse — `GetRootActions()` alone is insufficient), (3) fetch
  `EventGPUDuration` for every leaf draw/dispatch event, (4) sum leaf times inside each
  PushMarker group. Pass total ≈ sum of leaf times; the remainder (BeginPass/EndPass, blits,
  gaps) should be reported as "ungrouped/other" so the table sums to the frame total.
- **One batched `FetchCounters` call, not one per event.** `FetchCounters(counter, eventIds)`
  accepts a list of event ids and RenderDoc replays only once up to the last requested event —
  fetching hundreds of draws individually would re-replay the frame hundreds of times.
- **Verified environment facts:** `/tmp/RenderDoc/` is currently empty (capture must happen
  first); `PYTHONPATH=/home/enes/Apps/renderdoc/build/lib` python API works; `scripts/rdc.py`
  (331 lines) already has reusable `open_replay`, `walk_actions`, `pass_groups` helpers to
  fork from; the GPU is AMD (`VK_ICD_FILENAMES=.../radeon_icd.json`), which RenderDoc supports
  for generic timestamp counters.
- **SWIG wrapper warnings (measured):** `ReplayController.FetchCounters.__doc__` is malformed
  (only documents a `counters` param); `CounterScope` is absent from the module;
  `CounterResult` fields are `counter`, `eventId`, `value` — so the worker must print the
  actual return type/shape on a smoke fetch before trusting it.

### Candidate approaches

1. **Generic `EventGPUDuration` counter via Python replay, aggregated per PushMarker.**
   Sketch: capture one frame; script (fork of rdc.py) enumerates counters, finds ID for
   `EventGPUDuration`, smoke-fetches 2 events, then batch-fetches all leaf events, aggregates
   per pass. Risk: counter unsupported or SWIG layer broken → early smoke test makes this a
   2-minute failure, not a 30-minute one. Effort: moderate (~100-line throwaway script + 1
   ~12 s capture run).
2. **AMD-specific hardware counters (IDs 1000000–1999999) for deeper hotspot analysis.**
   Sketch: after approach 1 finds the top pass, fetch AMD PM4 counters (PS invocations,
   texture throughput, …) to explain *why*. Risk: RenderDoc's AMD counter sets are often
   unavailable in headless replay on RADV; high setup effort. Use only as a second round if a
   hotspot needs a deeper explanation.
3. **Proxy-cost ranking, no GPU timers at all.** Sketch: action census (draw/dispatch counts,
   indirect draw instance counts, dispatch thread dims, output texture formats/dims from
   pipeline state) + known full-screen pass list (FFX at render res) to *estimate* relative
   cost. Risk: estimates, not measurements — vertex-bound terrain vs pixel-bound FFX cannot be
   distinguished. Low effort; keep as automatic fallback if approach 1's counter fails.
4. **Interactive qrenderdoc GUI (GPU Time column).** Sketch: user opens the .rdc and reads
   timings visually. Risk: not headless, needs the user at the machine; defeats the automation.
   Last resort only.

### Recommended approach

Approach 1, with approach 3 hardwired in as the fallback (same script: if the smoke
`FetchCounters` returns an error/empty, print the proxy census instead so the run is never
wasted). It is the only option that produces actual measured per-pass GPU time with zero
project code changes, and the engine's PushMarker discipline makes the aggregation nearly
trivial. It must be true that: (a) the 6 s-delay capture lands in gameplay (non-zero draws,
verified via `rdc.py list`), and (b) the AMD driver serves generic timestamp counters in
replay — both checked before the expensive full fetch.

### Proposed tasks

1. **Capture one gameplay frame.** Run
   `ENGINE_RENDERDOC_CAPTURE=1 ENGINE_RENDERDOC_CAPTURE_DELAY_MS=6000 ENGINE_SKIP_MAIN_MENU=1 ENGINE_LOG_TIMEOUT=12000 ./scripts/run.sh renderdoc`.
   Verify: console shows "RenderDoc: TriggerCapture called", a fresh `c-game_*.rdc` (~1 GB)
   exists in `/tmp/RenderDoc/`, and `scripts/rdc.py list` on it shows multiple pass groups with
   non-zero draw counts (i.e. not the asset-loading phase). Do not set `ENGINE_HIDE_GUI` (keep
   the real played frame). Clean up any older .rdc files afterwards.
2. **Write `/tmp/rdc-timing.py` (outside the repo — the task forbids project code changes).**
   Fork `open_replay`/`walk_actions`/`pass_groups` from `scripts/rdc.py`. `EnumerateCounters()`,
   find the entry with `.counter == rd.GPUCounter.EventGPUDuration` (int value 1) and `.unit`
   seconds; smoke-test `FetchCounters` on 2–3 event ids and print the raw return (guard against
   the malformed SWIG binding). Then one batched fetch over all leaf draw/dispatch event ids;
   if it fails, fall back to the proxy census (per-pass draw/dispatch counts, indirect
   numInstances, dispatch dims, output res/format).
3. **Produce the ranked timing table.** Per pass (PushMarker name): total GPU µs, % of frame,
   draw/dispatch count, plus the top-5 leaf events inside each of the top-3 passes (event id,
   customName, µs). Also report ungrouped/other time so totals reconcile with the frame total.
   Append the table to `notes.md`.
4. **Explain the top 3 hotspots.** Cross-reference each with the pass code under
   `c-engine/renderer/vulkan/pass/` (and `c-game` where relevant) and docs (`docs/oit-amd-dcc.md`,
   `docs/fsr3.1.md`, `plans/heightmap-terrain.md`, `docs/vegetation-map.md`): e.g. how many
   full-screen passes run at render resolution, terrain tile count / indirect draw scale,
   vegetation instance counts, OIT sample count. If two passes are within ~2% of each other,
   take one more capture (same recipe) to check frame-to-frame variance before ranking them.

## round 1

### Task 1 — gameplay capture: DONE

- Capture file: `/tmp/RenderDoc/c-game_2026.09.01_16.19_frame308.rdc` (1.97 GB, frame 308, taken 16:19).
- Run command: `ENGINE_RENDERDOC_CAPTURE=1 ENGINE_RENDERDOC_CAPTURE_DELAY_MS=6000 ENGINE_SKIP_MAIN_MENU=1 ENGINE_LOG_TIMEOUT=12000 ./scripts/run.sh renderdoc` (no `ENGINE_HIDE_GUI`).
- "TriggerCapture called" could not be grepped from console (worker truncated stdout with `tail -40`), but it is provably fired: the message is `printf`ed immediately before `renderDoc->TriggerCapture()` in `c-engine/renderer/vulkan/utils/VulkanUtils.cpp:467-468`, and the .rdc is only written after `TriggerCapture()` succeeds. If an explicit console confirmation is ever required, re-run without piping through `tail`.
- `rdc.py list` confirms gameplay, not asset loading: event ids run to ~2081 with the full pass chain — scene depth/prepass indirect draws, `contact_shadow`, `light_culling`, `heightmap_terrain`, `azgaar_props`, `scene_graphics` (many indirect draws), `skybox`, `azgaar_river`, `azgaar_water`, `oit_accumulate` + `oit_composite`, `ssr`, `gi_*`, `ao_temporal`, CACAO FSR chain (`CACAO-PREPARE…`→`CACAO-UPSCALE_BILATERAL_5X5_SMAR`), volumetric light sources/shafts + temporal, `composite`, `taa`, DOF (5 passes), bloom (6 downsample + 5 upsample), `final`, `LPM-FILTER`, `LENS-MAIN`, and `rml` GUI (49+20 indirect draws, proving GUI was NOT hidden). Main scene render targets are 2880×1627 (R16G16B16A16_FLOAT color + R16G16_FLOAT depth + R8G8B8A8_UNORM + R16G16B16A16_FLOAT).
- Cleanup: this capture is the only .rdc in /tmp/RenderDoc/ (was empty before), so nothing to delete.
- Frame has heavy compute-side post (CACAO/FSR, volumetrics, bloom, DOF, GI/AO) — useful context for the timing analysis tasks.

## round 2 (tasks 2–4: GPU timing analysis, no code changes)

### Method

- Script: `/tmp/rdc-timing.py` (throwaway, outside repo). Walks the action tree, assigns every
  draw/dispatch leaf to its innermost PushMarker group, and fetches per-event counters in ONE
  `FetchCounters()` call (after `SetFrameEvent(last_event)`): `EventGPUDuration` (1) + hardware
  pipeline stats `InputVerticesRead`(2), `RasterizerInvocations`(5), `RasterizedPrimitives`(6),
  `SamplesPassed`(7), `PSInvocations`(12), `CSInvocations`(13).
- SWIG binding facts (v1.46-dev build): `FetchCounters` takes exactly ONE arg — a list of
  counter ids — and returns `CounterResult{eventId, counter, value}` for ALL events in the set
  frame (445 events here). `value` is a Swig `CounterValue*` union: the driver stores
  EventGPUDuration in `.d` (seconds) and every integer stat in `.u64` — reading the wrong member
  silently yields 0/garbage. `EnumerateCounters()` returns raw ints 1..13 + 4000000.. (all
  servable on this AMD RADV setup; no fallback census was needed).
- CRITICAL CAVEAT: `EventGPUDuration` = GPU timestamp delta around each event, and in headless
  replay the GPU goes idle between per-event replay submissions. Measured frame total is
  **54.7 ms (f309) / 57.5 ms (f308)** — ~3.5–5× inflated vs a real frame (15 events >1 ms; the
  top-10 events alone are 33% of the sum). Treat gpu_us as a *rough* ordering, and treat the
  hardware counters (PS/VS/raster/CS invocations) as the ground-truth workload. The ranking is
  nonetheless stable across the two independently captured frames (see table).
- Variance check (plan required a 2nd capture when two passes are within ~2%): no two ranked
  passes are that close, and f308 vs f309 agree on the top-5 order (azgaar_props 39.9→39.4%,
  prepass 15.7→20.6%, terrain 9.9→8.7%, shadow_csm 8.2/7.4→7.7/5.8%).

### Ranked table — frame 309 (raw output saved: `/tmp/timing_f309.txt`, `/tmp/timing_f308.txt`)

| # | pass (innermost PushMarker) | gpu_us (replay) | % | draws | cs | PS invocations | input vertices |
|---|---|---|---|---|---|---|---|
| 1 | azgaar_props (vegetation/props) | 21837 | 39.9% | 33 | 0 | 6.82 M | 14.79 M |
| 2 | scene_depth_prepass | 8602 | 15.7% | 50 | 0 | 10.43 M | 17.91 M |
| 3 | heightmap_terrain | 5409 | 9.9% | 8 | 0 | 2.47 M | 3.12 M |
| 4 | shadow_csm (group A) | 4462 | 8.2% | 26 | 0 | 0.42 M | 14.46 M |
| 5 | shadow_csm (group B) | 4030 | 7.4% | 21 | 0 | 1.41 M | 11.02 M |
| 6 | scene_graphics tile batches (11/13/1-draw groups) | ~4400 (sum) | ~8% | ~80 | 0 | ~1.94 M | ~3.4 M |
| 7 | gi_estimate | 1095 | 2.0% | 0 | 1 | – | – |
| 8 | contact_shadow_spatial | 527 | 1.0% | 0 | 1 | – | – |
| 9 | DOF-BLUR | 483 | 0.9% | 0 | 1 | – | – |
| 10 | everything else (13 full-res cs + DOF/bloom/CACAO/volumetric/OIT/composite/taa/final/…) | ~5000 | ~9% | 49 | ~70 | – | – |
|   | **frame total (replay-inflated)** | **54716** | 100% | 457 | 78 | ~25 M PS / ~46 M input verts | |

Ungrouped + non-leaf: <0.1% (reconciles).

### What it means (cross-referenced with code)

1. **azgaar_props — #1 hotspot (≈40% of measured GPU time).**
   `c-engine/renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.cpp` +
   `c-game/game/azgaar/AzgaarProps.h`: per-(species,variant) instance ranges per resident tile
   (25 tiles) + whole-map globals (buildings/landmarks). 33 draws push **14.8 M input vertices
   and 6.8 M PS invocations (3.25 M rasterized prims)** — ~450 k verts/draw, i.e. thousands of
   grass/prop instances per draw with heavy overdraw. It is also the heaviest *real* workload
   (not just replay gap): top-5 leaf draws each 1.8–2.8 ms.
2. **scene_depth_prepass — #2 (≈16%).** Redraws the entire scene for depth (50 indirect draws,
   10.4 M PS, 17.9 M verts — the single biggest PS count in the frame). It duplicates the vertex
   work that shadow + main pass also do: total input verts per frame ≈ **46 M**, of which
   prepass+props+shadows ≈ 41 M. The pipeline is vertex/geometry bound, not pixel bound.
3. **heightmap_terrain — #3 (≈10%).** 8 draws, 25 resident 2048 m tiles (256² implicit lattice
   per tile, per `plans/heightmap-terrain.md`), 2.47 M PS. Modest; tile streaming uploads take
   ~55–65 ms each on load (game.log) but are one-time hitch, not per-frame cost.
4. **shadow_csm — #4/5 combined ≈15%.** `SHADOW_CASCADE_COUNT=4`
   (`c-engine/ecs/system/light/LightComponent.h:34`); "the raster CSM redraws the visible casters
   once per cascade" (VulkanShadowPass.cpp:27-28). Two shadow groups (26+21 draws) read
   **25.5 M input vertices with only 1.8 M PS** (small shadow maps + early-z) — the most
   vertex-wasteful pass in the frame: 55% of the frame's input-vertex budget.
5. **Post-process (≈9% combined, nothing >2%):** 13 dispatches at full render resolution
   (2880×1627 → 90×51 32×32 groups = 4,700,160 threads each: taa, composite, oit_composite, ssr,
   gi_temporal, ao_temporal, light_culling, contact_shadow ×3, hiz_copy_depth ×2, LENS-MAIN) plus
   ~65 lower-res dispatches (DOF ×5, bloom ×11, CACAO/FSR 3.1 chain, volumetrics). gi_estimate is
   the priciest single compute pass (1.1 ms); CACAO-UPSCALE_BILATERAL_5X5 is only 0.17 ms — FSR is
   not a problem. OIT composite 0.03 ms — the AMD DCC issue from docs/oit-amd-dcc.md is a
   correctness issue, not a time issue.
- **No single full-screen pass is expensive.** The frame is dominated by geometry: props
  (40%), prepass (16%), terrain (10%), CSM shadows (15%).

### Actionable suggestions (NOT applied — task forbids code changes)

1. Shadows: exclude non-casting vegetation/grass from CSM, and/or tighten per-cascade frustum
   culling — 25.5 M shadow input verts at 1.8 M PS is the clearest waste (~15% of frame).
2. Depth prepass: it redraws everything (17.9 M verts) — consider scoping it to overdraw-heavy
   transparents/water, or rely on early-z for opaque props.
3. azgaar_props: distance-based grass LOD / per-blade vertex reduction / cluster culling would
   cut the 14.8 M input verts; also check how many of the 33 draws are near-camera dense tiles.
4. Post: 13 full-res compute dispatches (61 M threads) — candidates to move to half-res or merge:
   DOF chain (5 passes), ao_temporal+gi_temporal, contact_shadow triplet.
5. Terrain: 8 draws / 2.47 M PS is fine; no action.

### Housekeeping

- `scripts/rdc.py clean --keep 1` NOT used; manually deleted the older capture
  `c-game_2026.09.01_16.19_frame308.rdc` (1.97 GB), kept `c-game_2026.09.01_16.21_frame309.rdc`.
  Both were analyzed; raw tables in `/tmp/timing_f30{8,9}.txt`; script in `/tmp/rdc-timing.py`.
- No project files were modified.

# Scaffold session

- Task: analzye gpu times please.
  lets see what is taking too long render.
  no code changes.
- Date: Tue Sep 1 16:36:56 2026
- Outcome: no clean sign-off
- Last verifier verdict: PASS

## Final report

Scaffold finished without a clean sign-off (last verifier verdict PASS). Final worker report:

## Task result

done — GPU timing analysis completed for both captured frames (tasks 2–4); ranked per-pass table, code cross-reference, and suggestions written to `notes.md`; no project code changed.

## Files changed

- `.miniagent/ledger/notes.md` — appended `## round 2`: method + SWIG binding facts, ranked GPU-time table (with variance check across 2 captures), top-hotspot explanations cross-referenced to engine code, actionable (unapplied) optimization suggestions, cleanup notes.
- `/tmp/rdc-timing.py` (outside repo, per task constraint) — analysis script: action-tree walk → innermost-PushMarker aggregation → one batched `FetchCounters()` for `EventGPUDuration` + 6 hardware pipeline stats.
- `/tmp/timing_f308.txt`, `/tmp/timing_f309.txt` — raw per-pass output for both captures.
- Deleted `/tmp/RenderDoc/c-game_2026.09.01_16.19_frame308.rdc` (1.97 GB, older duplicate; both were analyzed, newest kept).

## Findings

- **Hotspots (stable across 2 independent frames):** `azgaar_props` (vegetation/props) ≈40%, `scene_depth_prepass` ≈16%, `heightmap_terrain` ≈10%, `shadow_csm` ×2 ≈15%, scene graphics ≈8%, everything else (incl. all FSR/CACAO/DOF/bloom post) ≈9%. No two passes within 2%, so no extra capture was needed.
- **Key insight:** the frame is **vertex/geometry-bound, not pixel-bound** — ~46 M input vertices per frame, with CSM shadows alone reading 25.5 M verts (4 cascades × casters, `SHADOW_CASCADE_COUNT=4`) while producing only 1.8 M PS invocations. Post-process has 13 full-res compute dispatches (4,700,160 threads each = 90×51 32×32 groups at 2880×1627) but nothing exceeds 2% of the frame; FSR/CACAO upscale is 0.17 ms.
- **Measurement caveat (important for any later worker):** in this v1.46-dev SWIG build `FetchCounters(list[GPUCounter])` takes one list arg and returns per-event results for the whole set frame; `CounterResult.value` is a union (`.d` for duration, `.u64` for stats — wrong member reads 0 silently). `EventGPUDuration` includes GPU-idle replay gaps (measured frame total 54.7 ms, ~3.5–5× real); absolute µs are inflated, hardware pipeline counters are the trustworthy signal. All counters 1–13 are servable headless on AMD RADV — no fallback census was needed.
- Terrain tile streaming is a load hitch (~55–65 ms/tile, one-time), not per-frame cost.

## Remaining steps

none — task 1 (capture) was already done; tasks 2–4 are complete and verified against two captures. (tasks.json statuses 2–4 are still "pending"; only the manager may update them.)
[usage: ↑1731097 ↓38984 tokens]

Verifier:

## Verdict

PASS

## Commands run

- `ENGINE_RENDERDOC_CAPTURE=1 ENGINE_RENDERDOC_CAPTURE_DELAY_MS=6000 ENGINE_SKIP_MAIN_MENU=1 ENGINE_LOG_TIMEOUT=12000 ./scripts/run.sh renderdoc` — exit 0
- `ls -la /tmp/RenderDoc/` — exit 0 (artifact check)

## First failure

None.

## Notes

- Capture succeeded: log shows `RenderDoc: TriggerCapture called` and the replay artifact `/tmp/RenderDoc/c-game_2026.09.01_16.36_frame309.rdc` (~1.98 GB) exists, timestamped at the expected ~6 s delay after startup (gameplay frame, frame 309 — past asset loading, so not a zero-draw load frame).
- Full startup was healthy: Azgaar world loaded, heightmap grid verification passed 5/5, player/camera loaded saved (parked) transforms untouched, clean shutdown after `ENGINE_LOG_TIMEOUT`.
- A previous capture from this session, `c-game_2026.09.01_16.21_frame309.rdc` (~1.97 GB), is still in `/tmp/RenderDoc/` — the plan says old captures should be cleaned up afterwards; I left both in place (verifier doesn't modify state).
  [usage: ↑56408 ↓824 tokens]

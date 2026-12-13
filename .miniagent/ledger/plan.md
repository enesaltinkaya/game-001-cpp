# Plan

Goal: determine which parts of the renderer are costing the most GPU time, with zero code changes.

Strategy: capture one gameplay frame headlessly with RenderDoc using the documented recipe
(`./scripts/run.sh renderdoc` with `ENGINE_RENDERDOC_CAPTURE=1`, a ~6s delay so the frame lands in
gameplay, `ENGINE_SKIP_MAIN_MENU=1`, `ENGINE_LOG_TIMEOUT=12000`); the .rdc lands in
`/tmp/RenderDoc/`. Then replay it headlessly via the local RenderDoc Python API
(`PYTHONPATH=/home/enes/Apps/renderdoc/build/lib python3 ...`, see AGENTS.md quick start) to extract
per-drawcall / per-pass GPU times and the marker tree. Rank render passes (heightmap terrain,
vegetation, OIT, lighting, FSR, etc.) by GPU time and cross-reference the top hotspots against the
engine pass code and docs (oit-amd-dcc.md, fsr3.1.md, terrain plan) to explain *why* they are
costly. All findings and a ranked timing table go into `notes.md`; no source files are modified, and
old ~1 GB .rdc captures are cleaned up afterwards.

Verification: ENGINE_RENDERDOC_CAPTURE=1 ENGINE_RENDERDOC_CAPTURE_DELAY_MS=6000 ENGINE_SKIP_MAIN_MENU=1 ENGINE_LOG_TIMEOUT=12000 ./scripts/run.sh renderdoc

#pragma once

namespace engine {
class System;

/* Per-frame CPU+GPU frame logger.
 *
 * Armed with ENGINE_GPULOG=<path> (path to the output CSV). On the
 * "gameLoaded" signal it starts recording one row per frame for
 * ENGINE_GPULOG_SECONDS (default 30) seconds:
 *
 *  - CPU: frame time, CPU work, per-phase totals (futureTask / pre / update /
 *    post), fixed-step substep count, and a column per ECS system (sum of
 *    its pre+update+post time, including all substeps). Render passes are
 *    also System objects; they run nested inside the renderer system and get
 *    their own <pass>_cpu columns (not added to the phase totals). gap_ms is
 *    what is in timer.elapsed but outside every ecs system — stalls in the
 *    window/present/driver path show up there.
 *  - GPU: overall render time plus one column per render pass. GPU values
 *    lag CPU values by FRAMES_IN_FLIGHT frames (the timestamp result of a
 *    flight is only readable once its fence is waited at the next use of
 *    that flight index).
 *
 * The file is written when the window ends and flushed again on shutdown
 * as a safety net. All per-frame cost while inactive is a single int read.
 */
void frameLogInit(void);
bool frameLogActive(void);

void frameLogBeginFrame(void);
void frameLogFutureTask(double nanos);
void frameLogUpdateSubstep(void);
void frameLogAccumSystem(System* system, double nanos, int phase); // 0 pre, 1 update, 2 post
void frameLogGpuSample(double totalNanos, const double* passNanos, int passCount);
void frameLogEndFrame(void);
void frameLogFlush(void);
}  // namespace engine

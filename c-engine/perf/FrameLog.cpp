#include "FrameLog.h"
#include "Utils.h"
#include "ecs/Ecs.h"
#include "ecs/system/System.h"
#include "renderer/Renderer.h"
#include "timer/Timer.h"
#include <cstdio>

namespace engine {
namespace {
constexpr int MAX_SYS_COLS = 64;
constexpr int MAX_PASS_COLS = 64;

struct FrameLogRecord {
    u64  frame;
    double tSec;
    double frameTimeMs;
    double cpuWorkMs;
    double futureTaskMs;
    double preMs;
    double updateMs;
    double postMs;
    int    updateSteps;
    double otherSysMs;
    double sysMs[MAX_SYS_COLS];
    double gpuTotalMs;
    double gpuPassMs[MAX_PASS_COLS];
    double cpuPassMs[MAX_PASS_COLS];
};

int      state = 0;  // 0 idle, 1 recording, 2 done
char     pathBuf[1024];
double   startNano = 0;
double   endNano   = 0;
int      sysColCount = 0;
int      passColCount = 0;
std::vector<System*> sysCols;      // fixed when the window arms
std::vector<System*> passPtrs;     // render passes (nested in the renderer system)
std::vector<const char*> passCols; // render pass names, pass order

// Per-frame scratch (reset in frameLogBeginFrame)
double frameSysMs[MAX_SYS_COLS]  = {};
double framePhaseMs[3]           = {};
double framePassMs[MAX_PASS_COLS] = {};
double frameFutureMs             = 0;
double frameOtherSysMs           = 0;
int    frameUpdateSteps          = 0;
bool   frameHasGpu               = false;
double frameGpuTotalNs           = 0;
double frameGpuPassNs[MAX_PASS_COLS] = {};

std::vector<FrameLogRecord> records;

void write(const char* reason) {
    if (state == 2 || records.empty()) {
        return;
    }
    FILE* f = fopen(pathBuf, "w");
    if (!f) {
        utils::error("frameLog: failed to open %s for writing", pathBuf);
        return;
    }
    fprintf(f, "# frame log (%s), %d records\n", reason, (int)records.size());
    fprintf(f, "# gpu columns lag cpu columns by FRAMES_IN_FLIGHT=%d frames; -1 = no gpu sample for that frame\n",
            FRAMES_IN_FLIGHT);
    fprintf(f, "# *_cpu columns are render-pass CPU time, nested inside the renderer system column (not added to phase totals)\n");
    fprintf(f, "# gap_ms = cpu_work - (futuretask + pre + update + post): time in the CPU frame outside "
               "every ecs system (window/present/driver)\n");
    fprintf(f, "frame,t_s,frame_time_ms,cpu_work_ms,futuretask_ms,pre_ms,update_ms,post_ms,update_steps,"
               "other_sys_ms,gap_ms");
    for (int i = 0; i < sysColCount; i++) {
        fprintf(f, ",%s", sysCols[i]->name);
    }
    fprintf(f, ",gpu_total_ms");
    for (int i = 0; i < passColCount; i++) {
        fprintf(f, ",%s,%s_cpu", passCols[i], passCols[i]);
    }
    fprintf(f, "\n");
    for (const FrameLogRecord& r : records) {
        double gap = r.cpuWorkMs - (r.futureTaskMs + r.preMs + r.updateMs + r.postMs);
        fprintf(f, "%llu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f",
                (unsigned long long)r.frame, r.tSec, r.frameTimeMs, r.cpuWorkMs, r.futureTaskMs, r.preMs,
                r.updateMs, r.postMs, r.updateSteps, r.otherSysMs, gap);
        for (int i = 0; i < sysColCount; i++) {
            fprintf(f, ",%.3f", r.sysMs[i]);
        }
        fprintf(f, ",%.3f", r.gpuTotalMs);
        for (int i = 0; i < passColCount; i++) {
            double v = (r.gpuTotalMs < 0) ? -1.0 : r.gpuPassMs[i];
            fprintf(f, ",%.3f,%.3f", v, r.cpuPassMs[i]);
        }
        fprintf(f, "\n");
    }
    fclose(f);
    utils::info("frameLog: wrote %d records to %s (%s)", (int)records.size(), pathBuf, reason);
}

void onGameLoaded(void* _) {
    (void)_;
    if (state != 0) {
        return;
    }
    const char* pathEnv = getenv("ENGINE_GPULOG");
    if (!pathEnv || !*pathEnv) {
        return; // logger disabled
    }
    snprintf(pathBuf, sizeof(pathBuf), "%s", pathEnv);
    int seconds = 30;
    const char* secEnv = getenv("ENGINE_GPULOG_SECONDS");
    if (secEnv && *secEnv) seconds = atoi(secEnv);
    if (seconds < 1) seconds = 1;

    sysCols   = ecs.systems;
    sysColCount = (int)sysCols.size();
    if (sysColCount > MAX_SYS_COLS) sysColCount = MAX_SYS_COLS;
    for (System* pass : renderer.passes) {
        if ((int)passPtrs.size() >= MAX_PASS_COLS) break;
        passPtrs.push_back(pass);
        passCols.push_back(pass->name);
    }
    passColCount = (int)passCols.size();
    records.reserve(seconds * 64);
    startNano = utils::nanos();
    endNano   = startNano + (double)seconds * 1e9;
    state     = 1;
    utils::info("frameLog: recording %d s of per-system CPU + per-pass GPU time to %s", seconds, pathBuf);
}
}  // namespace

void frameLogInit(void) {
    utils::signalSubscribe("gameLoaded", onGameLoaded);
}

bool frameLogActive(void) {
    return state == 1;
}

void frameLogBeginFrame(void) {
    if (state != 1) {
        return;
    }
    for (int i = 0; i < sysColCount; i++) frameSysMs[i] = 0;
    for (int i = 0; i < MAX_PASS_COLS; i++) framePassMs[i] = 0;
    framePhaseMs[0] = framePhaseMs[1] = framePhaseMs[2] = 0;
    frameFutureMs   = 0;
    frameOtherSysMs = 0;
    frameUpdateSteps = 0;
    frameHasGpu      = false;
    frameGpuTotalNs  = 0;
    for (int i = 0; i < MAX_PASS_COLS; i++) frameGpuPassNs[i] = 0;
}

void frameLogFutureTask(double nanos) {
    if (state == 1) frameFutureMs += nanos;
}

void frameLogUpdateSubstep(void) {
    if (state == 1) frameUpdateSteps++;
}

void frameLogAccumSystem(System* system, double nanos, int phase) {
    if (state != 1) {
        return;
    }
    // Render passes are System objects too and run inside the renderer ecs
    // system's postUpdate — their time is already inside the phase totals,
    // so keep them in separate columns instead of double counting.
    for (int i = 0; i < passColCount; i++) {
        if (passPtrs[i] == system) {
            framePassMs[i] += nanos;
            return;
        }
    }
    framePhaseMs[phase] += nanos;
    for (int i = 0; i < sysColCount; i++) {
        if (sysCols[i] == system) {
            frameSysMs[i] += nanos;
            return;
        }
    }
    frameOtherSysMs += nanos; // ecs system registered after the window armed
}

void frameLogGpuSample(double totalNanos, const double* passNanos, int passCount) {
    if (state != 1) {
        return;
    }
    if (passCount > passColCount) passCount = passColCount;
    if (passCount > MAX_PASS_COLS) passCount = MAX_PASS_COLS;
    frameHasGpu     = true;
    frameGpuTotalNs = totalNanos;
    for (int i = 0; i < passCount; i++) {
        frameGpuPassNs[i] = passNanos[i];
    }
}

void frameLogEndFrame(void) {
    if (state != 1) {
        return;
    }
    FrameLogRecord r = {};
    r.frame       = utils::timer.frameCounter;
    r.tSec        = (utils::nanos() - startNano) / 1e9;
    r.frameTimeMs = utils::timer.frameTime / 1e6;
    r.cpuWorkMs   = utils::timer.elapsed / 1e6;
    r.futureTaskMs = frameFutureMs / 1e6;
    r.preMs       = framePhaseMs[0] / 1e6;
    r.updateMs    = framePhaseMs[1] / 1e6;
    r.postMs      = framePhaseMs[2] / 1e6;
    r.updateSteps = frameUpdateSteps;
    r.otherSysMs  = frameOtherSysMs / 1e6;
    for (int i = 0; i < sysColCount; i++) r.sysMs[i] = frameSysMs[i] / 1e6;
    r.gpuTotalMs  = frameHasGpu ? frameGpuTotalNs / 1e6 : -1.0;
    for (int i = 0; i < passColCount; i++) {
        r.gpuPassMs[i] = frameGpuPassNs[i] / 1e6;
        r.cpuPassMs[i] = framePassMs[i] / 1e6;
    }
    records.push_back(r);

    if (utils::nanos() >= endNano) {
        write("window ended");
        state = 2;
    }
}

void frameLogFlush(void) {
    write("shutdown");
    state = 2;
}
}  // namespace engine

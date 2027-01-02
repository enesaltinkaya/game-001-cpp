#include <algorithm>
#include <assert.h>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <stdlib.h>
#include <vector>
#include "ecs/Ecs.h"
#include "ecs/system/lua/LuaSystem.h"
#include "ecs/system/window/WindowSystem.h"
#include "futuretask/FutureTask.h"
#include "perf/FrameLog.h"
#include "renderer/Renderer.h"
#include "timer/Timer.h"

namespace engine {
volatile char engineRunning = 1;

static double engineStartNanos = 0;
static char logTimeoutEnabled = 0;

// Opt-in frame-time recorder (ENGINE_FRAME_TIMES_LOG). Recording starts on the
// "gameLoaded" signal, so asset-loading frames never reach the summary: their
// short frames would drag the mean down and the numbers would not match the
// in-game display. The per-frame CSV logger (ENGINE_GPULOG) uses the same gate.
static char frameTimesEnv     = 0;
static char frameTimesLogging = 0;

static void onGameLoaded(void* _) {
    (void)_;
    if (!frameTimesEnv || frameTimesLogging) {
        return;
    }
    frameTimesLogging = 1;
    utils::info("frameTimes: recording frame times from now on (game loaded)");
}

static System* gameSystem;

void engineSetGameSystem(System* system) {
    gameSystem = system;
}

void engineStart(void) {
    if (!gameSystem) {
        utils::terminate("call engineSetGameSystem(...) before engineStart()");
    }

    char* logTimeoutEnv = getenv("ENGINE_LOG_TIMEOUT");
    if (logTimeoutEnv) {
        engineStartNanos = utils::nanos() + atof(logTimeoutEnv) * MILLION;
        logTimeoutEnabled = 1;
    }

    ecsInit(gameSystem);
    frameLogInit();

    // Opt-in frame-time recorder: per-frame cost is exactly four field reads
    // and one push_back into a pre-reserved vector. No I/O, no logging inside
    // the loop; the single file write happens after the loop exits.
    struct FrameTimeSample {
        double timeSinceStartSeconds;  // sub-second (utils::timer.timeSinceStart, untruncated)
        double frameTime;  // wall time since previous frame (ns), clamped at 250 ms by Timer
        double elapsed;    // CPU+GPU work in this frame's timer window (ns)
        // GPU work time (ns) from the renderer's overall GPU profile.
        // CAVEAT: this value is read ~FRAMES_IN_FLIGHT frames late — the
        // profile timestamp result for flight index N is from the previous
        // submission reusing that index — so it is 0 for the first few
        // frames (leading zero-GPU warmup) and must not be correlated
        // per-sample with the CPU columns of the same row.
        double gpu;
    };
    char* frameTimesLogEnv = getenv("ENGINE_FRAME_TIMES_LOG");
    frameTimesEnv          = (frameTimesLogEnv && *frameTimesLogEnv) ? 1 : 0;
    frameTimesLogging      = 0;
    std::vector<FrameTimeSample> frameTimeSamples;
    if (frameTimesEnv) {
        frameTimeSamples.reserve(8192);
        utils::signalSubscribe("gameLoaded", onGameLoaded);
    }

    do {
        utils::timerBegin();
        frameLogBeginFrame();
        {
            double ft0 = frameLogActive() ? utils::nanos() : 0;
            utils::futureTaskRun();
            if (ft0) {
                frameLogFutureTask(utils::nanos() - ft0);
            }
        }
        ecsPreUpdate();
        ecsUpdate();
        ecsPostUpdate();
        utils::timerEnd();
        frameLogEndFrame();

        // Optional periodic performance log: ENGINE_LOG_FPS=1 writes to the
        // regular game.log through utils::info, at most 10 times per second.
        {
            static int logFpsGpu = -1;
            static double lastLog = 0;
            if (logFpsGpu < 0) {
                const char* env = getenv("ENGINE_LOG_FPS");
                logFpsGpu = env && *env && atoi(env) != 0;
                lastLog = utils::nanos();
            }
            if (logFpsGpu) {
                double now = utils::nanos();
                if (now - lastLog >= BILLION / 10.0) {
                    lastLog = now;
                    utils::info("PERF: fps=%.2f gpu_frame_time=%.3f ms draw_calls=%u instances=%u triangles=%u",
                                utils::timer.fps,
                                renderer.rendererElapsedGpu / MILLION,
                                renderer.drawCalls,
                                renderer.instanceCount,
                                renderer.triangleCount);
                }
            }
        }

        if (frameTimesLogging)
            frameTimeSamples.push_back({utils::timer.timeSinceStart / BILLION, utils::timer.frameTime, utils::timer.elapsed, renderer.rendererElapsedGpu});

        {
            static int hitchOn = -1;
            if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != NULL;
            if (hitchOn && utils::timer.elapsed > 20.0 * MILLION)
                utils::info("HITCH: frame cpu %.1f ms (fps %.1f)", utils::timer.elapsed / MILLION, utils::timer.fps);
        }

        if (logTimeoutEnabled && utils::nanos() > engineStartNanos) {
            utils::info("ENGINE_LOG_TIMEOUT reached (%.0f ms) — shutting down", (utils::nanos() - engineStartNanos) / MILLION);
            engineRunning = 0;
            break;
        }

    } while (engineRunning);

    // Single blocking write of everything recorded (kept out of the loop on
    // purpose: no I/O may touch the frame timing being measured).
    if (frameTimesLogging) {
        std::ofstream out(frameTimesLogEnv);
        if (!out.is_open()) {
            utils::error("ENGINE_FRAME_TIMES_LOG: cannot open '%s' for writing", frameTimesLogEnv);
        } else {
            out << "# time_offset_s frame_time_ms cpu_work_ms gpu_ms\n";
            out << std::fixed << std::setprecision(3);
            for (const FrameTimeSample& s : frameTimeSamples)
                out << s.timeSinceStartSeconds << ' ' << s.frameTime / MILLION << ' ' << s.elapsed / MILLION << ' ' << s.gpu / MILLION << '\n';
            out << "# count " << frameTimeSamples.size() << '\n';
            out.close();

            auto summarize = [](const char* name, const std::vector<FrameTimeSample>& samples, double FrameTimeSample::*member) {
                std::vector<double> v;
                v.reserve(samples.size());
                for (const FrameTimeSample& s : samples) v.push_back(s.*member);
                if (v.empty()) return;
                std::sort(v.begin(), v.end());
                double sum = 0.;
                for (double x : v) sum += x;
                double mean = sum / v.size();
                double var = 0.; for (double x : v) var += (x - mean) * (x - mean);
                auto pct = [&](double p) { return v[(size_t)(p / 100.0 * (v.size() - 1))]; };
                utils::info("FRAME_TIMES %s: n=%zu mean=%.3f ms stdev=%.3f ms p50=%.3f ms p95=%.3f ms p99=%.3f ms max=%.3f ms",
                            name, v.size(), mean / MILLION, std::sqrt(var / v.size()) / MILLION,
                            pct(50.) / MILLION, pct(95.) / MILLION, pct(99.) / MILLION, v.back() / MILLION);
            };
            summarize("frameTime", frameTimeSamples, &FrameTimeSample::frameTime);
            summarize("cpuWork", frameTimeSamples, &FrameTimeSample::elapsed);
            summarize("gpuWork", frameTimeSamples, &FrameTimeSample::gpu);
            utils::info("FRAME_TIMES: wrote %zu samples to %s", frameTimeSamples.size(), frameTimesLogEnv);
        }
    } else if (frameTimesEnv) {
        utils::warn("frameTimes: 'gameLoaded' never fired, nothing was recorded");
    }

    frameLogFlush();

    windowSystemHide();
    utils::gotoSleepMS(200);
    ecsDestroy();
    utils::futureTaskFinish();
    luaDestroy();
}

void engineStop(void) {
    engineRunning = 0;
}
}  // namespace engine

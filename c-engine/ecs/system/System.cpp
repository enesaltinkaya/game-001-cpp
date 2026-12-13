#include "ecs/system/System.h"
#include "ecs/Ecs.h"
#include "perf/FrameLog.h"

namespace engine {
void systemPreUpdate(System* system) {
    bool timed = ecs.showStats || frameLogActive();
    if (ecs.showStats) {
        system->cpuElapsedLastFrame = system->cpuElapsed;
        system->cpuElapsed          = 0;
    }
    double start = timed ? utils::nanos() : 0;
    system->preUpdate();
    if (timed) {
        double dt = utils::nanos() - start;
        if (ecs.showStats) {
            system->cpuElapsed += dt;
        }
        if (frameLogActive()) {
            frameLogAccumSystem(system, dt, 0);
        }
    }
}

void systemUpdate(System* system) {
    bool timed = ecs.showStats || frameLogActive();
    double start = timed ? utils::nanos() : 0;
    system->update();
    if (timed) {
        double dt = utils::nanos() - start;
        if (ecs.showStats) {
            system->cpuElapsed += dt;
        }
        if (frameLogActive()) {
            frameLogAccumSystem(system, dt, 1);
        }
    }
}

void systemPostUpdate(System* system) {
    bool timed = ecs.showStats || frameLogActive();
    double start = timed ? utils::nanos() : 0;
    system->postUpdate();
    if (timed) {
        double dt = utils::nanos() - start;
        if (ecs.showStats) {
            system->cpuElapsed += dt;
        }
        if (frameLogActive()) {
            frameLogAccumSystem(system, dt, 2);
        }
    }
}
}  // namespace engine

#pragma once

namespace engine {
constexpr float FAST_FLY_ALTITUDE_M = 50.0f;

void flyingCameraInit(u32 cameraEntity);
void flyingCameraPreUpdate(u32 cameraEntity);
void flyingCameraUpdate(u32 cameraEntity);
void flyingCameraPostUpdate(void);
void flyingCameraLoadForGameplay(void);
char flyingCameraFastFlyEnabled(void);
char flyingCameraStartFastFly(const float position[3], float yaw, float waterLevel);
void flyingCameraStopFastFly(void);
char flyingCameraIsActive(void);
}  // namespace engine

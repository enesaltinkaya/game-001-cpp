#include "camera/ThirdPersonCamera.h"

#include "player/Player.h"
#include "ecs/Ecs.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include "ecs/system/camera/CameraComponent.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/transform/TransformComponent.h"
#include "ecs/system/transform/TransformSystem.h"
#include "renderer/vulkan/pass/dof/VulkanDofPass.h"
#include "renderer/vulkan/pass/shadow/VulkanShadowPass.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "timer/Timer.h"

// ── Orbit camera parameters (1 unit = 1 meter, character height 1.39m) ──────
namespace game {
static float tpCameraDistance    = 10.0f;  // default orbit distance (m)
static float tpCameraSensitivity = 0.15f;
// The lower bound only avoids the look-at singularity. Collision raycasts
// below provide the practical grazing-angle limit against world geometry.
static float tpPitchMin          = -89.0f * GLM_PIf / 180.0f;
static float tpPitchMax          = 60.0f * GLM_PIf / 180.0f;
static float tpLookAtHeight      = 1.1f;  // camera look-at ~chest height
static const float tpCameraRadius = 0.5f;
/* DoF focus height above the feet: the player transform sits at the feet, so
 * the focus point is offset up to the head to keep the character sharp. */
static const float tpDofFocusHeight = 1.5f;

static vec3 Y_UP = {0.0f, 1.0f, 0.0f};
static vec3 X_AXIS = {1.0f, 0.0f, 0.0f};

static struct {
    u32 followEntityId;
    engine::Scene* followScene;
    engine::Entity* camEntity;
    engine::Camera* camera;
    engine::Transform* camTransform;
    float yaw;
    float pitch;
    float distance;
    // Shared state exposed for player movement queries
    bool moving;
    bool anyDrag;
    float mouseY;      // raw dy from last input
    // Smooth obstacle recovery
    float smoothDist;
    // Ground-contact view rotation
    float skyPitchOffset;
    bool groundLocked;
    float groundPitch;
    float groundYaw;
    vec3 groundOffset;
    vec3 lastSafeOffset;
    bool hasLastSafeOffset;
} tpCam;

void thirdPersonCameraInit(void) {
    tpCam.followScene    = nullptr;
    tpCam.followEntityId = 0;
    tpCam.yaw            = glm_rad(180.0f);
    tpCam.pitch          = glm_rad(8.0f);
    tpCam.distance       = tpCameraDistance;
    tpCam.smoothDist     = -1.0f;
    tpCam.skyPitchOffset = 0.0f;
    tpCam.groundLocked   = false;
    tpCam.groundPitch    = 0.0f;
    tpCam.groundYaw      = 0.0f;
    glm_vec3_zero(tpCam.groundOffset);
    glm_vec3_zero(tpCam.lastSafeOffset);
    tpCam.hasLastSafeOffset = false;
    tpCam.moving         = false;
    tpCam.anyDrag        = false;
    tpCam.mouseY         = 0.0f;

    tpCam.camEntity    = engine::cameraGetEntity();
    tpCam.camera       = getComponent(engine::ecs.defaultScene, engine::Camera, tpCam.camEntity->id);
    tpCam.camTransform = getComponent(engine::ecs.defaultScene, engine::Transform, tpCam.camEntity->id);
}

void thirdPersonCameraSetTarget(engine::Scene* scene, u32 entityId) {
    tpCam.followScene    = scene;
    tpCam.followEntityId = entityId;
    tpCam.groundLocked   = false;
    tpCam.skyPitchOffset = 0.0f;
    tpCam.smoothDist     = -1.0f;
    tpCam.hasLastSafeOffset = false;
}

void thirdPersonCameraHandleInput(float dx, float dy) {
    if (dx != 0.0f || dy != 0.0f) {
        tpCam.yaw   -= dx * tpCameraSensitivity * utils::timer.dt;
        tpCam.pitch += dy * tpCameraSensitivity * utils::timer.dt;
        tpCam.pitch  = glm_clamp(tpCam.pitch, tpPitchMin, tpPitchMax);
        tpCam.mouseY = dy;
    }
}

void thirdPersonCameraSetDistance(float distance) {
    tpCam.distance = glm_clamp(distance, 1.5f, 20.0f);
}

float thirdPersonCameraGetDistance(void) {
    return tpCam.distance;
}

float thirdPersonCameraGetYaw(void) {
    return tpCam.yaw;
}

float thirdPersonCameraGetPitch(void) {
    return tpCam.pitch;
}

void thirdPersonCameraSetAngles(float yaw, float pitch) {
    tpCam.yaw   = yaw;
    tpCam.pitch = glm_clamp(pitch, tpPitchMin, tpPitchMax);
}

bool thirdPersonCameraIsMoving(void) {
    return tpCam.moving;
}

void thirdPersonCameraSetMoving(bool moving) {
    tpCam.moving = moving;
}

bool thirdPersonCameraIsAnyDrag(void) {
    return tpCam.anyDrag;
}

void thirdPersonCameraSetAnyDrag(bool anyDrag) {
    tpCam.anyDrag = anyDrag;
}

void thirdPersonCameraSetMouseDy(float dy) {
    tpCam.mouseY = dy;
}

/* TAA ghost test: pan the orbit camera's yaw at a constant rate (deg/s) to
 * sweep the view across the scene.  This creates real disocclusions at the
 * screen edges and depth-dependent parallax at object silhouettes — the exact
 * conditions where temporal ghosting would show up.  ENGINE_TAA_GHOST_PAN. */
static float tpGhostPan = 0.0f;
static bool tpGhostPanInit = false;

static bool tpCameraGroundHeightAt(const vec3 pos, const vec3 playerPos, float* outGroundY) {
    engine::HeightmapTerrain* terrain = engine::heightmapTerrainGetActive();
    if (terrain && terrain->initialized) {
        *outGroundY =
            engine::heightmapTerrainSamplePhysics(terrain, pos[0], pos[2]);
        return true;
    }

    // Mesh worlds: start above both the player and camera so the probe is
    // above the surface even after a yaw step puts the camera underneath it.
    const float originY =
        fmaxf(pos[1], playerPos[1]) + tpCam.distance + 2.0f;
    vec3 origin = {pos[0], originY, pos[2]};
    vec3 down = {0.0f, -1.0f, 0.0f};
    const float maxDistance =
        originY - fminf(pos[1], playerPos[1]) + tpCam.distance + 2.0f;
    vec3 hit;
    if (!joltCastRay(origin, down, maxDistance, hit)) return false;
    *outGroundY = hit[1];
    return true;
}

static bool tpCameraHitIsGround(const vec3 hit) {
    engine::HeightmapTerrain* terrain = engine::heightmapTerrainGetActive();
    if (terrain && terrain->initialized) {
        const float groundY =
            engine::heightmapTerrainSamplePhysics(terrain, hit[0], hit[2]);
        return fabsf(hit[1] - groundY) < 0.2f;
    }

    // Mesh worlds have no heightmap query. A nearby downward hit identifies
    // an upward-facing surface; a vertical wall continues past this probe.
    vec3 origin = {hit[0], hit[1] + 0.1f, hit[2]};
    vec3 down = {0.0f, -1.0f, 0.0f};
    vec3 groundHit;
    if (!joltCastRay(origin, down, 0.2f, groundHit)) return false;
    const float deltaY = groundHit[1] - hit[1];
    return deltaY <= 0.02f && deltaY >= -0.12f;
}

void thirdPersonCameraUpdate(void) {
    engine::vulkanResourceSetCameraOccluders(nullptr, nullptr, 0);
    if (!tpCam.camEntity || !tpCam.camera || !tpCam.camTransform) return;
    if (!tpCam.followScene || !tpCam.followEntityId) return;

    if (!tpGhostPanInit) {
        tpGhostPanInit = true;
        const char* env = getenv("ENGINE_TAA_GHOST_PAN");
        if (env && *env) tpGhostPan = static_cast<float>(atof(env));
    }
    if (tpGhostPan != 0.0f) {
        tpCam.yaw += tpGhostPan * GLM_PIf / 180.0f * utils::timer.dt;
    }

    engine::Transform* transform = getComponent(tpCam.followScene, engine::Transform, tpCam.followEntityId);
    if (!transform) return;

    double followAbs[3];
    Player* followPlayer = getComponent(tpCam.followScene, Player, tpCam.followEntityId);
    if (followPlayer && followPlayer->posAbsValid) {
        for (int i = 0; i < 3; i++) followAbs[i] = followPlayer->posAbs[i];
    } else {
        for (int i = 0; i < 3; i++) followAbs[i] = static_cast<double>(transform->pos[i]);
    }

    // ── Position camera behind player (orbit on a sphere) ──────────────
    float camYaw   = tpCam.yaw;
    float camPitch = tpCam.pitch;

    // Look-at point: player position + chest height
    vec3 playerPos;
    glm_vec3_copy(transform->pos, playerPos);
    playerPos[1] += tpLookAtHeight;

    // Camera offset from the look-at point: a fixed spherical DIRECTION
    // (from yaw/pitch) scaled by the zoom distance. Scaling the whole
    // vector means scrolling the wheel slides the camera along a straight
    // line (the view ray) toward/away from the character while preserving
    // the viewing angle — no arc, and no flip to top-down when close.
    float cp   = cosf(camPitch);
    float sp   = sinf(camPitch);
    vec3 dir   = {-sinf(camYaw) * cp, sp, -cosf(camYaw) * cp};
    vec3 offset;
    glm_vec3_scale(dir, tpCam.distance, offset);

    vec3 desiredCamPos;
    glm_vec3_add(playerPos, offset, desiredCamPos);
    float fullOrbitDist = glm_vec3_norm(offset);

    // Once the orbit reaches the ground, keep its contact offset instead of
    // letting subsequent downward pitch values shorten the collision ray.
    // tpCam.pitch remains the virtual input angle: moving back up first
    // unwinds skyPitchOffset, then resumes the normal orbit.
    if (tpCam.groundLocked && tpCam.pitch >= tpCam.groundPitch - 0.0001f) {
        tpCam.groundLocked = false;
        tpCam.skyPitchOffset = 0.0f;
        tpCam.smoothDist = -1.0f;
    }

    if (tpCam.groundLocked) {
        // Preserve the contact offset while the player moves or the user
        // rotates horizontally. Yaw rotation uses the same convention as dir.
        const float yawDelta = tpCam.yaw - tpCam.groundYaw;
        const bool horizontalMove = fabsf(yawDelta) > 0.00001f;
        if (horizontalMove) {
            float c = cosf(yawDelta);
            float s = sinf(yawDelta);
            float x = tpCam.groundOffset[0];
            float z = tpCam.groundOffset[2];
            tpCam.groundOffset[0] = c * x + s * z;
            tpCam.groundOffset[2] = -s * x + c * z;
        }
        tpCam.groundYaw = tpCam.yaw;
        glm_vec3_add(playerPos, tpCam.groundOffset, desiredCamPos);

        if (horizontalMove || tpCam.moving) {
            float groundY;
            if (tpCameraGroundHeightAt(desiredCamPos, playerPos, &groundY)) {
                // Yaw changes XZ but not Y. Follow the sampled surface while
                // sliding, and never let the camera sphere cross below it.
                const float targetY = groundY + tpCameraRadius;
                if (desiredCamPos[1] < targetY) {
                    desiredCamPos[1] = targetY;
                } else {
                    const float t =
                        glm_clamp(12.0f * utils::timer.dt, 0.0f, 1.0f);
                    desiredCamPos[1] = glm_lerp(desiredCamPos[1], targetY, t);
                }
                tpCam.groundOffset[1] = desiredCamPos[1] - playerPos[1];
            }
        }
        tpCam.skyPitchOffset =
            glm_clamp(tpCam.groundPitch - tpCam.pitch, 0.0f, GLM_PIf);
    } else {
        // ── Collision raycast (sphere approximation) ───────────────────────
        bool groundCollision = false;
        bool currentSafe = false;
        {
            const float cameraRadius = tpCameraRadius;

            vec3 mainDir;
            glm_vec3_sub(desiredCamPos, playerPos, mainDir);
            float mainLen = glm_vec3_norm(mainDir);

            if (mainLen > 0.001f) {
                glm_vec3_scale(mainDir, 1.0f / mainLen, mainDir);

                vec3 right, up;
                if (fabsf(mainDir[1]) < 0.99f) {
                    glm_vec3_cross(mainDir, Y_UP, right);
                } else {
                    glm_vec3_cross(mainDir, X_AXIS, right);
                }
                glm_vec3_normalize(right);
                glm_vec3_cross(right, mainDir, up);
                glm_vec3_normalize(up);

                vec3 offsets[5];
                glm_vec3_zero(offsets[0]);
                glm_vec3_scale(right, cameraRadius, offsets[1]);
                glm_vec3_scale(right, -cameraRadius, offsets[2]);
                glm_vec3_scale(up, cameraRadius, offsets[3]);
                glm_vec3_scale(up, -cameraRadius, offsets[4]);

                float closestDist = mainLen;
                vec3 closestHit = {};
                bool haveHit = false;

                for (int i = 0; i < 5; i++) {
                    vec3 target;
                    glm_vec3_add(desiredCamPos, offsets[i], target);
                    vec3 rayDir;
                    glm_vec3_sub(target, playerPos, rayDir);
                    float rayLen = glm_vec3_norm(rayDir);
                    if (rayLen < 0.001f) continue;
                    glm_vec3_scale(rayDir, 1.0f / rayLen, rayDir);

                    vec3 hit;
                    if (joltCastRay(playerPos, rayDir, rayLen, hit)) {
                        float hitDist  = glm_vec3_distance(playerPos, hit);
                        float projected = hitDist - cameraRadius;
                        if (projected < closestDist) {
                            closestDist = projected;
                            glm_vec3_copy(hit, closestHit);
                            haveHit = true;
                        }
                    }
                }

                groundCollision = haveHit && tpCameraHitIsGround(closestHit);

                float safeDist = closestDist;
                if (safeDist < 0.05f) safeDist = 0.05f;
                if (safeDist < mainLen) {
                    vec3 safeOffset;
                    glm_vec3_scale(mainDir, safeDist, safeOffset);
                    glm_vec3_add(playerPos, safeOffset, desiredCamPos);
                }
            }
        }

        // ── Smooth obstacle recovery ──────────────────────────────────────
        {
            vec3 probePos = {
                playerPos[0] + offset[0],
                playerPos[1] + offset[1],
                playerPos[2] + offset[2],
            };
            float fullDist    = glm_vec3_distance(playerPos, probePos);
            float clampedDist = glm_vec3_distance(playerPos, desiredCamPos);
            bool wasClamped   = (clampedDist < fullDist - 0.01f);
            currentSafe       = !wasClamped && !groundCollision;

            if (tpCam.smoothDist < 0.0f) tpCam.smoothDist = clampedDist;

            if (wasClamped) {
                tpCam.smoothDist = clampedDist;
            } else {
                float t          = glm_clamp(12.0f * utils::timer.dt, 0.0f, 1.0f);
                tpCam.smoothDist = glm_lerp(tpCam.smoothDist, clampedDist, t);
            }

            if (fabsf(tpCam.smoothDist - clampedDist) > 0.001f) {
                vec3 dir;
                glm_vec3_sub(desiredCamPos, playerPos, dir);
                glm_vec3_normalize(dir);
                glm_vec3_scale(dir, tpCam.smoothDist, dir);
                glm_vec3_add(playerPos, dir, desiredCamPos);
            }
        }

        // Latch on the first terrain hit during an upward drag, regardless of
        // whether the view is currently pointing down or up. Other obstacles
        // keep the usual collision response.
        if (groundCollision && tpCam.mouseY < 0.0f && tpCam.anyDrag) {
            tpCam.groundLocked = true;
            tpCam.groundPitch = tpCam.pitch;
            tpCam.groundYaw = tpCam.yaw;
            if (tpCam.hasLastSafeOffset) {
                glm_vec3_copy(tpCam.lastSafeOffset, tpCam.groundOffset);
            } else {
                glm_vec3_sub(desiredCamPos, playerPos, tpCam.groundOffset);
            }
            glm_vec3_add(playerPos, tpCam.groundOffset, desiredCamPos);

            float groundY;
            if (tpCameraGroundHeightAt(desiredCamPos, playerPos, &groundY)) {
                const float minY = groundY + tpCameraRadius;
                if (desiredCamPos[1] < minY) {
                    desiredCamPos[1] = minY;
                    tpCam.groundOffset[1] = desiredCamPos[1] - playerPos[1];
                }
            }
            tpCam.skyPitchOffset = 0.0f;
            tpCam.smoothDist = glm_vec3_norm(tpCam.groundOffset);
            tpCam.hasLastSafeOffset = false;
        } else if (currentSafe) {
            glm_vec3_sub(desiredCamPos, playerPos, tpCam.lastSafeOffset);
            tpCam.hasLastSafeOffset = true;
        } else {
            tpCam.hasLastSafeOffset = false;
        }
    }

    // Save previous camera pose BEFORE writing the new one so that
    // render-frame interpolation (LastTransform → WorldTransform)
    // has two distinct endpoints to lerp between.
    engine::transformSaveLast(engine::ecs.defaultScene, tpCam.camEntity->id);

    glm_vec3_copy(desiredCamPos, tpCam.camTransform->pos);
    tpCam.camTransform->pos[3] = 1.0f;

    double eyeAbs[3];
    for (int i = 0; i < 3; i++) {
        eyeAbs[i] = followAbs[i] +
                    (static_cast<double>(desiredCamPos[i]) -
                     static_cast<double>(transform->pos[i]));
    }
    engine::cameraSetPositionAbs(tpCam.camera, eyeAbs);

    engine::vulkanShadowPassSetFocusDistance(fullOrbitDist);

    /* DoF focuses on the player's head: the transform is at the feet, so
     * offset the focus point up by the head height before measuring the
     * (obstacle-clamped) camera-to-subject distance. Keeps the character
     * sharp and blurs the background; follows wheel zoom. */
    vec3 dofFocusPoint;
    glm_vec3_copy(transform->pos, dofFocusPoint);
    dofFocusPoint[1] += tpDofFocusHeight;
    engine::vulkanDofPassSetFocusDistance(glm_vec3_distance(dofFocusPoint, desiredCamPos));

    // Camera looks at the player's look-at point. At ground contact, rotate
    // the view around its own horizontal axis instead of moving the camera.
    vec3 lookTarget;
    glm_vec3_copy(playerPos, lookTarget);
    if (tpCam.groundLocked && tpCam.skyPitchOffset > 0.001f) {
        vec3 forward;
        glm_vec3_sub(playerPos, desiredCamPos, forward);
        float camDist = glm_vec3_norm(forward);
        if (camDist > 0.001f) {
            glm_vec3_scale(forward, 1.0f / camDist, forward);
            const float basePitch = asinf(glm_clamp(forward[1], -1.0f, 1.0f));
            const float baseYaw = -atan2f(forward[0], -forward[2]);
            const float viewPitchLimit = -tpPitchMin;
            const float viewPitch = glm_clamp(
                basePitch + tpCam.skyPitchOffset, tpPitchMin, viewPitchLimit);
            const float viewCp = cosf(viewPitch);
            vec3 viewDir = {-sinf(baseYaw) * viewCp,
                            sinf(viewPitch),
                            -cosf(baseYaw) * viewCp};
            glm_vec3_scale(viewDir, camDist, viewDir);
            glm_vec3_add(desiredCamPos, viewDir, lookTarget);
        }
    }

    mat4 lookMat;
    glm_lookat(tpCam.camTransform->pos, lookTarget, Y_UP, lookMat);
    glm_mat4_quat(lookMat, tpCam.camTransform->rot);
    glm_quat_inv(tpCam.camTransform->rot, tpCam.camTransform->rot);

    engine::transformQuatToPitchYaw(tpCam.camTransform->rot, &tpCam.camera->pitch, &tpCam.camera->yaw);
}
}  // namespace game

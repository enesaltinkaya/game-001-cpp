#include "CameraSystem.h"
#include "ecs/Ecs.h"
#include "ecs/system/System.h"
#include "ecs/system/camera/CameraComponent.h"
#include "ecs/system/camera/flyingCamera/FlyingCamera.h"
#include "ecs/system/transform/TransformComponent.h"
#include "ecs/system/transform/TransformDb.h"
#include "ecs/system/transform/TransformSystem.h"
#include "ecs/system/window/WindowSystem.h"
#include "renderer/Renderer.h"
#include "timer/Timer.h"

namespace engine {
static vec3 Y_UP     = {0.0f, 1.0f, 0.0f};
static vec3 FORWARD  = {0.0f, 0.0f, -1.0f};  // GLM_FORWARD
static void perspective(u32 cameraEntity);

static Entity* cameraEntityObj;
static u32 cameraEntity;
static Scene* scene;

CameraSystem cameraSystem;

CameraSystem::CameraSystem() : System("camera") {}

void CameraSystem::added() {
    scene = ecs.defaultScene;

    cameraEntityObj = createEntity(scene, "camera");
    cameraEntity    = cameraEntityObj->id;
    auto camera     = createComponent(scene, Camera, cameraEntity);

    camera->aspectRatio = 1.77F;
    camera->yfov        = glm_rad(40.f);
    camera->znear       = 0.20F;
    camera->zfar        = 4096.0F;
    // TEMP DEBUG: ENGINE_CAM_ZFAR (metres) overrides the far plane for
    // distant-landmark screenshots (e.g. the volcano from 5 km).
    {
        const char* zfarEnv = getenv("ENGINE_CAM_ZFAR");
        if (zfarEnv && *zfarEnv) camera->zfar = strtof(zfarEnv, nullptr);
    }
    camera->exposure    = 1.0f;

    auto transform = createComponent(scene, Transform, cameraEntity);
    createComponent(scene, LastTransform, cameraEntity);

    if (!transformDbLoad("camera", transform)) {
        transform->pos[0] = 59.51;
        transform->pos[1] = 1.66;
        transform->pos[2] = 28.87;
        transform->pos[3] = 1.0;
        transform->rot[0] = -0.01742;
        transform->rot[1] = 0.97608;
        transform->rot[2] = 0.19918;
        transform->rot[3] = 0.08538;
    }
    transform->pos[3] = 1.0;

    transformQuatToPitchYaw(transform->rot, &camera->pitch, &camera->yaw);
    const float pitch_limit_rad = glm_rad(88.0F);
    camera->pitch               = glm_clamp(camera->pitch, -pitch_limit_rad, pitch_limit_rad);

    // DEBUG: offset yaw for IBL investigation
    const char* yawOff = getenv("ENGINE_YAW_OFFSET");
    if (yawOff && *yawOff) {
        camera->yaw += glm_rad(static_cast<float>(atof(yawOff)));
    }

    flyingCameraInit(cameraEntity);
}

void CameraSystem::preUpdate() {
    flyingCameraPreUpdate(cameraEntity);
}

void CameraSystem::update() {
    flyingCameraUpdate(cameraEntity);
}

void CameraSystem::postUpdate() {
    Camera* camera = getComponent(scene, Camera, cameraEntity);
    perspective(cameraEntity);
    rendererSetCamera(camera);

    /* ENGINE_AUTO_RUN and ENGINE_TAA_GHOST_MOUSE_LOOK move the camera during
     * tests; saving would clobber the parked camera row. */
    static char motionTest     = 0;
    static char motionTestInit = 0;
    if (!motionTestInit) {
        motionTestInit = 1;
        const char* autoRunEnv = getenv("ENGINE_AUTO_RUN");
        if (autoRunEnv && *autoRunEnv && atoi(autoRunEnv)) motionTest = 1;
        const char* mouseLookEnv = getenv("ENGINE_TAA_GHOST_MOUSE_LOOK");
        if (mouseLookEnv && *mouseLookEnv && atoi(mouseLookEnv)) motionTest = 1;
    }

    static double lastSave;
    double now = utils::millies();
    if (now > lastSave + 1000) {
        lastSave = now;
        if (!motionTest) {
            Transform* transform = getComponent(scene, Transform, cameraEntity);
            transformDbSave("camera", transform);
        }
    }
    flyingCameraPostUpdate();
}

static bool cameraWorldAnchorDisabled(void) {
    static int cached = -1;
    if (cached < 0) cached = getenv("ENGINE_NO_WORLD_ANCHOR") ? 1 : 0;
    return cached != 0;
}

void perspective(u32 cameraEntity) {
    auto camera = getComponent(scene, Camera, cameraEntity);

    camera->aspectRatio           = window.ratio;
    camera->cameraUbo.viewport[0] = static_cast<float>(window.renderWidth);
    camera->cameraUbo.viewport[1] = static_cast<float>(window.renderHeight);
    camera->cameraUbo.znear       = camera->znear;
    camera->cameraUbo.zfar        = camera->zfar;

    auto transform = getComponent(scene, Transform, cameraEntity);
    auto last      = getComponent(scene, LastTransform, cameraEntity);

    if (camera->frameIndex > 0) {
        glm_mat4_copy(camera->cameraUbo.viewProjectionNoJitterRender,
                      camera->cameraUbo.prevViewProjectionNoJitterRender);
    }

    vec3 currentPos;
    vec3 currentDir;

    if (last) {
        vec3 direction;
        transformGetDirection(scene, cameraEntity, direction);
        vec3 lastDirection;
        glm_quat_rotatev(last->rot, FORWARD, lastDirection);
        glm_vec3_normalize(lastDirection);

        glm_vec3_lerp(last->pos, transform->pos, utils::timer.alpha, currentPos);
        glm_vec3_lerp(lastDirection, direction, utils::timer.alpha, currentDir);
    } else {
        vec3 direction;
        transformGetDirection(scene, cameraEntity, direction);
        glm_vec3_copy(transform->pos, currentPos);
        glm_vec3_copy(direction, currentDir);
    }

    vec3 transformPos;
    glm_vec3_copy(currentPos, transformPos);

    /* TAA ghost test: dolly the camera forward/back along its view direction
     * (amplitude = ENGINE_TAA_GHOST_DOLLY, metres).  Applied to the UBO
     * position (not the transform) so it works regardless of which camera mode
     * is driving the transform.  The velocity pre-pass reads the UBO's view,
     * so it captures this motion — letting us check disocclusion ghosting. */
    {
        static float dollyAmp = 0.0f;
        static bool dollyInit = false;
        if (!dollyInit) {
            dollyInit = true;
            const char* env = getenv("ENGINE_TAA_GHOST_DOLLY");
            if (env && *env) dollyAmp = static_cast<float>(atof(env));
        }
        if (dollyAmp != 0.0f) {
            float dist = sinf(static_cast<float>(camera->frameIndex) * 0.03f) * dollyAmp;
            vec3 off;
            glm_vec3_scale(currentDir, dist, off);
            glm_vec3_add(currentPos, off, currentPos);
        }
    }

    double eyeAbs[3];
    char posAbsFresh = camera->posAbsValid && utils::timer.tickCounter <= camera->posAbsTick + 1;
    char posAbsTracks = 0;
    if (camera->posAbsValid) {
        double drift2 = 0.0;
        for (int i = 0; i < 3; i++) {
            double drift = static_cast<double>(transform->pos[i]) - camera->posAbs[i];
            drift2 += drift * drift;
        }
        posAbsTracks = drift2 <= 0.05 * 0.05;
    }
    if (posAbsFresh || posAbsTracks) {
        for (int i = 0; i < 3; i++) {
            eyeAbs[i] = camera->prevPosAbs[i] +
                        (camera->posAbs[i] - camera->prevPosAbs[i]) *
                            static_cast<double>(utils::timer.alpha);
            eyeAbs[i] += static_cast<double>(currentPos[i]) -
                         static_cast<double>(transformPos[i]);
        }
    } else {
        for (int i = 0; i < 3; i++) eyeAbs[i] = static_cast<double>(currentPos[i]);
    }

    char anchored = cameraWorldAnchorDisabled() ? 0 : 1;
    if (camera->frameIndex > 0) {
        glm_vec4_copy(camera->cameraUbo.worldAnchor, camera->cameraUbo.prevWorldAnchor);
        glm_vec4_copy(camera->cameraUbo.worldAnchorResidual,
                      camera->cameraUbo.prevWorldAnchorResidual);
    }
    vec3 renderPos;
    for (int i = 0; i < 3; i++) {
        camera->worldAnchorAbs[i] = anchored ? eyeAbs[i] : 0.0;
        float anchorF = static_cast<float>(camera->worldAnchorAbs[i]);
        renderPos[i] = static_cast<float>(eyeAbs[i] - camera->worldAnchorAbs[i]);
        camera->cameraUbo.worldAnchor[i] = anchorF;
        camera->cameraUbo.worldAnchorResidual[i] =
            static_cast<float>(camera->worldAnchorAbs[i] - static_cast<double>(anchorF));
    }
    camera->cameraUbo.worldAnchor[3] = 1.0f;
    camera->cameraUbo.worldAnchorResidual[3] = 0.0f;
    if (camera->frameIndex == 0) {
        glm_vec4_copy(camera->cameraUbo.worldAnchor, camera->cameraUbo.prevWorldAnchor);
        glm_vec4_copy(camera->cameraUbo.worldAnchorResidual,
                      camera->cameraUbo.prevWorldAnchorResidual);
    }
    camera->worldAnchorValid = 1;

    if (camera->frameIndex > 0) {
        glm_vec4_copy(camera->cameraUbo.renderLocation, camera->cameraUbo.prevRenderLocation);
    }

    glm_vec3_copy(currentPos, camera->cameraUbo.renderLocation);
    camera->cameraUbo.renderLocation[3] = 1.0f;

    glm_vec3_copy(currentDir, camera->cameraUbo.renderDirection);
    camera->cameraUbo.renderDirection[3] = 0.0f;

    mat4 viewRender;
    glm_look(renderPos, currentDir, Y_UP, viewRender);
    glm_look(currentPos, currentDir, Y_UP, camera->cameraUbo.view);

    // Build the stable projection.
    mat4 projectionNoJitter;
    glm_perspective(camera->yfov,
                    camera->aspectRatio,
                    camera->zfar,   // <--- Passed as "near" (Reverse-Z)
                    camera->znear,  // <--- Passed as "far"  (Reverse-Z)
                    projectionNoJitter);

    // Stable VP (used for velocity calculation and frustum planes)
    mat4 vpNoJitter;
    glm_mat4_mul(projectionNoJitter, camera->cameraUbo.view, vpNoJitter);
    mat4 vpNoJitterRender;
    glm_mat4_mul(projectionNoJitter, viewRender, vpNoJitterRender);
    glm_mat4_copy(vpNoJitterRender,
                  camera->cameraUbo.viewProjectionNoJitterRender);
    glm_mat4_inv(viewRender, camera->cameraUbo.invViewRender);
    glm_mat4_copy(vpNoJitter, camera->cameraUbo.viewProjectionNoJitter);
    glm_mat4_inv(vpNoJitter, camera->cameraUbo.invViewProjectionNoJitter);

    camera->frameIndex++;
    camera->cameraUbo.frameIndex = camera->frameIndex;
    camera->cameraUbo.exposure   = camera->exposure;
    if (camera->frameIndex <= 1) {
        glm_vec4_copy(camera->cameraUbo.renderLocation, camera->cameraUbo.prevRenderLocation);
    }

    /* Apply sub-pixel jitter when upscaler is enabled. */
    mat4 projectionJittered;
    glm_mat4_copy(projectionNoJitter, projectionJittered);

    float prevJitterX             = camera->cameraUbo.jitterX;
    float prevJitterY             = camera->cameraUbo.jitterY;
    camera->cameraUbo.jitterX     = 0.0f;
    camera->cameraUbo.jitterY     = 0.0f;
    camera->cameraUbo.prevJitterX = prevJitterX;
    camera->cameraUbo.prevJitterY = prevJitterY;

    if (window.renderWidth > 0 && window.renderHeight > 0) {
        float jitterX  = 0.0f;
        float jitterY  = 0.0f;
        char useJitter = 0;

        if ((rendererIsUpscalerEnabled() || rendererIsTAAEnabled()) && window.width > 0) {
            int32_t phaseCount =
                rendererGetJitterPhaseCount(static_cast<uint32_t>(window.renderWidth), static_cast<uint32_t>(window.width));
            if (phaseCount > 0) {
                rendererGetJitterOffset(&jitterX,
                                        &jitterY,
                                        static_cast<int32_t>(((camera->frameIndex - 1) % static_cast<u32>(phaseCount))),
                                        phaseCount);
                useJitter = 1;
            }
        }

        if (useJitter) {
            /* Convert from pixel offset to NDC (±1 range).
             *
             * cglm's RH_ZO perspective matrix has projection[2][3] = -1,
             * so clip.xy += projection[2][0..1] * v.z.  Because v.z is
             * negative (RH, camera looks down -Z), modifying projection[2][k]
             * by delta shifts ndc[k] by -delta.
             *
             * X: SUBTRACT jxNdc so ndc.x shifts by +jxNdc → image RIGHT.
             * Y: ADD jyNdc so ndc.y shifts by -jyNdc.  With the flipped
             *    viewport (negative height) ndc.y-down = screen-down, so
             *    the image moves DOWN by jitterY pixels, matching FSR's
             *    convention.                                               */
            float jxNdc = jitterX * 2.0f / static_cast<float>(window.renderWidth);
            float jyNdc = jitterY * 2.0f / static_cast<float>(window.renderHeight);
            projectionJittered[2][0] -= jxNdc;
            projectionJittered[2][1] += jyNdc;
            /* Store jitter as the UV unjitter offset.  Shaders recover
             * the unjittered position via:
             *   unjitteredUv = uv + vec2(jitterX, jitterY)
             *
             * X: Δ(uv.x) = +jxNdc/2       → unjitter = −jxNdc/2
             * Y: Δ(uv.y) = +jyNdc/2        → unjitter = −jyNdc/2
             *    (flipped viewport: uv.y = (1−ndc.y)/2, Δ(ndc.y) = −jyNdc
             *     → Δ(uv.y) = +jyNdc/2)                                   */
            camera->cameraUbo.jitterX = -jxNdc * 0.5f;
            camera->cameraUbo.jitterY = -jyNdc * 0.5f;
        }
    }

    glm_mat4_copy(projectionJittered, camera->cameraUbo.projection);

    glm_mat4_mul(camera->cameraUbo.projection,
                 camera->cameraUbo.view,
                 camera->cameraUbo.viewProjection);
    glm_mat4_mul(camera->cameraUbo.projection,
                 viewRender,
                 camera->cameraUbo.viewProjectionRender);
    glm_mat4_inv(camera->cameraUbo.viewProjection, camera->cameraUbo.invViewProjection);
    glm_mat4_inv(camera->cameraUbo.view, camera->cameraUbo.invView);
    glm_mat4_inv(camera->cameraUbo.projection, camera->cameraUbo.invProjection);

    /* Build the camera reflected across Y=0 for planar-reflection motion
     * vectors. Keep its previous VP alongside the main camera's previous VP. */
    vec3 reflectionPos;
    glm_vec3_copy(currentPos, reflectionPos);
    reflectionPos[1] = -reflectionPos[1];
    vec3 reflectionDir;
    glm_vec3_copy(currentDir, reflectionDir);
    reflectionDir[1] = -reflectionDir[1];
    vec3 reflectionUp;
    glm_vec3_copy(Y_UP, reflectionUp);
    reflectionUp[1] = -reflectionUp[1];
    mat4 reflectionView;
    glm_look(reflectionPos, reflectionDir, reflectionUp, reflectionView);
    mat4 reflectionVpNoJitter;
    glm_mat4_mul(projectionNoJitter, reflectionView, reflectionVpNoJitter);

    if (camera->frameIndex > 1) {
        glm_mat4_copy(camera->prevViewProjection, camera->cameraUbo.prevViewProjection);
        glm_mat4_copy(camera->prevViewProjectionNoJitter,
                      camera->cameraUbo.prevViewProjectionNoJitter);
        glm_mat4_copy(camera->reflectionViewProjectionNoJitter,
                      camera->prevReflectionViewProjectionNoJitter);
    } else {
        glm_mat4_copy(camera->cameraUbo.viewProjection, camera->cameraUbo.prevViewProjection);
        glm_mat4_copy(vpNoJitter, camera->cameraUbo.prevViewProjectionNoJitter);
        glm_mat4_copy(reflectionVpNoJitter,
                      camera->prevReflectionViewProjectionNoJitter);
    }
    glm_mat4_copy(reflectionVpNoJitter, camera->reflectionViewProjectionNoJitter);

    // Frustum planes from the stable VP.
    // Custom extraction for Vulkan ZO depth (glm_frustum_planes uses OpenGL NO formulas).
    // ZO clip volume: -w <= x <= w, -w <= y <= w, 0 <= z <= w
    //   left/right/bottom/top: same as OpenGL (w±x, w±y)
    //   near: z >= 0  → row2           (NOT row3+row2 which assumes z >= -w)
    //   far:  w-z >= 0 → row3 - row2   (same as OpenGL)
    {
        mat4 t;
        glm_mat4_transpose_to(vpNoJitter, t);
        vec4* fp = camera->cameraUbo.frustumPlanes;
        glm_vec4_add(t[3], t[0], fp[0]); /* left   */
        glm_vec4_sub(t[3], t[0], fp[1]); /* right  */
        glm_vec4_add(t[3], t[1], fp[2]); /* bottom */
        glm_vec4_sub(t[3], t[1], fp[3]); /* top    */
        glm_vec4_copy(t[2], fp[4]);      /* near   — ZO: z >= 0 */
        glm_vec4_sub(t[3], t[2], fp[5]); /* far    — ZO: w - z >= 0 */
        glm_plane_normalize(fp[0]);
        glm_plane_normalize(fp[1]);
        glm_plane_normalize(fp[2]);
        glm_plane_normalize(fp[3]);
        glm_plane_normalize(fp[4]);
        glm_plane_normalize(fp[5]);
    }

    glm_mat4_copy(camera->cameraUbo.viewProjection, camera->prevViewProjection);
    glm_mat4_copy(vpNoJitter, camera->prevViewProjectionNoJitter);
    if (camera->frameIndex <= 1) {
        glm_mat4_copy(vpNoJitterRender,
                      camera->cameraUbo.prevViewProjectionNoJitterRender);
    }
}

void cameraSetPositionAbs(Camera* camera, const double* posAbs) {
    if (!camera || !posAbs) return;

    char fresh = camera->posAbsValid &&
                 utils::timer.tickCounter <= camera->posAbsTick + 1;
    if (fresh) {
        for (int i = 0; i < 3; i++) camera->prevPosAbs[i] = camera->posAbs[i];
    } else {
        for (int i = 0; i < 3; i++) camera->prevPosAbs[i] = posAbs[i];
        camera->posAbsValid = 1;
    }
    for (int i = 0; i < 3; i++) camera->posAbs[i] = posAbs[i];
    camera->posAbsTick = utils::timer.tickCounter;
}

char cameraGetWorldAnchor(double* out) {
    Camera* camera = getComponent(scene, Camera, cameraEntity);
    if (!camera || !camera->worldAnchorValid) {
        if (out) out[0] = out[1] = out[2] = 0.0;
        return 0;
    }
    if (out) {
        for (int i = 0; i < 3; i++) out[i] = camera->worldAnchorAbs[i];
    }
    return 1;
}

Entity* cameraGetEntity(void) {
    return cameraEntityObj;
}

bool cameraIsCurrent(void) {
    Entity* entity = cameraGetEntity();
    if (!entity) return false;
    Camera* camera = getComponent(entity->scene, Camera, entity->id);
    Transform* transform = getComponent(entity->scene, Transform, entity->id);
    if (!camera || !transform) return false;
    // The dolly test intentionally offsets the UBO from the transform.
    if (getenv("ENGINE_TAA_GHOST_DOLLY")) return true;
    vec3 direction;
    transformGetDirection(entity->scene, entity->id, direction);
    float posError = 0.0f, dirError = 0.0f;
    for (u32 c = 0; c < 3; c++) {
        const float pd = transform->pos[c] - camera->cameraUbo.renderLocation[c];
        const float dd = direction[c] - camera->cameraUbo.renderDirection[c];
        posError += pd * pd;
        dirError += dd * dd;
    }
    // The UBO is rebuilt in CameraSystem::postUpdate, after game systems have
    // run, so it can be one frame behind the transform during normal mouse-look
    // or orbit motion.  Only reject it when it disagrees grossly with the
    // current view (uninitialized UBO at load, teleport): the props cull sweep
    // margins (PROPS_CULL_MOVE 8 m, PROPS_CULL_ROT 5 deg) cover ordinary
    // frame-to-frame motion, and rejecting it there would force a full re-cull
    // every frame while turning.  Direction chord^2 of 20 deg is ~0.117.
    const float posLimit = 8.0f * 8.0f;
    const float dirLimit = 0.12f;
    return posError < posLimit && dirError < dirLimit;
}
}  // namespace engine

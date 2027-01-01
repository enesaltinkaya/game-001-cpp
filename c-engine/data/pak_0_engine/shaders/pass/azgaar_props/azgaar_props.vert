#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar props vertex shader (workstream B) ─────────────────────────────
// Instanced vegetation / landmarks.  Binding 0 = merged species mesh
// (SceneVertex: position/normal/uv), binding 1 = per-instance transform
// (PropInstance: pos/yaw/pitch/scale/color/phase/species).  The per-species push
// constants carry the local AABB (sway weight normalisation) and the sway
// factor, so the wind animation is identical for procedural placeholders and
// later hand-drawn .glb models (D11).

layout(location = 0) in vec3 inPosition;  // mesh local (metres, origin at base)
layout(location = 1) in vec3 inNormal;
layout(location = 8) in vec2 inUV;
layout(location = 9) in uint inTexId;     // texture-array index (NO_PROPS_TEX = none)
layout(location = 10) in vec3 inVertColor; // per-part colour (white = tintable)

layout(location = 2) in vec3 inPos;       // instance world position (ground)
layout(location = 3) in float inYaw;      // 0..2pi
layout(location = 4) in float inScale;    // target height (metres)
layout(location = 5) in vec3 inColor;     // per-instance tint
layout(location = 6) in float inPhase;    // 0..2pi wind de-sync
layout(location = 7) in uint inSpecies;
layout(location = 11) in float inPitch;  // local X rotation before yaw (bridges)
layout(location = 15) in float inRoll;   // roll at local z=-0.5
layout(location = 14) in float inTwist;  // roll change along local Z
layout(location = 16) in float inWidthScale; // bridge cross-section multiplier; 0 = 1

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"

// Must match PropPushConstants in VulkanAzgaarPropsPass.c (std430).
layout(push_constant) uniform PropPush {
    vec4  boundsMin;  // xyz = local AABB min (metres)
    vec4  boundsMax;  // xyz = local AABB max (metres)
    float swayFactor; // 0..1, how much this species sways
    float  lodRole;    // PROPS_LOD_ROLE_* (globalset.shader)
    float playerPush; // 0..1, reaction to the player brushing past (0 = trees)
    float mineralClarity; // crystal clarity (fragment mineral material)
    float mineralMetal;   // metalness factor
    float mineralRough;   // roughness factor
    uint  flags;          // PROPS_VARIANT_FLAG_* bits
    uint  impostorAlbedo; // impostor atlas texture ids (0xFFFFFFFF = no atlas)
    uint  impostorNormal;
    uint  impostorDepth;
    uint  impostorGrid;   // views per axis
    uint  impostorTile;   // tile size in pixels
    uint  impostorFlags;  // bit0 = bilinear frame blend
    uint  impostorParallaxSteps; // 0 = off
    uint  cascadeIndex;   // shadow card pass only (unused here)
    uint  impostorCutoffMilli;
    uint  impostorDitherMilli;
    float cullDistance;
    uint  detailNormalTex;
} pc;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outColor;
layout(location = 3) out vec2 outUV;
layout(location = 4) flat out uint outSpecies;
layout(location = 5) flat out uint outTexId;
layout(location = 6) out vec3 outVertColor;
layout(location = 7) flat out vec2 outLodRange;  // dithered LOD survival interval
layout(location = 8) flat out float outImpostorYaw; // impostor cards: instance yaw (0 on the mesh path)
layout(location = 9)  flat out vec3  outImpostorViewDir;
layout(location = 10) out vec2       outImpostorQ;
layout(location = 11) flat out vec2  outImpostorTile;
layout(location = 12) flat out vec2  outImpostorBlend;
layout(location = 13) flat out vec3  outImpostorTileDir;
layout(location = 14) flat out float outDistanceOpacity;
layout(location = 15) flat out float outWearSeed; // bridge wood: per-instance UV/aging offset

void main() {
    // Dithered distance LOD cross-fade: propsLodRange returns the noise
    // interval [lo, hi) this tier survives in; the fragment shaders discard
    // outside it.  The intervals partition [0,1) across near/far/far2, so the
    // switch dissolves over the fade band instead of popping.  A tier whose
    // interval is empty collapses to a point (visScale 0) and produces no
    // fragments.  The cull stage keeps the tiers alive across the fade band.
    float dist    = length(inPos.xz - sceneBuffer.cameras[0].position.xz);
    vec2 lodRange = propsLodRange(dist, pc.lodRole);
    float visScale = (lodRange.y > lodRange.x) ? 1.0 : 0.0;
    float distanceOpacity = propsDistanceOpacity(dist, pc.cullDistance);

    // Uniform scale (mesh local is already metre-scale; inScale ==
    // targetMeters / unitHeight, identical for placeholders and .glb models).
    float widthScale = inWidthScale > 0.0 ? inWidthScale : 1.0;
    vec3 local = inPosition * (inScale * visScale);
    local.x *= widthScale;
    local.y *= widthScale;

    // Pitch around local X, then yaw around Y.  Bridges use pitch to meet
    // banks at different heights; ordinary props keep pitch at zero.
    float roll = inRoll + inTwist * (inPosition.z + 0.5);
    float cr = cos(roll);
    float sr = sin(roll);
    mat3 rollRot = mat3(cr, sr, 0.0,
                        -sr, cr, 0.0,
                        0.0, 0.0, 1.0);
    local = rollRot * local;
    vec3 nrm = inNormal;
    nrm.x /= widthScale;
    nrm.y /= widthScale;
    nrm = rollRot * nrm;

    float cp = cos(inPitch);
    float sp = sin(inPitch);
    mat3 pitchRot = mat3(1.0, 0.0, 0.0,
                         0.0, cp, sp,
                         0.0, -sp, cp);
    local = pitchRot * local;
    nrm = pitchRot * nrm;

    // Yaw rotation around Y (trees/rocks face random headings).
    float cy = cos(inYaw);
    float sy = sin(inYaw);
    mat3 rot = mat3(cy, 0.0, -sy,
                    0.0, 1.0, 0.0,
                    sy, 0.0,  cy);
    local = rot * local;
    nrm = rot * nrm;

    // Wind sway: weight by the fraction of the mesh height (authored space,
    // so it is identical for unit-height placeholders and hand-drawn .glb
    // models), squared so the base stays anchored.  Direction + strength come
    // from the shared AzgaarPropsData wind vector; the per-instance phase
    // de-syncs the field.
    vec4 wind = sceneBuffer.props.wind; // xy dir, z speed, w strength
    float span = max(pc.boundsMax.y - pc.boundsMin.y, 1e-3);
    float hN   = clamp((inPosition.y - pc.boundsMin.y) / span, 0.0, 1.0);
    float swayW = hN * hN * pc.swayFactor;
    float t    = float(sceneBuffer.time) / 1000.0;
    float sway = sin(t * wind.z + inPhase) * wind.w * swayW;

    // Work in the camera's render-anchor space before adding the small local
    // and wind offsets. At large world coordinates, adding them to `inPos`
    // first rounds the sway to float32 world-space steps.
    vec3 relPos = worldToAnchor(inPos) + local;
    relPos.xz += wind.xy * sway; // world-space drift (independent of yaw)

    // Player reaction (v1, stateless): radial push away from the player's
    // ground position.  Amplitude = standing base + speed-scaled term, so the
    // grass parts around a standing player and swishes harder while running.
    // Weighted by swayW (height² x species sway factor) and the species
    // playerPush factor so the base stays anchored, static species (rocks,
    // buildings) do not react, and trees sway in wind but are not pushed by a
    // person brushing against them.  The falloff uses the 3D distance to the
    // player, so grass on a hill below the player does not react; the push
    // itself is horizontal (xz).
    vec4  player = sceneBuffer.props.playerPos;
    float pDist  = length(vec3(inPos) - player.xyz);
    float pFall  = 1.0 - smoothstep(0.0, PROPS_PLAYER_REACH, pDist);
    float pAmp   = (PROPS_PLAYER_BASE + PROPS_PLAYER_SPEED_SCALE * player.w) * pFall * swayW *
                   pc.playerPush;
    vec2  pDir   = (inPos.xz - player.xz) / max(pDist, 1e-3);
    relPos.xz += pDir * pAmp;

    gl_Position = sceneBuffer.cameras[0].viewProjectionRender * vec4(relPos, 1.0);

    outWorldPos = anchorToWorld(relPos);
    outNormal   = normalize(nrm);
    outColor    = inColor;
    outUV       = inUV;
    outSpecies  = inSpecies;
    outTexId    = inTexId;
    outVertColor = inVertColor;
    outLodRange = lodRange;
    outDistanceOpacity = distanceOpacity;
    // Bridge instances share one mesh; use the wind phase as a deterministic
    // per-instance seed so their weathered wood grain and bleaching differ.
    outWearSeed = inPhase / (2.0 * 3.14159265);
    outImpostorYaw = 0.0;
    // Impostor card interface (shared fragment shader): the mesh path never
    // takes the card branch, so these are inert.
    outImpostorViewDir   = vec3(0.0, 1.0, 0.0);
    outImpostorQ         = vec2(0.0);
    outImpostorTile      = vec2(0.0);
    outImpostorBlend     = vec2(0.0);
    outImpostorTileDir   = vec3(0.0, 1.0, 0.0);
}
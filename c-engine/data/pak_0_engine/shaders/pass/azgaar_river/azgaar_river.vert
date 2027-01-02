#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar river and ice vertex shader ─────────────────────────────────
// Unlike the water grid, the river ribbon is authored directly in world
// space, so there is no camera-following recentering.  Per-vertex attributes
// (SceneVertex layout):
//   loc0 position  = lifted world position (terrain height + 3 cm)
//   loc1 normal    = x = carved channel width (m), y = centerline bank noise,
//                    z = analytic centre carve depth (m)
//   loc2 tangent   = xz flow direction, y = target centre water depth (m),
//                    w signed across-channel distance (m)
//   loc3 uv        = x arc length (for scrolling ripples), y flow factor
//                      (0..1, discharge-normalised)
//   loc4 joints    = material: 0 regular water, 1 frozen river, 2 ice polygon

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inTangent;
layout(location = 3) in vec2 inUV;
layout(location = 4) in uint inMaterial;

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outFlowDir;
layout(location = 3) out float outArcLen;
layout(location = 4) out float outFlowFactor;
layout(location = 5) out float outCrossCoord;
layout(location = 6) out float outTargetDepth;
layout(location = 7) out float outCarveW;
layout(location = 8) out float outBankNoise;
layout(location = 9) out float outCarveDepth;
layout(location = 10) flat out uint outMaterial;

void main() {
    // Match the terrain's anchored clip-space path to avoid losing precision
    // when river vertices are far from the world origin.
    vec3 relPos = worldToAnchor(inPosition);
    gl_Position = sceneBuffer.cameras[0].viewProjectionRender * vec4(relPos, 1.0);
    outWorldPos = anchorToWorld(relPos);
    // The ribbon is a flat water plane; the fragment shader perturbs the
    // shading normal with the ripple field.
    outNormal   = vec3(0.0, 1.0, 0.0);

    vec2 fd    = inTangent.xz;
    float fdLen = length(fd);
    outFlowDir = fdLen > 1e-6 ? vec3(fd.x / fdLen, 0.0, fd.y / fdLen) : vec3(1.0, 0.0, 0.0);
    outArcLen      = inUV.x;
    outFlowFactor  = inUV.y;
    outCrossCoord  = inTangent.w;
    outTargetDepth = inTangent.y;
    outCarveW      = inNormal.x;
    outBankNoise   = inNormal.y;
    outCarveDepth  = inNormal.z;
    outMaterial    = inMaterial;
}

#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_ARB_shading_language_include : enable

// Grass blade vertex shader (scene / G-buffer pass).

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec4 outTint;
layout(location = 3) out vec4 outMisc;
layout(location = 4) out vec3 outClumpNormal;
layout(location = 5) out float outSway;
layout(location = 6) out vec3 outRelPos;

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#define GRASS_VERTEX_HELPERS
#include "../../includes/grass.shader"

void main() {
    GrassVertexRef v = grassResolveVertex();
    if (!v.valid) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        outWorldPos = vec3(0.0);
        outNormal = vec3(0.0, 1.0, 0.0);
        outTint = vec4(0.0);
        outMisc = vec4(0.0);
        outClumpNormal = vec3(0.0, 1.0, 0.0);
        outSway = 0.0;
        outRelPos = vec3(0.0);
        return;
    }

    GrassBlade b = grassBlade(v.tuft,
                              v.bladeIndex,
                              v.segments,
                              v.coarseSegments,
                              v.lodBlend,
                              v.vertexInBlade,
                              v.widthScale,
                              v.lodDist,
                              grassWindTime(),
                              v.tuft.push.xy);
    vec3 relPos   = grassDepthBias(worldToAnchor(v.tuft.base.xyz) + b.offset);
    vec3 worldPos = anchorToWorld(relPos);

    outWorldPos    = worldPos;
    outNormal      = b.normal;
    outTint        = vec4(v.tuft.color.rgb, 0.85 + 0.30 * b.tint);
    outMisc        = vec4(b.t, v.tuft.color.w, float(gl_DrawID), v.lodDist);
    outClumpNormal = normalize(v.tuft.clump.xyz);
    outSway        = grassWindSway(v.tuft.base, v.bladeIndex, grassWindTime());
    outRelPos      = relPos;

    gl_Position = sceneBuffer.cameras[0].viewProjectionRender * vec4(relPos, 1.0);
}

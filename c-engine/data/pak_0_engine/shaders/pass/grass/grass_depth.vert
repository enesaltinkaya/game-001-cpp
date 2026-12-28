#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_ARB_shading_language_include : enable

// Grass blade vertex shader (depth / velocity pre-pass).  The blade is
// evaluated twice - current and previous frame's wind phase - so the animated
// grass writes a correct motion vector for TAA / FSR.

layout(location = 0) out vec4 outClipCurrent;
layout(location = 1) out vec3 outViewNormal;
layout(location = 2) out vec4 outClipPrev;

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#define GRASS_VERTEX_HELPERS
#include "../../includes/grass.shader"

void main() {
    GrassVertexRef v = grassResolveVertex();
    if (!v.valid) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        outClipCurrent = vec4(0.0);
        outClipPrev = vec4(0.0);
        outViewNormal = vec3(0.0, 0.0, 1.0);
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
    vec3 relPos = grassDepthBias(worldToAnchor(v.tuft.base.xyz) + b.offset);

    gl_Position    = sceneBuffer.cameras[0].viewProjectionRender * vec4(relPos, 1.0);
    outClipCurrent = sceneBuffer.cameras[0].viewProjectionNoJitterRender * vec4(relPos, 1.0);

    GrassBlade pb = grassBlade(v.tuft,
                               v.bladeIndex,
                               v.segments,
                               v.coarseSegments,
                               v.lodBlend,
                               v.vertexInBlade,
                               v.widthScale,
                               v.lodDist,
                               grassWindPrevTime(),
                               v.tuft.push.zw);
    vec3 prevRelPos = grassDepthBias(prevWorldToAnchor(v.tuft.base.xyz) + pb.offset);
    outClipPrev = sceneBuffer.cameras[0].prevViewProjectionNoJitterRender * vec4(prevRelPos, 1.0);

    outViewNormal = normalize((sceneBuffer.cameras[0].view * vec4(b.normal, 0.0)).xyz);
}

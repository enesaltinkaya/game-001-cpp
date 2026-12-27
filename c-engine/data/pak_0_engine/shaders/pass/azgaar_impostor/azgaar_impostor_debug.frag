#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar impostor debug view fragment shader (Phase 1 atlas dump) ────────
// Samples one uploaded channel atlas at LOD 0 and writes it unmodified into
// an RGBA8 debug image (sRGB attachment for the albedo atlas, UNORM for the
// normal / depth+roughness atlases).  Used to compare the BC and RGBA8
// (debug) paths pixel for pixel.

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform DebugPush {
    uint textureIndex;  // sampled-pool index (textures[id])
    uint channel;       // 0 = albedo RGBA, 1 = normal RG, 2 = depth+rough RG
    uint pad0;
    uint pad1;
} pc;

#include "../../includes/globalset.shader"

void main() {
    vec4 c = textureLod(sampler2D(textures[nonuniformEXT(pc.textureIndex)],
                                  samplers[SAMPLER_CLAMP_LINEAR_MIPMAP]),
                        inUV,
                        0.0);
    if (pc.channel == 0u) {
        outColor = c;
    } else if (pc.channel == 1u) {
        outColor = vec4(c.r, c.g, 0.5, 1.0);
    } else {
        outColor = vec4(c.r, c.g, 0.0, 1.0);
    }
}

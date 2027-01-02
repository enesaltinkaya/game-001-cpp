#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar impostor bake fragment shader (plans/proctree-impostors.md Phase 0) ──
// Writes the surface channels of one baked impostor atlas tile instead of a
// lit colour (the draw-time relight happens later):
//   attachment 0  albedo RGB + coverage A   (RGBA8_SRGB)
//   attachment 1  object-space normal XY    (RGBA8_UNORM, OctEncode(N) * 0.5 + 0.5)
//   attachment 2  linear depth + roughness  (RGBA8_UNORM, R = depth, G = roughness)

layout(location = 0) in vec3 inNormal;
layout(location = 1) in vec2 inUV;
layout(location = 2) flat in uint inTexId;
layout(location = 3) in vec3 inVertColor;
layout(location = 4) in float inDepth;

layout(push_constant) uniform BakePush {
    mat4  viewProjection;
    vec4  center;
    vec4  viewFwdRadius;
    float roughness;
    uint flags;
    float pad1;
    float pad2;
} pc;

layout(location = 0) out vec4 outAlbedoCoverage;  // albedo rgb, coverage a
layout(location = 1) out vec4 outNormalXY;        // normal xy encoded (ba unused)
layout(location = 2) out vec4 outDepthRoughness;  // depth r, roughness g (ba unused)

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"

void main() {
    vec3 albedo;
    if (inTexId != 0xFFFFFFFFu) {
        vec4 tex = texture(sampler2D(textures[nonuniformEXT(inTexId)],
                                     samplers[SAMPLER_LINEAR]), inUV);
        // Alpha cutout for leaf cards: the same hard 0.5 test azgaar_props.frag
        // uses, so the baked silhouette matches the mesh tier.
        if (tex.a < 0.5) discard;
        // Identity tint at bake time: per-instance biome tint is applied at
        // draw time, so the atlas stores the untinted base colour.
        albedo = tex.rgb;
    } else {
        // Procedural (untextured) parts carry their colour in the vertex.
        albedo = inVertColor;
    }

    // Foliage leaf cards are thin, two-sided surfaces whose authored normals
    // point at the sky (ProcThreeTreeCard growCards).  Flipping them on the
    // back face (which the mesh tier does for solid props) turns half a
    // crown's normals downward and leaves the baked normal mosaic
    // camera-facing, so the card would relight like a flat billboard and go
    // dark when the camera faces away from the sun.  Keep the authored leaf
    // normal on both sides; solids (bark / trunk: non-tintable vertex colour)
    // keep the outward flip.
    const float tintable =
        step(0.99, min(inVertColor.r, min(inVertColor.g, inVertColor.b)));
    if ((pc.flags & 32u) != 0u && tintable > 0.5) {
        // Keep bark unchanged, but replace green foliage with a blue-white
        // snow albedo while retaining a little authored texture variation.
        float lum = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
        vec3 snow = vec3(0.88, 0.93, 1.0) * (0.80 + 0.20 * lum);
        albedo = mix(albedo, snow, 0.90);
    }
    vec3 N = normalize(inNormal);
    if (tintable < 0.5 && !gl_FrontFacing) N = -N;

    // Octahedral encoding keeps the full sphere (including the sign of Z) in
    // two channels; the card fragment rebuilds the unit vector with OctDecode.
    vec2 enc = clamp(OctEncode(N) * 0.5 + 0.5, vec2(0.0), vec2(1.0));

    outAlbedoCoverage = vec4(albedo, 1.0);
    outNormalXY       = vec4(enc, 0.0, 0.0);
    outDepthRoughness = vec4(inDepth, pc.roughness, 0.0, 0.0);
}

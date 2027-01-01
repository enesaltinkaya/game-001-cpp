#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar props impostor card shadow fragment shader ───────────────────────
// Depth-only CSM caster for the impostor card tier: dissolves with the same
// dithered LOD interval as the colour card ([0, t3)) and discards fragments
// whose baked coverage is below the cutout threshold.  Coverage is the same
// bilinear frame blend the colour card uses (nearest tile for the nearest-view
// preset), so the cast shadow follows the visible silhouette.

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"

// Must match PropPushConstants in VulkanAzgaarPropsPass.cpp (std430) and the
// block declared in azgaar_props.frag / impostor_card.shader.
layout(push_constant) uniform PropPush {
    vec4  boundsMin;
    vec4  boundsMax;
    float swayFactor;
    float lodRole;
    float playerPush;
    float mineralClarity;
    float mineralMetal;
    float mineralRough;
    uint  flags;
    uint  impostorAlbedo;
    uint  impostorNormal;
    uint  impostorDepth;
    uint  impostorGrid;
    uint  impostorTile;
    uint  impostorFlags;
    uint  impostorParallaxSteps;
    uint  cascadeIndex;
    uint  impostorCutoffMilli;
    uint  impostorDitherMilli;
    float cullDistance;
    uint  detailNormalTex;
} pc;

layout(location = 7) flat in vec2 inLodRange;
layout(location = 9) flat in vec3 inImpostorViewDir;
layout(location = 10) in vec2 inImpostorQ;
layout(location = 11) flat in vec2 inImpostorTile;
layout(location = 12) flat in vec2 inImpostorBlend;
layout(location = 13) flat in float inDistanceOpacity;

vec2 impostorShadowTileUV(vec2 tileCoord, vec2 frac) {
    float tile    = float(pc.impostorTile);
    float pad     = (pc.impostorTile >= 8u) ? 2.0 : 0.0;
    float content = tile - 2.0 * pad;
    vec2  uvLocal = (vec2(pad) + frac * content) / tile;
    return (tileCoord + uvLocal) / float(pc.impostorGrid);
}

// Project the card-plane point onto one tile's captured view basis.
vec2 impostorShadowFrac(vec2 tileCoord, vec3 pointCam) {
    float grid  = float(pc.impostorGrid);
    float az    = tileCoord.x * 2.0 * PI / grid;
    float elDeg = grid > 1.5 ? (-10.0 + tileCoord.y * (80.0 / (grid - 1.0))) : 30.0;
    float el    = radians(elDeg);
    float ce    = cos(el);
    vec3 d      = vec3(ce * sin(az), sin(el), ce * cos(az));
    vec3 r      = normalize(cross(vec3(0.0, 1.0, 0.0), d));
    vec3 u      = cross(d, r);
    return vec2(0.5 + 0.5 * dot(pointCam, r), 0.5 - 0.5 * dot(pointCam, u));
}

float impostorShadowCoverage(vec2 tileCoord, vec3 pointCam) {
    vec2 frac = clamp(impostorShadowFrac(tileCoord, pointCam), vec2(0.0), vec2(1.0));
    vec2 uv   = impostorShadowTileUV(tileCoord, frac);
    return textureLod(sampler2D(textures[nonuniformEXT(pc.impostorAlbedo)],
                                samplers[SAMPLER_LINEAR]),
                      uv, 0.0).a;
}

void main() {
    // Dithered LOD cross-fade: complementary to the mesh tier, so exactly one
    // caster survives each shadow texel.
    if (lodDitherDiscard(gl_FragCoord.xy, inLodRange)) discard;
    if (interleavedGradientNoise(gl_FragCoord.xy, 0u) >= inDistanceOpacity) discard;

    vec3 camDir = inImpostorViewDir;
    vec3 camRight = abs(camDir.y) > 0.99999
                        ? vec3(1.0, 0.0, 0.0)
                        : normalize(cross(vec3(0.0, 1.0, 0.0), camDir));
    vec3 camUp    = cross(camDir, camRight);
    vec3 pointCam = camRight * inImpostorQ.x + camUp * inImpostorQ.y;

    float cov;
    if ((pc.impostorFlags & 1u) != 0u) {
        float grid   = float(pc.impostorGrid);
        vec2  bc     = inImpostorBlend;
        float c0     = floor(bc.x);
        float fx     = bc.x - c0;
        float c0m    = mod(c0, grid);
        float c1m    = mod(c0m + 1.0, grid);
        float r0     = clamp(floor(bc.y), 0.0, grid - 1.0);
        float fy     = clamp(bc.y - r0, 0.0, 1.0);
        float r1     = min(r0 + 1.0, grid - 1.0);
        if (r1 == r0) fy = 0.0;
        float w[4]   = {(1.0 - fx) * (1.0 - fy), fx * (1.0 - fy),
                        (1.0 - fx) * fy, fx * fy};
        vec2  tc[4]  = {vec2(c0m, r0), vec2(c1m, r0), vec2(c0m, r1), vec2(c1m, r1)};
        cov = 0.0;
        for (int i = 0; i < 4; i++) {
            if (w[i] <= 0.0001) continue;
            cov += w[i] * impostorShadowCoverage(tc[i], pointCam);
        }
    } else {
        cov = impostorShadowCoverage(inImpostorTile, pointCam);
    }
    if (cov < float(pc.impostorCutoffMilli) / 1000.0) discard;
}

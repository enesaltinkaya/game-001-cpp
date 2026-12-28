#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar props impostor card depth/velocity pre-pass fragment shader ────
// Writes pixel motion vectors for card pixels (TAA / FSR / DittoSR).  The
// coverage cutout mirrors the impostor branch of azgaar_props.frag exactly
// (same jitter compensation, parallax probe, 4-tile blend and Bayer
// cutoff/dither), so velocity is written only where the colour card draws and
// background pixels under transparent card texels keep their own velocity.
//
// The pipeline masks the view-normal attachment off and does not write depth:
// cards keep the background depth/view-normal for contact shadow / HiZ / AO,
// as before, while their motion vector is their own.

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#include "../../includes/impostor_atlas.shader"

layout(location = 0) in vec4 inClipCurrent;
layout(location = 1) in vec4 inClipPrev;
layout(location = 2) in vec2 inUV;
layout(location = 3) flat in vec2 inLodRange;
layout(location = 4) flat in vec3 inImpostorViewDir;
layout(location = 5) in vec2 inImpostorQ;
layout(location = 6) flat in vec2 inImpostorTile;
layout(location = 7) flat in vec2 inImpostorBlend;
layout(location = 8) flat in vec3 inImpostorTileDir;
layout(location = 9) flat in float inDistanceOpacity;

layout(location = 0) out vec2 outVelocity;
layout(location = 1) out vec2 outViewNormalXY; // masked off by the pipeline

void main() {
    if (lodDitherDiscard(gl_FragCoord.xy, inLodRange)) discard;
    // Partial cards are alpha-blended over the terrain in the colour pass and
    // must not write depth in the prepass.  Fully opaque cards still do.
    if (inDistanceOpacity < 1.0) discard;

    // Must match azgaar_props.frag impostor branch (coverage only).
    vec2 gradX    = dFdx(inUV);
    vec2 gradY    = dFdy(inUV);
    vec2 jitterPx = -vec2(sceneBuffer.cameras[0].jitterX, sceneBuffer.cameras[0].jitterY)
                    * sceneBuffer.cameras[0].viewport;
    vec2 uvShift  = gradX * jitterPx.x + gradY * jitterPx.y;

    vec3 camDir   = inImpostorViewDir;
    vec3 camRight = abs(camDir.y) > 0.99999
                        ? vec3(1.0, 0.0, 0.0)
                        : normalize(cross(vec3(0.0, 1.0, 0.0), camDir));
    vec3 camUp    = cross(camDir, camRight);
    vec3 pointCam = camRight * inImpostorQ.x + camUp * inImpostorQ.y;

    float tShift    = 0.0;
    float zFinal    = 0.0;
    bool  haveDepth = false;
    vec3  q3        = vec3(0.0);
    float denom     = 1.0;
    uint  steps     = min(pc.impostorParallaxSteps, 6u);
    if (steps > 0u) {
        vec3  tileDir = inImpostorTileDir;
        vec3  bRight  = normalize(cross(vec3(0.0, 1.0, 0.0), tileDir));
        vec3  bUp     = cross(tileDir, bRight);
        vec3  v       = vec3(dot(camDir, bRight), dot(camDir, bUp),
                             dot(camDir, tileDir));
        denom         = max(0.35, v.z);
        q3            = vec3(dot(pointCam, bRight), dot(pointCam, bUp),
                             dot(pointCam, tileDir));
        vec2  probe   = q3.xy;
        for (uint s = 0u; s < steps; s++) {
            vec2 pf = clamp(vec2(0.5 + 0.5 * probe.x, 0.5 - 0.5 * probe.y),
                            vec2(0.0), vec2(1.0));
            vec2 uv = impostorTileUV(inImpostorTile, pf) + uvShift;
            float cov = textureGrad(
                sampler2D(textures[nonuniformEXT(pc.impostorAlbedo)], samplers[SAMPLER_LINEAR]),
                uv, gradX, gradY).a;
            if (cov <= 0.05) break;
            float dep = textureGrad(
                sampler2D(textures[nonuniformEXT(pc.impostorDepth)], samplers[SAMPLER_LINEAR]),
                uv, gradX, gradY).r;
            float zE = 1.0 - 2.0 * dep;
            zFinal    = zE;
            haveDepth = true;
            float t   = (zE - q3.z) / denom;
            vec2 next = q3.xy + v.xy * t;
            if (s > 0u) {
                if (length(next - probe) * 0.5 * float(pc.impostorTile) < 0.5) {
                    probe = next;
                    break;
                }
                next = mix(probe, next, 0.65);
            }
            probe = next;
        }
    }
    if (haveDepth) tShift = clamp((zFinal - q3.z) / denom, -1.0, 1.0);

    vec3 hit = pointCam + camDir * tShift;
    float cov = 0.0;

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
        float w[4]  = {(1.0 - fx) * (1.0 - fy), fx * (1.0 - fy),
                       (1.0 - fx) * fy, fx * fy};
        vec2  tc[4] = {vec2(c0m, r0), vec2(c1m, r0), vec2(c0m, r1), vec2(c1m, r1)};
        for (int i = 0; i < 4; i++) {
            if (w[i] <= 0.0001) continue;
            vec2 frac = clamp(impostorTileFrac(tc[i], hit), vec2(0.0), vec2(1.0));
            vec2 uv   = impostorTileUV(tc[i], frac) + uvShift;
            vec4 a = textureGrad(
                sampler2D(textures[nonuniformEXT(pc.impostorAlbedo)], samplers[SAMPLER_LINEAR]),
                uv, gradX, gradY);
            if (a.a <= 0.0) continue;
            cov += w[i] * a.a;
        }
    } else {
        vec2 frac = clamp(impostorTileFrac(inImpostorTile, hit), vec2(0.0), vec2(1.0));
        vec2 uv   = impostorTileUV(inImpostorTile, frac) + uvShift;
        vec4 a = textureGrad(
            sampler2D(textures[nonuniformEXT(pc.impostorAlbedo)], samplers[SAMPLER_LINEAR]),
            uv, gradX, gradY);
        if (a.a > 0.0) cov = a.a;
    }
    if (cov <= 0.0) discard;

    vec2  px   = floor(gl_FragCoord.xy);
    float rank = 4.0 * impostorBayer2(px) + impostorBayer2(floor(px * 0.5));
    float cutoff = float(pc.impostorCutoffMilli) / 1000.0;
    float dither = float(pc.impostorDitherMilli) / 1000.0;
    float threshold = clamp(cutoff + dither * ((rank + 0.5) / 16.0 - 0.5),
                            0.005, 0.995);
    if (cov < threshold) discard;

    vec2 ndcCurrent  = inClipCurrent.xy / inClipCurrent.w;
    vec2 ndcPrev     = inClipPrev.xy    / inClipPrev.w;
    vec2 pixelVelocity = (ndcCurrent - ndcPrev) * (sceneBuffer.cameras[0].viewport * 0.5);
    pixelVelocity.y    = -pixelVelocity.y;
    outVelocity = clamp(pixelVelocity, vec2(-32767.0), vec2(32767.0));
    // Attachment 2 has colorWriteMask 0 on this pipeline; the background
    // view-normal stays untouched.
    outViewNormalXY = vec2(0.0);
}

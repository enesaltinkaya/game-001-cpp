#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar river ribbon fragment shader ─────────────────────────────────
// Physically-based river surface model:
//   • flow-advected multi-octave ripple field (normal perturbation, with
//     screen-space derivative fading so distant octaves do not shimmer)
//   • Schlick Fresnel sky reflection
//   • Fresnel-weighted Blinn-Phong sun glint
//   • depth-resolved Beer-Lambert absorption + turbidity (water body colour
//     and opacity from the scene depth buffer)
//   • channel flow foam (the shoreline is a soft depth fade, not foam)
//
// The ribbon is a flat water plane in the carved channel.  The scene depth
// buffer gives the real water depth (bed height) and the shoreline; the
// water is hard-culled where the terrain is at or above the water surface,
// so no translucent film is painted over dry banks.

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inFlowDir;
layout(location = 3) in float inArcLen;
layout(location = 4) in float inFlowFactor;
layout(location = 5) in float inCrossCoord;

layout(location = 0) out vec4 outColor;  // sceneColor (HDR, R16G16B16A16)

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#include "../../includes/sky.shader"
#include "../../includes/forwardplus.shader"

// ── Push constants (must match RiverPushConstants in VulkanAzgaarRiverPass.cpp) ─
layout(push_constant) uniform RiverPushConstants {
    uint  depthIndex;
    uint  width;
    uint  height;
    float nearZ;
    float farZ;
    float projM00;
    float projM11;
    float projM20;  // jittered-VP x translation term (TAA), 0 when jitter off
    float projM21;  // jittered-VP y translation term (TAA)
} pc;

// ── Scene depth sampling ───────────────────────────────────────────────
// The pass is a pure color pass (no depth attachment), so the scene depth
// buffer is sampled here for the manual depth test and to recover the carved
// channel bed below the water surface.  Same reconstruction as azgaar_water.
float linearizeDepth(float d) {
    return (pc.nearZ * pc.farZ) / max(pc.nearZ + (pc.farZ - pc.nearZ) * d, 1e-7);
}

vec3 terrainPosAtPixel() {
    float d = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)],
                                   samplers[SAMPLER_NEAREST]),
                  ivec2(gl_FragCoord.xy), 0).r;
    vec2 uv  = (vec2(gl_FragCoord.xy) + 0.5) / vec2(pc.width, pc.height);
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float linZ  = linearizeDepth(d);
    // Add back the TAA jitter translation so the recovered terrain height is
    // stable frame-to-frame (same fix as azgaar_water.frag).
    vec3 viewPos = vec3((ndc.x + pc.projM20) * linZ / pc.projM00,
                        (ndc.y + pc.projM21) * linZ / pc.projM11,
                        -linZ);
    return (sceneBuffer.cameras[0].invView * vec4(viewPos, 1.0)).xyz;
}

// ── Ripple field ────────────────────────────────────────────────────────
// Drop a ripple octave once its wavelength spans fewer than ~2 pixels in
// either screen axis (the same grazing-aware fade the terrain micro band
// uses).  `lambda` is the wavelength in metres of the noise input.
float octaveFade(float lambda, float dpx, float dpy) {
    float pxX = lambda / max(dpx, 1e-5);
    float pxY = lambda / max(dpy, 1e-5);
    return smoothstep(2.0, 8.0, min(pxX, pxY));
}

// Flow-advected ripple height (arbitrary units).  `across` is the signed
// distance across the channel, `along` the arc length along the flow, `t`
// the time in seconds, `speed` the flow speed in m/s.  Each octave advects
// at a slightly different speed (dispersion) so the pattern evolves as it
// travels downstream instead of sliding rigidly.
float riverRipple(float across, float along, float t, float speed,
                  float dpx, float dpy) {
    float s1 = along - t * speed;
    float s2 = along - t * speed * 1.35;
    float s3 = along - t * speed * 1.70;
    float s4 = along - t * speed * 2.10;
    float h = 0.0;
    h += 0.55 * snoise(vec2(across * 0.16, s1 * 0.08)) * octaveFade(6.25, dpx, dpy);
    h += 0.30 * snoise(vec2(across * 0.35 + 7.0, s2 * 0.18 - 3.0)) * octaveFade(2.86, dpx, dpy);
    h += 0.15 * snoise(vec2(across * 0.80 + 13.0, s3 * 0.42 + 5.0)) * octaveFade(1.25, dpx, dpy);
    h += 0.08 * snoise(vec2(across * 1.90 + 21.0, s4 * 0.95 - 7.0)) * octaveFade(0.53, dpx, dpy);
    return h;
}

void main() {
    float time = float(sceneBuffer.time) / 1000.0;

    // Screen-space footprint of the world position, computed before any
    // discard so derivatives are in uniform control flow.
    vec2 dWorldXZ_dx = dFdx(inWorldPos.xz);
    vec2 dWorldXZ_dy = dFdy(inWorldPos.xz);
    float dpx = length(dWorldXZ_dx);
    float dpy = length(dWorldXZ_dy);

    // ── Scene depth: manual depth test + channel bed ─────────────────────
    float sceneD = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)],
                                        samplers[SAMPLER_NEAREST]),
                              ivec2(gl_FragCoord.xy), 0).r;
    vec3 fragView = (sceneBuffer.cameras[0].view * vec4(inWorldPos, 1.0)).xyz;
    float fragLinZ  = -fragView.z;
    float sceneLinZ = linearizeDepth(sceneD);
    // The ribbon is in front of the carved bed; anything closer (grass blades,
    // buildings, terrain on the far bank) occludes it.
    if (fragLinZ > sceneLinZ + 0.02) discard;

    float waterY = inWorldPos.y;
    float waterDepth = 0.0;
    // Reverse-Z: 0 is the far/sky clear value and 1 is the near plane.
    bool hasScene = sceneD > 0.000001;
    if (hasScene) {
        vec3 terrainPos = terrainPosAtPixel();
        waterDepth = waterY - terrainPos.y;
        // Hard cull over dry land: the water surface is keyed to the
        // undisturbed water level, so no translucent film bleeds onto the
        // banks.  The shoreline is organic because the terrain is noisy.
        if (waterDepth <= 0.0) discard;
    } else {
        // No scene depth (e.g. sky): treat as deep water.
        waterDepth = 2.0;
    }
    waterDepth = max(waterDepth, 0.0);

    // ── Flow-advected ripples ────────────────────────────────────────────
    vec2 flowXZ  = normalize(inFlowDir.xz);
    vec2 crossXZ = vec2(-flowXZ.y, flowXZ.x);
    vec3 T = vec3(flowXZ.x, 0.0, flowXZ.y);
    vec3 B = vec3(crossXZ.x, 0.0, crossXZ.y);

    float speed  = mix(0.55, 2.40, inFlowFactor);  // m/s, discharge-driven
    float across = inCrossCoord;
    float along  = inArcLen;

    // Finite-difference gradient of the ripple height field.
    const float eps = 0.15;  // metres
    float hC = riverRipple(across, along, time, speed, dpx, dpy);
    float hA = riverRipple(across + eps, along, time, speed, dpx, dpy);
    float hL = riverRipple(across, along + eps, time, speed, dpx, dpy);
    float gradAcross = (hA - hC) / eps;
    float gradAlong  = (hL - hC) / eps;

    // Calm near the shoreline, rougher in fast/deep flow.
    float normalStrength = (0.08 + 0.12 * inFlowFactor) *
                           smoothstep(0.03, 0.45, waterDepth);
    if (sceneBuffer.water.enabled > 0.5) {
        normalStrength *= clamp(sceneBuffer.water.normalStrength, 0.5, 1.5);
    }
    vec3 N = normalize(inNormal - T * gradAlong * normalStrength
                                - B * gradAcross * normalStrength);

    vec3 V = normalize(sceneBuffer.cameras[0].position.xyz - inWorldPos);
    float NdotV = max(dot(N, V), 0.0);

    // ── Fresnel (Schlick, water F0 = 0.02) ───────────────────────────────
    const float F0 = 0.02;
    float fresnel = F0 + (1.0 - F0) * pow(1.0 - NdotV, 5.0);
    fresnel = clamp(fresnel, 0.0, 0.98);

    // ── Sky reflection + sun glint ───────────────────────────────────────
    vec3 reflectDir = reflect(-V, N);
    // Diffuse sky dome (no sun lobe): the sun's reflection is handled by the
    // tight specular glint below, so the water reflects blue sky instead of
    // a broad white wash around the sun.
    vec3 skyRefl = skyEvaluateDiffuse(reflectDir);
    vec3 reflectionTint = vec3(0.92, 0.96, 1.0);

    vec3 sunDir = normalize(-sceneBuffer.directionalLight.direction.xyz);
    vec3 sunColor = sceneBuffer.directionalLight.color.rgb
                  * sceneBuffer.directionalLight.direction.w;
    vec3 H = normalize(V + sunDir);
    float NdotH = max(dot(N, H), 0.0);

    // Sun glint: a tight, Fresnel-weighted Blinn-Phong lobe.  The ripple-
    // perturbed normal breaks the glint into sparkles instead of a single
    // flat streak, and the Fresnel weight keeps it strong only at grazing
    // angles (where a real water surface mirrors the sun).
    float specPower = sceneBuffer.water.enabled > 0.5
        ? clamp(sceneBuffer.water.sunSpecularPower, 128.0, 512.0) : 256.0;
    float specIntensity = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.sunSpecularIntensity : 0.75;
    float spec = pow(NdotH, specPower) * specIntensity * 0.35;
    vec3 sunSpecular = spec * sunColor * fresnel;
    // Broad sun sheen (a softer lobe under the tight glint).
    sunSpecular += pow(NdotH, 16.0) * sunColor * 0.01;
    sunSpecular = min(sunSpecular, vec3(8.0));

    // ── Depth-resolved water body (Beer-Lambert + turbidity) ─────────────
    float night = clamp(sceneBuffer.directionalLight.skyParams.x, 0.0, 1.0);
    float bodyScale = mix(1.0, 0.08, night);

    vec3 shallowTint = sceneBuffer.water.enabled > 0.5
        ? mix(sceneBuffer.water.shallowColor.rgb * 0.55, vec3(0.045, 0.14, 0.12), 0.55)
        : vec3(0.045, 0.14, 0.12);
    vec3 deepTint = sceneBuffer.water.enabled > 0.5
        ? mix(sceneBuffer.water.deepColor.rgb * 0.45, vec3(0.012, 0.055, 0.065), 0.55)
        : vec3(0.012, 0.055, 0.065);

    // Wavelength-dependent absorption (red is absorbed first) plus suspended
    // sediment scattering.  Extinction drives both the body colour and the
    // opacity: shallow water is clear, deep water is opaque.
    const vec3 ABSORB = vec3(0.45, 0.09, 0.035);  // 1/m
    const float TURBIDITY = 0.70;                  // 1/m
    float extinction = dot(ABSORB, vec3(0.2126, 0.7152, 0.0722)) + TURBIDITY;
    float bodyOpacity = 1.0 - exp(-extinction * waterDepth);
    float absorptionT = 1.0 - exp(-0.30 * waterDepth);
    vec3 waterColor = mix(shallowTint, deepTint, absorptionT) * bodyScale;

    // ── Foam ─────────────────────────────────────────────────────────────
    // Flow foam only: a blue-noise break-up of fast water in the channel
    // interior.  The old shoreline foam term painted unlit near-white blobs
    // along the banks, which read as paint rather than water; the shoreline
    // now relies on the depth fade below.
    float foam = 0.0;
    if (inFlowFactor > 0.01) {
        float streakNoise = 0.5 + 0.5 * snoise(vec2(across * 0.5 + 3.0,
                                                     along * 0.25 - time * speed * 1.2));
        float streak = smoothstep(0.68, 0.92, streakNoise) * inFlowFactor;
        foam = clamp(streak * smoothstep(0.35, 0.85, waterDepth), 0.0, 1.0) * 0.35;
    }
    vec3 foamColor = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.foamColor.rgb
        : vec3(0.85, 0.90, 0.92);

    // ── Compose ──────────────────────────────────────────────────────────
    vec3 color = mix(waterColor, skyRefl * reflectionTint, fresnel);
    color += sunSpecular;
    // Point/spot light streaks: tight glint on the ripple-perturbed normal,
    // using the same Forward+ light grid as terrain/scene.
    color += evaluateForwardPlusLightsSpecular(inWorldPos, N, V, 96.0) * (1.0 - foam);
    // Subtle ripple-driven shading modulation (breaks up the flat body).
    color *= 1.0 - 0.06 * clamp(hC * 0.5 + 0.5, 0.0, 1.0);
    color = mix(color, foamColor * bodyScale, foam * 0.55);

    // ── Alpha ────────────────────────────────────────────────────────────
    // Body opacity grows with depth; Fresnel reflection is opaque at grazing
    // angles.  Fade to zero over a soft band at the waterline so the shore
    // blends smoothly instead of ending on the corridor grid's triangle edges.
    float shoreFade = smoothstep(0.0, 0.20, waterDepth);
    float alpha = clamp(bodyOpacity + fresnel * (1.0 - bodyOpacity), 0.0, 1.0);
    alpha *= shoreFade;
    // Deep water is effectively opaque: this hides the coarse heightmap
    // lattice triangles that poke through the carved channel bed under the
    // translucent water (the visible "see-through" wedges on the river bed).
    float deepSolid = smoothstep(0.25, 0.75, waterDepth);
    alpha = mix(alpha, 1.0, deepSolid * 0.98);
    alpha = max(alpha, foam * 0.9);

    if (any(isnan(color)) || any(isinf(color))) color = vec3(0.0);
    color = clamp(color, vec3(0.0), vec3(65504.0));

    outColor = vec4(color, alpha);
}

#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar river ribbon fragment shader ─────────────────────────────────
// Physically-based river surface model:
//   • flow-advected multi-octave ripple field + wind-driven surface chop
//     (normal perturbation, with screen-space derivative fading so distant
//     octaves do not shimmer)
//   • Schlick Fresnel reflection of the procedural sky and the scene IBL
//     (ripple-broken, so the reflection reads as moving water instead of a
//     flat mirror)
//   • Fresnel-weighted Blinn-Phong sun glint + broad sun sheen
//   • sun/ambient-lit water body with depth-resolved Beer-Lambert absorption
//     and turbidity (shallow edges stay translucent over the wet bed, deep
//     water turns dark and opaque)
//   • organic noise-displaced shoreline, plus flow foam streaks in faster
//     water
//
// The ribbon is a flat water plane in the carved channel.  The scene depth
// buffer gives the real water depth (bed height) and the shoreline; the
// analytic channel profile remains a fallback on the coarse distant lattice.
// The water is hard-culled where the terrain is at or above the water surface,
// so no translucent film is painted over dry banks.

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inFlowDir;
layout(location = 3) in float inArcLen;
layout(location = 4) in float inFlowFactor;
layout(location = 5) in float inCrossCoord;
layout(location = 6) in float inTargetDepth;
layout(location = 7) in float inCarveW;

layout(location = 0) out vec4 outColor;  // sceneColor (HDR, R16G16B16A16)

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#include "../../includes/sky.shader"
#include "../../includes/shadow.shader"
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
    uint  materialIndex;
    uint  sceneColorIndex;
} pc;

// ── Scene depth sampling ───────────────────────────────────────────────
// The pass is a pure color pass (no depth attachment), so the scene depth
// buffer is sampled here for the manual depth test and to recover the carved
// channel bed below the water surface.  Same reconstruction as azgaar_water.
float linearizeDepth(float d) {
    return (pc.nearZ * pc.farZ) / max(pc.nearZ + (pc.farZ - pc.nearZ) * d, 1e-7);
}

// Reconstruct the visible scene position, including the player and props.
// The ground flag alone cannot distinguish a submerged bed from a dry bank.
vec3 scenePosAtPixel() {
    float d = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)],
                                   samplers[SAMPLER_NEAREST]),
                  ivec2(gl_FragCoord.xy), 0).r;
    vec2 uv  = (vec2(gl_FragCoord.xy) + 0.5) / vec2(pc.width, pc.height);
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float linZ = linearizeDepth(d);
    vec3 viewPos = vec3((ndc.x + pc.projM20) * linZ / pc.projM00,
                        (ndc.y + pc.projM21) * linZ / pc.projM11,
                        -linZ);
    return (sceneBuffer.cameras[0].invView * vec4(viewPos, 1.0)).xyz;
}

// Short screen-space reflection march over the pre-river scene copy.  The
// depth test rejects samples beyond the first visible bank or prop; if no
// hit is found, the procedural sky/IBL reflection remains the fallback.
vec4 riverSceneReflection(vec3 worldPos, vec3 reflectDir, vec3 fallback) {
    const float distances[3] = float[3](4.0, 12.0, 30.0);
    for (int i = 0; i < 3; ++i) {
        vec3 p = worldPos + reflectDir * distances[i];
        vec4 clip = sceneBuffer.cameras[0].viewProjection * vec4(p, 1.0);
        if (clip.w <= 0.0) continue;
        vec2 ndc = clip.xy / clip.w;
        vec2 uv = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
        if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) continue;

        ivec2 pixel = ivec2(uv * vec2(pc.width, pc.height));
        pixel = clamp(pixel, ivec2(0), ivec2(int(pc.width) - 1, int(pc.height) - 1));
        float sceneD = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)],
                                            samplers[SAMPLER_NEAREST]), pixel, 0).r;
        if (sceneD <= 0.000001) continue;
        float pointLinZ = -(sceneBuffer.cameras[0].view * vec4(p, 1.0)).z;
        if (linearizeDepth(sceneD) > pointLinZ + 0.25) continue;

        vec3 hitColor = texture(
            sampler2D(textures[nonuniformEXT(pc.sceneColorIndex)], samplers[SAMPLER_LINEAR]),
            uv).rgb;
        return vec4(hitColor, 1.0);
    }
    return vec4(fallback, 0.0);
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
// travels downstream instead of sliding rigidly.  The along-flow
// wavelengths match the across-flow ones so transverse ripples (crests
// perpendicular to the flow) are as strong as the longitudinal streaks —
// they are what break up the sky reflection when looking along the river.
float riverRipple(float across, float along, float t, float speed,
                  float dpx, float dpy) {
    float s1 = along - t * speed;
    float s2 = along - t * speed * 1.35;
    float s3 = along - t * speed * 1.70;
    float s4 = along - t * speed * 2.10;
    float h = 0.0;
    // Stretch the first octave along the flow: long, soft streaks sit on
    // top of shorter transverse ripples instead of reading as one repeated
    // isotropic noise pattern.  The later octaves add capillary detail.
    h += 0.46 * snoise(vec2(across * 0.22, s1 * 0.11)) * octaveFade(4.55, dpx, dpy);
    h += 0.28 * snoise(vec2(across * 0.55 + 7.0, s2 * 0.32 - 3.0)) * octaveFade(1.82, dpx, dpy);
    h += 0.16 * snoise(vec2(across * 1.10 + 13.0, s3 * 1.25 + 5.0)) * octaveFade(0.80, dpx, dpy);
    h += 0.08 * snoise(vec2(across * 2.40 + 21.0, s4 * 2.80 - 7.0)) * octaveFade(0.36, dpx, dpy);
    return h;
}

// Wind-driven surface chop (world-anchored, slow drift).  Breaks up the
// flow-aligned ripple pattern so the surface reads as water from every view
// direction, not just downstream, and gives the sky reflection a moving
// texture instead of a uniform sheet.
float windRipple(vec2 p, float t, float dpx, float dpy) {
    float h = 0.0;
    h += 0.35 * snoise(p * 0.45 + vec2(t * 0.35, t * 0.22)) * octaveFade(2.22, dpx, dpy);
    h += 0.20 * snoise(p * 1.10 + vec2(-t * 0.55, t * 0.45) + 17.0) * octaveFade(0.91, dpx, dpy);
    h += 0.10 * snoise(p * 2.70 + vec2(t * 0.85, -t * 0.65) + 31.0) * octaveFade(0.37, dpx, dpy);
    return h;
}

float rippleHeight(vec2 p, float across, float along, float t, float speed,
                   float dpx, float dpy) {
    return riverRipple(across, along, t, speed, dpx, dpy) +
           windRipple(p, t, dpx, dpy);
}

void main() {
    float time = float(sceneBuffer.time) / 1000.0;

    // Smooth world-space pixel footprint.  dFdx/dFdy are constant over each
    // large ribbon triangle, so using them here makes the ripple octaves fade
    // in visible triangular patches at bends and changes in water height.
    // A camera-distance/grazing estimate is continuous across those edges.
    vec3 cameraDelta = inWorldPos - sceneBuffer.cameras[0].position.xyz;
    float cameraDistance = max(length(cameraDelta), 1e-4);
    float viewY = abs(cameraDelta.y) / cameraDistance;
    float pixelWorld = cameraDistance /
                       max(abs(pc.projM11) * float(pc.height) * 0.5, 1e-4);
    float dpx = pixelWorld / max(viewY, 0.08);
    float dpy = pixelWorld;

    // ── Scene depth: manual depth test + channel bed ─────────────────────
    float sceneD = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)],
                                        samplers[SAMPLER_NEAREST]),
                              ivec2(gl_FragCoord.xy), 0).r;
    vec3 fragView = (sceneBuffer.cameras[0].view * vec4(inWorldPos, 1.0)).xyz;
    float fragLinZ  = -fragView.z;
    float sceneLinZ = linearizeDepth(sceneD);
    float waterY = inWorldPos.y;

    // Reverse-Z: 0 is the far/sky clear value and 1 is the near plane.
    bool hasScene = sceneD > 0.000001;
    float sceneGround = 0.0;
    vec3 scenePos = vec3(0.0);
    if (hasScene) {
        scenePos = scenePosAtPixel();
        sceneGround = texelFetch(sampler2D(textures[nonuniformEXT(pc.materialIndex)],
                                           samplers[SAMPLER_NEAREST]),
                                 ivec2(gl_FragCoord.xy), 0).a;
    }

    // ── Smooth analytic channel depth ────────────────────────────────────
    // Mirrors azgaarRiverCarveDepth(): the carved channel is a rounded trough
    // (flat-ish bed, sloped banks).  Use this analytic profile for coverage
    // and absorption so the waterline stays smooth even where the rendered
    // bed is the coarse 8 m lattice.
    float bankNoise = sin(inWorldPos.x * 0.17 + inWorldPos.z * 0.11) * 0.60 +
                      sin(inWorldPos.x * 0.043 - inWorldPos.z * 0.071) * 0.40;
    float carveW = max(inCarveW, 0.5);
    float hw = max(carveW * 0.5 * (1.0 + 0.10 * bankNoise), 0.5);
    float dep = clamp(0.9 + 0.04 * carveW, 0.9, 2.6) * (1.0 + 0.06 * bankNoise);
    float innerFrac = 0.55 + 0.10 * min(carveW / 40.0, 1.0) + 0.06 * bankNoise;
    float inner = clamp(hw * innerFrac, 0.0, hw);
    float carve = dep * (1.0 - smoothstep(inner, hw, abs(inCrossCoord)));
    float analyticDepth = carve - dep + inTargetDepth;

    float colorDepth = max(analyticDepth, 0.0);

    bool sceneIsBed = hasScene && sceneGround > 0.5 && scenePos.y < waterY;

    // ── Occlusion ────────────────────────────────────────────────────────
    // Only submerged ground is a bed: coarse or fine terrain triangles there
    // must not cut the water into sand bars.  Dry ground and the player still
    // occlude the ribbon normally.
    if (hasScene && !sceneIsBed && fragLinZ > sceneLinZ + 0.02) discard;

    // The analytic profile can extend onto a dry bank at grazing angles.
    // Use the reconstructed surface height to keep the water off that bank.
    if (hasScene && sceneGround > 0.5 && scenePos.y >= waterY) discard;

    // Hard cull over dry land: the water surface is keyed to the undisturbed
    // water level, so no translucent film bleeds onto the banks.  The
    // shoreline is organic because the terrain is noisy.
    if (colorDepth <= 0.0) discard;

    // ── Organic shoreline ────────────────────────────────────────────────
    // Displace the waterline with static, world-anchored noise near the
    // shoreline so the edge is not a ruler-straight ribbon border.  The
    // noise only acts within the shallow band; deeper water stays pinned to
    // the undisturbed water level.
    float shoreNoise = snoise(vec2(inWorldPos.xz * 0.55)) * 0.14 +
                       snoise(vec2(inWorldPos.xz * 1.70 + 5.0)) * 0.06;
    float lineProx = 1.0 - smoothstep(0.35, 1.0, colorDepth);
    float shoreDepth = colorDepth + shoreNoise * lineProx;
    if (shoreDepth <= 0.0) discard;

    // ── Flow-advected ripples + wind chop ────────────────────────────────
    vec2 flowXZ  = normalize(inFlowDir.xz);
    vec2 crossXZ = vec2(-flowXZ.y, flowXZ.x);
    vec3 T = vec3(flowXZ.x, 0.0, flowXZ.y);
    vec3 B = vec3(crossXZ.x, 0.0, crossXZ.y);

    float speed  = mix(0.55, 2.40, inFlowFactor);  // m/s, discharge-driven
    float across = inCrossCoord;
    float along  = inArcLen;

    // Finite-difference gradient of the ripple height field in world XZ.
    // Shifting the world position shifts `across` along the cross-flow axis
    // and `along` along the flow axis, so the flow-advected field and the
    // world-anchored wind field share one gradient.
    const float eps = 0.08;  // metres
    vec2 p = inWorldPos.xz;
    float hC = rippleHeight(p, across, along, time, speed, dpx, dpy);
    float hX = rippleHeight(p + vec2(eps, 0.0),
                            across + crossXZ.x * eps, along + flowXZ.x * eps,
                            time, speed, dpx, dpy);
    float hZ = rippleHeight(p + vec2(0.0, eps),
                            across + crossXZ.y * eps, along + flowXZ.y * eps,
                            time, speed, dpx, dpy);
    vec2 gradXZ = vec2(hX - hC, hZ - hC) / eps;

    // Calm near the shoreline, rougher in fast/deep flow.
    float normalStrength = (0.18 + 0.20 * inFlowFactor) *
                           smoothstep(0.02, 0.35, colorDepth);
    if (sceneBuffer.water.enabled > 0.5) {
        normalStrength *= clamp(sceneBuffer.water.normalStrength, 0.5, 1.5);
    }
    vec3 N = normalize(vec3(-gradXZ.x * normalStrength, 1.0,
                            -gradXZ.y * normalStrength));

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
    // a broad white wash around the sun.  The ripple-perturbed normal makes
    // the reflected elevation vary across the surface, breaking the sky
    // gradient into wavelets.
    vec3 skyRefl = skyEvaluateDiffuse(reflectDir);
    // The procedural sky supplies the clear blue fallback, while the outdoor
    // IBL adds environmental colour variation to the reflected wavelets.
    // A small roughness-dependent LOD keeps the reflection soft and stable.
    if (sceneBuffer.ibl.enabled != 0u && sceneBuffer.ibl.prefilterMapIndex != 0u) {
        float reflectionRoughness = clamp(0.08 + 0.10 * length(gradXZ) * normalStrength,
                                          0.04, 0.32);
        float envLod = reflectionRoughness * max(sceneBuffer.ibl.prefilterMapMaxLod, 1.0);
        vec3 envDir = normalize(mat3(sceneBuffer.ibl.envRotation) * reflectDir);
        vec3 envRefl = textureLod(
            samplerCube(cubeTextures[nonuniformEXT(sceneBuffer.ibl.prefilterMapIndex)],
                        samplers[SAMPLER_LINEAR]), envDir, envLod).rgb;
        envRefl *= sceneBuffer.ibl.specularIntensity;
        skyRefl = mix(skyRefl, envRefl, 0.25);
    }
    // Below the horizon the reflection sees the opposite bank/vegetation, not
    // the sky dome's neutral ground colour.  Keep some IBL colour in this band
    // so the troughs read as soft bank reflections instead of dark patches.
    float belowHorizon = 1.0 - smoothstep(-0.35, 0.10, reflectDir.y);
    skyRefl = mix(skyRefl, vec3(0.070, 0.095, 0.060), belowHorizon * 0.65);
    vec4 localReflection = riverSceneReflection(inWorldPos, reflectDir, skyRefl);
    skyRefl = mix(skyRefl, localReflection.rgb, localReflection.a * 0.75);
    vec3 reflectionTint = vec3(0.78, 0.90, 1.0);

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
    float spec = pow(NdotH, specPower) * specIntensity * 0.50;
    vec3 sunSpecular = spec * sunColor * fresnel;
    // Broad sun sheen (a softer lobe under the tight glint).
    sunSpecular += pow(NdotH, 16.0) * sunColor * 0.02 * fresnel;
    sunSpecular = min(sunSpecular, vec3(8.0));

    // ── Shadows ──────────────────────────────────────────────────────────
    // The water body is lit by the sun, so banks, trees and bridges cast
    // shadows onto it; the sun glint is shadowed too (a shadowed patch of
    // water cannot mirror the sun).
    vec4 shadowFull = sampleShadowFull(inWorldPos, vec3(0.0, 1.0, 0.0));
    float contactShadow = sampleContactShadow();
    vec3 shadow = shadowFull.rgb * contactShadow;
    float NdotL = max(dot(N, sunDir), 0.0);
    sunSpecular *= shadow;

    // ── Depth-resolved water body (Beer-Lambert + turbidity) ─────────────
    float night = clamp(sceneBuffer.directionalLight.skyParams.x, 0.0, 1.0);
    float bodyScale = mix(1.0, 0.08, night);

    vec3 shallowTint = sceneBuffer.water.enabled > 0.5
        ? mix(sceneBuffer.water.shallowColor.rgb * 0.30, vec3(0.045, 0.115, 0.095), 0.75)
        : vec3(0.045, 0.115, 0.095);
    vec3 deepTint = sceneBuffer.water.enabled > 0.5
        ? mix(sceneBuffer.water.deepColor.rgb * 0.25, vec3(0.006, 0.035, 0.055), 0.75)
        : vec3(0.006, 0.035, 0.055);

    // Wavelength-dependent absorption (red is absorbed first) plus suspended
    // sediment scattering.  Extinction drives both the body colour and the
    // opacity: shallow water is clear, deep water is opaque.
    const vec3 ABSORB = vec3(0.32, 0.08, 0.04);  // 1/m
    const float TURBIDITY = 0.40;                 // 1/m: clear shallow river water
    float extinction = dot(ABSORB, vec3(0.2126, 0.7152, 0.0722)) + TURBIDITY;
    float bodyOpacity = 1.0 - exp(-extinction * colorDepth);
    float deepMix = 1.0 - exp(-0.30 * colorDepth);
    vec3 waterColor = mix(shallowTint, deepTint, deepMix);

    // Light the water body like the surrounding terrain: sun (shadowed) plus
    // sky ambient.  Without this the body tint is a flat unlit paint colour
    // that does not respond to sun direction or shadows.
    vec3 ambientSky = skyEvaluateDiffuse(vec3(0.0, 1.0, 0.0));
    vec3 bodyLight = sunColor * NdotL * shadow / PI + ambientSky * 0.55;
    vec3 bodyColor = waterColor * bodyLight * bodyScale;

    // ── Foam ─────────────────────────────────────────────────────────────
    // Flow streaks in the channel interior, lit by the same sun/ambient as
    // the body so they do not read as unlit white paint.
    float foam = 0.0;
    // Even small tributaries get a little broken flow foam; discharge mainly
    // controls how much of the surface is broken up.  Two stretched noise
    // scales make the streaks follow the current instead of forming dots.
    float streakNoise = 0.5 + 0.5 * snoise(vec2(across * 0.72 + 3.0,
                                                 along * 0.16 - time * speed * 1.2));
    streakNoise = 0.65 * streakNoise +
                  0.35 * (0.5 + 0.5 * snoise(vec2(across * 1.65 - 8.0,
                                                  along * 0.42 - time * speed * 1.8)));
    float streak = smoothstep(0.58, 0.88, streakNoise);
    float foamGate = smoothstep(0.18, 0.65, colorDepth) * (0.10 + 0.90 * inFlowFactor);
    foam = clamp(streak * foamGate, 0.0, 1.0) * 0.24;

    vec3 foamColor = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.foamColor.rgb
        : vec3(0.85, 0.90, 0.92);
    vec3 foamLit = foamColor * bodyLight * bodyScale;

    // ── Compose ──────────────────────────────────────────────────────────
    vec3 color = mix(bodyColor, skyRefl * reflectionTint, fresnel);
    color += sunSpecular;
    // Point/spot light streaks: tight glint on the ripple-perturbed normal,
    // using the same Forward+ light grid as terrain/scene.
    color += evaluateForwardPlusLightsSpecular(inWorldPos, N, V, 96.0) * (1.0 - foam);
    // Subtle ripple-driven shading modulation (breaks up the flat body).
    color *= 1.0 - 0.06 * clamp(hC * 0.5 + 0.5, 0.0, 1.0);
    color = mix(color, foamLit, foam);

    // ── Alpha ────────────────────────────────────────────────────────────
    // Body opacity grows with depth; Fresnel reflection is opaque at grazing
    // angles.  Shallow water stays translucent so the wet gravel bed shows
    // through, deep water turns opaque.  Fade to zero over a soft band at the
    // waterline so the shore blends smoothly instead of ending on the
    // corridor grid's triangle edges.
    float shoreFade = smoothstep(0.0, 0.12, shoreDepth);
    float alpha = clamp(bodyOpacity + fresnel * (1.0 - bodyOpacity), 0.0, 1.0);
    alpha *= shoreFade;
    alpha = max(alpha, foam * 0.9);

    // Refract the opaque scene through the ripple gradient.  Composite in
    // the shader and write alpha 1 so the bed is sampled once, rather than
    // being blended a second time by the fixed-function pipeline.
    vec2 screenUV = (gl_FragCoord.xy + 0.5) / vec2(pc.width, pc.height);
    vec2 refractionOffset = gradXZ * (0.0015 / max(colorDepth, 0.35));
    vec2 refractionUV = clamp(screenUV + refractionOffset, vec2(0.001), vec2(0.999));
    vec3 refractedScene = texture(
        sampler2D(textures[nonuniformEXT(pc.sceneColorIndex)], samplers[SAMPLER_LINEAR]),
        refractionUV).rgb;
    float compositeAlpha = clamp(alpha, 0.0, 1.0);
    vec3 finalColor = color * compositeAlpha + refractedScene * (1.0 - compositeAlpha);

    if (any(isnan(finalColor)) || any(isinf(finalColor))) finalColor = vec3(0.0);
    finalColor = clamp(finalColor, vec3(0.0), vec3(65504.0));
    outColor = vec4(finalColor, 1.0);
}

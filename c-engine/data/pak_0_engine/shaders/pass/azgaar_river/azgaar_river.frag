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
// The ribbon is a flat water plane in the carved channel.  Ground coverage
// uses the reconstructed scene depth so the shoreline meets the rendered
// bank; the analytic channel profile is the fallback without ground depth.
// The pre-river scene copy supplies the refracted bed colour.

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inFlowDir;
layout(location = 3) in float inArcLen;
layout(location = 4) in float inFlowFactor;
layout(location = 5) in float inCrossCoord;
layout(location = 6) in float inTargetDepth;
layout(location = 7) in float inCarveW;
layout(location = 8) in float inBankNoise;
layout(location = 9) in float inCarveDepth;
layout(location = 10) flat in uint inMaterial;

layout(location = 0) out vec4 outColor;  // premultiplied river layer
// Summed water coverage for the AO pass. Additive blending clamps this to one
// where overlapping ribbons cover the same pixel.
layout(location = 1) out float outRiverCoverage;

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

// Reconstruct the visible scene world position at an arbitrary pixel.
vec3 sceneWorldPosAt(ivec2 pixel) {
    float d = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)],
                                   samplers[SAMPLER_NEAREST]), pixel, 0).r;
    vec2 uv  = (vec2(pixel) + 0.5) / vec2(pc.width, pc.height);
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float linZ = linearizeDepth(d);
    vec3 viewPos = vec3((ndc.x + pc.projM20) * linZ / pc.projM00,
                        (ndc.y + pc.projM21) * linZ / pc.projM11,
                        -linZ);
    // Reconstruct in the camera's anchored frame.  At Azgaar world coordinates
    // the world-space invView loses enough height precision to make the river
    // waterline and refracted bed break along terrain triangles.
    vec3 rel = (sceneBuffer.cameras[0].invViewRender * vec4(viewPos, 1.0)).xyz;
    return anchorToWorld(rel);
}

// Reconstruct the visible scene position, including the player and props.
// The ground flag alone cannot distinguish a submerged bed from a dry bank.
vec3 scenePosAtPixel() {
    return sceneWorldPosAt(ivec2(gl_FragCoord.xy));
}

// Short screen-space reflection march over the pre-river scene copy.  The
// depth test rejects samples beyond the first visible bank or prop; if no
// hit is found, the procedural sky/IBL reflection remains the fallback.
//
// A flat water plane can only mirror geometry above the surface.  At grazing
// angles the reflection ray runs almost parallel to the view ray, so the
// marched samples project onto the terrain sitting behind the water plane
// (the submerged bed / lower ground seen through the water).  The depth test
// accepts them because they are nearer than the marched point along the view
// axis, which mirrored the dry terrain colour onto the distant water instead
// of the sky.  Reject hits at or below the water plane.
vec4 riverSceneReflection(vec3 worldPos, vec3 reflectDir, vec3 fallback) {
    const float distances[3] = float[3](4.0, 12.0, 30.0);
    for (int i = 0; i < 3; ++i) {
        vec3 p = worldPos + reflectDir * distances[i];
        vec4 clip = sceneBuffer.cameras[0].viewProjectionRender * vec4(worldToAnchor(p), 1.0);
        if (clip.w <= 0.0) continue;
        vec2 ndc = clip.xy / clip.w;
        vec2 uv = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
        if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) continue;

        ivec2 pixel = ivec2(uv * vec2(pc.width, pc.height));
        pixel = clamp(pixel, ivec2(0), ivec2(int(pc.width) - 1, int(pc.height) - 1));
        float sceneD = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)],
                                            samplers[SAMPLER_NEAREST]), pixel, 0).r;
        if (sceneD <= 0.000001) continue;
        float pointLinZ = clip.w;
        if (linearizeDepth(sceneD) > pointLinZ + 0.25) continue;
        if (sceneWorldPosAt(pixel).y <= worldPos.y) continue;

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

// Flow-advected ripple height in metres.  Small physical amplitudes keep
// the surface calm and believable instead of turning the river into a sheet
// of corrugated noise.  Each octave advects at its own speed (dispersion),
// and octaveFade drops wavelengths below ~2 screen pixels so distant water
// never shimmers.  The along-flow wavelengths match the across-flow ones so
// transverse ripples break up reflections when viewing along the river.
float riverRipple(float across, float along, float t, float speed,
                  float dpx, float dpy) {
    float s1 = along - t * speed;
    float s2 = along - t * speed * 1.35;
    float s3 = along - t * speed * 1.70;
    float s4 = along - t * speed * 2.10;
    float h = 0.0;
    h += 0.030 * snoise(vec2(across * 0.18, s1 * 0.11)) * octaveFade(5.55, dpx, dpy);
    h += 0.019 * snoise(vec2(across * 0.52 + 7.0, s2 * 0.30 - 3.0)) * octaveFade(2.00, dpx, dpy);
    h += 0.012 * snoise(vec2(across * 1.05 + 13.0, s3 * 1.10 + 5.0)) * octaveFade(0.91, dpx, dpy);
    h += 0.007 * snoise(vec2(across * 2.20 + 21.0, s4 * 2.40 - 7.0)) * octaveFade(0.45, dpx, dpy);
    return h;
}

// Wind-driven surface chop (world-anchored, slow drift), in metres.
float windRipple(vec2 p, float t, float dpx, float dpy) {
    float h = 0.0;
    h += 0.018 * snoise(p * 0.38 + vec2(t * 0.28, t * 0.18)) * octaveFade(2.63, dpx, dpy);
    h += 0.010 * snoise(p * 0.90 + vec2(-t * 0.42, t * 0.35) + 17.0) * octaveFade(1.11, dpx, dpy);
    h += 0.006 * snoise(p * 2.10 + vec2(t * 0.65, -t * 0.50) + 31.0) * octaveFade(0.48, dpx, dpy);
    return h;
}

float rippleHeight(vec2 p, float across, float along, float t, float speed,
                   float dpx, float dpy) {
    return riverRipple(across, along, t, speed, dpx, dpy) +
           windRipple(p, t, dpx, dpy);
}

vec3 evaluateIceSurface(vec3 worldPos, vec2 coord) {
    vec3 iceNormal = vec3(0.0, 1.0, 0.0);
    vec3 iceView = normalize(sceneBuffer.cameras[0].position.xyz - worldPos);
    vec3 iceSunDir = normalize(-sceneBuffer.directionalLight.direction.xyz);
    vec3 iceSunColor = sceneBuffer.directionalLight.color.rgb *
                       sceneBuffer.directionalLight.direction.w;
    vec4 iceShadowFull = sampleShadowFull(worldPos, iceNormal);
    float iceContactShadow = sampleContactShadow();
    vec3 iceShadow = iceShadowFull.rgb * iceContactShadow;
    float iceNight = clamp(sceneBuffer.directionalLight.skyParams.x, 0.0, 1.0);

    float iceNoise = 0.5 + 0.5 * snoise(vec2(coord.x * 0.42, coord.y * 0.09));
    float iceFine = 0.5 + 0.5 * snoise(vec2(coord.x * 1.70 + 11.0,
                                             coord.y * 0.31 - 7.0));
    float iceCrack = smoothstep(0.80, 0.97,
                                0.5 + 0.5 * snoise(vec2(coord.x * 0.85 + 3.0,
                                                         coord.y * 0.12)));
    vec3 iceBase = mix(vec3(0.36, 0.55, 0.66), vec3(0.80, 0.90, 0.96), iceNoise);
    iceBase = mix(iceBase, vec3(0.94, 0.98, 1.0), iceFine * 0.18);
    iceBase *= 1.0 - iceCrack * 0.24;

    vec3 iceAmbient = skyEvaluateDiffuse(iceNormal);
    vec3 iceLight = iceSunColor * max(dot(iceNormal, iceSunDir), 0.0) *
                    iceShadow / PI + iceAmbient * 0.55;
    vec3 iceColor = iceBase * iceLight * mix(1.0, 0.08, iceNight);
    vec3 iceHalf = normalize(iceView + iceSunDir);
    float iceSpec = pow(max(dot(iceNormal, iceHalf), 0.0), 96.0) *
                    max(dot(iceNormal, iceSunDir), 0.0) * 0.18;
    iceColor += iceSunColor * iceSpec * iceShadow;
    if (any(isnan(iceColor)) || any(isinf(iceColor))) iceColor = vec3(0.0);
    return clamp(iceColor, vec3(0.0), vec3(65504.0));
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
    float fragLinZ = (sceneBuffer.cameras[0].viewProjectionRender *
                      vec4(worldToAnchor(inWorldPos), 1.0)).w;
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

    // Authored iceberg polygons are opaque surfaces at sea level, not river
    // ribbons. Use scene occlusion only: river depth and sea-handoff rules would
    // incorrectly erase ice floating over the submerged seabed.
    if (inMaterial == 2u) {
        float iceCoverage = 1.0;
        if (hasScene && fragLinZ > sceneLinZ + 0.02) {
            if (sceneGround < 0.5) discard;
            float occlusionWidth = max(0.35, dpx * 0.75);
            iceCoverage = 1.0 - smoothstep(0.0, occlusionWidth, fragLinZ - sceneLinZ);
            if (iceCoverage <= 0.001) discard;
        }
        vec3 iceColor = evaluateIceSurface(inWorldPos, inWorldPos.xz);
        outColor = vec4(iceColor * iceCoverage, iceCoverage);
        outRiverCoverage = iceCoverage;
        return;
    }

    // ── Smooth analytic channel depth ────────────────────────────────────
    // Mirrors azgaarRiverBankProfile(): the carved channel is a rounded trough
    // with a bank falloff spanning >= 8 m (>= 2 heightmap texels).
    float bankNoise = inBankNoise;
    float carveW = max(inCarveW, 0.5);
    float hw = max(carveW * 0.5 * (1.0 + 0.10 * bankNoise), 10.0);
    float dep = max(inCarveDepth, 0.5);
    float falloff = 8.0 + 0.10 * carveW;
    float inner = clamp(hw - falloff, 0.0, hw);
    float carve = dep * (1.0 - smoothstep(inner, hw, abs(inCrossCoord)));
    float analyticDepth = carve - dep + inTargetDepth;

    // The analytic profile is the fallback where no scene depth is available.
    // Ground and submerged prop fragments override it with their reconstructed
    // scene depth; dry props are handled by the occlusion test below.
    float colorDepth = max(analyticDepth, 0.0);

    vec2 flowXZ  = normalize(inFlowDir.xz);
    vec2 crossXZ = vec2(-flowXZ.y, flowXZ.x);

    // Cover both the analytic channel and ground reconstructed below the
    // water.  The union hides coarse-lattice triangles inside the channel
    // without letting the analytic bank cut the ribbon off early.
    float sceneDepth = analyticDepth;
    if (hasScene && (sceneGround > 0.5 || scenePos.y < waterY)) {
        sceneDepth = max(analyticDepth, waterY - scenePos.y);
        colorDepth = max(sceneDepth, 0.0);
    }

    // ── Occlusion ────────────────────────────────────────────────────────
    // Non-ground geometry and the player still occlude the ribbon normally.
    // Ground at the waterline gets a soft transition instead of a hard depth
    // cutoff; at grazing angles the wider footprint keeps that transition
    // visible instead of collapsing it into a one-pixel line.
    // The fade must key on the view-depth gap, not on the height difference
    // between the water plane and the occluder: an upstream reach of the
    // ribbon can sit higher than a nearer bank, so `waterY - scenePos.y` is
    // positive even though the bank is in front of the water and must hide
    // it.  The gap is ~0 only where the terrain surface actually crosses the
    // water plane (the shoreline).
    float occlusionFade = 1.0;
    if (hasScene && fragLinZ > sceneLinZ + 0.02) {
        if (sceneGround < 0.5) discard;
        float occlusionWidth = max(0.35, dpx * 0.75);
        occlusionFade = 1.0 - smoothstep(0.0, occlusionWidth, fragLinZ - sceneLinZ);
        if (occlusionFade <= 0.001) discard;
    }

    // Feather the waterline from the scene or analytic depth and widen the
    // band with the view footprint so it remains soft at grazing angles.
    float channelFadeWidth = max(0.35, dpx * 0.75);
    // Scene depth may deepen water inside the channel, but it must not expand
    // coverage past the analytic bank onto a cross-slope.
    float channelFade = smoothstep(-channelFadeWidth, 0.0, colorDepth) *
                        smoothstep(-channelFadeWidth, 0.0, analyticDepth);
    if (channelFade <= 0.001) discard;

    // ── Organic shoreline ────────────────────────────────────────────────
    // Displace the waterline with static, world-anchored noise near the
    // shoreline so the edge is not a ruler-straight ribbon border.  The
    // noise only acts within the shallow band; deeper water stays pinned to
    // the undisturbed water level.
    // The shoreline noise is world-anchored, so its octaves must fade with
    // the same grazing-aware screen footprint as the ripple field.  Without
    // this, sub-pixel noise breaks the waterline into triangular teeth.
    float shoreNoiseFade = smoothstep(0.25, 0.60, viewY);
    float shoreNoise = snoise(vec2(inWorldPos.xz * 0.55)) * 0.14 *
                       shoreNoiseFade * octaveFade(1.82, dpx, dpy) +
                       snoise(vec2(inWorldPos.xz * 1.70 + 5.0)) * 0.06 *
                       shoreNoiseFade * octaveFade(0.59, dpx, dpy);
    float lineProx = 1.0 - smoothstep(0.35, 1.0, colorDepth);
    float shoreDepth = colorDepth + shoreNoise * lineProx;
    // Bound the feather by local depth so a large grazing-angle footprint
    // cannot fade the whole river back into the bed.
    float shoreFadeWidth = max(0.12, min(max(dpx, dpy) * 8.0, colorDepth));
    if (shoreDepth <= 0.0) discard;

    // Frozen rivers keep the carved ribbon and its coverage, but use a static,
    // opaque ice surface instead of flowing-water ripples and refraction.
    if (inMaterial == 1u) {
        float bankHalfWidth = hw + 0.5;
        float edgeFadeWidth = min(bankHalfWidth * 0.20, max(0.25, dpx * 0.5));
        float edgeFade = smoothstep(0.0, max(edgeFadeWidth, 0.001),
                                    bankHalfWidth - abs(inCrossCoord));
        float iceShoreFade = smoothstep(0.0, shoreFadeWidth, shoreDepth) *
                             channelFade * occlusionFade;
        float iceCoverage = iceShoreFade * edgeFade;
        if (hasScene && sceneBuffer.water.enabled > 0.5) {
            float seaLevel = sceneBuffer.water.surfaceY.x;
            iceCoverage *= smoothstep(-1.0, 0.0, scenePos.y - seaLevel);
        }
        if (iceCoverage <= 0.001) discard;

        vec3 iceColor = evaluateIceSurface(inWorldPos, vec2(inCrossCoord, inArcLen));
        outColor = vec4(iceColor * iceCoverage, iceCoverage);
        outRiverCoverage = iceCoverage;
        return;
    }

    // ── Flow-advected ripples + wind chop ────────────────────────────────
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
    float normalStrength = (1.05 + 0.55 * inFlowFactor) *
                           smoothstep(0.02, 0.40, colorDepth);
    if (sceneBuffer.water.enabled > 0.5) {
        normalStrength *= clamp(sceneBuffer.water.normalStrength, 0.5, 1.5);
    }
    vec3 N = normalize(vec3(-gradXZ.x * normalStrength, 1.0,
                            -gradXZ.y * normalStrength));

    vec3 V = normalize(sceneBuffer.cameras[0].position.xyz - inWorldPos);
    float NdotV = max(dot(N, V), 0.0);

    // ── Fresnel (Schlick, water F0 = 0.02) ───────────────────────────────
    // A small constant sky glaze keeps reflections readable at steep angles
    // while the Schlick term preserves strong grazing-angle mirroring.
    const float F0 = 0.02;
    float fresnel = F0 + (1.0 - F0) * pow(1.0 - NdotV, 5.0) * 0.85 + 0.045;
    fresnel = clamp(fresnel, 0.065, 0.98);

    // ── Sky reflection + sun glint ───────────────────────────────────────
    vec3 reflectDir = reflect(-V, N);
    // Diffuse sky dome (no sun lobe): the sun's reflection is handled by the
    // tight specular glint below, so the water reflects blue sky instead of
    // a broad white wash around the sun.  The ripple-perturbed normal makes
    // the reflected elevation vary across the surface, breaking the sky
    // gradient into wavelets.
    vec3 skyRefl = skyEvaluateDiffuse(reflectDir) * 0.85;
    // The procedural sky supplies the clear blue fallback, while the outdoor
    // IBL adds environmental colour variation to the reflected wavelets.
    // A small roughness-dependent LOD keeps the reflection soft and stable.
    if (sceneBuffer.ibl.enabled != 0u && sceneBuffer.ibl.prefilterMapIndex != 0u) {
        float reflectionRoughness = clamp(0.08 + 0.06 * length(gradXZ) * normalStrength,
                                          0.04, 0.22);
        float envLod = reflectionRoughness * max(sceneBuffer.ibl.prefilterMapMaxLod, 1.0);
        vec3 envDir = normalize(mat3(sceneBuffer.ibl.envRotation) * reflectDir);
        vec3 envRefl = textureLod(
            samplerCube(cubeTextures[nonuniformEXT(sceneBuffer.ibl.prefilterMapIndex)],
                        samplers[SAMPLER_LINEAR]), envDir, envLod).rgb;
        envRefl *= sceneBuffer.ibl.specularIntensity;
        skyRefl = mix(skyRefl, envRefl, 0.45);
    }
    // Below the horizon the reflection sees the opposite bank/vegetation, not
    // the sky dome's neutral ground colour.  Keep some IBL colour in this band
    // so the troughs read as soft bank reflections instead of dark patches.
    float belowHorizon = 1.0 - smoothstep(-0.35, 0.10, reflectDir.y);
    skyRefl = mix(skyRefl, vec3(0.070, 0.095, 0.060), belowHorizon * 0.15);
    vec4 localReflection = riverSceneReflection(inWorldPos, reflectDir, skyRefl);
    skyRefl = mix(skyRefl, localReflection.rgb, localReflection.a * 0.85);
    vec3 reflectionTint = vec3(0.78, 0.90, 0.96);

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
        ? clamp(sceneBuffer.water.sunSpecularPower, 96.0, 256.0) : 128.0;
    float specIntensity = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.sunSpecularIntensity : 0.75;
    // Capillary facets catch the sun only near the camera and on wave
    // crests; octaveFade keeps them from aliasing into noise at distance.
    vec2 capillarySlope = vec2(
        snoise(vec2(p.x * 8.50 + time * 0.55, p.y * 8.50 - time * speed * 1.40)),
        snoise(vec2(p.x * 8.50 + 19.0 - time * speed * 1.20, p.y * 8.50 + 7.0))
    ) * 0.45 * octaveFade(0.118, dpx, dpy);
    vec3 specN = normalize(vec3(-(gradXZ.x * normalStrength + capillarySlope.x),
                                1.0,
                                -(gradXZ.y * normalStrength + capillarySlope.y)));
    float NdotSpecH = max(dot(specN, H), 0.0);
    float glintFresnel = mix(0.35, 1.0, fresnel);
    float spec = pow(NdotSpecH, specPower) * specIntensity * 0.25 *
                 smoothstep(-0.015, 0.025, hC);
    vec3 sunSpecular = spec * sunColor * glintFresnel;
    // Broad sun sheen (a softer lobe under the tight glint).
    sunSpecular += pow(NdotH, 24.0) * sunColor * 0.03 * glintFresnel;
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
        ? mix(sceneBuffer.water.shallowColor.rgb * 0.35, vec3(0.030, 0.075, 0.065), 0.65)
        : vec3(0.030, 0.075, 0.065);
    vec3 deepTint = sceneBuffer.water.enabled > 0.5
        ? mix(sceneBuffer.water.deepColor.rgb * 0.25, vec3(0.008, 0.024, 0.032), 0.75)
        : vec3(0.008, 0.024, 0.032);

    // Wavelength-dependent absorption (red is absorbed first) plus suspended
    // sediment scattering.  Extinction drives both the body colour and the
    // opacity: shallow water is clear, deep water is opaque.
    const vec3 ABSORB = vec3(0.32, 0.08, 0.04);  // 1/m
    const float TURBIDITY = 0.50;                 // 1/m: flowing river with sediment
    float extinction = dot(ABSORB, vec3(0.2126, 0.7152, 0.0722)) + TURBIDITY;
    float bodyOpacity = 1.0 - exp(-extinction * colorDepth);
    float deepMix = 1.0 - exp(-0.45 * colorDepth);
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
    float streak = smoothstep(0.62, 0.90, streakNoise);
    float foamGate = smoothstep(0.28, 0.80, colorDepth) * (0.03 + 0.32 * inFlowFactor);
    foam = clamp(streak * foamGate, 0.0, 1.0) * 0.14;
    float foamNoise = 0.5 + 0.5 * snoise(vec2(inWorldPos.xz * 2.40 +
                                               vec2(time * 0.12, -time * 0.08)));
    foamNoise = 0.60 * foamNoise +
                0.40 * (0.5 + 0.5 * snoise(vec2(inWorldPos.xz * 5.50 -
                                                 vec2(time * 0.20, 0.0))));
    float shoreFoam = (1.0 - smoothstep(0.01, 0.16, shoreDepth)) *
                      smoothstep(0.48, 0.88, foamNoise) * 0.22;
    foam = clamp(foam + shoreFoam, 0.0, 0.45);

    vec3 foamColor = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.foamColor.rgb
        : vec3(0.85, 0.90, 0.92);
    vec3 foamLit = foamColor * bodyLight * bodyScale;

    // Fade to zero over a soft band at the waterline so the shore blends into
    // the damp bed instead of ending on a hard ribbon boundary.
    float shoreFade = smoothstep(0.0, shoreFadeWidth, shoreDepth) *
                      channelFade * occlusionFade;

    // ── Composition ─────────────────────────────────────────────────────
    vec2 screenUV = gl_FragCoord.xy / vec2(pc.width, pc.height);
    // Snell refraction of the view ray through the ripple-perturbed surface
    // down to the carved bed: deeper water displaces the sampled bed pixel
    // more than shallow water, and the shore fade pins the waterline to the
    // rendered bed.  At zero coverage, sample the scene exactly so the
    // ribbon's outer boundary has no refraction seam.
    vec3 refractDir = refract(-V, N, 1.0 / 1.333);
    if (dot(refractDir, refractDir) < 0.001) refractDir = -V;
    float refractRayLen = colorDepth / max(-refractDir.y, 0.25);
    vec3 bedPos = inWorldPos + refractDir * refractRayLen;
    vec4 bedClip = sceneBuffer.cameras[0].viewProjectionRender *
                   vec4(worldToAnchor(bedPos), 1.0);
    vec2 refractionOffset = vec2(0.0);
    if (bedClip.w > 0.0) {
        vec2 bedNdc = bedClip.xy / bedClip.w;
        vec2 bedUV = vec2(bedNdc.x * 0.5 + 0.5, 0.5 - bedNdc.y * 0.5);
        refractionOffset = clamp(bedUV - screenUV,
                                 vec2(-0.012), vec2(0.012)) * shoreFade;
    }
    vec2 refractionUV = clamp(screenUV + refractionOffset, vec2(0.001), vec2(0.999));
    // Only let submerged-bed pixels supply the refracted colour; pulling dry
    // bank or foreground geometry into the lookup would smear their silhouettes
    // across the water surface.
    ivec2 refrPixel = clamp(ivec2(refractionUV * vec2(pc.width, pc.height)),
                            ivec2(0), ivec2(int(pc.width) - 1, int(pc.height) - 1));
    float refrD = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)],
                                       samplers[SAMPLER_NEAREST]), refrPixel, 0).r;
    float refrValid = 0.0;
    if (refrD > 0.000001) {
        refrValid = 1.0 - smoothstep(-0.12, 0.12, sceneWorldPosAt(refrPixel).y - waterY);
    }
    refractionUV = mix(screenUV, refractionUV, refrValid);
    // The bed colour always comes from the visible scene: where the coarse
    // terrain sits above the water plane inside the analytic channel it is
    // still the ground under the water plane, so sampling it keeps the
    // overpainted channel continuous with the submerged bed instead of
    // cutting along the coarse lattice triangles.
    vec3 refractedScene = texture(
        sampler2D(textures[nonuniformEXT(pc.sceneColorIndex)], samplers[SAMPLER_LINEAR]),
        refractionUV).rgb;
    // Beer-Lambert attenuation of the bed before scattering is added back.
    vec3 transmit = exp(-ABSORB * colorDepth * 1.5);
    vec3 underwater = mix(refractedScene * transmit, bodyColor, bodyOpacity);

    vec3 surfaceColor = underwater * (1.0 - fresnel) +
                        skyRefl * reflectionTint * fresnel + sunSpecular;
    // Point/spot light streaks: tight glint on the ripple-perturbed normal,
    // using the same Forward+ light grid as terrain/scene.
    surfaceColor += evaluateForwardPlusLightsSpecular(inWorldPos, N, V, 96.0) * (1.0 - foam);
    // Subtle ripple-driven shading modulation (breaks up the flat body).
    surfaceColor *= 0.94 + 0.12 * smoothstep(-0.02, 0.02, hC);

    // Fade the geometric bank boundary as well as the depth-based shoreline.
    // The ribbon mesh extends past the carved channel so ordinary terrain
    // occludes its edge, but on steep cross-slopes the ground outside the
    // carved bank can drop far below the water plane; fading at the bank keeps
    // the water from spilling out as a floating shelf over the cliff.
    float bankHalfWidth = hw + 0.5;
    float edgeFadeWidth = min(bankHalfWidth * 0.20, max(0.25, dpx * 0.5));
    float edgeFade = smoothstep(0.0, max(edgeFadeWidth, 0.001),
                                bankHalfWidth - abs(inCrossCoord));
    float waterCoverage = shoreFade * edgeFade;

    // Where the river enters a natural lake/ocean (the carved bed passes
    // below sea level), hand the surface over to the global water plane so
    // the two shaders do not overlap and blend over each other.
    if (hasScene && sceneBuffer.water.enabled > 0.5) {
        float seaLevel = sceneBuffer.water.surfaceY.x;
        waterCoverage *= smoothstep(-1.0, 0.0, scenePos.y - seaLevel);
    }

    vec3 finalWaterColor = mix(surfaceColor, foamLit, foam);
    if (any(isnan(finalWaterColor)) || any(isinf(finalWaterColor))) finalWaterColor = vec3(0.0);
    finalWaterColor = clamp(finalWaterColor, vec3(0.0), vec3(65504.0));
    outColor = vec4(finalWaterColor * waterCoverage, waterCoverage);
    outRiverCoverage = waterCoverage;
}

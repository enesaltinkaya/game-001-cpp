#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar river ribbon fragment shader ─────────────────────────────────
// Derived from azgaar_water.frag: same ripple noise + fresnel + sun
// specular, but the ripple UVs are advected along the per-vertex flow
// direction (loc2) at a speed proportional to the river's discharge (loc4,
// flowFactor 0..1).  A subtle dark bed tint comes from the depth-buffer
// height difference (terrain below the ribbon), replacing a constant tint.

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inFlowDir;
layout(location = 3) in float inArcLen;
layout(location = 4) in float inFlowFactor;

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

// Procedural sky (shared with skybox.frag / water.frag — includes/sky.shader)

void main() {
    float time = float(sceneBuffer.time) / 1000.0;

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
    float waterDepth = 1.0;
    bool hasScene = sceneD < 0.999999;
    if (hasScene) {
        vec3 terrainPos = terrainPosAtPixel();
        waterDepth = waterY - terrainPos.y;
        // Organic shoreline: displace the waterline with slow noise so the
        // channel edge is not a ruler-straight ribbon border.  The noise is
        // static (world-anchored) so the bank does not crawl frame to frame.
        float shoreNoise = snoise(vec2(inWorldPos.x, inWorldPos.z) * 0.08);
        float shoreline = waterDepth + shoreNoise * 0.22;
        // Dry bank: the ribbon edge extends past the waterline; drop it.
        if (shoreline <= 0.0) discard;
        waterDepth = max(waterDepth, 0.0);
    }

    // ── Flow-advected ripples ────────────────────────────────────────────
    // Stream coordinate along the flow direction; advected at a speed driven
    // by the river's discharge (inFlowFactor 0..1).
    vec2 flowXZ = inFlowDir.xz;
    float flowCoord = dot(inWorldPos.xz, flowXZ) * 0.5;
    float flowSpeed = 0.2 + 0.8 * inFlowFactor;
    float ripplePhase = time * flowSpeed;

    float s1 = inArcLen * 0.05 - ripplePhase;
    float s2 = inArcLen * 0.11 - ripplePhase * 1.7;
    float ripple = snoise(vec2(flowCoord, s1));
    ripple += 0.5 * snoise(vec2(flowCoord * 2.3 + 7.0, s2));

    // Perturb the up-normal with the ripple gradient
    float dudv = 0.05;
    float rippleStrength = sceneBuffer.water.enabled > 0.5
        ? max(sceneBuffer.water.normalStrength, 1.0) : 1.5;
    vec2 grad = vec2(
        snoise(vec2(flowCoord, s1 + dudv)) - snoise(vec2(flowCoord, s1 - dudv)),
        snoise(vec2(s1, flowCoord + dudv)) - snoise(vec2(s1, flowCoord - dudv))
    ) * dudv * 0.6 * rippleStrength;
    vec3 N = normalize(inNormal + vec3(grad.x, 0.0, grad.y));

    vec3 V = normalize(sceneBuffer.cameras[0].position.xyz - inWorldPos);

    // ── Fresnel (Schlick) ────────────────────────────────────────────────
    float NdotV = max(dot(N, V), 0.0);
    float fresnelPower = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.fresnelPower : 3.0;
    float fresnelScale = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.fresnelScale : 1.2;
    float fresnel = clamp(pow(1.0 - NdotV, fresnelPower) * fresnelScale, 0.0, 1.0);

    // ── Sky reflection + sun specular ─────────────────────────────────────
    vec3 reflectDir = reflect(-V, N);
    vec3 skyRefl = skyEvaluate(reflectDir);
    vec3 sunDir = normalize(-sceneBuffer.directionalLight.direction.xyz);
    vec3 sunColor = sceneBuffer.directionalLight.color.rgb
                  * sceneBuffer.directionalLight.direction.w;
    vec3 H = normalize(V + sunDir);
    float specPower = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.sunSpecularPower : 32.0;
    float specIntensity = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.sunSpecularIntensity : 1.0;
    vec3 sunSpecular = pow(max(dot(N, H), 0.0), specPower) * sunColor * specIntensity;

    // ── Depth-driven absorption (Beer-Lambert) ───────────────────────────
    float night = clamp(sceneBuffer.directionalLight.skyParams.x, 0.0, 1.0);
    float bodyScale = mix(1.0, 0.08, night);
    vec3 shallowTint = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.shallowColor.rgb
        : vec3(0.16, 0.24, 0.22);
    vec3 deepTint = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.deepColor.rgb
        : vec3(0.03, 0.08, 0.10);
    float absorbDepth = sceneBuffer.water.enabled > 0.5
        ? max(sceneBuffer.water.deepColor.a, 0.5)
        : 1.5;
    float absorptionT = clamp(waterDepth / absorbDepth, 0.0, 1.0);
    vec3 waterColor = mix(shallowTint, deepTint, absorptionT) * bodyScale;

    // Compose
    vec3 color = mix(waterColor, skyRefl, fresnel) + sunSpecular;
    // Point/spot light streaks: tight glint on the ripple-perturbed normal,
    // using the same Forward+ light grid as terrain/scene.  Exponent 32
    // matches this pass's sun streak pow so both read consistently.
    color += evaluateForwardPlusLightsSpecular(inWorldPos, N, V, 32.0);
    // Subtle animated bed darkening from the ripple field
    color *= (1.0 - 0.15 * clamp(ripple * 0.5 + 0.5, 0.0, 1.0));

    // ── Shore foam / fade where the channel is shallow ────────────────────
    float foam = 1.0 - smoothstep(0.0, 0.35, waterDepth);
    vec3 foamColor = sceneBuffer.water.enabled > 0.5
        ? sceneBuffer.water.foamColor.rgb
        : vec3(0.85, 0.90, 0.92);
    color = mix(color, foamColor * bodyScale, foam * 0.55);

    float shoreFade = smoothstep(0.0, 0.35, waterDepth);
    float alpha = mix(0.88, 0.98, fresnel) * shoreFade;
    alpha = max(alpha, foam * 0.75);

    if (any(isnan(color)) || any(isinf(color))) color = vec3(0.0);
    color = clamp(color, vec3(0.0), vec3(65504.0));

    outColor = vec4(color, alpha);
}

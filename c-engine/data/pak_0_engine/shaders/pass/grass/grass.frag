#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// Grass blade shading (scene / G-buffer pass).
//
// Blades are thin, doubly-sided ribbons, so they are not shaded as flat
// geometry: the geometric normal is flipped toward the viewer (no back-face
// darkening), the normal is blended towards the tuft's clump normal with
// distance (a patch of grass reads as one fuzzy mass rather than thousands of
// cards), and a per-blade AO ramp darkens the roots.  The albedo is the ground
// colour the tuft grew out of (computed in the generator), which is what makes
// dry / green / sandy terrain carry matching grass hues.

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inTint;
layout(location = 3) in vec4 inMisc;
layout(location = 4) in vec3 inClumpNormal;
layout(location = 5) in float inSway;

layout(location = 0) out vec4 outColor;     // scene color (HDR, R16G16B16A16)
layout(location = 1) out vec2 outNormal;    // oct-encoded world normal (R16G16)
layout(location = 2) out vec4 outMaterial;  // r=roughness g=metallic b=ao a=ground flag
layout(location = 3) out vec4 outAlbedo;    // base albedo (R16G16B16A16)

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#include "../../includes/ibl_common.shader"
#include "../../includes/shadow.shader"
#include "../../includes/forwardplus.shader"
#include "../../includes/grass.shader"

// ENGINE_GRASS_DEBUG values (see VulkanGrassPass).
#define GRASS_DEBUG_COVERAGE 2
#define GRASS_DEBUG_ALBEDO   3
#define GRASS_DEBUG_SHAPE    4
#define GRASS_DEBUG_BANDS    5
#define GRASS_DEBUG_CLUMP    6
#define GRASS_DEBUG_SWAY     7

#define GRASS_ROUGHNESS     0.62
#define GRASS_MIN_ROUGHNESS 0.30
#define GRASS_SPEC_AA       0.45
// Distance over which the shading normal blends from the individual blade to the
// clump normal (the "one fuzzy mass" effect).
#define GRASS_MASS_NEAR     6.0
#define GRASS_MASS_FAR      26.0
#define GRASS_MASS_MAX      0.70
#define GRASS_MASS_MIN      0.50
// Distance over which the specular lobe switches to the clump normal: near the
// camera individual blades must keep their own sheen, far away the patch should
// flare as a whole.
#define GRASS_SPEC_NEAR     8.0
#define GRASS_SPEC_FAR      40.0

vec3 grassSampleEnvironment(vec3 dir, float lod) {
    dir = mat3(sceneBuffer.ibl.envRotation) * dir;
    return textureLod(sampler2D(textures[nonuniformEXT(sceneBuffer.ibl.environmentMapIndex)],
                                samplers[SAMPLER_LINEAR]),
                      directionToEquirectUv(dir),
                      clamp(lod, 0.0, sceneBuffer.ibl.environmentMapMaxLod))
        .rgb;
}

vec3 grassSampleIrradiance(vec3 dir) {
    dir = mat3(sceneBuffer.ibl.envRotation) * dir;
    return min(texture(samplerCube(cubeTextures[nonuniformEXT(sceneBuffer.ibl.irradianceMapIndex)],
                                   samplers[SAMPLER_LINEAR]),
                       normalize(dir))
                   .rgb,
               vec3(32.0));
}

vec3 grassSamplePrefilter(vec3 dir, float lod) {
    dir = mat3(sceneBuffer.ibl.envRotation) * dir;
    return textureLod(samplerCube(cubeTextures[nonuniformEXT(sceneBuffer.ibl.prefilterMapIndex)],
                                  samplers[SAMPLER_LINEAR]),
                      normalize(dir),
                      clamp(lod, 0.0, sceneBuffer.ibl.prefilterMapMaxLod))
        .rgb;
}

vec3 grassEvaluateSHIrradiance(vec3 N) {
    vec3 rN         = mat3(sceneBuffer.ibl.envRotation) * N;
    const float A0  = PI;
    const float A1  = 2.0 * PI / 3.0;
    const float Y00 = 0.282095;
    const float Y1x = 0.488603;
    vec3 irr        = vec3(0.0);
    irr += sceneBuffer.ibl.shL0_M0.rgb * A0 * Y00;
    irr += sceneBuffer.ibl.shL1_Mp1.rgb * A1 * Y1x * rN.x;
    irr += sceneBuffer.ibl.shL1_Mn1.rgb * A1 * Y1x * rN.y;
    irr += sceneBuffer.ibl.shL1_M0.rgb * A1 * Y1x * rN.z;
    return max(irr, vec3(0.0));
}

void main() {
    float bladeT   = inMisc.x;
    float coverage = inMisc.y;
    int   band     = int(inMisc.z);

    if (debugMode == GRASS_DEBUG_ALBEDO) {
        outColor    = vec4(inTint.rgb * inTint.a, 1.0);
        outNormal   = OctEncode(vec3(0.0, 1.0, 0.0));
        outMaterial = vec4(GRASS_ROUGHNESS, 0.0, 1.0, 0.0);
        outAlbedo   = vec4(inTint.rgb, 0.0);
        return;
    }
    if (debugMode == GRASS_DEBUG_COVERAGE) {
        outColor    = vec4(mix(vec3(1.0, 0.05, 0.05), vec3(0.1, 0.9, 0.1), coverage), 1.0);
        outNormal   = OctEncode(vec3(0.0, 1.0, 0.0));
        outMaterial = vec4(GRASS_ROUGHNESS, 0.0, 1.0, 0.0);
        outAlbedo   = vec4(coverage);
        return;
    }
    if (debugMode == GRASS_DEBUG_SHAPE) {
        outColor    = vec4(vec3(0.7 + 0.3 * bladeT), 1.0);
        outNormal   = OctEncode(vec3(0.0, 1.0, 0.0));
        outMaterial = vec4(GRASS_ROUGHNESS, 0.0, 1.0, 0.0);
        outAlbedo   = vec4(0.0);
        return;
    }
    if (debugMode == GRASS_DEBUG_BANDS) {
        vec3 bandColor[GRASS_BAND_COUNT] = vec3[](vec3(1.0, 0.15, 0.15),
                                                  vec3(0.15, 1.0, 0.15),
                                                  vec3(0.2, 0.4, 1.0),
                                                  vec3(1.0, 1.0, 0.2),
                                                  vec3(1.0, 0.2, 1.0));
        outColor    = vec4(bandColor[min(band, GRASS_BAND_COUNT - 1)], 1.0);
        outNormal   = OctEncode(vec3(0.0, 1.0, 0.0));
        outMaterial = vec4(GRASS_ROUGHNESS, 0.0, 1.0, 0.0);
        outAlbedo   = vec4(0.0);
        return;
    }
    if (debugMode == GRASS_DEBUG_CLUMP) {
        vec3  cn    = normalize(inClumpNormal);
        outColor    = vec4(cn * 0.5 + 0.5, 1.0);
        outNormal   = OctEncode(cn);
        outMaterial = vec4(GRASS_ROUGHNESS, 0.0, 1.0, 0.0);
        outAlbedo   = vec4(0.0);
        return;
    }
    if (debugMode == GRASS_DEBUG_SWAY) {
        float norm = clamp(inSway / 1.4, -1.0, 1.0);
        vec2  dir  = grassWindDirection();
        outColor    = vec4(vec3(0.5) + vec3(dir.x, norm, dir.y) * 0.45, 1.0);
        outNormal   = OctEncode(vec3(0.0, 1.0, 0.0));
        outMaterial = vec4(GRASS_ROUGHNESS, 0.0, 1.0, 0.0);
        outAlbedo   = vec4(0.0);
        return;
    }

    vec3 rawNormal  = normalize(inNormal);
    vec3 V          = normalize(sceneBuffer.cameras[0].position.xyz - inWorldPos);
    // Two-sided ribbon: never let the back face shade as dark geometry.
    vec3 faceNormal = dot(rawNormal, V) < 0.0 ? vec3(-rawNormal.x, rawNormal.y, -rawNormal.z) : rawNormal;
    vec3 clumpN     = length(inClumpNormal) > 1e-4 ? normalize(inClumpNormal) : vec3(0.0, 1.0, 0.0);

    float lodDist   = inMisc.w;
    float massBlend = mix(GRASS_MASS_MIN,
                          GRASS_MASS_MAX,
                          clamp((lodDist - GRASS_MASS_NEAR) / (GRASS_MASS_FAR - GRASS_MASS_NEAR),
                                0.0,
                                1.0));
    float specBlend = clamp(specNormalBlend, 0.0, 1.0)
                    * smoothstep(GRASS_SPEC_NEAR, GRASS_SPEC_FAR, lodDist);
    vec3  Ns        = normalize(mix(faceNormal, clumpN, specBlend));
    vec3  N         = normalize(mix(rawNormal, clumpN, massBlend));

    float roughness = GRASS_ROUGHNESS;
    float metallic  = 0.0;

    // Roots are shaded and slightly cooler, tips catch the light and warm up.
    float tipWeight = smoothstep(0.0, 1.0, bladeT);
    vec3  baseColor = inTint.rgb * inTint.a;
    baseColor *= mix(vec3(0.88, 0.91, 0.97), vec3(1.12, 1.16, 0.95), tipWeight);

    float NdotV = max(dot(N, V), 0.001);

    // AA the specular: a blade spans a couple of pixels, so its normal varies
    // wildly per pixel and an un-roughened GGX lobe shimmers.
    vec3  dSpecNdx  = dFdx(Ns);
    vec3  dSpecNdy  = dFdy(Ns);
    float specSigma = sqrt(0.5 * (dot(dSpecNdx, dSpecNdx) + dot(dSpecNdy, dSpecNdy)));
    float roughnessAA =
        sqrt(clamp(roughness * roughness + specSigma * GRASS_SPEC_AA,
                   roughness * roughness,
                   1.0));
    roughnessAA = max(roughnessAA, GRASS_MIN_ROUGHNESS);

    vec3  F0        = vec3(0.04);
    DirectionalLight dirLight = sceneBuffer.directionalLight;
    vec3 lightDir             = normalize(dirLight.direction.xyz);
    vec3 lightColor           = dirLight.color.rgb * dirLight.direction.w;
    vec3 L                    = -lightDir;
    vec3 H                    = normalize(V + L);
    float NdotL               = abs(dot(N, L));
    float HdotV               = max(dot(H, V), 0.0);
    float NdotVSpec           = max(dot(Ns, V), 0.001);

    vec4  shadowFull      = sampleShadowFull(inWorldPos, N);
    float contactShadow   = sampleContactShadow();
    vec3  shadow          = shadowFull.rgb * contactShadow;
    vec3  shadowCascade   = shadowFull.rgb;
    vec3  shadowDarkFactor = mix(vec3(1.0), vec3(1.0 - SHADOW_DARKNESS), vec3(1.0 - shadowCascade));
    shadowDarkFactor       = mix(shadowDarkFactor, vec3(1.0), smoothstep(0.3, 0.0, NdotL));

    float D         = DistributionGGX(Ns, H, roughnessAA);
    float G         = GeometrySmith(Ns, V, L, roughnessAA);
    vec3  F         = fresnelSchlick(HdotV, F0);
    float NdotLSpec = max(dot(Ns, L), 0.0);
    vec3  specular  = (D * G * F) / (4.0 * NdotVSpec * NdotLSpec + 0.0001);
    vec3  kS        = F;
    vec3  kD        = (1.0 - kS) * (1.0 - metallic);
    vec3  Lo        = (kD * baseColor / PI * NdotL + specular * NdotLSpec) * lightColor * shadow;

    vec3 ambientDiffuse  = vec3(0.03) * baseColor;
    vec3 ambientSpecular = vec3(0.0);
    if (sceneBuffer.ibl.enabled != 0u) {
        vec3  F_ibl            = fresnelSchlickRoughness(NdotV, F0, roughnessAA);
        vec3  R                = reflect(-V, Ns);
        float iblIntensity     = sceneBuffer.ibl.intensity;
        float iblSpecIntensity = sceneBuffer.ibl.specularIntensity;
        float maxLod           = sceneBuffer.ibl.prefilterMapMaxLod;
        float specLod          = sqrt(roughnessAA) * maxLod;

        if (sceneBuffer.ibl.prefilterMapIndex != 0u && sceneBuffer.ibl.brdfLutIndex != 0u) {
            vec3 prefilteredColor = grassSamplePrefilter(R, specLod);
            vec2 brdf = texture(sampler2D(textures[nonuniformEXT(sceneBuffer.ibl.brdfLutIndex)],
                                          samplers[SAMPLER_CLAMP_LINEAR]),
                                vec2(NdotVSpec, roughnessAA))
                            .rg;
            vec3  specFactor = F0 * brdf.x + brdf.y;
            vec3  kD_ibl     = (1.0 - specFactor) * (1.0 - metallic);

            ambientSpecular = prefilteredColor * specFactor * iblIntensity * iblSpecIntensity;

            vec3 irradiance;
            if (sceneBuffer.ibl.irradianceMapIndex != 0u)
                irradiance = grassSampleIrradiance(N);
            else if (sceneBuffer.ibl.hasSH != 0u)
                irradiance = grassEvaluateSHIrradiance(N);
            else
                irradiance = grassSampleEnvironment(N, sceneBuffer.ibl.environmentMapMaxLod);
            ambientDiffuse = kD_ibl * irradiance * baseColor / PI * iblIntensity;

            // Screen-space GI history (previous frame), same treatment as
            // scene.frag / azgaar_props.frag: mix over the IBL diffuse term,
            // gated by the estimate confidence.
            if (sceneBuffer.gi.giImageIndex != 0xFFFFFFFFu) {
                vec2 giUv = gl_FragCoord.xy / sceneBuffer.cameras[0].viewport;
                vec4 gi   = texture(
                    sampler2D(textures[nonuniformEXT(sceneBuffer.gi.giImageIndex)],
                              samplers[SAMPLER_LINEAR]),
                    giUv);
                ambientDiffuse =
                    mix(ambientDiffuse,
                        kD_ibl * gi.rgb * baseColor / PI * iblIntensity,
                        clamp(gi.a * sceneBuffer.gi.giIntensity, 0.0, 1.0));
            }
        }
    }

    // Per-blade AO only: screen-space AO is applied to the whole scene later
    // (composite pass), so multiplying it in here would double-count.
    float ao         = 0.55 + 0.45 * smoothstep(0.0, 0.65, bladeT);
    vec3  shadowFill = vec3(1.0 - SHADOW_DARKNESS) * (1.0 - shadowCascade) * 0.03;

    vec3 color =
        (ambientDiffuse + ambientSpecular) * ao * shadowDarkFactor + shadowFill + Lo;

    vec3 T_aniso = vec3(0.0);
    vec3 B_aniso = vec3(0.0);
    color += evaluateForwardPlusLights(inWorldPos,
                                       N,
                                       V,
                                       NdotV,
                                       F0,
                                       roughnessAA,
                                       metallic,
                                       baseColor,
                                       T_aniso,
                                       B_aniso,
                                       0.0);

    if (any(isnan(color)) || any(isinf(color))) color = vec3(0.0);
    color = clamp(color, vec3(0.0), vec3(65504.0));

    outColor    = vec4(color, 1.0);
    outNormal   = OctEncode(normalize(N));
    outMaterial = vec4(roughnessAA, metallic, 1.0, 0.0);
    outAlbedo   = vec4(baseColor, 0.0);
}

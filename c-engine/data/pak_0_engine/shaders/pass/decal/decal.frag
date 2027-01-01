#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#include "../../includes/terrain_surface.shader"
#include "../../includes/pom.shader"
#include "../../includes/shadow.shader"
#include "../../includes/forwardplus.shader"

#define DECAL_FLAG_GROUND_ONLY 1u
#define DECAL_FLAG_EMISSIVE    2u
#define DECAL_FLAG_ROAD        16u
#define DECAL_FLAG_SNOW_ONLY   32u
#define DECAL_FLAG_FOOTPRINT   64u

#define ROAD_POM_HEIGHT_SCALE (0.15 * (2048.0 / 7000.0))
#define ROAD_POM_FADE_START   10.0
#define ROAD_POM_FADE_END     20.0
#define ROAD_NORMAL_STRENGTH  2.0
#define ROAD_MIN_ROUGHNESS    0.60

struct DecalGpu {
    mat4 model;
    mat4 invModel;
    vec4 color;
    vec4 params0;
    vec4 params1;
    uvec4 params2;
    vec4 params3;
    vec4 params4;
};

layout(buffer_reference, std430) buffer DecalBufferRef {
    DecalGpu decals[];
};

layout(push_constant) uniform PushConstants {
    uint64_t decalsAddress;
    uint decalCount;
    uint depthIndex;
    uint normalsIndex;
    uint width;
    uint height;
    uint materialIndex;   // 0xffffffff = no ground mask
} pc;

layout(location = 0) flat in uint inDecalIndex;
layout(location = 1) in vec3 inCubeLocal;
layout(location = 0) out vec4 outColor;

vec4 proceduralCircle(vec2 uv) {
    vec2 p = uv * 2.0 - 1.0;
    float r = length(p);
    float ring = 1.0 - smoothstep(0.88, 0.98, r);
    float inner = smoothstep(0.55, 0.62, r);
    float a = ring * mix(0.22, 1.0, inner);
    return vec4(1.0, 1.0, 1.0, a);
}

vec4 proceduralFootprint(vec2 uv) {
    vec2 p = uv * 2.0 - 1.0;
    vec2 q = (p - vec2(0.0, 0.05)) / vec2(0.68, 0.90);
    float d = (length(q) - 1.0) * 0.68;
    float alpha = 1.0 - smoothstep(-0.04, 0.04, d);
    return vec4(1.0, 1.0, 1.0, alpha);
}

vec4 proceduralRoad(vec2 uv, vec2 uvScale) {
    float x = abs(uv.x * 2.0 - 1.0);
    float edge = 1.0 - smoothstep(0.62, 1.0, x);
    float stripe = fract(uv.y * uvScale.y);
    float grain = fract(sin(dot(floor(vec2(uv.x * 19.0, uv.y * uvScale.y * 7.0)), vec2(12.9898, 78.233))) * 43758.5453);
    float broken = mix(0.82, 1.0, grain) * (0.92 + 0.08 * sin(stripe * 6.28318));
    return vec4(1.0, 1.0, 1.0, edge * broken);
}

// R is the river ribbon/channel coverage in the shared near-field mask.
float roadRiverCoverage(vec2 worldXZ) {
    uint maskIndex = sceneBuffer.riverWetness.maskIndex;
    if (maskIndex == 0xFFFFFFFFu) return 0.0;
    vec4 bounds = sceneBuffer.riverWetness.bounds;
    if (bounds.z <= 0.0 || bounds.w <= 0.0) return 0.0;
    vec2 uv = (worldXZ - bounds.xy) / bounds.zw;
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return 0.0;
    return texture(sampler2D(textures[nonuniformEXT(maskIndex)],
                             samplers[SAMPLER_CLAMP_LINEAR]), uv).r;
}

mat3 roadTangentFrame(vec3 geomNormal, mat4 model) {
    vec3 N = normalize(geomNormal);
    vec3 T = mat3(model) * vec3(1.0, 0.0, 0.0);
    T -= N * dot(T, N);
    if (dot(T, T) < 1e-6) T = vec3(1.0, 0.0, 0.0) - N * N.x;
    T = normalize(T);
    vec3 B = normalize(cross(N, T));
    return mat3(T, B, N);
}

// Roads are composited after the terrain lighting pass. Shade the textured
// road here with the same sun/IBL/forward+ terms as the heightmap terrain so
// the POM normal and packed AO affect the final image, not just its UVs.
vec3 shadeRoad(vec3 worldPos, vec3 N, vec3 V, vec3 baseColor,
               float roughness, float ao) {
    float NdotV = max(dot(N, V), 0.001);
    const vec3 F0 = vec3(0.04);
    const float metallic = 0.0;

    DirectionalLight dirLight = sceneBuffer.directionalLight;
    vec3 L = -normalize(dirLight.direction.xyz);
    vec3 lightColor = dirLight.color.rgb * dirLight.direction.w;
    float NdotL = max(dot(N, L), 0.0);
    vec3 H = normalize(V + L);
    float D = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 specular = (D * G * F) / (4.0 * NdotV * NdotL + 0.0001);
    vec3 kD = vec3(1.0) - F;

    vec4 shadowFull = sampleShadowFull(worldPos, N);
    vec3 shadow = shadowFull.rgb * sampleContactShadow();
    float cascadeShadow = shadowFull.a;
    vec3 Lo = (kD * baseColor / PI + specular) * lightColor * NdotL * shadow;

    vec3 ambientDiffuse = vec3(0.0);
    vec3 ambientSpecular = vec3(0.0);
    if (sceneBuffer.ibl.enabled != 0u) {
        vec3 R = reflect(-V, N);
        float iblIntensity = sceneBuffer.ibl.intensity;
        float iblSpecIntensity = sceneBuffer.ibl.specularIntensity;
        float maxLod = sceneBuffer.ibl.prefilterMapMaxLod;
        float specLod = sqrt(roughness) * maxLod;
        if (sceneBuffer.ibl.prefilterMapIndex != 0u && sceneBuffer.ibl.brdfLutIndex != 0u) {
            vec3 prefilteredColor = textureLod(
                samplerCube(cubeTextures[nonuniformEXT(sceneBuffer.ibl.prefilterMapIndex)],
                            samplers[SAMPLER_LINEAR]),
                normalize(mat3(sceneBuffer.ibl.envRotation) * R),
                clamp(specLod, 0.0, maxLod)).rgb;
            vec3 irradiance;
            if (sceneBuffer.ibl.hasSH != 0u) {
                vec3 rN = mat3(sceneBuffer.ibl.envRotation) * N;
                const float A0 = PI, A1 = 2.0 * PI / 3.0;
                const float Y00 = 0.282095, Y1x = 0.488603;
                irradiance = sceneBuffer.ibl.shL0_M0.rgb * A0 * Y00;
                irradiance += sceneBuffer.ibl.shL1_Mp1.rgb * A1 * Y1x * rN.x;
                irradiance += sceneBuffer.ibl.shL1_Mn1.rgb * A1 * Y1x * rN.y;
                irradiance += sceneBuffer.ibl.shL1_M0.rgb * A1 * Y1x * rN.z;
                irradiance = max(irradiance, vec3(0.0));
            } else {
                irradiance = vec3(0.5);
            }
            float specBlend = clamp((roughness - 0.7) / 0.2, 0.0, 1.0);
            specBlend *= specBlend;
            vec3 specColor = mix(prefilteredColor, irradiance / PI, specBlend);
            vec2 brdf = texture(
                sampler2D(textures[nonuniformEXT(sceneBuffer.ibl.brdfLutIndex)],
                          samplers[SAMPLER_CLAMP_LINEAR]),
                vec2(NdotV, roughness)).rg;
            vec3 specFactor = F0 * brdf.x + brdf.y;
            ambientDiffuse = (vec3(1.0) - specFactor) * irradiance * baseColor / PI * iblIntensity;
            ambientSpecular = specColor * specFactor * iblIntensity * iblSpecIntensity;
        }
    }

    float shadowAmbientFade = mix(1.0 - SHADOW_DARKNESS, 1.0,
                                  mix(1.0, cascadeShadow, NdotL));
    vec3 color = (ambientDiffuse + ambientSpecular) * shadowAmbientFade + Lo;
    vec3 T_aniso = vec3(0.0);
    vec3 B_aniso = vec3(0.0);
    color += evaluateForwardPlusLights(worldPos, N, V, NdotV, F0, roughness,
                                       metallic, baseColor, T_aniso, B_aniso, 0.0);
    return color * ao;
}

void main() {
    ivec2 coord = ivec2(gl_FragCoord.xy);
    if (coord.x < 0 || coord.y < 0 || coord.x >= int(pc.width) || coord.y >= int(pc.height)) discard;

    DecalBufferRef decalBuffer = DecalBufferRef(pc.decalsAddress);
    DecalGpu d = decalBuffer.decals[inDecalIndex];
    uint flags = d.params2.x;
    uint textureIdRaw = d.params2.y;
    uint normalTextureIdRaw = d.params2.z;
    bool procedural = textureIdRaw == 0xffffffffu;
    bool roadDecal = (flags & DECAL_FLAG_ROAD) != 0u;
    bool proceduralRoadDecal = procedural && roadDecal && d.params1.y > 1.5;
    bool footprintDecal = (flags & DECAL_FLAG_FOOTPRINT) != 0u;
    bool texturedRoad = roadDecal && !procedural && normalTextureIdRaw != 0u &&
                        normalTextureIdRaw != 0xffffffffu;

    float depth = texelFetch(sampler2D(textures[nonuniformEXT(pc.depthIndex)], samplers[SAMPLER_NEAREST]), coord, 0).r;
    if (depth == 0.0) discard;

    vec2 uv = (vec2(coord) + 0.5) / vec2(pc.width, pc.height);
    vec2 unjitteredUv = uv + vec2(sceneBuffer.cameras[0].jitterX, sceneBuffer.cameras[0].jitterY);
    vec2 ndc = vec2(unjitteredUv.x * 2.0 - 1.0, 1.0 - unjitteredUv.y * 2.0);
    vec4 viewH = sceneBuffer.cameras[0].invProjection * vec4(ndc, depth, 1.0);
    vec3 viewPos = viewH.xyz / viewH.w;
    vec3 sceneRel = (sceneBuffer.cameras[0].invViewRender * vec4(viewPos, 1.0)).xyz;
    vec3 worldPos = anchorToWorld(sceneRel);

    vec3 centerRel = worldToAnchor(d.model[3].xyz);
    vec3 local = (d.invModel * vec4(sceneRel - centerRel, 0.0)).xyz;
    vec3 a = abs(local);
    if (any(greaterThan(a, vec3(1.0)))) discard;

    // Road pieces use a capsule in their local XZ frame. Real route joins
    // leave the caps open so the weighted road layer can blend the overlap;
    // artificial split-piece boundaries are clipped to avoid duplicate coverage.
    float roadRadial = abs(local.x);
    if (roadDecal) {
        const float eps = 1e-5;
        vec2 clipXZ = local.xz;
        float capExcess = max(abs(clipXZ.y) - d.params4.x, 0.0) * d.params4.y;
        roadRadial = sqrt(clipXZ.x * clipXZ.x + capExcess * capExcess);
        if (roadRadial > 1.0 + eps) discard;
        if (clipXZ.y + eps < d.params3.x * clipXZ.x + d.params3.y) discard;
        if (clipXZ.y - eps > d.params3.z * clipXZ.x + d.params3.w) discard;
    }

    // The road layer is composited over the scene, so depth testing alone
    // cannot keep it out of the river (or off a bridge deck).
    if (roadDecal && roadRiverCoverage(worldPos.xz) > 0.5) discard;

    vec3 worldN = vec3(0.0, 1.0, 0.0);
    if (pc.normalsIndex != 0xffffffffu) {
        vec2 enc = texelFetch(sampler2D(textures[nonuniformEXT(pc.normalsIndex)], samplers[SAMPLER_NEAREST]), coord, 0).rg;
        worldN = normalize(OctDecode(enc));
    }

    vec3 cameraRel = cameraAnchorPosition();
    vec3 cameraLocal = (d.invModel * vec4(cameraRel - centerRel, 0.0)).xyz;
    vec3 rayDirLocal = normalize(local - cameraLocal);
    vec3 absLocal = abs(inCubeLocal);
    vec3 faceNormalLocal;
    if (absLocal.x >= absLocal.y && absLocal.x >= absLocal.z) {
        faceNormalLocal = vec3(sign(inCubeLocal.x), 0.0, 0.0);
    } else if (absLocal.y >= absLocal.z) {
        faceNormalLocal = vec3(0.0, sign(inCubeLocal.y), 0.0);
    } else {
        faceNormalLocal = vec3(0.0, 0.0, sign(inCubeLocal.z));
    }
    if (dot(faceNormalLocal, rayDirLocal) <= 0.0) discard;

    if ((flags & DECAL_FLAG_GROUND_ONLY) != 0u && pc.normalsIndex != 0xffffffffu) {
        if (worldN.y < d.params0.y) discard;
    }
    if ((flags & DECAL_FLAG_GROUND_ONLY) != 0u && pc.materialIndex != 0xffffffffu) {
        float ground = texelFetch(sampler2D(textures[nonuniformEXT(pc.materialIndex)], samplers[SAMPLER_NEAREST]), coord, 0).a;
        if (ground < 0.5) discard;
    }

    float snowCoverage = 1.0;
    if ((flags & DECAL_FLAG_SNOW_ONLY) != 0u) {
        TerrainSurface ground = terrainSurface(worldPos, worldN, true, 0.0);
        snowCoverage = smoothstep(0.15, 0.65, ground.snowT);
        if (snowCoverage <= 0.001) discard;
    }

    vec2 duv = local.xz * 0.5 + 0.5;
    vec3 V = normalize(cameraRel - sceneRel);
    vec4 texel = vec4(0.0);
    float edge = 1.0;
    vec3 roadN = worldN;
    float roadRoughness = 0.9;
    float roadAo = 1.0;

    if (texturedRoad) {
        mat3 TBN = roadTangentFrame(worldN, d.model);
        vec3 viewTS = normalize(transpose(TBN) * V);
        vec2 roadUV = duv * d.params1.xy + d.params1.zw;
        vec2 ddx = dFdx(roadUV);
        vec2 ddy = dFdy(roadUV);
        float distanceToCamera = length(cameraRel - sceneRel);
        float fade = (1.0 - smoothstep(ROAD_POM_FADE_START, ROAD_POM_FADE_END, distanceToCamera)) *
                     (sceneBuffer.terrain.roadPomEnabled > 0.5 ? 1.0 : 0.0);
        vec3 hit = parallaxOcclusionMap(normalTextureIdRaw, SAMPLER_LINEAR,
                                        roadUV, viewTS, ROAD_POM_HEIGHT_SCALE,
                                        fade, ddx, ddy);
        texel = texture(sampler2D(textures[nonuniformEXT(textureIdRaw)], samplers[SAMPLER_LINEAR]), hit.xy);
        vec4 normalSample = texture(sampler2D(textures[nonuniformEXT(normalTextureIdRaw)], samplers[SAMPLER_LINEAR]), hit.xy);
        vec2 nxy = (normalSample.rg * 2.0 - 1.0) * ROAD_NORMAL_STRENGTH;
        vec3 normalT = normalize(vec3(nxy, sqrt(max(1.0 - dot(nxy, nxy), 0.0))));
        roadN = normalize(TBN * normalT);
        roadRoughness = clamp(texel.a, ROAD_MIN_ROUGHNESS, 1.0);
        roadAo = clamp(normalSample.b, 0.0, 1.0);
        roadAo *= 1.0 - 0.35 * clamp(0.5 - hit.z, 0.0, 0.5) * 2.0 * fade;
        edge = 1.0 - smoothstep(0.62, 1.0, roadRadial);
    } else if (procedural) {
        if (footprintDecal) {
            float remaining = d.params0.w - float(sceneBuffer.time) * 0.001;
            texel = proceduralFootprint(duv);
            texel.a *= smoothstep(0.0, 1.0, remaining);
            edge = 1.0;
        } else {
            texel = proceduralRoadDecal ? proceduralRoad(duv, d.params1.xy) : proceduralCircle(duv);
            if (!proceduralRoadDecal) {
                float distToEdge = min(min(1.0 - a.x, 1.0 - a.y), 1.0 - a.z);
                float feather = max(d.params0.z, 0.0001);
                edge = smoothstep(0.0, feather, distToEdge);
            }
        }
    } else {
        texel = texture(sampler2D(textures[nonuniformEXT(textureIdRaw)], samplers[SAMPLER_LINEAR]), duv * d.params1.xy);
        float distToEdge = min(min(1.0 - a.x, 1.0 - a.y), 1.0 - a.z);
        float feather = max(d.params0.z, 0.0001);
        edge = smoothstep(0.0, feather, distToEdge);
    }

    float alpha = clamp(texel.a * d.params0.x * d.color.a * edge * snowCoverage, 0.0, 1.0);
    if (texturedRoad) alpha = clamp(d.params0.x * d.color.a * edge, 0.0, 1.0);
    if (alpha <= 0.0001) discard;

    vec3 rgb;
    if (texturedRoad) {
        rgb = shadeRoad(worldPos, roadN, V, texel.rgb * d.color.rgb, roadRoughness, roadAo);
    } else {
        rgb = proceduralRoadDecal ? vec3(0.34, 0.24, 0.14) : clamp(texel.rgb * d.color.rgb, vec3(0.0), vec3(8.0));
        if (!proceduralRoadDecal && (flags & DECAL_FLAG_EMISSIVE) != 0u) rgb *= 2.0;
    }
    outColor = vec4(rgb, alpha);
}

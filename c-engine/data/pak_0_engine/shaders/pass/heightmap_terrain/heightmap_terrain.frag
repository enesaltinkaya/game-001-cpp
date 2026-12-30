#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// Fragment shader for the heightmap terrain pass.
//
// The ground's base colour / roughness / normal chain (tiled grass texture,
// biome tint, dry-turf patches, beach sand, slope + altitude cliff rock,
// climate snow line) lives in includes/terrain_surface.shader, shared with the
// grass pass so blades are tinted by (and thin out over) the exact surface they
// grow out of.  What stays here is everything that needs the rasterizer: the
// micro-band shading-normal perturbation, the PBR lighting, and the debug
// ramps.

layout(location = 0) in vec3 inNormal;
layout(location = 1) in vec3 inWorldPos;
layout(location = 2) in float inWetness;
layout(location = 3) in float inWaterY;

layout(location = 0) out vec4 outColor;     // scene color (HDR, R16G16B16A16)
layout(location = 1) out vec2 outNormal;    // oct-encoded world normal (R16G16)
layout(location = 2) out vec4 outMaterial;  // r=roughness g=metallic b=ao a=ground flag for decal pass (R8G8B8A8)
layout(location = 3) out vec4 outAlbedo;    // base albedo (R16G16B16A16)

// Push constants: identical layout to the vertex shader's HeightmapPC block
// (Vulkan requires compatible push constant declarations across stages; a
// separate smaller block here would read wireFrame/debugHeightRamp from
// offsets 0/4 — i.e. the tile origin — and force the red wireframe color).
layout(push_constant, std430) uniform HeightmapPC {
    vec4 tile;   // x = originX, y = originZ, z = sizeMeters, w = gridSegments
    vec4 flags;  // x = heightScale, y = texDim (TEX), z = wireFrame,
                 // w = debugHeightRamp
} pc;

// set1/binding0 is the tile's R32F height texture (bound for the coarse
// lattice pipes; nothing in this shader samples it any more — the river
// corridor mesh replaces the coarse lattice inside the channel).

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#include "../../includes/terrain_surface.shader"
#include "../../includes/shadow.shader"
#include "../../includes/forwardplus.shader"

// ── Lighting toggles (set to 0 to disable) ────────────────────────────
// Same rationale as the experimental pass: keep the full PBR spec terms on
// (the plates are mostly viewed at grazing angles but the GGX lobe there is
// acceptable with the grass albedo).
#define HEIGHTMAP_TERRAIN_ENABLE_SPECULAR 1

// ── Micro-band procedural normal perturbation ──────────────────────────
// Value noise in the 4-32 m band (octaves at 32/16/8/4 m). The geometry
// band baked into the height texture is limited to wavelengths >= 64 m
// (Nyquist-safe on the ring-0 lattice); everything shorter perturbs the
// shading normal only, so render/physics/CPU geometry all stay on the
// shared bilinear height surface. The 32 m / 16 m octaves carry the
// amplitudes they had in the old (aliased) geometry band, so the perceived
// surface roughness is unchanged.
// World-anchored and pure: no state, deterministic across frames/tiles.
// The cell hash is the project's fract-based hash() (see utils.shader) so it
// works with the project's shader front-end (no uintBitsFloat).
#define MICRO_NOISE_STRENGTH 0.45

// Synthetic "height" of the micro band (metres), used only for its slope.
float microBump(vec2 p) {
    return 0.5 * terrainMicroNoise(p / 32.0 + 11.17) + 0.25 * terrainMicroNoise(p / 16.0 + 5.93) +
           0.5 * terrainMicroNoise(p / 8.0 + 7.31) + 0.25 * terrainMicroNoise(p / 4.0 + 3.7);
}

// Grazing-aware octave fade, driven by the screen-space derivatives of the
// noise input (world XZ) — the same signal hardware mip-mapping uses.
//
// The old fade keyed off vertical pixels-per-metre at the fragment's
// distance, which ignores the view angle. At grazing angles the depth
// direction is heavily compressed toward the horizon, so a noise octave
// that looks resolvable by distance is actually sub-pixel on screen and the
// GGX lobe aliases it into the dark horizontal smudges. dFdx/dFdy of the
// world XZ position capture the TRUE on-screen sampling rate in both screen
// axes (including that compression), so an octave is only kept while its
// wavelength spans a few pixels in BOTH screen directions.
//
// `dpx`/`dpy` are the per-pixel rates of change of the noise input along the
// screen X / Y axes (world metres per pixel). An octave of wavelength
// `lambda` spans `lambda / dpx` (resp. `lambda / dpy`) pixels in that axis;
// it is resolvable only when both span >= ~2 px. Fade out below 2 px, ramp
// back to full amplitude by 8 px.
float octaveFade(float lambda, float dpx, float dpy) {
    float pxX = lambda / max(dpx, 1e-5);
    float pxY = lambda / max(dpy, 1e-5);
    return smoothstep(2.0, 8.0, min(pxX, pxY));
}

// Derivative-faded variant of microBump: each octave is only resolvable on
// screen while its wavelength spans a few pixels in both screen axes.
// Below ~2 px the octave is sub-pixel and pure aliasing — invisible in the
// diffuse term but amplified into smudges by the GGX specular lobe at
// grazing angles. Fade each octave out below 2 px, ramping back to full
// amplitude by 8 px.
float microBumpFaded(vec2 p, float dpx, float dpy) {
    return 0.5 * terrainMicroNoise(p / 32.0 + 11.17) * octaveFade(32.0, dpx, dpy) +
           0.25 * terrainMicroNoise(p / 16.0 + 5.93) * octaveFade(16.0, dpx, dpy) +
           0.5 * terrainMicroNoise(p / 8.0 + 7.31) * octaveFade(8.0, dpx, dpy) +
           0.25 * terrainMicroNoise(p / 4.0 + 3.7) * octaveFade(4.0, dpx, dpy);
}

// Large-wavelength shading relief (90-610 m).  Geometry detail stops at the
// 64 m fBm octave and the micro band fades out at distance, leaving far hills
// flat-shaded; this restores gentle ridge/gully shading without moving the
// surface.  Weights are metres so the finite-difference slopes are readable at
// distance (~0.05-0.10), and each octave fades out by its on-screen footprint.
float macroBumpFaded(vec2 p, float dpx, float dpy) {
    return 24.0 * terrainMicroNoise(p / 90.0 + 7.11) * octaveFade(90.0, dpx, dpy) +
           48.0 * terrainMicroNoise(p / 230.0 + 2.37) * octaveFade(230.0, dpx, dpy) +
           90.0 * terrainMicroNoise(p / 610.0 + 4.93) * octaveFade(610.0, dpx, dpy);
}

// Procedural turf grain (3-31 m) for the albedo.  The 4K grass detail texture
// tiles every 3.4 m, so past a few tens of metres it mips to an average colour;
// these world-anchored octaves keep the same fine mottling all the way to the
// horizon, each fading out by its on-screen footprint to avoid shimmer.
float turfGrainFaded(vec2 p, float dpx, float dpy) {
    return 0.42 * terrainMicroNoise(p / 31.0 + 4.1) * octaveFade(31.0, dpx, dpy) +
           0.34 * terrainMicroNoise(p / 15.0 + 9.7) * octaveFade(15.0, dpx, dpy) +
           0.28 * terrainMicroNoise(p / 7.0 + 17.3) * octaveFade(7.0, dpx, dpy) +
           0.20 * terrainMicroNoise(p / 3.0 + 27.9) * octaveFade(3.0, dpx, dpy) +
           0.14 * terrainMicroNoise(p / 1.5 + 3.3) * octaveFade(1.5, dpx, dpy);
}

void main() {
    // River-corridor pipe marks itself via pc.flags.x == 0 (heightScale is
    // unused by this shader).  At the outer margin and run ends its blend
    // fades to 0: discard those fragments so the coarse lattice underneath
    // stays visible with no z-fighting or shading seam.
    if (pc.flags.x < 0.5 && inWetness <= 0.001) discard;

    vec3 geometryNormal = normalize(inNormal);
    if (!gl_FrontFacing) geometryNormal = -geometryNormal;

    vec3 fragPos = inWorldPos;

    vec3 V = normalize(sceneBuffer.cameras[0].position.xyz - fragPos);

    // Ground material: the shared surface chain (see terrain_surface.shader).
    // River-corridor vertices carry the corridor blend in wetness (0 on the
    // plain terrain lattice, fading to 0 at the outer seam and run ends) and
    // the river's water surface height; resolve the submerged fraction per
    // pixel from the fragment's world height so the wet shoreline is smooth
    // instead of following the corridor grid's triangle rows.
    float corridor = clamp(inWetness, 0.0, 1.0);
    // Confine the dark wet-bed shading to just below the waterline so the
    // coarse bank above it is never painted into dark triangular wedges.
    float wet      = smoothstep(-0.35, 0.35, inWaterY - fragPos.y) * corridor;

    TerrainSurface surface = terrainSurface(fragPos, geometryNormal, gl_FrontFacing, corridor);
    vec3 baseColor         = surface.albedo;
    float roughness        = surface.roughness;
    vec3 N                 = surface.normal;

    // Near-camera river bank damp fringe: at grazing angles the high-res
    // corridor wet margin can be hidden behind the near bank rim, so darken
    // the visible bank around the nearest river centerline; surfaceY.y is
    // -1e5 when no river is near and surfaceY.zw is that centerline point.
    float localWaterY = sceneBuffer.water.surfaceY.y;
    if (localWaterY > -1000.0 &&
        length(sceneBuffer.cameras[0].position.xyz - fragPos) < 90.0 &&
        length(fragPos.xz - sceneBuffer.water.surfaceY.zw) < 25.0) {
        float above     = localWaterY - fragPos.y;
        float bankDamp  = smoothstep(-1.30, -0.20, above) *
                          (1.0 - smoothstep(-0.20, 0.25, above)) * 0.85;
        baseColor = mix(baseColor, baseColor * vec3(0.42, 0.37, 0.30), bankDamp);
    }

    // A narrow riparian fringe keeps the river from looking like a canal cut
    // through uniform biome sand.  It is strongest just above the waterline
    // and fades into the ordinary bank material a few metres inland.
    float bankHeight = fragPos.y - inWaterY;
    float riparian = corridor * smoothstep(-0.05, 0.35, bankHeight) *
                     (1.0 - smoothstep(1.4, 3.8, bankHeight));
    if (riparian > 0.001) {
        float bankNoise = 0.5 + 0.5 * terrainMicroNoise(fragPos.xz / 2.7 + 12.4);
        vec3 riparianColor = mix(vec3(0.10, 0.14, 0.055),
                                 baseColor * vec3(0.58, 0.82, 0.42), 0.62);
        riparianColor *= 0.82 + 0.30 * bankNoise;
        baseColor = mix(baseColor, riparianColor, riparian * 0.58);
        roughness = mix(roughness, 0.82, riparian * 0.45);
        surface.grassMask = max(surface.grassMask, riparian * 0.65);
    }

    // River-bed corridor material: wet gravel/sand.  wet is 1 on the carved
    // channel bed and fades to 0 on the banks.  Keep the geometry normal (no
    // grass normal bump) and darken the albedo so the bed reads as wet river
    // substrate through the translucent water.  Two pebble scales provide
    // close-up gravel grain without adding another texture or draw pass.
    if (wet > 0.001) {
        vec2 bedUV = fragPos.xz * (TERRAIN_GRASS_TILE * 2.5);
        vec3 gravel = sceneBuffer.terrain.sandAlbedoIndex != 0u
            ? texture(sampler2D(textures[nonuniformEXT(sceneBuffer.terrain.sandAlbedoIndex)],
                                samplers[SAMPLER_LINEAR]), bedUV).rgb
            : TERRAIN_FALLBACK_SAND_COLOR;
        float pebbleFine = terrainMicroNoise(fragPos.xz / 0.38 + 19.1);
        float pebbleMid  = terrainMicroNoise(fragPos.xz / 1.15 + 5.3);
        float pebble = 0.5 + 0.5 * (0.55 * pebbleFine + 0.45 * pebbleMid);
        vec3 wetColor = mix(gravel * vec3(0.38, 0.34, 0.27), vec3(0.09, 0.08, 0.06), 0.55);
        wetColor *= 0.72 + 0.48 * pebble;
        wetColor = mix(wetColor, wetColor * vec3(0.72, 0.80, 0.68),
                       smoothstep(0.10, 0.80, pebbleMid) * 0.25);
        baseColor = mix(baseColor, wetColor, wet * 0.90);
        roughness = mix(roughness, 0.24 + 0.16 * pebble, wet * 0.90);
        N = terrainSafeNormalize(mix(N, geometryNormal, wet * 0.90), geometryNormal);
        N = terrainSafeNormalize(N + vec3(pebbleFine, 0.0, pebbleMid) * (0.10 * wet),
                                 geometryNormal);
    }

    // Micro-band roughness: perturb the shading normal with the 4-16 m value
    // noise (finite differences, 0.5 m step).  Does not move geometry.
    //
    // Two guards keep the GGX lobe from turning this into visible smudges:
    //   1) octaveFade (screen-space derivatives): sub-pixel octaves are
    //      faded out so they don't alias into shimmer (grazing-aware).
    //   2) grazing gain: even a *resolvable* octave tilts the normal by
    //      several degrees, and at grazing angles the (Fresnel-dominant)
    //      specular lobe is hypersensitive to that tilt — it modulates the
    //      sky/sun reflection into the dark horizontal smudges. The tilt is
    //      only useful where the surface detail actually reads (steep view),
    //      so attenuate it to zero as the view goes grazing. Keyed on the
    //      geometry normal (stable, pre-perturbation) so it isn't circular.
    vec3 microN = vec3(0.0);
    {
        const float e = 0.5;
        vec2 p        = fragPos.xz;
        // True on-screen sampling rate of the noise input (metres/pixel),
        // in both screen axes — captures grazing-angle depth compression.
        float dpx = length(dFdx(p));
        float dpy = length(dFdy(p));
        float hC  = microBumpFaded(p, dpx, dpy);
        float hX  = microBumpFaded(p + vec2(e, 0.0), dpx, dpy);
        float hZ  = microBumpFaded(p + vec2(0.0, e), dpx, dpy);
        microN    = vec3((hC - hX) / e, 0.0, (hC - hZ) / e);

        // Macro band: same finite difference, larger wavelengths, so distant
        // terrain keeps readable relief after the micro octaves have faded.
        float mC = macroBumpFaded(p, dpx, dpy);
        float mX = macroBumpFaded(p + vec2(e, 0.0), dpx, dpy);
        float mZ = macroBumpFaded(p + vec2(0.0, e), dpx, dpy);
        vec3  macroN = vec3((mC - mX) / e, 0.0, (mC - mZ) / e);

        // Albedo grain: let the ground keep turf texture in the distance.
        // Only turf-derived surfaces get it (rock/snow/sand/desert are mostly
        // left alone by the grassMask weight and the explicit exclusion).
        float grain = turfGrainFaded(p, dpx, dpy);
        float turfW = smoothstep(0.02, 0.14, surface.grassMask) *
                      (1.0 - max(surface.snowT,
                                 max(surface.rockT, max(surface.beachT, surface.desertT))));
        // Use the same grain to break the colour into lush green vs sun-bleached
        // straw flecks: at distance this is what makes a turf surface read as
        // grass rather than a flat painted hillside.
        float gm = 0.5 + 0.5 * grain;
        vec3 strawTint = baseColor * vec3(1.12, 1.02, 0.78);
        vec3 lushTint  = baseColor * vec3(0.82, 1.06, 0.78);
        baseColor = mix(baseColor, mix(strawTint, lushTint, gm), 0.36 * turfW);
        baseColor *= 1.0 + 0.18 * grain * turfW;

        float gX = turfGrainFaded(p + vec2(e, 0.0), dpx, dpy);
        float gZ = turfGrainFaded(p + vec2(0.0, e), dpx, dpy);
        vec3  grainN = vec3((grain - gX) / e, 0.0, (grain - gZ) / e);

        float geomNdotV   = max(dot(geometryNormal, V), 0.0);
        float grazingGain = smoothstep(0.05, 0.30, geomNdotV);
        // The micro/grain bands are grazing-attenuated (their high-frequency
        // specular would smear), but the macro relief must survive: distant
        // hills are viewed almost edge-on, and fading it there is what left
        // them looking flat.
        N = terrainSafeNormalize(
            N + microN * MICRO_NOISE_STRENGTH * grazingGain +
                    grainN * 0.35 * turfW * grazingGain + macroN,
            N);
        if (!gl_FrontFacing) N = -N;
    }

    // ── Full PBR lighting (parity with terrain.frag / azgaar_terrain.frag) ──
    float NdotV = max(dot(N, V), 0.001);

    const vec3 F0        = vec3(0.04);
    const float metallic = 0.0;

    // Directional sun (Cook-Torrance GGX).
    DirectionalLight dirLight = sceneBuffer.directionalLight;
    vec3 lightDir             = normalize(dirLight.direction.xyz);
    vec3 lightColor           = dirLight.color.rgb * dirLight.direction.w;
    vec3 L                    = -lightDir;
    float NdotL               = max(dot(N, L), 0.0);

    vec3 specular = vec3(0.0);
    vec3 kD;
#if HEIGHTMAP_TERRAIN_ENABLE_SPECULAR
    vec3 H      = normalize(V + L);
    float HdotV = max(dot(H, V), 0.0);

    float D  = DistributionGGX(N, H, roughness);
    float G  = GeometrySmith(N, V, L, roughness);
    vec3 F   = fresnelSchlick(HdotV, F0);
    specular = (D * G * F) / (4.0 * NdotV * NdotL + 0.0001);
    kD       = vec3(1.0) - F;
#else
    kD = vec3(1.0);
#endif

    // Shadows: cascaded directional (objects/characters cast onto the terrain)
    // multiplied by screen-space contact shadows.
    vec4 shadowFull     = sampleShadowFull(fragPos, N);
    float contactShadow = sampleContactShadow();
    vec3 shadow         = shadowFull.rgb * contactShadow;
    float cascadeShadow = shadowFull.a;
    // Corridor bed vertices sit below the coarse shadow caster; keep their
    // self-shadow suppressed so wet bank margins do not turn into dark
    // triangular patches (rock/tree shadows still land on the water surface).
    if (pc.flags.x < 0.5) shadow = max(shadow, vec3(0.85));

    vec3 Lo = (kD * baseColor / PI + specular) * lightColor * NdotL * shadow;

    // Ambient / IBL — ambient comes exclusively from the IBL resource;
    // with IBL disabled there is no fill at all.
    vec3 ambientDiffuse  = vec3(0.0);
    vec3 ambientSpecular = vec3(0.0);
    if (sceneBuffer.ibl.enabled != 0u) {
        vec3 R                 = reflect(-V, N);
        float iblIntensity     = sceneBuffer.ibl.intensity;
        float iblSpecIntensity = sceneBuffer.ibl.specularIntensity;
        float maxLod           = sceneBuffer.ibl.prefilterMapMaxLod;
        float specLod          = sqrt(roughness) * maxLod;

        if (sceneBuffer.ibl.prefilterMapIndex != 0u && sceneBuffer.ibl.brdfLutIndex != 0u) {
            vec3 irradiance;
            if (sceneBuffer.ibl.hasSH != 0u) {
                vec3 rN         = mat3(sceneBuffer.ibl.envRotation) * N;
                const float A0  = PI, A1 = 2.0 * PI / 3.0;
                const float Y00 = 0.282095, Y1x = 0.488603;
                irradiance = sceneBuffer.ibl.shL0_M0.rgb * A0 * Y00;
                irradiance += sceneBuffer.ibl.shL1_Mp1.rgb * A1 * Y1x * rN.x;
                irradiance += sceneBuffer.ibl.shL1_Mn1.rgb * A1 * Y1x * rN.y;
                irradiance += sceneBuffer.ibl.shL1_M0.rgb * A1 * Y1x * rN.z;
                irradiance = max(irradiance, vec3(0.0));
            } else {
                irradiance = vec3(0.5);
            }

            vec3 prefilteredColor =
                textureLod(
                    samplerCube(cubeTextures[nonuniformEXT(sceneBuffer.ibl.prefilterMapIndex)],
                                samplers[SAMPLER_LINEAR]),
                    normalize(mat3(sceneBuffer.ibl.envRotation) * R),
                    clamp(specLod, 0.0, maxLod))
                    .rgb;

            const float BLEND_START = 0.7;
            const float BLEND_END   = 0.9;
            float specBlend =
                clamp((roughness - BLEND_START) / (BLEND_END - BLEND_START), 0.0, 1.0);
            specBlend *= specBlend;
            vec3 specColor = mix(prefilteredColor, irradiance / PI, specBlend);

            vec2 brdf = texture(sampler2D(textures[nonuniformEXT(sceneBuffer.ibl.brdfLutIndex)],
                                          samplers[SAMPLER_CLAMP_LINEAR]),
                                vec2(NdotV, roughness))
                            .rg;
            vec3 specFactor = F0 * brdf.x + brdf.y;
#if HEIGHTMAP_TERRAIN_ENABLE_SPECULAR
            ambientDiffuse  = (vec3(1.0) - specFactor) * irradiance * baseColor / PI * iblIntensity;
            ambientSpecular = specColor * specFactor * iblIntensity * iblSpecIntensity;
#else
            ambientDiffuse  = irradiance * baseColor / PI * iblIntensity;
            ambientSpecular = vec3(0.0);
#endif
        }
    }

    // Attenuate ambient in shadow so shadowed terrain isn't lit only by sky.
    float shadowAmbientFade = mix(1.0 - SHADOW_DARKNESS, 1.0, mix(1.0, cascadeShadow, NdotL));
    vec3 color = (ambientDiffuse + ambientSpecular) * shadowAmbientFade + Lo;

    // Forward+ point/spot lights (includes per-light specular BRDF).
#if HEIGHTMAP_TERRAIN_ENABLE_SPECULAR
    {
        vec3 T_aniso = vec3(0.0);
        vec3 B_aniso = vec3(0.0);
        color += evaluateForwardPlusLights(fragPos,
                                           N,
                                           V,
                                           NdotV,
                                           F0,
                                           roughness,
                                           metallic,
                                           baseColor,
                                           T_aniso,
                                           B_aniso,
                                           0.0);
    }
#endif

    // Debug: height ramp (periodic hue cycle, one full cycle per 256 m).
    if (pc.flags.w != 0.0) {
        float h = fragPos.y;
        color   = 0.5 + 0.5 * cos(6.2831853 * (h * (1.0 / 256.0) + vec3(0.0, 0.33, 0.67)));
    }

    if (pc.flags.z != 0.0) color = vec3(1.0, 0.0, 0.0);
    if (pc.flags.z != 0.0) {
        // Debug: corridor wetness ramp (red = wet, green = dry).
        outColor = vec4(clamp(inWetness, 0.0, 1.0), clamp(1.0 - inWetness, 0.0, 1.0), 0.0, 1.0);
        return;
    }

    if (any(isnan(color)) || any(isinf(color))) color = vec3(0.0);
    color = clamp(color, vec3(0.0), vec3(65504.0));

    outColor    = vec4(color, 1.0);
    outNormal   = OctEncode(normalize(N));
    outMaterial = vec4(roughness, 0.0, 1.0, 1.0);
    outAlbedo   = vec4(baseColor, 0.0);
}

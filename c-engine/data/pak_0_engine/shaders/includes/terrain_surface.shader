#ifndef TERRAIN_SURFACE_SHADER
#define TERRAIN_SURFACE_SHADER

/*
 * Shared ground-surface evaluation for the heightmap (Azgaar) terrain.
 * -------------------------------------------------------------------
 * The heightmap terrain fragment shader (pass/heightmap_terrain) and the
 * grass pass (pass/grass: blade tint + growth coverage, computed on the
 * compute shader for up to ~200k tufts per frame) must agree on what the
 * ground looks like at a world position: the blades are tinted by the exact
 * albedo they grow out of, and where that albedo is sand / rock / snow (or
 * sun-bleached straw) the turf thins out.
 *
 * So the whole base-colour chain lives here, evaluated as a pure function of
 * (world position, geometry normal) and free of screen-space derivatives:
 *   tiled grass albedo/normal  ->  biome tint  ->  dry-turf patches
 *   ->  beach sand  ->  slope/altitude cliff rock
 *   ->  noise-warped altitude/climate snow line (slope-gated)
 *
 * The terrain FS keeps everything that needs the rasterizer (the micro-band
 * normal perturbation, lighting, debug ramps); everything else is this file,
 * so the two consumers cannot drift apart.
 *
 * Requires utils.shader (hash) and globalset.shader (sceneBuffer, textures,
 * samplers) to be included first.
 */

// World-space tiling frequency for the grass texture (repeats per metre).
// Matches the regular terrain pass's DEFAULT_GRASS_DETAIL_TILE /
// TERRAIN_DETAIL_REFERENCE_METERS ratio and the experimental azgaar pass, so
// the grass reads at the same density on both backends.
#define TERRAIN_GRASS_TILE (2048.0 / 7000.0)

// Keep cliff detail at a 64 m world-space repeat. The previous 128 m repeat
// stretched the normal map into large, foil-like plates on steep faces.
#define TERRAIN_CLIFF_DETAIL_TILE 64.0
#define TERRAIN_CLIFF_TRIPLANAR_SCALE (1.0 / TERRAIN_CLIFF_DETAIL_TILE)
#define TERRAIN_CLIFF_UV_WARP_FREQUENCY 0.017
#define TERRAIN_CLIFF_UV_WARP_AMOUNT 0.32
// Packed maps already contain authored relief; do not boost XY a second time.
#define TERRAIN_SPLAT_NORMAL_STRENGTH 1.0

// Flat fallback albedo when no grass texture is registered (matches the
// engine's default ground green in HeightmapTerrain).
#define TERRAIN_FALLBACK_GRASS_COLOR vec3(0.36, 0.55, 0.28)
// Fallbacks when the snow / sand default albedo assets are unavailable —
// flat colours in the right hue so the climate bands still read.
#define TERRAIN_FALLBACK_SNOW_COLOR vec3(0.90, 0.92, 0.96)
#define TERRAIN_FALLBACK_SAND_COLOR vec3(0.76, 0.70, 0.55)

// Climate texture channel encodings (must match azgaarWorldPackClimateTexture):
//   R = temperature (deg C) + 64, G = precipitation, B = coast cells + 11,
//   A = biome id.  Biased unsigned encodes keep every channel monotonic so
//   bilinear filtering cannot ring across a sign change.
#define TERRAIN_CLIMATE_TEMP_BIAS 64.0
#define TERRAIN_CLIMATE_COAST_BIAS 11.0
// Biome id (FMG): 11 = Glacier.  Desert sand is driven by the blurred
// Hot/Cold-desert mask packed in the biome-colour texture's alpha.
#define TERRAIN_BIOME_GLACIER 11.0

// Sun-bleached straw (linear space; the grass albedo is sRGB-decoded).
// Warm golden, not near-white: the old (0.58, 0.50, 0.32) read as pale
// frost under dim light, especially once mixed flat over the grass texture.
#define TERRAIN_DRY_COLOR vec3(0.44, 0.35, 0.20)

// Warm brown tint applied to the default sand albedo in FMG desert biomes.
// The default sand texture is pale beach sand; multiplying keeps its grain
// while pulling it toward the brown desert sand the biome should read as.
#define TERRAIN_DESERT_SAND_TINT vec3(0.72, 0.56, 0.40)

// ── Turf (grass blade) density tuning ───────────────────────────────
// Each surface state keeps a floor: how much turf still grows there.
// 1 = full density, 0 = nothing grows.
#define TERRAIN_GRASS_DRY_FLOOR 0.22 // sun-bleached straw patches stay sparse
#define TERRAIN_GRASS_SAND_FLOOR 0.05 // beach sand: a few scattered blades
#define TERRAIN_GRASS_DESERT_FLOOR 0.03 // desert sand: sparse dry tufts only
#define TERRAIN_GRASS_SNOW_FLOOR 0.0  // snow cover: nothing shows through
#define TERRAIN_GRASS_ROCK_FLOOR 0.0  // bare rock: nothing to root in
// Blades are buried before the ground reaches full white: partial snowT (a
// dusted fringe) keeps green tufts instead of half-density white-tinted
// blades standing in the patch.  Density ramps from full at LO to the snow
// floor at HI.
#define TERRAIN_GRASS_SNOW_CUT_LO 0.15
#define TERRAIN_GRASS_SNOW_CUT_HI 0.55

struct TerrainSurface {
    vec3 albedo;    // ground base colour (linear)
    float roughness;
    vec3 normal;    // shading normal after grass / cliff normal mapping
                    // (the micro-band perturbation stays in the terrain FS)
    float grassMask; // 0..1 turf density for this surface state
    float dryMask;   // 0 green turf .. 1 sun-bleached straw
    float snowT;
    float rockT;
    float beachT;
    float desertT;   // 0 non-desert .. 1 FMG desert sand surface
};

// World-anchored value noise in [-1,1]. World-anchored + stateless -> stable
// across tiles/frames, and identical on the rasterizer and the compute
// pipeline (the grass generator runs it per tuft).
float terrainMicroNoise(vec2 p) {
    vec2 ip = floor(p);
    vec2 fp = p - ip;
    vec2 u  = fp * fp * (3.0 - 2.0 * fp);
    float a = hash(ip);
    float b = hash(ip + vec2(1.0, 0.0));
    float c = hash(ip + vec2(0.0, 1.0));
    float d = hash(ip + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y) * 2.0 - 1.0;
}

vec3 terrainSafeNormalize(vec3 v, vec3 fallback) {
    float len2 = dot(v, v);
    if (len2 <= 1e-8) return fallback;
    return v / sqrt(len2);
}

// Near-field river mask baked by the game. R is grass coverage; G is the
// wetness of the ground at the local river waterline.
float terrainRiverWetness(vec2 worldXZ) {
    uint maskIndex = sceneBuffer.riverWetness.maskIndex;
    if (maskIndex == 0xFFFFFFFFu) return 0.0;
    vec4 bounds = sceneBuffer.riverWetness.bounds;
    if (bounds.z <= 0.0 || bounds.w <= 0.0) return 0.0;
    vec2 uv = (worldXZ - bounds.xy) / bounds.zw;
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return 0.0;
    return texture(sampler2D(textures[nonuniformEXT(maskIndex)],
                             samplers[SAMPLER_CLAMP_LINEAR]), uv).g;
}

vec3 terrainTriplanarWeights(vec3 worldNormal, float sharpness) {
    vec3 w = abs(worldNormal);
    w      = pow(w, vec3(sharpness));
    return w / (w.x + w.y + w.z + 1e-6);
}

// Warp the cliff UVs in world space so a repeating rock tile cannot line up
// into rows and columns across a large cliff face. Albedo and normals share
// these UVs, so their detail stays registered.
vec2 terrainCliffUV(vec2 worldUV) {
    vec2 warp = vec2(
        terrainMicroNoise(worldUV * TERRAIN_CLIFF_UV_WARP_FREQUENCY + 3.1),
        terrainMicroNoise(worldUV * TERRAIN_CLIFF_UV_WARP_FREQUENCY + 8.7)) *
            TERRAIN_CLIFF_UV_WARP_AMOUNT;
    return worldUV * TERRAIN_CLIFF_TRIPLANAR_SCALE + warp;
}

mat3 terrainBuildTBN(vec3 geomNormal) {
    vec3 N = terrainSafeNormalize(geomNormal, vec3(0.0, 1.0, 0.0));
    vec3 T = vec3(1.0, 0.0, 0.0) - N * N.x;
    T      = terrainSafeNormalize(T, vec3(1.0, 0.0, 0.0));

    // Keep T, B, N right-handed (T × B = N), matching scene normal mapping.
    vec3 B = terrainSafeNormalize(cross(N, T), vec3(0.0, 0.0, 1.0));

    return mat3(T, B, N);
}

// Decode the packed RG normal without scaling XY before reconstructing Z.
// B is AO and A is displacement, so the Z component must be reconstructed.
vec3 terrainDecodePackedNormal(vec4 normalSample) {
    vec2 nxy = normalSample.rg * 2.0 - 1.0;
    // Compression can push RG outside the unit circle; clamp before Z reconstruction.
    nxy /= max(length(nxy), 1.0);
    float nz = sqrt(max(1.0 - dot(nxy, nxy), 0.0));
    return terrainSafeNormalize(
        vec3(nxy * TERRAIN_SPLAT_NORMAL_STRENGTH, nz), vec3(0.0, 0.0, 1.0));
}

// Decode each triplanar projection in its own tangent frame before blending.
// The RG channels of different projections do not share a tangent basis.
vec3 terrainCliffProjectionNormal(vec4 normalSample,
                                  vec3 tangent,
                                  vec3 bitangent,
                                  vec3 projectionNormal) {
    vec3 tangentNormal = terrainDecodePackedNormal(normalSample);
    return terrainSafeNormalize(
        tangent * tangentNormal.x + bitangent * tangentNormal.y + projectionNormal * tangentNormal.z,
        projectionNormal);
}

// Evaluate the ground surface at `worldPos` with geometry normal `geomNormal`.
// `frontFacing` is the rasterizer's gl_FrontFacing (pass true from compute,
// where no facing exists — nothing is back-facing there anyway).
TerrainSurface terrainSurface(vec3 worldPos, vec3 geomNormal, bool frontFacing, float riverCorridor) {
    TerrainSurface ts;

    vec3 geometryNormal = terrainSafeNormalize(geomNormal, vec3(0.0, 1.0, 0.0));
    if (!frontFacing) geometryNormal = -geometryNormal;

    // World-space tiled UV for the grass texture (stable across tiles).
    vec2 grassUV = worldPos.xz * TERRAIN_GRASS_TILE;

    uint grassAlbedo = sceneBuffer.terrain.grassAlbedoIndex;
    uint grassNormal = sceneBuffer.terrain.grassNormalIndex;

    vec3 baseColor;
    float roughness = 0.9;
    vec3 N          = geometryNormal;

    if (grassAlbedo != 0u) {
        // Default grass albedo (rgb) + roughness (a).
        vec4 a = texture(sampler2D(textures[nonuniformEXT(grassAlbedo)], samplers[SAMPLER_LINEAR]),
                         grassUV);
        baseColor = a.rgb;
        roughness = clamp(a.a, 0.04, 1.0);

        // Tangent-space normal mapping (trivial TBN, matches the regular
        // terrain pass for near-horizontal geometry). Grass detail fades out
        // as the slope becomes rock instead of fighting the cliff projection.
        if (grassNormal != 0u) {
            vec4 n = texture(
                sampler2D(textures[nonuniformEXT(grassNormal)], samplers[SAMPLER_LINEAR]),
                grassUV);
            vec3 tangentNormal = terrainDecodePackedNormal(n);
            float slope       = 1.0 - max(geometryNormal.y, 0.0);
            float grassDetail = 1.0 - smoothstep(0.1, 0.4, slope);
            mat3 TBN          = terrainBuildTBN(geometryNormal);
            vec3 mappedN      = terrainSafeNormalize(TBN * tangentNormal, geometryNormal);
            N                 = terrainSafeNormalize(mix(geometryNormal, mappedN, grassDetail),
                                                     geometryNormal);
            if (!frontFacing) N = -N;
        }
    } else {
        // No grass texture registered — fall back to a flat ground green.
        baseColor = TERRAIN_FALLBACK_GRASS_COLOR;
    }

    // ── Azgaar climate fields (workstream A) ─────────────────────────────
    // Static per-world textures (biome tint + temperature/precipitation/
    // coast/biome) sampled through the map-space UV derived from the terrain
    // bounds the game sets at world load.  Map +X is world -X and map +Y is
    // world -Z (azgaarMapToWorld), hence the mirrored formulation.
    uint biomeColorIndex = sceneBuffer.terrain.biomeColorIndex;
    uint climateIndex    = sceneBuffer.terrain.climateIndex;
    uint worldMaskIndex  = sceneBuffer.water.seaMaskIndex;
    vec2 mapExtent  = sceneBuffer.terrain.worldMax.xz - sceneBuffer.terrain.worldMin.xz;
    bool climateOn  = sceneBuffer.terrain.climateParams.w > 0.5 && biomeColorIndex != 0u &&
                     climateIndex != 0u && mapExtent.x > 1.0 && mapExtent.y > 1.0;
    vec4 climate    = vec4(0.0);
    vec4 climateNearest = vec4(0.0);
    vec2 mapUV      = vec2(0.0);
    if (mapExtent.x > 1.0 && mapExtent.y > 1.0) {
        mapUV = clamp(vec2((sceneBuffer.terrain.worldMax.x - worldPos.x) / mapExtent.x,
                           (sceneBuffer.terrain.worldMax.z - worldPos.z) / mapExtent.y),
                      0.0,
                      1.0);
    }
    float landMask  = smoothstep(0.0, 0.2, worldPos.y);  // sea level = 0 m
    float snowT     = 0.0;
    float beachT    = 0.0;
    float desertT   = 0.0;
    float glacierT  = 0.0;
    float biomeId   = 0.0;
    uint sandAlbedo = sceneBuffer.terrain.sandAlbedoIndex;
    uint snowAlbedo = sceneBuffer.terrain.snowAlbedoIndex;
    vec3 sandColor  = TERRAIN_FALLBACK_SAND_COLOR;

    if (climateOn) {
        // 1) Biome tint over the grass base — soft multiply keeps the grass
        // texture detail while the world reads as FMG's authored biome map.
        // Alpha carries the blurred Hot/Cold-desert mask (packed by
        // azgaarWorldPackBiomeColorTexture) so the sand swap below eases
        // across neighbouring texels instead of following the nearest-sampled
        // biome-id staircase.
        vec4 biomeSample = texture(
            sampler2D(textures[nonuniformEXT(biomeColorIndex)], samplers[SAMPLER_LINEAR]),
            mapUV);
        vec3 biomeT      = biomeSample.rgb;
        float desertMask = biomeSample.a;
        baseColor = mix(baseColor, baseColor * (biomeT * 2.0), 0.55);

        climate = texture(
            sampler2D(textures[nonuniformEXT(climateIndex)], samplers[SAMPLER_LINEAR]),
            mapUV);

        // Biome ids are discrete: sample nearest so bilinear filtering cannot
        // invent intermediate ids.  Reused by the snow section below.
        climateNearest = texture(
            sampler2D(textures[nonuniformEXT(climateIndex)], samplers[SAMPLER_NEAREST]),
            mapUV);
        biomeId = floor(climateNearest.a * 255.0 + 0.5);

        // FMG Hot/Cold desert biomes read as bare sand, not yellow-tinted
        // turf.  `desertMask` is the blurred biome mask (smooth over the
        // climate-grid blur width), shaped so the biome edge stays defined
        // while the transition eases; the blurred precipitation field still
        // gates the arid fringe (desert cells carry precipitation 0).
        float precipFrac = clamp(climate.g * 2.55, 0.0, 1.0);
        desertT = smoothstep(0.2, 0.8, desertMask) *
                  (1.0 - smoothstep(0.0, 0.02, precipFrac));
    }

    // The shared world mask carries authored glacier coverage in G. Sample it
    // independently of the climate kill switch so ice remains terrain-bound.
    if (worldMaskIndex != 0u && mapExtent.x > 1.0 && mapExtent.y > 1.0) {
        float glacierMask = texture(
            sampler2D(textures[nonuniformEXT(worldMaskIndex)], samplers[SAMPLER_LINEAR]),
            mapUV).g;
        glacierT = smoothstep(0.15, 0.85, glacierMask) * landMask;
    }

    // ── Turf colour variation (dry-grass patches) ───────────────
    // World-anchored value noise splits the ground into patches of dry straw
    // and surviving green turf, like a parched summer field.  Three layers
    // keep the patches from reading as flat blobs:
    //   - a domain warp (23 m noise bending the coordinates by ±9 m) makes
    //     the patch outlines ragged and wind-blown instead of smooth ovals;
    //   - 14/52/6 m octaves give the large patches fractal edges and a fine
    //     dither at the fringe;
    //   - low precipitation (climate G, 0..100 %) biases the mask toward dry,
    //     so arid areas stay parched rather than relying on noise alone.
    // The straw tint is a warm golden straw modulated by the grass albedo's
    // luminance, so it keeps the texture grain instead of replacing it with
    // a flat fill (the old flat mix + 4 m wobble was what read as white
    // frost patches).  World-anchored + stateless -> stable across tiles and
    // frames.  Inserted before the beach/cliff/snow swaps below so only the
    // grass base is affected.
    float dryMask = 0.0;
    {
        vec2 p = worldPos.xz;
        vec2 w = vec2(terrainMicroNoise(p / 23.0 + 2.3),
                      terrainMicroNoise(p / 23.0 + 7.9)) * 9.0; // ±9 m warp
        float n = 0.55 * terrainMicroNoise((p + w) / 14.0 + 31.7) +
                  0.30 * terrainMicroNoise((p - w) / 52.0 + 71.3) +
                  0.15 * terrainMicroNoise(p / 6.0 + 4.7);  // [-1,1]
        float g = 0.5 + 0.5 * n;

        // Large-scale composition (70-550 m wavelengths).  Past a few tens of
        // metres the 3.4 m grass detail texture mips to its average colour and
        // the near-field patch noise turns into soft blobs; these octaves keep
        // whole hillsides varied (straw vs green, brightness) all the way to
        // the horizon without any extra geometry.
        float macro = 0.50 * terrainMicroNoise(p / 73.0 + 11.3) +
                      0.30 * terrainMicroNoise(p / 211.0 + 5.9) +
                      0.20 * terrainMicroNoise(p / 530.0 + 23.1);  // [-1,1]
        float macro01 = 0.5 + 0.5 * macro;

        // climate.g is the UNORM precipitation byte (value 0..100), so the
        // fraction is climate.g * 255 / 100.
        float dryBias = climateOn
                            ? 0.12 * (1.0 - clamp(climate.g * 2.55, 0.0, 1.0))
                            : 0.0;
        dryMask = smoothstep(0.42, 0.72, g + (macro01 - 0.5) * 0.45 + dryBias);

        float texLum  = dot(baseColor, vec3(0.2126, 0.7152, 0.0722));
        vec3 dryColor = TERRAIN_DRY_COLOR * clamp(texLum / 0.35, 0.65, 1.4);
        float wobble  = 0.88 + 0.24 * (0.5 + 0.5 * terrainMicroNoise(p / 3.0 + 13.9));
        baseColor     = mix(baseColor, dryColor, dryMask) * wobble;
        baseColor *= mix(0.84, 1.16, macro01);
    }

    // 1b) Desert sand: FMG Hot/Cold desert biomes are bare sand, not
    // grass-textured ground tinted yellow.  Blend to the sand albedo tinted
    // warm brown; the texture keeps grain instead of replacing it with a
    // flat fill.  Runs before beach/cliff/snow so those still override.
    if (desertT > 0.001) {
        vec3 sandTex = sandAlbedo != 0u
                           ? texture(sampler2D(textures[nonuniformEXT(sandAlbedo)],
                                               samplers[SAMPLER_LINEAR]),
                                     grassUV)
                                 .rgb
                           : TERRAIN_FALLBACK_SAND_COLOR;
        baseColor = mix(baseColor, sandTex * TERRAIN_DESERT_SAND_TINT, desertT);
        roughness = mix(roughness, 0.92, desertT);
    }

    // 2) Beach band: low land near sea level becomes sand, with a darker
    // wet-sand strip right at the waterline.  Driven by the fragment's own
    // height (metres, 4 m grid), not the coarse climate grid.
    {
        float beachH = sceneBuffer.terrain.climateParams.z;
        if (beachH > 0.0) {
            // The sand band extends ~1.5 m below the waterline: the shallow
            // submerged shelf around beaches/ponds would otherwise keep the
            // grass tint (landMask cuts off underwater) and reads as a green
            // ring seen through the translucent water.
            float beachMask = smoothstep(-1.5, 0.2, worldPos.y);
            beachT = (1.0 - smoothstep(beachH * 0.24, beachH, worldPos.y)) * beachMask;
            float wetT = (1.0 - smoothstep(0.1, 1.2, worldPos.y)) * landMask;
            sandColor =
                sandAlbedo != 0u
                    ? texture(sampler2D(textures[nonuniformEXT(sandAlbedo)],
                                        samplers[SAMPLER_LINEAR]),
                              grassUV)
                          .rgb
                    : TERRAIN_FALLBACK_SAND_COLOR;
            baseColor = mix(baseColor, sandColor, beachT);
            baseColor = mix(baseColor, sandColor * 0.55, wetT);
        }
    }

    // Slope-based cliff texturing + altitude rock band.  The rock weight is
    // the max of the slope blend and a highland band (55%..85% of the world's
    // max land height), so exposed rock appears both on steep faces and on
    // high plateaus above the snowless tree line.
    float rockT = 0.0;
    {
        float slope      = 1.0 - max(dot(geometryNormal, vec3(0.0, 1.0, 0.0)), 0.0);
        float cliffBlend = smoothstep(0.1, 0.4, slope) * (1.0 - clamp(riverCorridor, 0.0, 1.0));
        float maxLandY   = sceneBuffer.terrain.worldMax.y;
        float rockAlt    = maxLandY > 1.0
                               ? smoothstep(0.55, 0.85, worldPos.y / maxLandY) * landMask
                               : 0.0;
        rockT            = max(cliffBlend, rockAlt);

        uint cliffAlbedoIdx = sceneBuffer.terrain.cliffAlbedoIndex;
        uint cliffNormalIdx = sceneBuffer.terrain.cliffNormalIndex;

        if (rockT > 0.01 && cliffAlbedoIdx != 0u && grassAlbedo != 0u) {
            // Triplanar sampling for cliff
            vec3 w   = terrainTriplanarWeights(geometryNormal, 4.0);
            vec2 uvX = terrainCliffUV(worldPos.zy);
            vec2 uvY = terrainCliffUV(worldPos.xz);
            vec2 uvZ = terrainCliffUV(worldPos.xy);

            vec4 aX = texture(
                sampler2D(textures[nonuniformEXT(cliffAlbedoIdx)], samplers[SAMPLER_LINEAR]),
                uvX);
            vec4 aY = texture(
                sampler2D(textures[nonuniformEXT(cliffAlbedoIdx)], samplers[SAMPLER_LINEAR]),
                uvY);
            vec4 aZ = texture(
                sampler2D(textures[nonuniformEXT(cliffAlbedoIdx)], samplers[SAMPLER_LINEAR]),
                uvZ);
            vec4 cliffAlbedoSample = aX * w.x + aY * w.y + aZ * w.z;

            // Blend albedo and roughness
            baseColor = mix(baseColor, cliffAlbedoSample.rgb, rockT);
            roughness = mix(roughness, clamp(cliffAlbedoSample.a, 0.04, 1.0), rockT);

            // Decode each projection in its own frame, then blend the resulting
            // world-space normals.  The packed texture stores XY in RG, AO in B
            // and displacement in A.
            if (cliffNormalIdx != 0u) {
                vec4 nX = texture(
                    sampler2D(textures[nonuniformEXT(cliffNormalIdx)], samplers[SAMPLER_LINEAR]),
                    uvX);
                vec4 nY = texture(
                    sampler2D(textures[nonuniformEXT(cliffNormalIdx)], samplers[SAMPLER_LINEAR]),
                    uvY);
                vec4 nZ = texture(
                    sampler2D(textures[nonuniformEXT(cliffNormalIdx)], samplers[SAMPLER_LINEAR]),
                    uvZ);

                float sx = signNotZero(geometryNormal.x);
                float sy = signNotZero(geometryNormal.y);
                float sz = signNotZero(geometryNormal.z);
                vec3 worldNX = terrainCliffProjectionNormal(
                    nX, vec3(0.0, 0.0, 1.0), vec3(0.0, -sx, 0.0), vec3(sx, 0.0, 0.0));
                vec3 worldNY = terrainCliffProjectionNormal(
                    nY, vec3(1.0, 0.0, 0.0), vec3(0.0, 0.0, -sy), vec3(0.0, sy, 0.0));
                vec3 worldNZ = terrainCliffProjectionNormal(
                    nZ, vec3(1.0, 0.0, 0.0), vec3(0.0, sz, 0.0), vec3(0.0, 0.0, sz));
                // Use a softer blend for normals than for albedo; sharp weights
                // let unrelated projections dominate on sloped faces.
                vec3 normalWeights = terrainTriplanarWeights(geometryNormal, 1.0);
                vec3 cliffWorldNormal = terrainSafeNormalize(
                    worldNX * normalWeights.x + worldNY * normalWeights.y +
                        worldNZ * normalWeights.z,
                    geometryNormal);

                N = terrainSafeNormalize(mix(N, cliffWorldNormal, rockT), geometryNormal);
            }
        }
    }

    // 3) Snow line — last so the peaks stay white over rock.  Three signals
    // combine so cover reads as alpine snow rather than temperature-grid
    // blotches:
    //   - FMG's cell temperature isotherm (already falls with altitude),
    //   - an explicit altitude band (58–86% of max land height, next to the
    //     rock band) so caps stay coherent on ridges even where the coarse
    //     climate grid is noisy,
    //   - a multi-octave world-anchored noise warp applied to the *threshold*
    //     (not the intensity), so the boundary is fractal/ragged,
    //   - a slope gate: snow lies on flats and is scoured off cliffs, letting
    //     the cliff rock blended above show through.
    // The Glacier biome is snow unconditionally; the small intensity wobble
    // at the end keeps full-snow areas from reading as a flat fill.
    if (climateOn) {
    // `climateNearest` / `biomeId` were sampled nearest in the climate block
    // above: bilinear-filtering discrete ids invents bogus intermediate
    // biomes, and Wetland (id 12) numerically outranks Glacier (id 11).
        float tempC   = climate.r * 255.0 - TERRAIN_CLIMATE_TEMP_BIAS;
        float snowLo  = sceneBuffer.terrain.climateParams.x;
        float snowHi  = sceneBuffer.terrain.climateParams.y;

        // Threshold warp: 18/70/280 m octaves, ±2.5 °C equivalent.  The same
        // warp shifts the altitude fraction so both lines break together.
        float warp = 0.45 * terrainMicroNoise(worldPos.xz / 18.0 + 3.1) +
                     0.35 * terrainMicroNoise(worldPos.xz / 70.0 + 17.4) +
                     0.20 * terrainMicroNoise(worldPos.xz / 280.0 + 41.9); // [-1,1]

        float snowTemp = 1.0 - smoothstep(snowLo, snowHi, tempC + warp * 2.5);

        float maxLandY = sceneBuffer.terrain.worldMax.y;
        float altSnow  = 0.0;
        if (maxLandY > 1.0) {
            float altFrac = worldPos.y / maxLandY + warp * 0.06;
            altSnow = smoothstep(0.58, 0.86, altFrac);
        }

        snowT = max(snowTemp, altSnow);
        snowT = max(snowT,
                    (biomeId > TERRAIN_BIOME_GLACIER - 0.5 &&
                     biomeId < TERRAIN_BIOME_GLACIER + 0.5) ? 1.0 : 0.0);
        snowT *= landMask;

        // Slope gate: snow accumulates on flats, not on cliff faces (slope 0 =
        // flat, 1 = vertical; the cliff rock blend starts at 0.1).
        float slope     = 1.0 - max(dot(geometryNormal, vec3(0.0, 1.0, 0.0)), 0.0);
        float snowSlope = 1.0 - smoothstep(0.18, 0.38, slope);
        snowT *= snowSlope;
        snowT *= 0.75 + 0.25 * (0.5 + 0.5 * terrainMicroNoise(worldPos.xz * 0.02));

        if (snowT > 0.004) {
            vec3 snowColor =
                snowAlbedo != 0u
                    ? texture(sampler2D(textures[nonuniformEXT(snowAlbedo)],
                                        samplers[SAMPLER_LINEAR]),
                              grassUV)
                          .rgb
                    : TERRAIN_FALLBACK_SNOW_COLOR;
            baseColor = mix(baseColor, snowColor, snowT);
            // Snow normal stays flat in v1 (micro-band noise still applies in
            // the terrain FS, which reads well on snow).
            N = normalize(mix(N, geometryNormal, snowT));
        }
    }

    // Authored glaciers use the same terrain surface, with a static blue-white
    // ice material and world-anchored variation rather than a separate mesh.
    if (glacierT > 0.001) {
        float iceNoise = 0.5 + 0.5 * terrainMicroNoise(worldPos.xz * 0.035);
        float iceCrack = smoothstep(0.72, 0.95,
                                    abs(terrainMicroNoise(worldPos.xz * 0.09)));
        vec3 iceColor = mix(vec3(0.06, 0.20, 0.34),
                            vec3(0.28, 0.55, 0.72), iceNoise);
        iceColor *= 1.0 - 0.22 * iceCrack;
        baseColor = mix(baseColor, iceColor, glacierT);
        N = terrainSafeNormalize(mix(N, geometryNormal, glacierT), geometryNormal);
        snowT = max(snowT, glacierT);
    }

    // The heightmap is also the seabed.  Do not leave the land material
    // chain active below the waterline: dry grass, rock and snow have bright
    // albedos that show through the translucent water from a distance.
    // Keep the shoreline transition, but use sand in the shallows and the
    // water's deep colour as the seabed gets deeper.
    float waterY      = sceneBuffer.water.surfaceY.x;
    float underwaterT = 0.0;
    if (sceneBuffer.water.enabled > 0.5) {
        underwaterT = 1.0 - smoothstep(waterY - 0.2, waterY, worldPos.y);
    }
    if (underwaterT > 0.001) {
        float depth  = max(waterY - worldPos.y, 0.0);
        float depthT = smoothstep(0.0, max(sceneBuffer.water.deepColor.a, 1.0), depth);
        vec3 seabedColor = mix(sandColor * 0.45, sceneBuffer.water.deepColor.rgb, depthT);
        baseColor = mix(baseColor, seabedColor, underwaterT);
        roughness = mix(roughness, 0.95, underwaterT);
        N         = terrainSafeNormalize(mix(N, geometryNormal, underwaterT), geometryNormal);

        // These masks describe land only.  Clearing them also keeps any
        // shared grass/material consumers from treating the seabed as land.
        dryMask = 0.0;
        beachT  = 0.0;
        rockT   = 0.0;
        snowT   = 0.0;
    }

    // Roughness follows the same material chain (snow smooth, sand rough).
    roughness = mix(roughness, 0.6, snowT);
    roughness = mix(roughness, 0.85, beachT);

    // Wet river banks are darker and glossy, with the dry micro-normal
    // flattened so the specular response reads as a water film.
    float riverWet = terrainRiverWetness(worldPos.xz);
    if (riverWet > 0.001) {
        baseColor *= mix(1.0, 0.58, riverWet);
        roughness = mix(roughness, 0.28, riverWet);
        N = terrainSafeNormalize(mix(N, geometryNormal, riverWet * 0.65), geometryNormal);
    }

    // ── Turf density ────────────────────────────────────────────
    // The blades grow out of this surface, so they thin out exactly where the
    // ground stops being soil: parched straw keeps a fraction, sand keeps a
    // scatter, rock and snow keep nothing, and nothing grows under water.
    float grassMask = 1.0;
    grassMask *= mix(1.0, TERRAIN_GRASS_DRY_FLOOR, dryMask);
    grassMask *= mix(1.0, TERRAIN_GRASS_SAND_FLOOR, beachT);
    grassMask *= mix(1.0, TERRAIN_GRASS_DESERT_FLOOR, desertT);
    grassMask *= mix(1.0, TERRAIN_GRASS_ROCK_FLOOR, rockT);
    grassMask *= mix(1.0, TERRAIN_GRASS_SNOW_FLOOR,
                     smoothstep(TERRAIN_GRASS_SNOW_CUT_LO, TERRAIN_GRASS_SNOW_CUT_HI, snowT));
    grassMask *= landMask;
    grassMask *= 1.0 - glacierT;
    grassMask *= mix(1.0, 0.25, riverWet);

    ts.albedo     = baseColor;
    ts.roughness  = roughness;
    ts.normal     = N;
    ts.grassMask  = grassMask;
    ts.dryMask    = dryMask;
    ts.snowT      = snowT;
    ts.rockT      = rockT;
    ts.beachT     = beachT;
    ts.desertT    = desertT;
    return ts;
}

#endif /* TERRAIN_SURFACE_SHADER */

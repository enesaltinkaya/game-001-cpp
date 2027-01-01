#include "azgaar/AzgaarHeightmapSource.h"
#include "azgaar/AzgaarSettlements.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"

// ── Deterministic value noise (world-anchored) ─────────────────────────────

// Geometry-band fBm: broad 128/64 m shapes.  The terrain lattice/physics
// sample the height grid at ~4 m, so shorter wavelengths would alias; the
// river bed adds its own 32/16/8 m relief inside the carved channel (see
// azgaarRiverBedDetail), resolved by the analytic water depth profile.
namespace game {
enum {
    AZGAAR_HM_DETAIL_OCTAVES = 2,
};

static const float azgaarHmDetailWavelengths[AZGAAR_HM_DETAIL_OCTAVES] = {128.0f, 64.0f};
static const float azgaarHmDetailAmplitudes[AZGAAR_HM_DETAIL_OCTAVES]  = {1.2f, 0.8f};

static u32 azgaarHmHash(u32 x, u32 y, u32 seed) {
    u32 h = x * 0x8da6b343u;
    h     = h * 1013904223u + y * 0xc2b2ae35u + seed;
    h     = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h     = (h ^ (h >> 12)) * 0x297a2d39u;
    h     = h ^ (h >> 15);
    return h;
}

// Hash lattice value noise, output in [-1, 1]. Lattice cells are 1 unit;
// callers pre-scale coordinates by 1/wavelength.
static float azgaarHmValueNoise(float x, float y, u32 seed) {
    i32 xi = static_cast<i32>(floorf(x));
    i32 yi = static_cast<i32>(floorf(y));
    float xf = x - static_cast<float>(xi);
    float yf = y - static_cast<float>(yi);
    float u  = xf * xf * (3.0f - 2.0f * xf);
    float v  = yf * yf * (3.0f - 2.0f * yf);

    u32 kx = static_cast<u32>(xi);
    u32 ky = static_cast<u32>(yi);
    float a = static_cast<float>(azgaarHmHash(kx, ky, seed));
    float b = static_cast<float>(azgaarHmHash(kx + 1, ky, seed));
    float c = static_cast<float>(azgaarHmHash(kx, ky + 1, seed));
    float d = static_cast<float>(azgaarHmHash(kx + 1, ky + 1, seed));
    a      *= 1.0f / 4294967295.0f;
    b      *= 1.0f / 4294967295.0f;
    c      *= 1.0f / 4294967295.0f;
    d      *= 1.0f / 4294967295.0f;

    float top    = a + (b - a) * u;
    float bottom = c + (d - c) * u;
    return 2.0f * (top + (bottom - top) * v) - 1.0f;
}

static float azgaarHmDetail(const AzgaarHeightmapSource* src, float wx, float wz) {
    float sum = 0.0f;
    for (i32 i = 0; i < AZGAAR_HM_DETAIL_OCTAVES; ++i) {
        float inv = 1.0f / azgaarHmDetailWavelengths[i];
        u32 seed  = src->noiseSeed + static_cast<u32>(i + 1) * 1013904223u;
        sum += azgaarHmDetailAmplitudes[i] * azgaarHmValueNoise(wx * inv, wz * inv, seed);
    }
    return sum;
}

// River-bed relief is deliberately separate from the large terrain detail
// band: wavelengths below 16 m would alias against the 4 m height lattice
// and form saw-tooth facets under the water.
static float azgaarRiverBedDetail(const AzgaarHeightmapSource* src,
                                  float wx, float wz, float carve) {
    if (carve <= 0.0f) return 0.0f;
    float channel = fminf(carve / 0.25f, 1.0f);
    float broad = azgaarHmValueNoise(wx / 32.0f, wz / 32.0f,
                                     src->noiseSeed + 0x9e3779b9u);
    float mid = azgaarHmValueNoise(wx / 16.0f, wz / 16.0f,
                                   src->noiseSeed + 0x85ebca6bu);
    return (broad * 0.15f + mid * 0.10f) * channel;
}

// ── HeightmapSource callbacks ──────────────────────────────────────────────

static float azgaarHeightmapNaturalHeight(const AzgaarHeightmapSource* src,
                                          float wx, float wz) {
    const AzgaarWorld* world = src->world;
    if (!world) return 0.0f;

    // World -> map pixels (inverse of azgaarMapToWorld).
    float mapX = static_cast<float>(world->widthPx) * 0.5f - wx / static_cast<float>(world->metersPerPixel);
    float mapY = static_cast<float>(world->heightPx) * 0.5f - wz / static_cast<float>(world->metersPerPixel);

    float h      = azgaarWorldSampleHeightSmooth(world, mapX, mapY);
    float meters = azgaarHeightToMeters(world, h);

    if (src->detailEnabled) {
        // Fade the detail out below ~-10 m so the deep seabed keeps the clean
        // FMG shelf (nobody walks there; the water surface hides it anyway).
        float fade = (meters + 10.0f) / 10.0f;
        if (fade < 0.0f) fade = 0.0f;
        else if (fade > 1.0f) fade = 1.0f;
        meters += azgaarHmDetail(src, wx, wz) * fade;
    }

    // D8 (workstream D): blend the (natural + detail) height toward each
    // nearby settlement's flatY LAST, so the plateau wins inside the
    // settlement radius and the ground under buildings is exactly flatY.
    // (If the detail ran after the plateau, its ±2 m noise would make the
    // houses float above the ground.)
    return azgaarSettlementsPlateauY(world, wx, wz, meters);
}

static float azgaarHeightmapNaturalHeightCallback(void* userData, float wx, float wz) {
    return azgaarHeightmapNaturalHeight((AzgaarHeightmapSource*)userData, wx, wz);
}

// Lake / sea bed carve.  Water is rendered as a flat plane at sea level, but
// the FMG height field only shelves gently below it and the detail noise ponds
// lowlands just under it, so the player can wade straight through lakes and
// shore shelves.  Carve a bank like the river channels: within
// kWaterBankFalloffM of the waterline the bed drops to kWaterBedDepthM below
// sea level, and any shallower seabed further out is flattened to that bed.
// Dry land is never touched and deeper natural seabed is never raised.
//
// The distance to the waterline is estimated from the local natural-height
// gradient: d = (seaLevel - y) / |grad y|.  That is exact for a locally linear
// shore and saturates at the full bed depth wherever the shore is farther than
// the falloff, so flat pond bottoms become properly deep too.  The gradient
// uses the FULL natural height (detail noise included): pond shorelines are
// shaped by that noise, not by the smooth FMG field.  Everything stays a pure
// function of (world, wx, wz), so tiles regenerate bit-identically.
static const float kWaterBedDepthM   = 4.0f;
static const float kWaterBankFalloffM = 16.0f;

static float azgaarWaterCarveHeight(const AzgaarHeightmapSource* src,
                                    float wx, float wz, float naturalY) {
    const AzgaarWorld* world = src->world;
    if (!world) return naturalY;
    const float seaLevel = azgaarSeaLevelMeters(world);
    if (naturalY >= seaLevel) return naturalY;                      // dry land
    if (naturalY <= seaLevel - kWaterBedDepthM) return naturalY;    // already deep

    const float s = 6.0f;  // >= one height lattice cell, so the bank resolves
    const float yxp = azgaarHeightmapNaturalHeight(src, wx + s, wz);
    const float yxm = azgaarHeightmapNaturalHeight(src, wx - s, wz);
    const float yzp = azgaarHeightmapNaturalHeight(src, wx, wz + s);
    const float yzm = azgaarHeightmapNaturalHeight(src, wx, wz - s);
    const float gx = (yxp - yxm) / (2.0f * s);
    const float gz = (yzp - yzm) / (2.0f * s);
    const float g2 = gx * gx + gz * gz;

    float d = kWaterBankFalloffM;  // flat spot: treat as far from any shore
    if (g2 > 1e-10f) {
        d = (seaLevel - naturalY) / sqrtf(g2);
        if (d < 0.0f) d = 0.0f;
    }
    float t = d / kWaterBankFalloffM;
    if (t > 1.0f) t = 1.0f;
    const float bed = seaLevel - kWaterBedDepthM * (t * t * (3.0f - 2.0f * t));
    return fminf(naturalY, bed);
}

static float azgaarHeightmapHeightAt(void* userData, float wx, float wz) {
    AzgaarHeightmapSource* src = (AzgaarHeightmapSource*)userData;
    const AzgaarWorld* world   = src->world;
    float naturalY = azgaarHeightmapNaturalHeight(src, wx, wz);

    // River channels (workstream C): blend toward a flow-smoothed bed
    // elevation precomputed in the immutable carve index.
    float meters = azgaarRiverCarveHeight(world, wx, wz, naturalY);
    float riverCarve = naturalY - meters;
    meters += azgaarRiverBedDetail(src, wx, wz, riverCarve);

    // Lakes / sea: carve a real bed last.  It only lowers terrain, so river
    // channels on dry land (clamped above sea level) are unaffected.
    return azgaarWaterCarveHeight(src, wx, wz, meters);
}

float azgaarHeightmapRenderHeightAt(void* userData, float wx, float wz) {
    AzgaarHeightmapSource* src = static_cast<AzgaarHeightmapSource*>(userData);
    if (!src || !src->world) return 0.0f;
    if (src->vtable.smoothHeights) return azgaarHeightmapHeightAt(userData, wx, wz);

    const float tileSize = HEIGHTMAP_TILE_SIZE_M;
    const i32 tileX = static_cast<i32>(floorf(wx / tileSize));
    const i32 tileZ = static_cast<i32>(floorf(wz / tileSize));
    const float originX = static_cast<float>(tileX) * tileSize;
    const float originZ = static_cast<float>(tileZ) * tileSize;
    const float step = tileSize / static_cast<float>(HEIGHTMAP_TEX - 1);

    float gx = (wx - originX) / step;
    float gz = (wz - originZ) / step;
    gx = fmaxf(0.0f, fminf(gx, static_cast<float>(HEIGHTMAP_TEX - 1)));
    gz = fmaxf(0.0f, fminf(gz, static_cast<float>(HEIGHTMAP_TEX - 1)));
    i32 x0 = static_cast<i32>(floorf(gx));
    i32 z0 = static_cast<i32>(floorf(gz));
    if (x0 >= HEIGHTMAP_TEX - 1) x0 = HEIGHTMAP_TEX - 2;
    if (z0 >= HEIGHTMAP_TEX - 1) z0 = HEIGHTMAP_TEX - 2;
    const float tx = gx - static_cast<float>(x0);
    const float tz = gz - static_cast<float>(z0);

    const float x00 = originX + static_cast<float>(x0) * step;
    const float x10 = originX + static_cast<float>(x0 + 1) * step;
    const float z00 = originZ + static_cast<float>(z0) * step;
    const float z10 = originZ + static_cast<float>(z0 + 1) * step;
    const float ha = azgaarHeightmapHeightAt(userData, x00, z00);
    const float hb = azgaarHeightmapHeightAt(userData, x10, z00);
    const float hc = azgaarHeightmapHeightAt(userData, x00, z10);
    const float hd = azgaarHeightmapHeightAt(userData, x10, z10);

    // The render IBO splits each cell along a--d: (a,c,d) above the diagonal
    // and (a,d,b) below it.  Match that interpolation, not bilinear filtering.
    if (tz > tx) return ha + (hc - ha) * tz + (hd - hc) * tx;
    return ha + (hb - ha) * tx + (hd - hb) * tz;
}

// ── Init ───────────────────────────────────────────────────────────────────

static u32 azgaarHeightmapSourceSeed(const char* name) {
    u32 h = 2166136261u; // FNV-1a
    if (name) {
        for (const char* p = name; *p; ++p) {
            h ^= static_cast<u32>(static_cast<unsigned char>(*p));
            h *= 16777619u;
        }
    }
    return h ? h : 1u;
}

void azgaarHeightmapSourceInit(AzgaarHeightmapSource* src,
                               AzgaarWorld* world,
                               const char* mapName) {
    src->world         = world;
    src->noiseSeed     = azgaarHeightmapSourceSeed(mapName);
    src->detailEnabled = true;
    src->vtable.heightAt = azgaarHeightmapHeightAt;
    src->vtable.userData = src;
    // The carved trough is already smooth (smoothstep falloff >= 8 m plus
    // along-flow bed smoothing); a tile blur lifted the rendered bed above
    // the water ribbon and broke the river into patches.
    src->vtable.smoothHeights = nullptr;
    azgaarRiverCarveBuild(world, azgaarHeightmapNaturalHeightCallback, src);
}}  // namespace game

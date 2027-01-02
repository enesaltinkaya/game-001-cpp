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

static i32 azgaarHeightmapFloorDiv(i32 value, i32 divisor) {
    i32 quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

static float azgaarHeightmapLatticeCoord(i32 value) {
    constexpr i32 perTile = HEIGHTMAP_TEX - 1;
    const i32 tile = azgaarHeightmapFloorDiv(value, perTile);
    const i32 local = value - tile * perTile;
    return static_cast<float>(tile) * HEIGHTMAP_TILE_SIZE_M +
           static_cast<float>(local) * (HEIGHTMAP_TILE_SIZE_M / static_cast<float>(perTile));
}

// Evaluate the four final grid values around one render-lattice cell.  The
// smoothing pass is separable, so a 4x4 exact-height patch is sufficient for
// the two by two filtered values; no resident tile is needed.
static void azgaarHeightmapLatticeCell(void* userData, i32 baseX, i32 baseZ,
                                       bool filtered, float out[2][2]) {
    if (!filtered) {
        out[0][0] = azgaarHeightmapHeightAt(
            userData, azgaarHeightmapLatticeCoord(baseX), azgaarHeightmapLatticeCoord(baseZ));
        out[0][1] = azgaarHeightmapHeightAt(
            userData, azgaarHeightmapLatticeCoord(baseX + 1), azgaarHeightmapLatticeCoord(baseZ));
        out[1][0] = azgaarHeightmapHeightAt(
            userData, azgaarHeightmapLatticeCoord(baseX), azgaarHeightmapLatticeCoord(baseZ + 1));
        out[1][1] = azgaarHeightmapHeightAt(
            userData, azgaarHeightmapLatticeCoord(baseX + 1), azgaarHeightmapLatticeCoord(baseZ + 1));
        return;
    }

    float h[4][4];
    for (i32 z = 0; z < 4; ++z) {
        const float wz = azgaarHeightmapLatticeCoord(baseZ + z - 1);
        for (i32 x = 0; x < 4; ++x) {
            h[z][x] = azgaarHeightmapHeightAt(
                userData, azgaarHeightmapLatticeCoord(baseX + x - 1), wz);
        }
    }

    float horizontal[4][2];
    float minHorizontal[4][2];
    for (i32 z = 0; z < 4; ++z) {
        for (i32 x = 0; x < 2; ++x) {
            const float left = h[z][x];
            const float center = h[z][x + 1];
            const float right = h[z][x + 2];
            horizontal[z][x] = (left + 2.0f * center + right) * 0.25f;
            minHorizontal[z][x] = std::min(left, std::min(center, right));
        }
    }

    for (i32 z = 0; z < 2; ++z) {
        for (i32 x = 0; x < 2; ++x) {
            const float original = h[z + 1][x + 1];
            const float localMin = std::min(minHorizontal[z][x],
                                            std::min(minHorizontal[z + 1][x], minHorizontal[z + 2][x]));
            float value = (horizontal[z][x] + 2.0f * horizontal[z + 1][x] +
                           horizontal[z + 2][x]) * 0.25f;
            if (original <= localMin) value = original;
            out[z][x] = value;
        }
    }
}

float azgaarHeightmapRenderHeightAt(void* userData, float wx, float wz) {
    AzgaarHeightmapSource* src = static_cast<AzgaarHeightmapSource*>(userData);
    if (!src || !src->world) return 0.0f;
    const bool filtered = src->vtable.smoothHeights != nullptr;
    if (filtered) {
        // Use the filtered physics grid whenever its tile is resident.  The
        // deterministic lattice fallback below covers unloaded tiles.
        if (engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
            ht && ht->source.userData == src) {
            return engine::heightmapTerrainSamplePhysics(ht, wx, wz);
        }
    }

    const float tileSize = HEIGHTMAP_TILE_SIZE_M;
    const i32 tileX = static_cast<i32>(floorf(wx / tileSize));
    const i32 tileZ = static_cast<i32>(floorf(wz / tileSize));
    const float originX = static_cast<float>(tileX) * tileSize;
    const float originZ = static_cast<float>(tileZ) * tileSize;

    float gx = (wx - originX) / tileSize * static_cast<float>(HEIGHTMAP_TEX - 1);
    float gz = (wz - originZ) / tileSize * static_cast<float>(HEIGHTMAP_TEX - 1);
    gx = fmaxf(0.0f, fminf(gx, static_cast<float>(HEIGHTMAP_TEX - 1)));
    gz = fmaxf(0.0f, fminf(gz, static_cast<float>(HEIGHTMAP_TEX - 1)));
    i32 x0 = static_cast<i32>(floorf(gx));
    i32 z0 = static_cast<i32>(floorf(gz));
    if (x0 >= HEIGHTMAP_TEX - 1) x0 = HEIGHTMAP_TEX - 2;
    if (z0 >= HEIGHTMAP_TEX - 1) z0 = HEIGHTMAP_TEX - 2;
    const float tx = gx - static_cast<float>(x0);
    const float tz = gz - static_cast<float>(z0);

    float cell[2][2];
    azgaarHeightmapLatticeCell(userData,
                               tileX * (HEIGHTMAP_TEX - 1) + x0,
                               tileZ * (HEIGHTMAP_TEX - 1) + z0,
                               filtered, cell);
    const float ha = cell[0][0];
    const float hb = cell[0][1];
    const float hc = cell[1][0];
    const float hd = cell[1][1];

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

// A one-cell binomial filter removes the remaining single-texel sawteeth
// without changing the tile resolution.  The halo is sampled from the pure
// source callback, so shared tile borders receive the same filtered values and
// the physics grid is resampled from this exact surface afterwards.
static void azgaarHeightmapSmoothHeights(void* userData,
                                         float* heights,
                                         u32 dim,
                                         float originX,
                                         float originZ,
                                         float sizeMeters) {
    if (dim < 3u) return;

    const u32 stride = dim + 2u;
    const float step = sizeMeters / static_cast<float>(dim - 1u);
    const size_t paddedCount = static_cast<size_t>(stride) * stride;
    const size_t horizontalCount = static_cast<size_t>(stride) * dim;

    // One allocation holds the padded input and the horizontal intermediates.
    // The inner loops use raw rows: bounds are needed only while filling the
    // one-cell halo, not for every filter tap.
    std::vector<float> scratch(paddedCount + 2u * horizontalCount);
    float* padded = scratch.data();
    float* horizontal = padded + paddedCount;
    float* minHorizontal = horizontal + horizontalCount;
    for (u32 z = 0; z < stride; ++z) {
        const float wz = originZ + (static_cast<float>(z) - 1.0f) * step;
        for (u32 x = 0; x < stride; ++x) {
            const bool inside = x > 0u && x + 1u < stride && z > 0u && z + 1u < stride;
            const float wx = originX + (static_cast<float>(x) - 1.0f) * step;
            padded[static_cast<size_t>(z) * stride + x] = inside
                ? heights[static_cast<size_t>(z - 1u) * dim + (x - 1u)]
                : azgaarHeightmapHeightAt(userData, wx, wz);
        }
    }

    // Horizontal [1 2 1]/4 pass, also reducing each row's three-tap minimum
    // for the local-bed guard in the vertical pass.
    for (u32 z = 0; z < stride; ++z) {
        const float* row = padded + static_cast<size_t>(z) * stride;
        float* out = horizontal + static_cast<size_t>(z) * dim;
        float* minOut = minHorizontal + static_cast<size_t>(z) * dim;
        const float left0 = row[0], center0 = row[1], right0 = row[2];
        out[0] = (left0 + 2.0f * center0 + right0) * 0.25f;
        minOut[0] = std::min(left0, std::min(center0, right0));
        for (u32 x = 1; x + 1u < dim; ++x) {
            const float left = row[x], center = row[x + 1u], right = row[x + 2u];
            out[x] = (left + 2.0f * center + right) * 0.25f;
            minOut[x] = std::min(left, std::min(center, right));
        }
        const float left1 = row[dim - 1u], center1 = row[dim], right1 = row[dim + 1u];
        out[dim - 1u] = (left1 + 2.0f * center1 + right1) * 0.25f;
        minOut[dim - 1u] = std::min(left1, std::min(center1, right1));
    }

    // Vertical [1 2 1]/4 pass, writing the final grid in place.
    for (u32 z = 0; z < dim; ++z) {
        const float* top = horizontal + static_cast<size_t>(z) * dim;
        const float* middle = top + dim;
        const float* bottom = middle + dim;
        const float* minTop = minHorizontal + static_cast<size_t>(z) * dim;
        const float* minMiddle = minTop + dim;
        const float* minBottom = minMiddle + dim;
        float* out = heights + static_cast<size_t>(z) * dim;
        for (u32 x = 0; x < dim; ++x) {
            const float* neighbourhood = padded + static_cast<size_t>(z) * stride + x;
            const float original = neighbourhood[stride + 1u];
            const float localMin = std::min(minTop[x], std::min(minMiddle[x], minBottom[x]));
            float filtered = (top[x] + 2.0f * middle[x] + bottom[x]) * 0.25f;
            // Do not lift a local bed minimum while smoothing its banks.
            if (original <= localMin) filtered = original;
            out[x] = filtered;
        }
    }
}

void azgaarHeightmapSourceInit(AzgaarHeightmapSource* src,
                               AzgaarWorld* world,
                               const char* mapName) {
    src->world         = world;
    src->noiseSeed     = azgaarHeightmapSourceSeed(mapName);
    src->detailEnabled = true;
    src->vtable.heightAt = azgaarHeightmapHeightAt;
    src->vtable.userData = src;
    src->vtable.smoothHeights = azgaarHeightmapSmoothHeights;
    azgaarRiverCarveBuild(world, azgaarHeightmapNaturalHeightCallback, src);
}}  // namespace game

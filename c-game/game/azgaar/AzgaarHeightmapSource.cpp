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

static float azgaarHeightmapHeightAt(void* userData, float wx, float wz) {
    AzgaarHeightmapSource* src = (AzgaarHeightmapSource*)userData;
    const AzgaarWorld* world   = src->world;
    float naturalY = azgaarHeightmapNaturalHeight(src, wx, wz);

    // River channels (workstream C): blend toward a flow-smoothed bed
    // elevation precomputed in the immutable carve index.
    float meters = azgaarRiverCarveHeight(world, wx, wz, naturalY);
    float riverCarve = naturalY - meters;
    meters += azgaarRiverBedDetail(src, wx, wz, riverCarve);
    return meters;
}

// One-time O(tex^2) smoothing of the carved river trough, run on the builder
// thread before physics resample.  Only the one-texel border halo is sampled
// from the pure source again, so neighbouring tiles get bit-identical edges.
static void azgaarHeightmapSmoothHeights(void* userData, float* heights,
                                         uint32_t tex, float originX,
                                         float originZ, float sizeMeters) {
    AzgaarHeightmapSource* src = (AzgaarHeightmapSource*)userData;
    const AzgaarWorld* world = src->world;
    if (!world || world->riverCarve.segs.empty() || tex < 3u) return;

    const uint32_t dim = tex + 2u;
    const float step = sizeMeters / (tex - 1u);
    std::vector<float> grid(static_cast<size_t>(dim) * dim);
    std::vector<float> tmp(static_cast<size_t>(dim) * dim);
    std::vector<uint8_t> mask(static_cast<size_t>(dim) * dim, 0u);
    std::vector<uint8_t> maskTmp(static_cast<size_t>(dim) * dim, 0u);

    for (uint32_t z = 0; z < dim; ++z) {
        float wz = originZ - step + static_cast<float>(z) * step;
        for (uint32_t x = 0; x < dim; ++x) {
            size_t idx = static_cast<size_t>(z) * dim + x;
            float wx = originX - step + static_cast<float>(x) * step;
            if (x == 0u || x == dim - 1u || z == 0u || z == dim - 1u) {
                grid[idx] = azgaarHeightmapHeightAt(src, wx, wz);
            } else {
                grid[idx] = heights[static_cast<size_t>(z - 1u) * tex + (x - 1u)];
            }
        }
    }

    // River mask from the sparse carve-index buckets: skip empty 64 m cells
    // so ~11% of grid points are queried rather than the whole tile.
    const AzgaarRiverCarveIndex& idx = world->riverCarve;
    i32 bx0 = static_cast<i32>(floorf((originX - idx.minX) / idx.cellSize)) - 1;
    i32 bx1 = static_cast<i32>(ceilf((originX - step + (dim - 1u) * step - idx.minX) / idx.cellSize)) + 1;
    i32 bz0 = static_cast<i32>(floorf((originZ - idx.minZ) / idx.cellSize)) - 1;
    i32 bz1 = static_cast<i32>(ceilf((originZ - step + (dim - 1u) * step - idx.minZ) / idx.cellSize)) + 1;
    if (bx0 < 0) bx0 = 0;
    if (bz0 < 0) bz0 = 0;
    if (bx1 >= static_cast<i32>(idx.cellsX)) bx1 = static_cast<i32>(idx.cellsX) - 1;
    if (bz1 >= static_cast<i32>(idx.cellsZ)) bz1 = static_cast<i32>(idx.cellsZ) - 1;
    for (i32 cz = bz0; cz <= bz1; ++cz) {
        for (i32 cx = bx0; cx <= bx1; ++cx) {
            size_t cell = static_cast<size_t>(cz) * idx.cellsX + static_cast<size_t>(cx);
            if (idx.cellStart[cell] == idx.cellStart[cell + 1u]) continue;
            float cellMinX = idx.minX + static_cast<float>(cx) * idx.cellSize;
            float cellMinZ = idx.minZ + static_cast<float>(cz) * idx.cellSize;
            i32 hx0 = static_cast<i32>(floorf((cellMinX - originX) / step)) + 1;
            i32 hx1 = static_cast<i32>(ceilf((cellMinX + idx.cellSize - originX) / step)) + 1;
            i32 hz0 = static_cast<i32>(floorf((cellMinZ - originZ) / step)) + 1;
            i32 hz1 = static_cast<i32>(ceilf((cellMinZ + idx.cellSize - originZ) / step)) + 1;
            if (hx0 < 0) hx0 = 0;
            if (hz0 < 0) hz0 = 0;
            if (hx1 >= static_cast<i32>(dim)) hx1 = static_cast<i32>(dim) - 1;
            if (hz1 >= static_cast<i32>(dim)) hz1 = static_cast<i32>(dim) - 1;
            for (i32 hz = hz0; hz <= hz1; ++hz) {
                for (i32 hx = hx0; hx <= hx1; ++hx) {
                    size_t hIdx = static_cast<size_t>(hz) * dim + hx;
                    float wx = originX - step + static_cast<float>(hx) * step;
                    float wz = originZ - step + static_cast<float>(hz) * step;
                    if (azgaarRiverCarveDepth(world, wx, wz) > 0.001f) mask[hIdx] = 1u;
                }
            }
        }
    }

    // Dilate the river mask by one texel so the bank margin is smoothed too.
    for (uint32_t z = 0; z < dim; ++z) {
        for (uint32_t x = 0; x < dim; ++x) {
            size_t idx = static_cast<size_t>(z) * dim + x;
            uint8_t m = mask[idx];
            if (x > 0u)  m |= mask[idx - 1u];
            if (x < dim - 1u) m |= mask[idx + 1u];
            maskTmp[idx] = m;
        }
    }
    for (uint32_t z = 0; z < dim; ++z) {
        for (uint32_t x = 0; x < dim; ++x) {
            size_t idx = static_cast<size_t>(z) * dim + x;
            uint8_t m = maskTmp[idx];
            if (z > 0u) m |= maskTmp[idx - dim];
            if (z < dim - 1u) m |= maskTmp[idx + dim];
            mask[idx] = m;
        }
    }

    // Separable [1,2,1]/4 Gaussian blur on the halo grid.
    for (uint32_t z = 0; z < dim; ++z) {
        size_t row = static_cast<size_t>(z) * dim;
        tmp[row] = grid[row];
        tmp[row + dim - 1u] = grid[row + dim - 1u];
        for (uint32_t x = 1u; x < dim - 1u; ++x) {
            tmp[row + x] = (grid[row + x - 1u] + 2.0f * grid[row + x] +
                            grid[row + x + 1u]) * 0.25f;
        }
    }
    for (uint32_t x = 0; x < dim; ++x) {
        grid[x] = tmp[x];
        grid[static_cast<size_t>(dim - 1u) * dim + x] = tmp[static_cast<size_t>(dim - 1u) * dim + x];
        for (uint32_t z = 1u; z < dim - 1u; ++z) {
            size_t idx = static_cast<size_t>(z) * dim + x;
            grid[idx] = (tmp[idx - dim] + 2.0f * tmp[idx] + tmp[idx + dim]) * 0.25f;
        }
    }

    for (uint32_t tz = 0; tz < tex; ++tz) {
        for (uint32_t tx = 0; tx < tex; ++tx) {
            size_t haloIdx = static_cast<size_t>(tz + 1u) * dim + (tx + 1u);
            if (mask[haloIdx]) {
                heights[static_cast<size_t>(tz) * tex + tx] = grid[haloIdx];
            }
        }
    }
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
    src->vtable.smoothHeights = azgaarHeightmapSmoothHeights;
    azgaarRiverCarveBuild(world, azgaarHeightmapNaturalHeightCallback, src);
}}  // namespace game

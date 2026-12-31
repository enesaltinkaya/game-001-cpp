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
// band.  The channel undulations (32/16/8 m) feed the analytic water depth
// profile, while the fade keeps the channel banks clean.
static float azgaarRiverBedDetail(const AzgaarHeightmapSource* src,
                                  float wx, float wz, float carve) {
    if (carve <= 0.0f) return 0.0f;
    float channel = fminf(carve / 0.25f, 1.0f);
    float broad = azgaarHmValueNoise(wx / 32.0f, wz / 32.0f,
                                     src->noiseSeed + 0x9e3779b9u);
    float mid = azgaarHmValueNoise(wx / 16.0f, wz / 16.0f,
                                   src->noiseSeed + 0x85ebca6bu);
    float fine = azgaarHmValueNoise(wx / 8.0f, wz / 8.0f,
                                    src->noiseSeed + 0xc2b2ae35u);
    return (broad * 0.15f + mid * 0.10f + fine * 0.06f) * channel;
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

    // River channels (workstream C): carve toward a shared centerline/bank
    // bed instead of subtracting a constant depth from the local terrain.
    // The natural callback deliberately excludes the river carve, avoiding
    // recursion while still including detail noise and settlement plateaus.
    float meters = azgaarRiverCarveHeight(world, wx, wz, naturalY,
                                          azgaarHeightmapNaturalHeightCallback, src);
    float riverCarve = naturalY - meters;
    meters += azgaarRiverBedDetail(src, wx, wz, riverCarve);
    return meters;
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
                               const AzgaarWorld* world,
                               const char* mapName) {
    src->world         = world;
    src->noiseSeed     = azgaarHeightmapSourceSeed(mapName);
    src->detailEnabled = true;
    src->vtable.heightAt = azgaarHeightmapHeightAt;
    src->vtable.userData = src;
}}  // namespace game

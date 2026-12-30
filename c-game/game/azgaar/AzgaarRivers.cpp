#include "azgaar/AzgaarRivers.h"
#include "azgaar/AzgaarWorld.h"
#include "ecs/Ecs.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include "ecs/system/transform/TransformComponent.h"
#include "renderer/decal/Decal.h"
#include "renderer/vulkan/scene/VulkanScene.h"
#include "renderer/vulkan/pass/azgaar_river/VulkanAzgaarRiverPass.h"
#include "renderer/vulkan/pass/grass/VulkanGrassPass.h"
#include "renderer/vulkan/pass/heightmap_terrain/VulkanHeightmapTerrainPass.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace game {
static vec3 Y_UP = {0.0f, 1.0f, 0.0f};

// One spatial-hash entry: a resampled river centerline point in world space.
// Kept parallel to AzgaarRiverNearHit (the query result type).
struct RiverHashPoint {
    float wx, wz;
    float tx, tz;
    u32   riverId;
    float widthM;
    float carveWidthM;
    float waterY;
};

// ── Azgaar rivers (workstream C) ────
// Builds, from the parsed AzgaarWorld rivers (section 32 metadata + section
// 5 SVG centerlines):
//   • a thin animated ribbon mesh uploaded to the azgaar_river pass
//   • a river-point spatial hash (10 m buckets) shared with riparian (B) and
//     bridges (E)
//   • a high-resolution river-bed corridor mesh near the camera (rendered by
//     the heightmap terrain pass) so the bed, banks and waterline are smooth
//   • a dark wet-earth ground strip via GROUND_ONLY decals (disabled by
//     default; the corridor mesh's wet material covers the banks)
// All of it is gated by the ENGINE_AZGAAR_RIVERS_DISABLED kill switch.

#define AZGAAR_RIVER_VERTS_PER_SAMPLE 2u   // left/right ribbon edges
#define AZGAAR_RIVER_INDICES_PER_SEGMENT 6u
#define AZGAAR_RIVER_WATER_DEPTH_MIN_M 0.45f
#define AZGAAR_RIVER_WATER_DEPTH_MAX_M 3.0f
#define AZGAAR_RIVER_RIBBON_WIDTH_SCALE 1.35f // covers the carved channel + shoreline-noise margin
#define AZGAAR_RIVER_BANK_FREEBOARD_M 0.35f   // water surface stays this far below the lower bank
#define AZGAAR_RIVER_BUCKET_M    10.0f   // hash bucket size
#define AZGAAR_RIVER_HASH_STRIDE 2u     // store every 2nd ribbon sample (~8 m)
#define AZGAAR_RIVER_STRIP_SPACING_M 80.0f // wet decal spacing
#define AZGAAR_RIVER_DECAL_MAX   2048u
#define AZGAAR_RIVER_DECALS_ENABLED 0 // wet-strip decals disabled; corridor wet material covers the banks

// High-resolution river-bed corridor (rendered by the heightmap terrain pass).
// Built only for rivers within this radius of the camera, at ~1 m along the
// flow and ~0.25 m across the channel.  The coarse terrain lattice stays at
// 8 m; the corridor mesh replaces it inside the river footprint near the
// camera, so the bed, banks and waterline are smooth without tessellating the
// whole world.
#define AZGAAR_RIVER_BED_RADIUS_M       120.0f
#define AZGAAR_RIVER_BED_REBUILD_M      80.0f
#define AZGAAR_RIVER_BED_LONG_SPACING_M 0.25f
#define AZGAAR_RIVER_BED_CROSS_SPACING_M 0.25f
#define AZGAAR_RIVER_BED_CROSS_MIN      8u
#define AZGAAR_RIVER_BED_CROSS_MAX      256u
// Corridor extends this far past the carved channel edge on each side.  Keep
// it a small absolute margin: widening the corridor proportionally to the
// channel (the old 20x half-width) pushed the column spacing out to several
// metres, leaving the bank and waterline as large sawtooth triangles.
#define AZGAAR_RIVER_BED_BANK_MARGIN_M  8.0f
#define AZGAAR_RIVER_BED_END_FADE_ROWS  16u   // blend to coarse terrain at run ends

// Near-field river-channel mask sampled by the grass generator.  The
// full-world vegetation clear mask texel is ~20 m, far coarser than a river,
// so its bilinear feather leaves blades standing in the water.  This mask
// rasterizes the carved channel footprint over the grass field at ~2 m texels
// and is re-centred as the field moves.
#define AZGAAR_RIVER_GRASS_MASK_DEFAULT_FIELD_M 1024.0f
#define AZGAAR_RIVER_GRASS_MASK_SLACK_M    128.0f  // covers field drift between rebuilds
#define AZGAAR_RIVER_GRASS_MASK_TEXEL_M    2.25f
#define AZGAAR_RIVER_GRASS_MASK_MIN_RES    256u
#define AZGAAR_RIVER_GRASS_MASK_MAX_RES    2048u
#define AZGAAR_RIVER_GRASS_MASK_REBUILD_M  64.0f

// World-space centerline cache, built once at init.  The river centerline is
// already resampled at 4 m spacing by azgaarRiverSmoothCenterline; keeping
// world XZ + cumulative arc length here avoids re-converting all points on
// every ribbon resample and every near-camera bed rebuild.
struct RiverCenterlineCache {
    std::vector<float> wx, wz, cum;
    // Water surface sampled along the ribbon (arc length -> surface height),
    // so the river-bed corridor's wet material follows the exact water plane
    // the ribbon renders instead of re-deriving it from the local bed.
    std::vector<float> waterS, waterY;
    float totalLen = 0.0f;
    float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;
};

// ── Growable CPU arrays ─────────────────────────────────────────────────
static std::vector<engine::SceneVertex> g_verts;
static size_t g_vertCount, g_vertCap;
static std::vector<u32> g_indices;
static size_t g_idxCount, g_idxCap;
static std::vector<engine::HeightmapRiverVertex> g_bedVerts;
static std::vector<u32> g_bedIndices;
static size_t g_bedVertCount, g_bedIdxCount;
static std::vector<RiverHashPoint> g_hashPts;
static size_t g_hashCount, g_hashCap;
static std::vector<RiverCenterlineCache> g_centerlines;
static const AzgaarWorld* g_riverWorld = nullptr;
static float (*g_riverGroundAt)(void*, float, float) = nullptr;
static void* g_riverGroundUserData = nullptr;
static bool   g_bedAnchorValid = false;
static bool   g_bedBuiltWithHt = false;
static float  g_bedAnchorX = 0.0f, g_bedAnchorZ = 0.0f;
static std::vector<u8> g_grassMask;
static bool   g_grassMaskValid = false;
static float  g_grassMaskAnchorX = 0.0f, g_grassMaskAnchorZ = 0.0f;

static void growVerts(size_t need) {
    if (need <= g_vertCap) return;
    size_t cap = g_vertCap ? g_vertCap : 4096u;
    while (cap < need) cap *= 2u;
    g_verts.resize(cap);
    g_vertCap = cap;
}
static void growIndices(size_t need) {
    if (need <= g_idxCap) return;
    size_t cap = g_idxCap ? g_idxCap : 8192u;
    while (cap < need) cap *= 2u;
    g_indices.resize(cap);
    g_idxCap = cap;
}
static void growHash(size_t need) {
    if (need <= g_hashCap) return;
    size_t cap = g_hashCap ? g_hashCap : 4096u;
    while (cap < need) cap *= 2u;
    g_hashPts.resize(cap);
    g_hashCap = cap;
}

// A single resampled centerline sample (world space).
struct RiverSample {
    float wx, wy, wz;
    float tx, tz;   // unit flow direction (source → mouth)
    float arcLen;   // cumulative arc length in metres
    float widthM;   // metadata ribbon width (used by the river-point hash)
    float ribbonWidthM; // carved channel width (>= AZGAAR_RIVER_MIN_CARVE_WIDTH_M)
    float bedY;     // carved channel bed height (before freeboard)
    float bankY;    // lower of the two channel-edge bank heights
    float waterDepth; // target water depth above the bed
};

// Miter-limited offset for the water ribbon.  A plain perpendicular offset
// folds the left/right edges through each other at sharp bends; those folded
// quads overlap and alpha-blend into pale triangular wedges.  The bed corridor
// already uses this join, so the water and terrain share the same bend shape.
static void riverRibbonMiterAt(const RiverSample* samples, u32 k, u32 n,
                               float* outX, float* outZ) {
    const RiverSample* s = &samples[k];
    u32 prev = k > 0u ? k - 1u : 0u;
    u32 next = k + 1u < n ? k + 1u : k;

    float ax = s->wx - samples[prev].wx;
    float az = s->wz - samples[prev].wz;
    if (k == 0u) {
        ax = samples[next].wx - s->wx;
        az = samples[next].wz - s->wz;
    }
    float bx = samples[next].wx - s->wx;
    float bz = samples[next].wz - s->wz;
    if (k + 1u >= n) {
        bx = s->wx - samples[prev].wx;
        bz = s->wz - samples[prev].wz;
    }
    float alen = sqrtf(ax * ax + az * az);
    float blen = sqrtf(bx * bx + bz * bz);
    if (alen > 1e-6f) { ax /= alen; az /= alen; }
    else { ax = s->tx; az = s->tz; }
    if (blen > 1e-6f) { bx /= blen; bz /= blen; }
    else { bx = ax; bz = az; }

    float p0x = -az, p0z = ax;
    float p1x = -bz, p1z = bx;
    float mx = p0x + p1x, mz = p0z + p1z;
    float ml = sqrtf(mx * mx + mz * mz);
    if (ml <= 1e-6f) {
        *outX = p0x;
        *outZ = p0z;
        return;
    }
    mx /= ml;
    mz /= ml;
    float mdot = mx * p0x + mz * p0z;
    float miterScale = 1.0f / fmaxf(mdot, 0.3f);
    *outX = mx * miterScale;
    *outZ = mz * miterScale;
}

// ── Hash storage (sparse) ───────────────────────────────────────────────
// The world spans hundreds of km, so a dense numBX*numBY grid would be
// gigabytes.  Instead: a compact list of DISTINCT buckets + an open
// addressing map from packed (by,bx) key → compact index.  g_hashPts stays
// bucket-sorted; g_bucketStart holds start offsets (size = distinct+1).
static std::vector<u64> g_bucketKeys;      // one packed (by,bx) key per distinct bucket
static u32              g_bucketCount;     // number of distinct buckets
static std::vector<u32> g_bucketStart;     // start offsets into g_hashPts (size = distinct+1)
static std::vector<u64> g_bucketMap;       // open-addressing key table
static std::vector<u8>  g_mapUsed;         // per-slot used flag (so key == 0 is representable)
static std::vector<u32> g_bucketMapIdx;    // compact bucket index per occupied slot
static size_t g_mapCap;        // power-of-two table size
static bool   g_hashReady;

static u64 packBucket(int by, int bx) {
    // Two's-complement via u32 cast so negative coordinates pack correctly.
    return (static_cast<u64>(static_cast<u32>(static_cast<int32_t>(by))) << 32) | static_cast<u32>(static_cast<int32_t>(bx));
}

static u32 bucketLookup(u64 key) {
    if (g_mapUsed.empty() || g_mapCap == 0) return 0xFFFFFFFFu;
    size_t idx = static_cast<size_t>((key * 0x9E3779B97F4A7C15ULL) & static_cast<u64>(g_mapCap - 1));
    while (g_mapUsed[idx]) {
        if (g_bucketMap[idx] == key) return g_bucketMapIdx[idx];
        idx = (idx + 1) & (g_mapCap - 1);
    }
    return 0xFFFFFFFFu;
}

static void bucketInsert(u64 key, u32 compactIdx) {
    size_t idx = static_cast<size_t>((key * 0x9E3779B97F4A7C15ULL) & static_cast<u64>(g_mapCap - 1));
    while (g_mapUsed[idx]) {
        if (g_bucketMap[idx] == key) { g_bucketMapIdx[idx] = compactIdx; return; }
        idx = (idx + 1) & (g_mapCap - 1);
    }
    g_bucketMap[idx] = key;
    g_bucketMapIdx[idx] = compactIdx;
    g_mapUsed[idx] = 1;
}

// Free all sparse hash structures (called before a rebuild and on clear).
static void freeHashStructs(void) {
    g_bucketKeys.clear();
    g_bucketStart.clear();
    g_bucketMap.clear();
    g_mapUsed.clear();
    g_bucketMapIdx.clear();
    g_bucketCount = 0;
    g_mapCap = 0;
}

// ── Wet-strip decals ────────────────────────────────────────────────────
static u32  g_decals[AZGAAR_RIVER_DECAL_MAX];
static u32  g_decalCount;

static void decalRemoveAll(void) {
    for (u32 i = 0; i < g_decalCount; ++i) engine::decalRemove(g_decals[i]);
    g_decalCount = 0;
}

void azgaarRiversClear(void) {
    engine::vulkanAzgaarRiverClear();
    engine::vulkanHeightmapTerrainClearRiverMesh();
    engine::vulkanGrassSetRiverMask(nullptr, 0u, 0u, 0.0f, 0.0f, 1.0f, 1.0f);
    decalRemoveAll();
    g_hashPts.clear();
    freeHashStructs();
    g_verts.clear();
    g_indices.clear();
    g_bedVerts.clear();
    g_bedIndices.clear();
    g_centerlines.clear();
    g_vertCount = g_vertCap = 0;
    g_idxCount = g_idxCap = 0;
    g_bedVertCount = g_bedIdxCount = 0;
    g_hashCount = g_hashCap = 0;
    g_hashReady = false;
    g_riverWorld = nullptr;
    g_riverGroundAt = nullptr;
    g_riverGroundUserData = nullptr;
    g_bedAnchorValid = false;
    g_bedBuiltWithHt = false;
    g_bedAnchorX = g_bedAnchorZ = 0.0f;
    g_grassMask.clear();
    g_grassMaskValid = false;
    g_grassMaskAnchorX = g_grassMaskAnchorZ = 0.0f;
}

// Fast bilinear read of the raw height grid (FMG 0..100) at map px.  Used as
// the cheap fallback when the heightmap terrain is not active, replacing the
// slower 4x4 Catmull-Rom smoothing (azgaarWorldSampleHeightSmooth) on the
// per-sample resample path.
static float azgaarDirectHeight(const AzgaarWorld* world, float xPx, float yPx) {
    if (world->heightGrid.empty() || world->heightGridWidth < 2 || world->heightGridHeight < 2) return 0.0f;
    float cellW = static_cast<float>(world->widthPx) / static_cast<float>(world->heightGridWidth);
    float cellH = static_cast<float>(world->heightPx) / static_cast<float>(world->heightGridHeight);
    float gx = xPx / cellW - 0.5f;
    float gy = yPx / cellH - 0.5f;
    i32 x1 = static_cast<i32>(floorf(gx));
    i32 y1 = static_cast<i32>(floorf(gy));
    float tx = gx - static_cast<float>(x1);
    float ty = gy - static_cast<float>(y1);
    if (x1 < 0) { x1 = 0; tx = 0.0f; }
    if (y1 < 0) { y1 = 0; ty = 0.0f; }
    if (x1 > static_cast<i32>(world->heightGridWidth) - 2) { x1 = static_cast<i32>(world->heightGridWidth) - 2; tx = 1.0f; }
    if (y1 > static_cast<i32>(world->heightGridHeight) - 2) { y1 = static_cast<i32>(world->heightGridHeight) - 2; ty = 1.0f; }
    u32 w = world->heightGridWidth;
    float top    = world->heightGrid[static_cast<u32>(y1) * w + static_cast<u32>(x1)]
                 + (world->heightGrid[static_cast<u32>(y1) * w + static_cast<u32>(x1 + 1)] - world->heightGrid[static_cast<u32>(y1) * w + static_cast<u32>(x1)]) * tx;
    float bottom = world->heightGrid[static_cast<u32>(y1 + 1) * w + static_cast<u32>(x1)]
                 + (world->heightGrid[static_cast<u32>(y1 + 1) * w + static_cast<u32>(x1 + 1)] - world->heightGrid[static_cast<u32>(y1 + 1) * w + static_cast<u32>(x1)]) * tx;
    return top + (bottom - top) * ty;
}

static u32 azgaarRiverSampleCount(float totalLen) {
    if (totalLen < 1e-4f) return 1u;
    float intervals = ceilf(totalLen / AZGAAR_RIVER_SPACING_M);
    if (intervals < 1.0f) intervals = 1.0f;
    return static_cast<u32>(intervals) + 1u;
}

// ── World-space centerline cache ────────────────────────────────────────
// Convert every river's map-pixel centerline to world XZ once and store the
// cumulative arc length.  Used by the ribbon resample and the near-camera
// river-bed corridor builder.
static void buildCenterlineCache(const AzgaarWorld* world) {
    g_centerlines.clear();
    if (!world) return;
    g_centerlines.resize(world->riverCount);
    for (u32 i = 0; i < world->riverCount; ++i) {
        const AzgaarRiver* r = &world->rivers[i];
        RiverCenterlineCache& c = g_centerlines[i];
        u32 n = r->pointCount;
        if (r->pointsPx.empty() || n < 2u) continue;
        c.wx.resize(n);
        c.wz.resize(n);
        c.cum.resize(n);
        float minX = 1e30f, maxX = -1e30f, minZ = 1e30f, maxZ = -1e30f;
        for (u32 p = 0; p < n; ++p) {
            float wx, wz;
            azgaarMapToWorld(world, r->pointsPx[p * 2], r->pointsPx[p * 2 + 1], &wx, &wz);
            c.wx[p] = wx;
            c.wz[p] = wz;
            if (wx < minX) minX = wx;
            if (wx > maxX) maxX = wx;
            if (wz < minZ) minZ = wz;
            if (wz > maxZ) maxZ = wz;
        }
        c.cum[0] = 0.0f;
        for (u32 p = 0; p + 1u < n; ++p) {
            float dx = c.wx[p + 1u] - c.wx[p];
            float dz = c.wz[p + 1u] - c.wz[p];
            c.cum[p + 1u] = c.cum[p] + sqrtf(dx * dx + dz * dz);
        }
        c.totalLen = c.cum[n - 1u];
        c.minX = minX; c.maxX = maxX; c.minZ = minZ; c.maxZ = maxZ;
    }
}

// ── Resample a river's centerline to uniform spacing (world XZ) ────────
// out must hold (totalLen / SPACING_M + 1) samples.  Returns the count.

static float riverBedFallbackHeight(const AzgaarWorld* world, float wx, float wz);

// World-anchored bank-width modulation shared by the carve index and the
// ribbon/corridor builders so the channel edge is identical everywhere.
static inline float riverBankNoiseAt(float wx, float wz) {
    return sinf(wx * 0.17f + wz * 0.11f) * 0.60f +
           sinf(wx * 0.043f - wz * 0.071f) * 0.40f;
}

// Terrain height at a world point, using the same source chain as the
// rendered terrain: active heightmap tile, then the exact heightAt callback,
// then the direct height-grid fallback.
static float riverSampleGround(const AzgaarWorld* world, engine::HeightmapTerrain* ht,
                               float (*groundAt)(void*, float, float), void* groundUserData,
                               float wx, float wz) {
    if (ht) return engine::heightmapTerrainSample(ht, wx, wz);
    if (groundAt) return groundAt(groundUserData, wx, wz);
    return riverBedFallbackHeight(world, wx, wz);
}

static u32 resampleRiver(const AzgaarWorld* world, const AzgaarRiver* r,
                           const RiverCenterlineCache* c,
                           RiverSample* out, u32 cap,
                           float (*groundAt)(void* userData, float wx, float wz),
                           void* groundUserData) {
    if (r->pointsPx.empty() || !c || c->wx.size() < 2u) return 0;
    u32 n = static_cast<u32>(c->wx.size());
    if (n < 2u || r->pointCount < 2u) return 0;

    // Width profile: w(s) = lerp(sourceWidthPx, widthPx, s / lengthM) * mpp,
    // clamped to [MIN_W_M, MAX_W_M].  Missing metadata → default 4 m width.
    // Use the actual centerline arc length in metres (the metadata `length`
    // is in map pixels, not kilometres).
    float totalLen = c->totalLen;
    float lengthM = totalLen;

    if (cap < 2u || totalLen < 1e-4f) return 0;
    u32 count = azgaarRiverSampleCount(totalLen) - 1u;
    if (count + 1u > cap) count = cap - 1u;

    engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
    float seaLevel = azgaarSeaLevelMeters(world);

    // `target = k * SPACING_M` increases monotonically, so the containing
    // segment index only moves forward.  A single running pointer keeps this
    // O(total samples) instead of O(samples * points) per river.
    u32 seg = 0;
    for (u32 k = 0; k <= count; ++k) {
        float target = fminf(static_cast<float>(k) * AZGAAR_RIVER_SPACING_M, totalLen);
        while (seg + 1u < n && c->cum[seg + 1u] < target) seg++;
        u32 i = seg;

        float wx, wz, tx, tz, hPxX, hPxY;
        if (i >= n - 1u) {
            // The final sample lands at (or beyond) the mouth: snap to the
            // last centerline point.  (Prevents an out-of-bounds index into
            // the cache when target reaches totalLen.)
            i = n - 1u;
            wx = c->wx[i];
            wz = c->wz[i];
            float pdx = c->wx[i] - c->wx[i - 1u];
            float pdz = c->wz[i] - c->wz[i - 1u];
            float pdl = sqrtf(pdx * pdx + pdz * pdz);
            tx = pdl > 1e-6f ? pdx / pdl : 1.0f;
            tz = pdl > 1e-6f ? pdz / pdl : 0.0f;
            hPxX = r->pointsPx[i * 2];
            hPxY = r->pointsPx[i * 2 + 1];
        } else {
            float segLen = c->cum[i + 1u] - c->cum[i];
            float t = segLen > 1e-6f ? (target - c->cum[i]) / segLen : 0.0f;
            wx = c->wx[i] + (c->wx[i + 1u] - c->wx[i]) * t;
            wz = c->wz[i] + (c->wz[i + 1u] - c->wz[i]) * t;
            float dx = c->wx[i + 1u] - c->wx[i];
            float dz = c->wz[i + 1u] - c->wz[i];
            float dl = sqrtf(dx * dx + dz * dz);
            tx = dl > 1e-6f ? dx / dl : 1.0f;
            tz = dl > 1e-6f ? dz / dl : 0.0f;
            hPxX = r->pointsPx[i * 2] + (r->pointsPx[(i + 1u) * 2] - r->pointsPx[i * 2]) * t;
            hPxY = r->pointsPx[i * 2 + 1] + (r->pointsPx[(i + 1u) * 2 + 1] - r->pointsPx[i * 2 + 1]) * t;
        }

        // The heightmap source already carved the channel, so the sampled
        // height is the channel bed.  Keep the water a controlled depth above
        // that bed instead of tying it to the center bank height: on sloping
        // terrain the old bank-relative level flooded the downhill side and
        // ended at a hard ribbon edge.
        float carve = azgaarRiverCarveDepth(world, wx, wz);
        float bedY;
        if (ht) {
            bedY = engine::heightmapTerrainSample(ht, wx, wz);
        } else if (groundAt) {
            bedY = groundAt(groundUserData, wx, wz);
        } else {
            bedY = azgaarHeightToMeters(world, azgaarDirectHeight(world, hPxX, hPxY)) - carve;
        }
        // Width profile at fraction s/lengthM (shared with the carve index).
        float frac = lengthM > 1e-6f ? target / lengthM : 0.0f;
        float widthM = azgaarRiverWidthMeters(world, r, frac);
        float carveW = azgaarRiverCarveWidthMeters(world, r, frac);
        float ribbonWidthM = carveW * AZGAAR_RIVER_RIBBON_WIDTH_SCALE;

        // Fill the carved channel to a realistic bank freeboard instead of
        // a fixed shallow depth above the bed centre.  The old 0.45-0.9 m
        // depth left the channel mostly dry and read as a trench; tying the
        // surface to the carve depth (minus a small freeboard) puts the
        // waterline near the channel edge while still following the bed
        // profile downstream.
        float freeboard = 0.55f + 0.10f * carve;
        float waterDepth = carve - freeboard;
        if (waterDepth < AZGAAR_RIVER_WATER_DEPTH_MIN_M) waterDepth = AZGAAR_RIVER_WATER_DEPTH_MIN_M;
        if (waterDepth > AZGAAR_RIVER_WATER_DEPTH_MAX_M) waterDepth = AZGAAR_RIVER_WATER_DEPTH_MAX_M;

        // Lower of the two channel-edge bank heights.  The ribbon is a flat
        // plane across the channel, so clamping the surface below the lower
        // bank keeps it from spilling over the downhill side on cross-slopes
        // (the old ±32 m smoothing lifted the surface above the bank and read
        // as a floating sheet).
        float bankNoise = riverBankNoiseAt(wx, wz);
        float hw = carveW * 0.5f * (1.0f + 0.10f * bankNoise);
        if (hw < 0.5f) hw = 0.5f;
        float px = -tz, pz = tx;
        float bankL = riverSampleGround(world, ht, groundAt, groundUserData,
                                        wx + px * hw, wz + pz * hw);
        float bankR = riverSampleGround(world, ht, groundAt, groundUserData,
                                        wx - px * hw, wz - pz * hw);
        float bankY = fminf(bankL, bankR);

        out[k].wx = wx; out[k].wz = wz; out[k].wy = bedY + waterDepth;
        out[k].bedY = bedY;
        out[k].bankY = bankY;
        out[k].waterDepth = waterDepth;
        out[k].tx = tx; out[k].tz = tz;
        out[k].arcLen = target;
        out[k].widthM = widthM;
        out[k].ribbonWidthM = ribbonWidthM;
    }

    // Use central differences for the flow direction.  Segment-local
    // tangents make the ribbon banks and ripple frame change abruptly at
    // every resampled point; central differences give a continuous frame
    // through bends while preserving the source-to-mouth direction.
    u32 nSamples = count + 1u;
    for (u32 k = 0; k < nSamples; ++k) {
        u32 prev = k > 0u ? k - 1u : 0u;
        u32 next = k + 1u < nSamples ? k + 1u : k;
        float dx = out[next].wx - out[prev].wx;
        float dz = out[next].wz - out[prev].wz;
        float len = sqrtf(dx * dx + dz * dz);
        if (len > 1e-6f) {
            out[k].tx = dx / len;
            out[k].tz = dz / len;
        }
    }

    // Smooth the bed profile along the flow (32 m window) so the water
    // surface follows the valley instead of every terrain bump.  The old
    // code smoothed the water surface itself without a bank clamp, which
    // lifted it above the banks on slopes (the floating sheet).  Here the
    // smoothed bed is clamped below the lower bank top (freeboard) and above
    // the local bed (minimum depth), so the surface stays in the channel.
    std::vector<float> bedSmooth(nSamples);
    for (u32 k = 0; k < nSamples; ++k) {
        float sum = 0.0f;
        u32 cnt = 0u;
        i32 lo = static_cast<i32>(k) - 8;
        i32 hi = static_cast<i32>(k) + 8;
        for (i32 j = lo; j <= hi; ++j) {
            if (j < 0 || j >= static_cast<i32>(nSamples)) continue;
            sum += out[j].bedY;
            ++cnt;
        }
        bedSmooth[k] = sum / static_cast<float>(cnt);
    }
    for (u32 k = 0; k < nSamples; ++k) {
        float wy = bedSmooth[k] + out[k].waterDepth;
        float minY = out[k].bedY + AZGAAR_RIVER_WATER_DEPTH_MIN_M;
        if (wy < minY) wy = minY;
        if (wy < seaLevel) wy = seaLevel;
        // Bank clamp is the final constraint: on a steep cross-slope the
        // lower bank can sit below bed + minDepth, and the water must stay
        // below it rather than spill over as a floating sheet.
        float maxY = out[k].bankY - AZGAAR_RIVER_BANK_FREEBOARD_M;
        if (wy > maxY) wy = maxY;
        out[k].wy = wy;
    }

    return nSamples;
}

// ── Spatial hash build (10 m buckets, sparse) ──────────────────────────
// Compute each point's bucket key once, dedup into g_bucketKeys, count per
// distinct bucket, prefix-sum for g_bucketStart, and scatter g_hashPts into
// bucket-sorted order.  An open-addressing map (g_bucketMap) maps key →
// compact bucket index for O(1) query lookups.  No dense numBX*numBY grid.
static void buildHash(void) {
    if (g_hashPts.empty() || g_hashCount == 0) { g_hashReady = false; return; }
    size_t n = g_hashCount;

    // Reset any prior sparse structures.
    freeHashStructs();

    // Open-addressing map sized to a power of two >= 2n (keeps load factor low).
    size_t mcap = 4096u;
    while (mcap < n * 2u) mcap *= 2u;
    g_mapCap = mcap;
    g_bucketMap.resize(mcap);
    g_mapUsed.assign(mcap, 0u);
    g_bucketMapIdx.resize(mcap);

    // Per-point bucket keys.
    std::vector<u64> keysTmp(n);
    for (size_t i = 0; i < n; ++i) {
        int bx = (int)floorf(g_hashPts[i].wx / AZGAAR_RIVER_BUCKET_M);
        int by = (int)floorf(g_hashPts[i].wz / AZGAAR_RIVER_BUCKET_M);
        keysTmp[i] = packBucket(by, bx);
    }

    // Dedup keys into g_bucketKeys (one per distinct bucket) + count points.
    g_bucketKeys.resize(n);
    std::vector<u32> counts(n + 1, 0u);
    for (size_t i = 0; i < n; ++i) {
        u64 key = keysTmp[i];
        u32 ci = bucketLookup(key);
        if (ci == 0xFFFFFFFFu) {
            ci = g_bucketCount++;
            g_bucketKeys[ci] = key;
            bucketInsert(key, ci);
        }
        counts[ci]++;
    }

    // Prefix sum over the compact distinct buckets -> g_bucketStart.
    g_bucketStart.resize(static_cast<size_t>(g_bucketCount) + 1);
    u32 running = 0;
    for (u32 b = 0; b < g_bucketCount; ++b) {
        g_bucketStart[b] = running;
        running += counts[b];
    }
    g_bucketStart[g_bucketCount] = running; // == n

    // Scatter g_hashPts into bucket-sorted order (compact bucket index order).
    std::vector<u32> cursor(g_bucketStart.begin(), g_bucketStart.end() - 1);
    std::vector<RiverHashPoint> sorted(n);
    for (size_t i = 0; i < n; ++i) {
        u32 ci = bucketLookup(keysTmp[i]);
        sorted[cursor[ci]++] = g_hashPts[i];
    }
    g_hashPts = std::move(sorted);

    g_hashReady = true;
}

// ── Public: query the river-point hash ──────────────────────────────────
u32 azgaarRiversNear(float wx, float wz, float radius,
                       AzgaarRiverNearHit* out, u32 maxPts) {
    if (!g_hashReady || g_hashPts.empty()) return 0;
    int qbx = (int)floorf(wx / AZGAAR_RIVER_BUCKET_M);
    int qby = (int)floorf(wz / AZGAAR_RIVER_BUCKET_M);
    u32 written = 0;
    float r2 = radius * radius;
    int br = static_cast<int>(ceilf(radius / AZGAAR_RIVER_BUCKET_M));
    if (br < 1) br = 1;
    for (int oy = -br; oy <= br; ++oy) {
        for (int ox = -br; ox <= br; ++ox) {
            u32 ci = bucketLookup(packBucket(qby + oy, qbx + ox));
            if (ci == 0xFFFFFFFFu) continue;
            u32 start = g_bucketStart[ci];
            u32 end   = g_bucketStart[ci + 1];
            for (u32 i = start; i < end && written < maxPts; ++i) {
                RiverHashPoint* p = &g_hashPts[i];
                float dx = p->wx - wx;
                float dz = p->wz - wz;
                if (dx * dx + dz * dz <= r2) {
                    out[written].wx = p->wx;
                    out[written].wz = p->wz;
                    out[written].tx = p->tx;
                    out[written].tz = p->tz;
                    out[written].riverId = p->riverId;
                    out[written].widthM = p->widthM;
                    out[written].carveWidthM = p->carveWidthM;
                    out[written].waterY = p->waterY;
                    written++;
                }
            }
        }
    }
    return written;
}

u32 azgaarRiversInRect(float minX, float minZ, float maxX, float maxZ,
                       AzgaarRiverNearHit* out, u32 maxPts) {
    if (!g_hashReady || !out || maxPts == 0u) return 0;
    u32 written = 0;
    for (u32 i = 0; i < g_hashCount && written < maxPts; ++i) {
        const RiverHashPoint& p = g_hashPts[i];
        if (p.wx < minX || p.wx > maxX || p.wz < minZ || p.wz > maxZ) continue;
        out[written].wx = p.wx;
        out[written].wz = p.wz;
        out[written].tx = p.tx;
        out[written].tz = p.tz;
        out[written].riverId = p.riverId;
        out[written].widthM = p.widthM;
        out[written].carveWidthM = p.carveWidthM;
        out[written].waterY = p.waterY;
        ++written;
    }
    return written;
}

// ── High-resolution river-bed corridor (near camera) ─────────────────────
// The coarse heightmap terrain lattice is 8 m; the corridor mesh samples the
// exact heightAt (analytic carve + 32/16/8 m bed relief) at ~0.25 m along the
// flow and ~0.25 m across the channel (capped at 256 columns for wide
// rivers) and blends the outer margin / run ends back to the coarse terrain
// height so it joins the lattice seamlessly.  The grid must be isotropic and
// sub-metre both ways: a coarser along-flow row spacing makes the waterline
// contour (and the wet bank band) a polyline whose segments project as large
// triangular wedges at the close camera distances the corridor serves.  Only
// rivers within AZGAAR_RIVER_BED_RADIUS_M of the camera are built, so the
// mesh stays small and is rebuilt only when the camera moves.

static inline float riverBedSmoothstep(float edge0, float edge1, float x) {
    float t = (x - edge0) / (edge1 - edge0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static void riverCenterlineSample(const RiverCenterlineCache& c, float s,
                                  float* outX, float* outZ) {
    u32 n = static_cast<u32>(c.wx.size());
    if (n == 0u) { *outX = 0.0f; *outZ = 0.0f; return; }
    if (n == 1u || s <= 0.0f) { *outX = c.wx[0]; *outZ = c.wz[0]; return; }
    if (s >= c.totalLen) { *outX = c.wx[n - 1u]; *outZ = c.wz[n - 1u]; return; }
    u32 lo = 0u, hi = n - 1u;
    while (lo + 1u < hi) {
        u32 mid = (lo + hi) >> 1;
        if (c.cum[mid] <= s) lo = mid;
        else hi = mid;
    }
    float segLen = c.cum[lo + 1u] - c.cum[lo];
    float t = segLen > 1e-8f ? (s - c.cum[lo]) / segLen : 0.0f;
    u32 i0 = lo > 0u ? lo - 1u : 0u;
    u32 i1 = lo;
    u32 i2 = lo + 1u;
    u32 i3 = i2 + 1u < n ? i2 + 1u : i2;
    auto cr = [](float p0, float p1, float p2, float p3, float t) {
        float t2 = t * t;
        float t3 = t2 * t;
        return 0.5f * (2.0f * p1 + (-p0 + p2) * t +
                       (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                       (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
    };
    *outX = cr(c.wx[i0], c.wx[i1], c.wx[i2], c.wx[i3], t);
    *outZ = cr(c.wz[i0], c.wz[i1], c.wz[i2], c.wz[i3], t);
}

// Water surface height at arc length s, matching the flat ribbon quads
// (linear interpolation between the ribbon's resampled samples).
static float riverWaterYAt(const RiverCenterlineCache& c, float s) {
    u32 n = static_cast<u32>(c.waterY.size());
    if (n == 0u) return 0.0f;
    if (n == 1u || s <= c.waterS[0]) return c.waterY[0];
    if (s >= c.waterS[n - 1u]) return c.waterY[n - 1u];
    u32 lo = 0u, hi = n - 1u;
    while (lo + 1u < hi) {
        u32 mid = (lo + hi) >> 1;
        if (c.waterS[mid] <= s) lo = mid;
        else hi = mid;
    }
    float segLen = c.waterS[lo + 1u] - c.waterS[lo];
    float t = segLen > 1e-8f ? (s - c.waterS[lo]) / segLen : 0.0f;
    return c.waterY[lo] + (c.waterY[lo + 1u] - c.waterY[lo]) * t;
}

static void riverCoarseNormalAt(const engine::HeightmapTerrain* ht, float wx, float wz,
                                float* outX, float* outY, float* outZ) {
    // Match latticeBuildCorners: one lattice cell on each side (span 2 cells)
    // sampled from the exact coarse lattice surface, so the corridor's outer
    // normal equals the rendered/physics terrain normal at the seam.
    const float e = ht->tileSizeMeters / static_cast<float>(HEIGHTMAP_TEX - 1);
    float hL = engine::heightmapTerrainSamplePhysics(ht, wx - e, wz);
    float hR = engine::heightmapTerrainSamplePhysics(ht, wx + e, wz);
    float hD = engine::heightmapTerrainSamplePhysics(ht, wx, wz - e);
    float hU = engine::heightmapTerrainSamplePhysics(ht, wx, wz + e);
    float gx = (hL - hR) / (2.0f * e);
    float gz = (hD - hU) / (2.0f * e);
    float inv = 1.0f / sqrtf(gx * gx + 1.0f + gz * gz);
    *outX = gx * inv; *outY = inv; *outZ = gz * inv;
}

static float riverBedFallbackHeight(const AzgaarWorld* world, float wx, float wz) {
    float mapX = static_cast<float>(world->widthPx) * 0.5f - wx / world->metersPerPixel;
    float mapY = static_cast<float>(world->heightPx) * 0.5f - wz / world->metersPerPixel;
    return azgaarHeightToMeters(world, azgaarDirectHeight(world, mapX, mapY)) -
           azgaarRiverCarveDepth(world, wx, wz);
}

static void buildRiverBedRun(const AzgaarWorld* world, const AzgaarRiver* river,
                             const RiverCenterlineCache& c,
                             u32 runStart, u32 runEnd,
                             engine::HeightmapTerrain* ht,
                             float (*groundAt)(void*, float, float),
                             void* groundUserData) {
    float s0 = c.cum[runStart];
    float s1 = c.cum[runEnd - 1u];
    if (s1 - s0 < AZGAAR_RIVER_BED_LONG_SPACING_M) return;

    // Fixed cross-section resolution for the whole run (a regular quad grid).
    float maxCarveW = 0.0f;
    for (u32 i = runStart; i < runEnd; ++i) {
        float frac = c.totalLen > 1e-6f ? c.cum[i] / c.totalLen : 0.0f;
        float w = azgaarRiverCarveWidthMeters(world, river, frac);
        if (w > maxCarveW) maxCarveW = w;
    }
    if (maxCarveW < 1.0f) return;
    // Corridor half-width = carve edge (channel half-width * 1.1 bank noise)
    // plus a fixed outer margin, keeping the column spacing sub-metre so the
    // bank and waterline are smooth.
    float corridorHalfW = maxCarveW * 0.55f + AZGAAR_RIVER_BED_BANK_MARGIN_M;
    float corridorW     = corridorHalfW * 2.0f;
    u32 crossSegs = static_cast<u32>(ceilf(corridorW / AZGAAR_RIVER_BED_CROSS_SPACING_M));
    if (crossSegs < AZGAAR_RIVER_BED_CROSS_MIN) crossSegs = AZGAAR_RIVER_BED_CROSS_MIN;
    if (crossSegs > AZGAAR_RIVER_BED_CROSS_MAX) crossSegs = AZGAAR_RIVER_BED_CROSS_MAX;
    u32 cols = crossSegs + 1u;
    u32 rows = static_cast<u32>(ceilf((s1 - s0) / AZGAAR_RIVER_BED_LONG_SPACING_M)) + 1u;
    if (rows < 2u) return;

    size_t vBase = g_bedVertCount;
    size_t iBase = g_bedIdxCount;
    size_t vertNeed = static_cast<size_t>(rows) * cols;
    size_t idxNeed = static_cast<size_t>(rows - 1u) * crossSegs * 6u;
    g_bedVerts.resize(vBase + vertNeed);
    g_bedIndices.resize(iBase + idxNeed);
    std::vector<float> rowColStep(rows, 0.0f);

    for (u32 row = 0; row < rows; ++row) {
        float s = s0 + static_cast<float>(row) * AZGAAR_RIVER_BED_LONG_SPACING_M;
        if (s > s1) s = s1;
        float wx, wz;
        riverCenterlineSample(c, s, &wx, &wz);
        float wxA, wzA, wxB, wzB;
        riverCenterlineSample(c, fmaxf(s - 1.0f, 0.0f), &wxA, &wzA);
        riverCenterlineSample(c, fminf(s + 1.0f, c.totalLen), &wxB, &wzB);
        // Miter-limited offset: average the perpendiculars of the incoming
        // and outgoing segment tangents, then scale the offset by the miter
        // length.  A plain perpendicular offset folds the wide corridor
        // grid over itself at sharp centerline bends, which produced sharp
        // triangular "wedges" on the bank.  The miter join keeps the offset
        // grid continuous; the 0.3 dot clamp limits the miter length at
        // very sharp turns.
        float t0x = wx - wxA, t0z = wz - wzA;
        float t0l = sqrtf(t0x * t0x + t0z * t0z);
        if (t0l > 1e-6f) { t0x /= t0l; t0z /= t0l; } else { t0x = 1.0f; t0z = 0.0f; }
        float t1x = wxB - wx, t1z = wzB - wz;
        float t1l = sqrtf(t1x * t1x + t1z * t1z);
        if (t1l > 1e-6f) { t1x /= t1l; t1z /= t1l; } else { t1x = t0x; t1z = t0z; }
        float p0x = -t0z, p0z = t0x;
        float p1x = -t1z, p1z = t1x;
        float mx = p0x + p1x, mz = p0z + p1z;
        float ml = sqrtf(mx * mx + mz * mz);
        if (ml > 1e-6f) { mx /= ml; mz /= ml; } else { mx = p0x; mz = p0z; }
        float mdot = mx * p0x + mz * p0z;
        float miterScale = 1.0f / fmaxf(mdot, 0.3f);

        float frac = c.totalLen > 1e-6f ? s / c.totalLen : 0.0f;
        float carveW = azgaarRiverCarveWidthMeters(world, river, frac);
        float bankNoiseCenter = riverBankNoiseAt(wx, wz);
        // Carved channel edge (half-width) including the bank noise, plus the
        // fixed outer margin the corridor fades to the coarse lattice over.
        float hwRow = carveW * 0.5f * (1.0f + 0.10f * bankNoiseCenter);
        if (hwRow < 0.5f) hwRow = 0.5f;
        float halfW = hwRow + AZGAAR_RIVER_BED_BANK_MARGIN_M;
        float px = mx * miterScale, pz = mz * miterScale;
        // Match the ribbon's water plane exactly so the wet substrate band
        // tracks the rendered waterline instead of drifting from it.
        float waterY = riverWaterYAt(c, s);
        if (c.waterY.empty()) {
            float bedYC = ht ? engine::heightmapTerrainSample(ht, wx, wz)
                        : (groundAt ? groundAt(groundUserData, wx, wz)
                                    : riverBedFallbackHeight(world, wx, wz));
            float carveC = azgaarRiverCarveDepth(world, wx, wz);
            float waterDepthC = carveC - (0.55f + 0.10f * carveC);
            if (waterDepthC < AZGAAR_RIVER_WATER_DEPTH_MIN_M) waterDepthC = AZGAAR_RIVER_WATER_DEPTH_MIN_M;
            if (waterDepthC > AZGAAR_RIVER_WATER_DEPTH_MAX_M) waterDepthC = AZGAAR_RIVER_WATER_DEPTH_MAX_M;
            waterY = bedYC + waterDepthC;
        }
        u32 rowDist = row < rows - 1u - row ? row : rows - 1u - row;
        float endBlend = static_cast<float>(rowDist) /
                         static_cast<float>(AZGAAR_RIVER_BED_END_FADE_ROWS);
        if (endBlend > 1.0f) endBlend = 1.0f;
        float colStep = halfW * 2.0f / static_cast<float>(crossSegs);
        rowColStep[row] = colStep;

        for (u32 col = 0; col < cols; ++col) {
            float acrossT = static_cast<float>(col) / static_cast<float>(crossSegs);
            float across = (acrossT * 2.0f - 1.0f) * halfW;
            float sx = wx + px * across;
            float sz = wz + pz * across;

            // Blend the height to the coarse lattice over the outer margin so
            // the corridor joins the 8 m lattice without a step, and fade the
            // corridor weight to 0 there (the coarse lattice takes over).
            u32 edge = col < crossSegs - col ? col : crossSegs - col;
            float edgeDist  = static_cast<float>(edge) * colStep;
            float edgeBlend = riverBedSmoothstep(0.0f, AZGAAR_RIVER_BED_BANK_MARGIN_M, edgeDist);
            float blend     = edgeBlend * endBlend;

            // The walkable surface is the coarse physics lattice; the corridor
            // samples the analytic heightAt (the carved channel incl. its
            // banks) and only ever digs BELOW the coarse surface, so it can
            // never occlude the walkable surface or the player.  Gate the dig
            // and the corridor weight on the COARSE water depth.  Where the
            // coarse bank is above the water, leave it in charge instead of
            // switching between the coarse and analytic surfaces at the
            // waterline; that switch is what produced triangular wedges at
            // grazing angles.  Deeper water hides the fine bed detail.
            float coarseY = ht ? engine::heightmapTerrainSamplePhysics(ht, sx, sz) : 0.0f;
            float exactY  = groundAt ? groundAt(groundUserData, sx, sz)
                           : (ht ? engine::heightmapTerrainSample(ht, sx, sz)
                                 : riverBedFallbackHeight(world, sx, sz));
            if (!ht) coarseY = exactY;

            float chan = ht ? riverBedSmoothstep(0.35f, 0.85f, waterY - coarseY) : 1.0f;
            float dig = blend * chan;
            float y   = coarseY;
            if (exactY < coarseY) {
                y = coarseY + (exactY - coarseY) * dig;
            }
            // Sit a hair below the coarse lattice so the corridor covers it
            // without z-fighting or occluding the walkable surface.
            float cover = coarseY - 0.01f * (1.0f - dig);
            if (y > cover) y = cover;

            engine::HeightmapRiverVertex* v = &g_bedVerts[vBase + static_cast<size_t>(row) * cols + col];
            v->position[0] = sx;
            v->position[1] = y;
            v->position[2] = sz;
            v->normal[0] = 0.0f; v->normal[1] = 1.0f; v->normal[2] = 0.0f;
            // Corridor material blend (fades smoothly to 0 at the outer
            // margin and run ends), plus the ribbon water plane.  Keep it
            // independent of `chan` so the wet transition on the bank does
            // not form a faceted cut through the corridor triangles.
            v->wetness = blend;
            v->waterY  = waterY;
        }
    }

    // Smooth normals from the corridor grid.  Outer columns and run ends are
    // blended toward the coarse terrain normal so the seam with the 8 m
    // lattice does not show a shading step.
    for (u32 row = 0; row < rows; ++row) {
        u32 prevRow = row > 0u ? row - 1u : 0u;
        u32 nextRow = row + 1u < rows ? row + 1u : row;
        u32 rowDist = row < rows - 1u - row ? row : rows - 1u - row;
        float endBlend = static_cast<float>(rowDist) /
                         static_cast<float>(AZGAAR_RIVER_BED_END_FADE_ROWS);
        if (endBlend > 1.0f) endBlend = 1.0f;
        float colStep = rowColStep[row];
        for (u32 col = 0; col < cols; ++col) {
            u32 left = col > 0u ? col - 1u : 0u;
            u32 right = col + 1u < cols ? col + 1u : col;
            const engine::HeightmapRiverVertex* acrossA =
                &g_bedVerts[vBase + static_cast<size_t>(row) * cols + left];
            const engine::HeightmapRiverVertex* acrossB =
                &g_bedVerts[vBase + static_cast<size_t>(row) * cols + right];
            const engine::HeightmapRiverVertex* alongA =
                &g_bedVerts[vBase + static_cast<size_t>(prevRow) * cols + col];
            const engine::HeightmapRiverVertex* alongB =
                &g_bedVerts[vBase + static_cast<size_t>(nextRow) * cols + col];
            float ax = acrossB->position[0] - acrossA->position[0];
            float ay = acrossB->position[1] - acrossA->position[1];
            float az = acrossB->position[2] - acrossA->position[2];
            float bx = alongB->position[0] - alongA->position[0];
            float by = alongB->position[1] - alongA->position[1];
            float bz = alongB->position[2] - alongA->position[2];
            float nx = ay * bz - az * by;
            float ny = az * bx - ax * bz;
            float nz = ax * by - ay * bx;
            float inv = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz + 1e-20f);
            nx *= inv; ny *= inv; nz *= inv;
            if (ny < 0.0f) { nx = -nx; ny = -ny; nz = -nz; }

            engine::HeightmapRiverVertex* v =
                &g_bedVerts[vBase + static_cast<size_t>(row) * cols + col];
            // Blend the smooth corridor normal toward the coarse lattice
            // normal at the outer margin and run ends so the seam with the
            // lattice has no shading step.
            u32 edge = col < crossSegs - col ? col : crossSegs - col;
            float edgeBlend = riverBedSmoothstep(0.0f, AZGAAR_RIVER_BED_BANK_MARGIN_M,
                                                 static_cast<float>(edge) * colStep);
            float blend = edgeBlend * endBlend;
            if (blend < 0.999f && ht) {
                float cnx, cny, cnz;
                riverCoarseNormalAt(ht, v->position[0], v->position[2], &cnx, &cny, &cnz);
                nx = cnx + (nx - cnx) * blend;
                ny = cny + (ny - cny) * blend;
                nz = cnz + (nz - cnz) * blend;
                float nlen = sqrtf(nx * nx + ny * ny + nz * nz + 1e-20f);
                nx /= nlen; ny /= nlen; nz /= nlen;
            }
            v->normal[0] = nx; v->normal[1] = ny; v->normal[2] = nz;
        }
    }

    for (u32 row = 0; row + 1u < rows; ++row) {
        for (u32 col = 0; col < crossSegs; ++col) {
            u32 a = static_cast<u32>(vBase + static_cast<size_t>(row) * cols + col);
            u32 b = a + 1u;
            u32 cIdx = a + cols;
            u32 d = cIdx + 1u;
            // Front-facing winding from above (same orientation as the coarse
            // lattice), so gl_FrontFacing and shading match the surrounding
            // terrain at the corridor seam.
            g_bedIndices[iBase++] = a;
            g_bedIndices[iBase++] = d;
            g_bedIndices[iBase++] = cIdx;
            g_bedIndices[iBase++] = a;
            g_bedIndices[iBase++] = b;
            g_bedIndices[iBase++] = d;
        }
    }
    g_bedVertCount = vBase + vertNeed;
    g_bedIdxCount = iBase;
}

// Rasterize the carved river channel footprint into the near-field mask the
// grass generator samples.  Walks the carve index cell grid overlapping the
// mask rect (cheap: only segments near the field), stamping each segment's
// capsule with the same half-width the carve uses (width * 0.55, the 10 %
// bank-noise maximum).  Re-centres as the grass field moves.
void azgaarRiverGrassMaskUpdate(float centerX, float centerZ, float fieldRadius) {
    if (!g_riverWorld) return;
    bool needRebuild = !g_grassMaskValid;
    if (!needRebuild) {
        float dx = centerX - g_grassMaskAnchorX;
        float dz = centerZ - g_grassMaskAnchorZ;
        needRebuild = dx * dx + dz * dz >=
                      AZGAAR_RIVER_GRASS_MASK_REBUILD_M * AZGAAR_RIVER_GRASS_MASK_REBUILD_M;
    }
    if (!needRebuild) return;

    const AzgaarWorld* world = g_riverWorld;
    const AzgaarRiverCarveIndex& idx = world->riverCarve;
    if (fieldRadius <= 0.0f) fieldRadius = AZGAAR_RIVER_GRASS_MASK_DEFAULT_FIELD_M;
    const float half = fieldRadius + AZGAAR_RIVER_GRASS_MASK_SLACK_M;
    const float size = half * 2.0f;
    u32 res = static_cast<u32>(ceilf(size / AZGAAR_RIVER_GRASS_MASK_TEXEL_M));
    if (res < AZGAAR_RIVER_GRASS_MASK_MIN_RES) res = AZGAAR_RIVER_GRASS_MASK_MIN_RES;
    if (res > AZGAAR_RIVER_GRASS_MASK_MAX_RES) res = AZGAAR_RIVER_GRASS_MASK_MAX_RES;
    const float texel = size / static_cast<float>(res);
    const float minX = centerX - half;
    const float minZ = centerZ - half;
    const float maxX = minX + size;
    const float maxZ = minZ + size;
    g_grassMask.assign(static_cast<size_t>(res) * res, 0u);

    if (!idx.segs.empty() && idx.cellsX > 0u && idx.cellsZ > 0u && idx.cellSize > 0.0f) {
        i32 cx0 = static_cast<i32>(floorf((minX - idx.minX) / idx.cellSize));
        i32 cx1 = static_cast<i32>(floorf((maxX - idx.minX) / idx.cellSize));
        i32 cz0 = static_cast<i32>(floorf((minZ - idx.minZ) / idx.cellSize));
        i32 cz1 = static_cast<i32>(floorf((maxZ - idx.minZ) / idx.cellSize));
        if (cx0 < 0) cx0 = 0;
        if (cz0 < 0) cz0 = 0;
        if (cx1 >= static_cast<i32>(idx.cellsX)) cx1 = static_cast<i32>(idx.cellsX) - 1;
        if (cz1 >= static_cast<i32>(idx.cellsZ)) cz1 = static_cast<i32>(idx.cellsZ) - 1;

        for (i32 cz = cz0; cz <= cz1; ++cz) {
            for (i32 cx = cx0; cx <= cx1; ++cx) {
                const size_t cell = static_cast<size_t>(cz) * idx.cellsX + static_cast<size_t>(cx);
                const u32 start = idx.cellStart[cell];
                const u32 end   = idx.cellStart[cell + 1u];
                for (u32 k = start; k < end; ++k) {
                    const AzgaarRiverCarveSeg& s = idx.segs[idx.cellSegs[k]];
                    const float wMax = fmaxf(s.widthA, s.widthB);
                    // Channel half-width (carve uses width * 0.5 * (1 + 0.1*bankNoise))
                    // plus one texel of stamp slack so the bilinear edge stays clean.
                    const float pad = wMax * 0.55f + texel;
                    const float sMinX = fminf(s.ax, s.bx) - pad;
                    const float sMaxX = fmaxf(s.ax, s.bx) + pad;
                    const float sMinZ = fminf(s.az, s.bz) - pad;
                    const float sMaxZ = fmaxf(s.az, s.bz) + pad;
                    if (sMaxX < minX || sMinX > maxX || sMaxZ < minZ || sMinZ > maxZ) continue;

                    i32 x0 = static_cast<i32>(floorf((sMinX - minX) / texel));
                    i32 x1 = static_cast<i32>(ceilf((sMaxX - minX) / texel));
                    i32 z0 = static_cast<i32>(floorf((sMinZ - minZ) / texel));
                    i32 z1 = static_cast<i32>(ceilf((sMaxZ - minZ) / texel));
                    if (x0 < 0) x0 = 0;
                    if (z0 < 0) z0 = 0;
                    if (x1 >= static_cast<i32>(res)) x1 = static_cast<i32>(res) - 1;
                    if (z1 >= static_cast<i32>(res)) z1 = static_cast<i32>(res) - 1;
                    if (x0 > x1 || z0 > z1) continue;

                    const float ex = s.bx - s.ax;
                    const float ez = s.bz - s.az;
                    const float len2 = ex * ex + ez * ez;
                    for (i32 z = z0; z <= z1; ++z) {
                        const float wz = minZ + (static_cast<float>(z) + 0.5f) * texel;
                        for (i32 x = x0; x <= x1; ++x) {
                            const float wx = minX + (static_cast<float>(x) + 0.5f) * texel;
                            float t = 0.0f;
                            if (len2 > 1e-8f) {
                                t = ((wx - s.ax) * ex + (wz - s.az) * ez) / len2;
                                t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                            }
                            const float dx = wx - (s.ax + ex * t);
                            const float dz = wz - (s.az + ez * t);
                            const float w  = s.widthA + (s.widthB - s.widthA) * t;
                            const float hw = w * 0.55f;
                            if (dx * dx + dz * dz <= hw * hw) {
                                g_grassMask[static_cast<size_t>(z) * res + static_cast<size_t>(x)] = 255u;
                            }
                        }
                    }
                }
            }
        }
    }

    g_grassMaskAnchorX = centerX;
    g_grassMaskAnchorZ = centerZ;
    g_grassMaskValid = true;
    engine::vulkanGrassSetRiverMask(g_grassMask.data(), res, res, minX, minZ, maxX, maxZ);
}

void azgaarRiverBedUpdate(float anchorX, float anchorZ) {
    if (!g_riverWorld || g_centerlines.empty()) return;
    bool needRebuild = !g_bedAnchorValid;
    // During world load the heightmap terrain is not active yet, so the
    // first corridor uses the exact heightAt for both edges and normals.
    // Rebuild once as soon as the coarse lattice is available so the outer
    // columns and normals blend to it seamlessly.
    if (engine::heightmapTerrainGetActive() != nullptr && !g_bedBuiltWithHt) needRebuild = true;
    if (!needRebuild) {
        float dx = anchorX - g_bedAnchorX;
        float dz = anchorZ - g_bedAnchorZ;
        needRebuild = dx * dx + dz * dz >=
                      AZGAAR_RIVER_BED_REBUILD_M * AZGAAR_RIVER_BED_REBUILD_M;
    }
    if (!needRebuild) return;

    double t0 = utils::millies();
    g_bedVerts.clear();
    g_bedIndices.clear();
    g_bedVertCount = g_bedIdxCount = 0;

    engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
    const float radius2 = AZGAAR_RIVER_BED_RADIUS_M * AZGAAR_RIVER_BED_RADIUS_M;
    const AzgaarWorld* world = g_riverWorld;
    for (u32 r = 0; r < world->riverCount; ++r) {
        const AzgaarRiver* river = &world->rivers[r];
        const RiverCenterlineCache& c = g_centerlines[r];
        if (c.wx.size() < 2u) continue;
        // Bounding-box reject before walking the centerline.
        float bx = fmaxf(fmaxf(c.minX - anchorX, anchorX - c.maxX), 0.0f);
        float bz = fmaxf(fmaxf(c.minZ - anchorZ, anchorZ - c.maxZ), 0.0f);
        if (bx * bx + bz * bz > radius2) continue;

        u32 n = static_cast<u32>(c.wx.size());
        u32 i = 0u;
        while (i < n) {
            while (i < n) {
                float dx = c.wx[i] - anchorX;
                float dz = c.wz[i] - anchorZ;
                if (dx * dx + dz * dz <= radius2) break;
                ++i;
            }
            if (i >= n) break;
            u32 runStart = i;
            while (i < n) {
                float dx = c.wx[i] - anchorX;
                float dz = c.wz[i] - anchorZ;
                if (dx * dx + dz * dz > radius2) break;
                ++i;
            }
            u32 runEnd = i;
            if (runEnd - runStart >= 2u) {
                buildRiverBedRun(world, river, c, runStart, runEnd, ht,
                                 g_riverGroundAt, g_riverGroundUserData);
            }
        }
    }

    g_bedAnchorX = anchorX;
    g_bedAnchorZ = anchorZ;
    g_bedAnchorValid = true;
    g_bedBuiltWithHt = (ht != nullptr);

    if (g_bedVertCount && g_bedIdxCount) {
        engine::vulkanHeightmapTerrainSetRiverMesh(g_bedVerts.data(),
                                                   static_cast<u32>(g_bedVertCount),
                                                   g_bedIndices.data(),
                                                   static_cast<u32>(g_bedIdxCount));
    } else {
        engine::vulkanHeightmapTerrainClearRiverMesh();
    }
    // Publish the nearest river water surface height for shoreline damp
    // shading on the coarse lattice (which can hide the corridor rim).
    {
        float best = 1e30f;
        const RiverHashPoint* nearest = nullptr;
        for (const RiverHashPoint& p : g_hashPts) {
            float dx = p.wx - anchorX, dz = p.wz - anchorZ;
            float d2 = dx * dx + dz * dz;
            if (d2 < best) { best = d2; nearest = &p; }
        }
        engine::VulkanWaterData wd = engine::vulkanResourceGetWaterData();
        if (nearest && sqrtf(best) < 120.0f) {
            wd.surfaceY[1] = nearest->waterY;
            wd.surfaceY[2] = nearest->wx;
            wd.surfaceY[3] = nearest->wz;
        } else {
            wd.surfaceY[1] = -1e5f;
        }
        engine::vulkanResourceSetWaterParams(&wd);
    }
    if (getenv("ENGINE_RIVER_BED_DEBUG")) {
        utils::info("Azgaar river bed: %u verts, %u indices, built in %.1f ms",
                    static_cast<u32>(g_bedVertCount), static_cast<u32>(g_bedIdxCount),
                    utils::millies() - t0);
    }
    if (getenv("ENGINE_RIVER_DIAG")) {
        float best = 1e30f;
        const RiverHashPoint* nearest = nullptr;
        for (const RiverHashPoint& p : g_hashPts) {
            float dx = p.wx - anchorX, dz = p.wz - anchorZ;
            float d2 = dx * dx + dz * dz;
            if (d2 < best) { best = d2; nearest = &p; }
        }
        if (nearest) {
            float wx = nearest->wx, wz = nearest->wz;
            float exact = g_riverGroundAt ? g_riverGroundAt(g_riverGroundUserData, wx, wz) : 0.0f;
            float coarse = ht ? engine::heightmapTerrainSamplePhysics(ht, wx, wz) : exact;
            float renderY = ht ? engine::heightmapTerrainSample(ht, wx, wz) : exact;
            utils::info("DIAG center=(%.3f,%.3f) dist=%.2f waterY=%.3f exactY=%.3f coarsePhysicsY=%.3f renderY=%.3f",
                        wx, wz, sqrtf(best), nearest->waterY, exact, coarse, renderY);
            float tx = nearest->tx, tz = nearest->tz;
            float px = -tz, pz = tx;
            for (int i = -12; i <= 12; i += 2) {
                float d = static_cast<float>(i);
                float sx = wx + px * d, sz = wz + pz * d;
                float e = g_riverGroundAt ? g_riverGroundAt(g_riverGroundUserData, sx, sz) : 0.0f;
                float c = ht ? engine::heightmapTerrainSample(ht, sx, sz) : e;
                utils::info("DIAG across=%+5.1f exactY=%.3f renderY=%.3f (waterY-render=%.3f) carve=%.3f",
                            d, e, c, nearest->waterY - c,
                            azgaarRiverCarveDepth(g_riverWorld, sx, sz));
            }
        }
    }
}

// ── Build entry point ────────────────────────────────────────────────────
void azgaarRiversInit(const AzgaarWorld* world,
                      float (*groundAt)(void* userData, float wx, float wz),
                      void* groundUserData) {
    const char* env = getenv("ENGINE_AZGAAR_RIVERS_DISABLED");
    if (env && atoi(env)) {
        utils::info("Azgaar rivers: disabled via ENGINE_AZGAAR_RIVERS_DISABLED");
        return;
    }
    if (world->rivers.empty() || world->riverCount == 0u) {
        utils::info("Azgaar rivers: no river geometry, skipping");
        return;
    }

    azgaarRiversClear();
    g_riverWorld = world;
    g_riverGroundAt = groundAt;
    g_riverGroundUserData = groundUserData;

    double t0 = utils::millies();

    buildCenterlineCache(world);

    // Discharge normalisation for the per-river flow factor (0..1).
    float maxDischarge = 0.0f;
    for (u32 i = 0; i < world->riverCount; ++i)
        if (world->rivers[i].discharge > maxDischarge)
            maxDischarge = world->rivers[i].discharge;

    // Single pass: compute each river's resampled sample count and pre-size
    // the growable buffers.  The world-space centerline cache is already
    // built, so this only reads totalLen.
    std::vector<u32> sampleCounts(world->riverCount);
    u32 totalVerts = 0;
    u32 totalHashPts = 0;
    size_t idxNeed = 0;
    for (u32 i = 0; i < world->riverCount; ++i) {
        const AzgaarRiver* r = &world->rivers[i];
        sampleCounts[i] = 0;
        if (r->pointCount < 2u) continue;
        float totalLen = g_centerlines[i].totalLen;
        u32 samples = azgaarRiverSampleCount(totalLen);
        sampleCounts[i] = samples;
        totalVerts += samples * AZGAAR_RIVER_VERTS_PER_SAMPLE;
        totalHashPts += samples / AZGAAR_RIVER_HASH_STRIDE + 1u;
        idxNeed += static_cast<size_t>(samples - 1u) * AZGAAR_RIVER_INDICES_PER_SEGMENT;
    }

    growVerts(static_cast<size_t>(totalVerts));
    growIndices(idxNeed);
    growHash(static_cast<size_t>(totalHashPts));
    g_bedVerts.clear();
    g_bedIndices.clear();

    u32 riverWithGeom = 0;
    for (u32 i = 0; i < world->riverCount; ++i) {
        const AzgaarRiver* r = &world->rivers[i];
        u32 samples = sampleCounts[i];
        if (r->pointCount < 2u || samples < 2u) continue;
        riverWithGeom++;

        float flowFactor = maxDischarge > 0.0f ? r->discharge / maxDischarge : 0.0f;

        std::vector<RiverSample> smp(samples);
        u32 n = resampleRiver(world, r, &g_centerlines[i], smp.data(), samples, groundAt, groundUserData);
        if (n < 2u) continue;

        // Publish the ribbon's water surface (arc length -> height) so the
        // river-bed corridor's wet band follows the rendered waterline.
        {
            RiverCenterlineCache& cc = g_centerlines[i];
            cc.waterS.resize(n);
            cc.waterY.resize(n);
            for (u32 k = 0; k < n; ++k) {
                cc.waterS[k] = smp[k].arcLen;
                cc.waterY[k] = smp[k].wy;
            }
        }

        // Ribbon vertices: left/right edges.  The water surface is flat
        // across the channel, so two vertices across are exact; extra cross
        // rows only added triangles.
        const u32 vertsPerSample = AZGAAR_RIVER_VERTS_PER_SAMPLE;
        size_t vBase = g_vertCount;
        for (u32 k = 0; k < n; ++k) {
            RiverSample* s = &smp[k];
            // Miter-limited perpendicular offset; see riverRibbonMiterAt.
            float px, pz;
            riverRibbonMiterAt(smp.data(), k, n, &px, &pz);
            float halfW = s->ribbonWidthM * 0.5f;
            // The ribbon carries the channel cross-section parameters the
            // fragment shader needs to rebuild a smooth depth profile far
            // from the camera (where the rendered bed is the coarse 8 m
            // lattice): carve width in normal.x, target centre depth in
            // tangent.y (tangent.xz stays the flow direction).
            float carveW = s->ribbonWidthM / AZGAAR_RIVER_RIBBON_WIDTH_SCALE;
            for (u32 j = 0; j < vertsPerSample; ++j) {
                float across = (j == 0u ? -halfW : halfW);
                engine::SceneVertex* v = &g_verts[g_vertCount++];
                v->position[0] = s->wx + px * across;
                v->position[1] = s->wy;
                v->position[2] = s->wz + pz * across;
                v->normal[0] = carveW; v->normal[1] = 1.0f; v->normal[2] = 0.0f;
                v->tangent[0] = s->tx; v->tangent[1] = s->waterDepth;
                v->tangent[2] = s->tz;
                // The river shader uses this signed across-channel distance
                // for stable, flow-aligned ripple coordinates.
                v->tangent[3] = across;
                v->uv[0] = s->arcLen; v->uv[1] = flowFactor;
            }

            // Hash point (every AZGAAR_RIVER_HASH_STRIDE samples, plus the
            // final sample).  Buffer pre-sized via growHash(totalHashPts).
            if ((k % AZGAAR_RIVER_HASH_STRIDE) == 0u || k + 1u == n) {
                RiverHashPoint* hp = &g_hashPts[g_hashCount++];
                hp->wx = s->wx; hp->wz = s->wz;
                hp->tx = s->tx; hp->tz = s->tz;
                hp->riverId = r->id; hp->widthM = s->widthM;
                hp->carveWidthM = s->ribbonWidthM / AZGAAR_RIVER_RIBBON_WIDTH_SCALE;
                hp->waterY = s->wy;
            }
        }

        // Ribbon indices: one quad between consecutive samples.  Buffer
        // pre-sized via growIndices(idxNeed) — no realloc here.
        for (u32 k = 0; k + 1u < n; ++k) {
            u32 li = static_cast<u32>(vBase + static_cast<size_t>(k) * vertsPerSample);
            u32 li1 = li + vertsPerSample;
            g_indices[g_idxCount++] = li;      // L_k
            g_indices[g_idxCount++] = li + 1u; // R_k
            g_indices[g_idxCount++] = li1;     // L_{k+1}
            g_indices[g_idxCount++] = li + 1u; // R_k
            g_indices[g_idxCount++] = li1 + 1u;// R_{k+1}
            g_indices[g_idxCount++] = li1;     // L_{k+1}
        }

        // Wet-strip ground decals along the centerline (coarse spacing).
        // Keep the strip near the carved channel width: ribbonWidthM is 3x
        // the carve width, so using it directly made the wet band 3x too
        // wide and read as a dark stripe along the whole river.
        float stripSpacing = AZGAAR_RIVER_STRIP_SPACING_M;
        u32 lastDecalS = 0;
        engine::HeightmapTerrain* ht2 = engine::heightmapTerrainGetActive();
        for (u32 k = 0; AZGAAR_RIVER_DECALS_ENABLED && k < n && g_decalCount < AZGAAR_RIVER_DECAL_MAX; ++k) {
            RiverSample* s = &smp[k];
            if (s->arcLen - lastDecalS < stripSpacing) continue;
            lastDecalS = s->arcLen;
            float stripW = (s->ribbonWidthM / AZGAAR_RIVER_RIBBON_WIDTH_SCALE) * 1.3f;
            // Sample ground height for the decal's natural height.
            float naturalH = ht2 ? engine::heightmapTerrainSample(ht2, s->wx, s->wz) : 0.0f;
            // yaw from flow direction
            float yaw = atan2f(s->tx, s->tz);
            engine::DecalInstance d = {};
            d.position[0] = s->wx;
            d.position[1] = naturalH + 40.0f;
            d.position[2] = s->wz;
            d.halfExtents[0] = stripW * 0.5f;
            d.halfExtents[1] = 140.0f;
            d.halfExtents[2] = stripSpacing * 0.5f;
            glm_quatv(d.rotation, yaw, Y_UP);
            vec4 riverColor = {0.18f, 0.14f, 0.09f, 0.18f};
            glm_vec4_copy(riverColor, d.color);
            d.textureId = DECAL_PROCEDURAL_CIRCLE_TEXTURE;
            d.flags = engine::DECAL_FLAG_GROUND_ONLY;
            d.opacity = 0.7f;
            d.normalThreshold = 0.28f;
            d.edgeFeather = 0.45f;
            d.uvScale[0] = 1.0f;
            d.uvScale[1] = fmaxf(1.0f, stripSpacing / stripW);
            u32 handle = engine::decalAdd(&d);
            if (handle != DECAL_INVALID_HANDLE) g_decals[g_decalCount++] = handle;
        }

    }

    // Build the spatial hash from the collected centerline points.
    buildHash();

    // Upload the ribbon mesh to the azgaar_river pass.
    if (g_vertCount && g_idxCount) {
        vulkanAzgaarRiverSetMesh(g_verts.data(), static_cast<u32>(g_vertCount), g_indices.data(), static_cast<u32>(g_idxCount));
    }

    // Build the near-camera high-resolution river-bed corridor.  The
    // heightmap terrain is not active yet during loading, so this build uses
    // the exact heightAt for the outer blend as well; the outer columns are
    // outside the carved channel where the terrain is smooth, so the seam
    // against the later 8 m lattice is negligible.  azgaarRiverBedUpdate
    // rebuilds when the camera moves.
    float anchorX = 0.0f, anchorZ = 0.0f;
    engine::Entity* camEntity = engine::cameraGetEntity();
    if (camEntity) {
        engine::Transform* t = getComponent(camEntity->scene, engine::Transform, camEntity->id);
        if (t) { anchorX = t->pos[0]; anchorZ = t->pos[2]; }
    }
    azgaarRiverBedUpdate(anchorX, anchorZ);
    azgaarRiverGrassMaskUpdate(anchorX, anchorZ);

    utils::info("Azgaar rivers: %u rivers (%u with geometry), %u ribbon verts, %u indices, "
          "%u hash points, %u wet decals, built in %.1f ms",
          world->riverCount, riverWithGeom, static_cast<u32>(g_vertCount), static_cast<u32>(g_idxCount),
          static_cast<u32>(g_hashCount), g_decalCount, utils::millies() - t0);
}
}  // namespace game

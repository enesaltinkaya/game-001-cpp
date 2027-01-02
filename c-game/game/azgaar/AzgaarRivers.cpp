#include "azgaar/AzgaarRivers.h"
#include "azgaar/AzgaarIce.h"
#include "azgaar/AzgaarWorld.h"
#include "ecs/Ecs.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include "ecs/system/transform/TransformComponent.h"
#include "renderer/decal/Decal.h"
#include "renderer/vulkan/scene/VulkanScene.h"
#include "renderer/vulkan/pass/azgaar_river/VulkanAzgaarRiverPass.h"
#include "renderer/vulkan/pass/grass/VulkanGrassPass.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "thread/Thread.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>
#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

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
// 5 SVG centerlines) and ice polygons (section 39):
//   • river ribbons and static iceberg surfaces uploaded to the azgaar_river
//     pass; river water is rendered analytically from the carve profile (no
//     geometry is dug below the walkable heightfield)
//   • a river-point spatial hash (10 m buckets) shared with riparian (B) and
//     bridges (E)
//   • a dark wet-earth ground strip via GROUND_ONLY decals (disabled by
//     default; the analytic shoreline shading covers the banks)
// All of it is gated by the ENGINE_AZGAAR_RIVERS_DISABLED kill switch.

#define AZGAAR_RIVER_VERTS_PER_SAMPLE 2u   // left/right ribbon edges
#define AZGAAR_RIVER_INDICES_PER_SEGMENT 6u
#define AZGAAR_RIVER_WATER_DEPTH_MIN_M 0.45f
#define AZGAAR_RIVER_WATER_DEPTH_MAX_M 3.0f
#define AZGAAR_RIVER_BUCKET_M    10.0f   // hash bucket size
#define AZGAAR_RIVER_HASH_STRIDE 2u     // store every 2nd ribbon sample (~8 m)
#define AZGAAR_RIVER_SAMPLE_CHUNK 256u  // independent ground samples per worker job
#define AZGAAR_RIVER_STRIP_SPACING_M 80.0f // wet decal spacing
#define AZGAAR_RIVER_DECAL_MAX   2048u
#define AZGAAR_RIVER_DECALS_ENABLED 0 // wet-strip decals disabled; analytic water covers the banks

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
// every ribbon resample and every near-camera anchor update.
struct RiverCenterlineCache {
    std::vector<float> wx, wz, cum;
    // Water surface sampled along the ribbon (arc length -> surface height).
    std::vector<float> waterS, waterY;
    float totalLen = 0.0f;
    float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;
};

// ── Growable CPU arrays ─────────────────────────────────────────────────
static std::vector<engine::SceneVertex> g_verts;
static size_t g_vertCount, g_vertCap;
static std::vector<u32> g_indices;
static size_t g_idxCount, g_idxCap;
static std::vector<RiverHashPoint> g_hashPts;
static size_t g_hashCount, g_hashCap;
static std::vector<RiverCenterlineCache> g_centerlines;
static const AzgaarWorld* g_riverWorld = nullptr;
static const AzgaarWorld* g_buildWorld = nullptr;
static std::atomic<bool> g_riverReady{false};
struct RiverSegmentWater {
    float a = 0.0f;
    float b = 0.0f;
    bool valid = false;
};
static std::vector<RiverSegmentWater> g_segmentWater;
static float (*g_maskGroundAt)(void*, float, float) = nullptr;
static void* g_maskGroundUserData = nullptr;
static double g_buildStartMs = 0.0;
static u32 g_riverWithGeom = 0;
static u32 g_frozenWithGeom = 0;
static u32 g_riverVertCount = 0;
static u32 g_riverIdxCount = 0;
static u32 g_icebergWithGeom = 0;
static u32 g_icebergDeferred = 0;
static u32 g_glacierMaskRecords = 0;
static u32 g_iceUnsupported = 0;
static u32 g_iceVertCount = 0;
static u32 g_iceIdxCount = 0;

static void stopRiverGrassMaskWorker(void);
static void clearRiverGrassMaskState(void);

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
// quads overlap and alpha-blend into pale triangular wedges.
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
    g_riverReady.store(false, std::memory_order_release);
    stopRiverGrassMaskWorker();
    engine::vulkanAzgaarRiverClear();
    engine::vulkanGrassSetRiverMask(nullptr, 0u, 0u, 0.0f, 0.0f, 1.0f, 1.0f);
    decalRemoveAll();
    g_hashPts.clear();
    freeHashStructs();
    g_verts.clear();
    g_indices.clear();
    g_centerlines.clear();
    g_vertCount = g_vertCap = 0;
    g_idxCount = g_idxCap = 0;
    g_hashCount = g_hashCap = 0;
    g_hashReady = false;
    g_riverWithGeom = g_frozenWithGeom = 0;
    g_riverVertCount = g_riverIdxCount = 0;
    g_icebergWithGeom = g_icebergDeferred = 0;
    g_glacierMaskRecords = g_iceUnsupported = 0;
    g_iceVertCount = g_iceIdxCount = 0;
    g_riverWorld = nullptr;
    g_buildWorld = nullptr;
    clearRiverGrassMaskState();
    g_segmentWater.clear();
    g_maskGroundAt = nullptr;
    g_maskGroundUserData = nullptr;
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
// cumulative arc length.  Used by the ribbon resample.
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

// Terrain height at a world point, using the same 4 m lattice as the rendered
// terrain and physics: active heightmap tile, then the exact heightAt callback,
// then the direct height-grid fallback.
static float riverSampleGround(const AzgaarWorld* world, engine::HeightmapTerrain* ht,
                               float (*groundAt)(void*, float, float), void* groundUserData,
                               float wx, float wz) {
    if (ht) return engine::heightmapTerrainSamplePhysics(ht, wx, wz);
    if (groundAt) return groundAt(groundUserData, wx, wz);
    return riverBedFallbackHeight(world, wx, wz);
}

static u32 resampleRiverRange(const AzgaarWorld* world, const AzgaarRiver* r,
                              const RiverCenterlineCache* c,
                              RiverSample* out, u32 cap, u32 begin, u32 end,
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

    const u32 nSamples = count + 1u;
    begin = std::min(begin, nSamples);
    end = std::min(end, nSamples);
    if (begin >= end) return nSamples;

    engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();

    // Each chunk starts at the same centerline segment as the original
    // running scan; samples within a chunk retain their original order.
    float firstTarget = fminf(static_cast<float>(begin) * AZGAAR_RIVER_SPACING_M, totalLen);
    u32 seg = 0;
    while (seg + 1u < n && c->cum[seg + 1u] < firstTarget) seg++;
    for (u32 k = begin; k < end; ++k) {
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

        // Undo the combined river carving to recover the uncarved natural
        // ground.  At confluences the deepest carve of intersecting rivers
        // can sit at this river's channel edge; referencing that trough as
        // a bank pushed the water below its own bed and cut the junction.
        float carveMax = azgaarRiverCarveDepth(world, wx, wz);
        float groundY;
        if (ht) {
            groundY = engine::heightmapTerrainSamplePhysics(ht, wx, wz);
        } else if (groundAt) {
            groundY = groundAt(groundUserData, wx, wz);
        } else {
            groundY = azgaarHeightToMeters(world, azgaarDirectHeight(world, hPxX, hPxY)) - carveMax;
        }
        float naturalY = groundY + carveMax;
        // Width profile at fraction s/lengthM (shared with the carve index).
        float frac = lengthM > 1e-6f ? target / lengthM : 0.0f;
        float widthM = azgaarRiverWidthMeters(world, r, frac);
        float carveW = azgaarRiverCarveWidthMeters(world, r, frac);
        float ribbonWidthM = carveW * AZGAAR_RIVER_RIBBON_WIDTH_SCALE;

        // Derive this river's own carve profile so crossing rivers do not
        // disturb its bed level or water surface.
        float bankNoise = azgaarRiverBankNoiseAt(wx, wz);
        float hw, ownDep, inner;
        azgaarRiverBankProfile(carveW, bankNoise, &hw, &ownDep, &inner);
        float bedY = naturalY - ownDep;

        // Fill the carved channel to a realistic bank freeboard; tying the
        // surface to the own carve depth (minus a small freeboard) puts the
        // waterline near the channel edge while following the natural valley.
        float freeboard = 0.55f + 0.10f * ownDep;
        float waterDepth = ownDep - freeboard;
        if (waterDepth < AZGAAR_RIVER_WATER_DEPTH_MIN_M) waterDepth = AZGAAR_RIVER_WATER_DEPTH_MIN_M;
        if (waterDepth > AZGAAR_RIVER_WATER_DEPTH_MAX_M) waterDepth = AZGAAR_RIVER_WATER_DEPTH_MAX_M;

        // Lower of the two uncarved channel-edge bank heights, so an
        // overlapping tributary channel cannot lower the bank clamp.
        float px = -tz, pz = tx;
        auto bankNaturalAt = [&](float bx, float bz) {
            return riverSampleGround(world, ht, groundAt, groundUserData, bx, bz) +
                   azgaarRiverCarveDepth(world, bx, bz);
        };
        float bankL = bankNaturalAt(wx + px * hw, wz + pz * hw);
        float bankR = bankNaturalAt(wx - px * hw, wz - pz * hw);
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

    return nSamples;
}

static void finalizeRiverSamples(const AzgaarWorld* world, RiverSample* out, u32 nSamples) {
    float seaLevel = azgaarSeaLevelMeters(world);

    // Use central differences for the flow direction.  Segment-local
    // tangents make the ribbon banks and ripple frame change abruptly at
    // every resampled point; central differences give a continuous frame
    // through bends while preserving the source-to-mouth direction.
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

    // Smooth the bed profile along the flow (12 m triangular window, matching
    // the carve index's own smoothing) so the water surface follows the valley
    // without a 32 m window dragging it far below the bed on steep descents.
    // The old code smoothed the water surface itself without a bank clamp, which
    // lifted it above the banks on slopes (the floating sheet).  Here the
    // smoothed bed is clamped below the lower bank top (freeboard) and above
    // the local bed (minimum depth), so the surface stays in the channel.
    std::vector<float> bedSmooth(nSamples);
    for (u32 k = 0; k < nSamples; ++k) {
        float sum = 0.0f;
        float wsum = 0.0f;
        i32 lo = static_cast<i32>(k) - 3;
        i32 hi = static_cast<i32>(k) + 3;
        for (i32 j = lo; j <= hi; ++j) {
            if (j < 0 || j >= static_cast<i32>(nSamples)) continue;
            float weight = 4.0f - static_cast<float>(j < 0 ? -j : j);
            sum += out[j].bedY * weight;
            wsum += weight;
        }
        bedSmooth[k] = sum / wsum;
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
        // The shader reconstructs the channel from this final depth.  Keep it
        // in sync after smoothing and clamping or the waterline stays at the
        // old level and the ribbon appears to float above the banks.
        out[k].waterDepth = wy - out[k].bedY;
    }

}

struct RiverResampleJob {
    const AzgaarWorld* world;
    const AzgaarRiver* river;
    const RiverCenterlineCache* centerline;
    std::vector<RiverSample>* samples;
    u32 begin;
    u32 end;
    float (*groundAt)(void* userData, float wx, float wz);
    void* groundUserData;
};

static void runRiverResampleJob(void* userData) {
    RiverResampleJob* job = static_cast<RiverResampleJob*>(userData);
    resampleRiverRange(job->world,
                       job->river,
                       job->centerline,
                       job->samples->data(),
                       static_cast<u32>(job->samples->size()),
                       job->begin,
                       job->end,
                       job->groundAt,
                       job->groundUserData);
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
    if (!g_riverReady.load(std::memory_order_acquire) || !g_hashReady || g_hashPts.empty()) return 0;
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
    if (!g_riverReady.load(std::memory_order_acquire) || !g_hashReady || !out || maxPts == 0u) return 0;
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

static float riverBedFallbackHeight(const AzgaarWorld* world, float wx, float wz) {
    float mapX = static_cast<float>(world->widthPx) * 0.5f - wx / world->metersPerPixel;
    float mapY = static_cast<float>(world->heightPx) * 0.5f - wz / world->metersPerPixel;
    return azgaarHeightToMeters(world, azgaarDirectHeight(world, mapX, mapY)) -
           azgaarRiverCarveDepth(world, wx, wz);
}

// Sample the finalized river water surface at an arc-length position.  The
// carve segments retain their original point indices, so confluences never
// borrow another river's water level.
static float riverWaterAtArc(const RiverCenterlineCache* c, float arc) {
    if (!c || c->waterS.empty() || c->waterY.empty()) return 0.0f;
    const size_t n = std::min(c->waterS.size(), c->waterY.size());
    if (n == 0u) return 0.0f;
    if (arc <= c->waterS[0]) return c->waterY[0];
    if (arc >= c->waterS[n - 1u]) return c->waterY[n - 1u];

    auto it = std::lower_bound(c->waterS.begin(), c->waterS.begin() + n, arc);
    const size_t hi = static_cast<size_t>(it - c->waterS.begin());
    const size_t lo = hi - 1u;
    const float span = c->waterS[hi] - c->waterS[lo];
    const float t = span > 1e-6f ? (arc - c->waterS[lo]) / span : 0.0f;
    return c->waterY[lo] + (c->waterY[hi] - c->waterY[lo]) * t;
}

static void buildSegmentWater(const AzgaarWorld* world) {
    g_segmentWater.clear();
    if (!world) return;
    const std::vector<AzgaarRiverCarveSeg>& segs = world->riverCarve.segs;
    g_segmentWater.resize(segs.size());
    for (size_t i = 0; i < segs.size(); ++i) {
        const AzgaarRiverCarveSeg& s = segs[i];
        RiverSegmentWater& out = g_segmentWater[i];
        if (s.riverIndex >= g_centerlines.size()) continue;
        const RiverCenterlineCache* c = &g_centerlines[s.riverIndex];
        if (s.pointA >= c->cum.size() || s.pointB >= c->cum.size() ||
            c->waterS.empty() || c->waterY.empty()) {
            continue;
        }
        out.a = riverWaterAtArc(c, c->cum[s.pointA]);
        out.b = riverWaterAtArc(c, c->cum[s.pointB]);
        out.valid = true;
    }
}

static float riverMaskGround(const AzgaarWorld* world, float wx, float wz) {
    if (g_maskGroundAt) return g_maskGroundAt(g_maskGroundUserData, wx, wz);
    engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
    if (ht) return engine::heightmapTerrainSamplePhysics(ht, wx, wz);
    return riverBedFallbackHeight(world, wx, wz);
}

static float riverMaskSmoothstep(float edge0, float edge1, float x) {
    float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static u8 riverMaskByte(float value) {
    value = std::clamp(value, 0.0f, 1.0f);
    return static_cast<u8>(value * 255.0f + 0.5f);
}

// Rasterize the full river ribbon footprint into the near-field mask the
// grass generator samples.  Walks the carve index cell grid overlapping the
// mask rect (cheap: only segments near the field), stamping each segment's
// capsule to the ribbon edge, including the shoreline-noise margin.  Re-centres
// as the grass field moves.
struct RiverGrassMaskBuild {
    std::vector<u8> pixels = {};
    u32 res = 0;
    float texel = 0.0f;
    float minX = 0.0f, minZ = 0.0f;
    float maxX = 0.0f, maxZ = 0.0f;
    float centerX = 0.0f, centerZ = 0.0f;
    float fieldRadius = 0.0f;
    bool valid = false;
};

struct RiverGrassMaskRequest {
    float centerX = 0.0f, centerZ = 0.0f;
    float fieldRadius = 0.0f;
    u64 generation = 0;
};

// The worker owns g_maskBuild. The main thread only records the latest
// requested centre and coalesces requests while a build is in flight.
static RiverGrassMaskBuild g_maskBuild;
static bool g_maskRequestedValid = false;
static float g_maskRequestedAnchorX = 0.0f, g_maskRequestedAnchorZ = 0.0f;
static float g_maskRequestedRadius = 0.0f;

static std::mutex g_maskMutex;
static std::condition_variable g_maskCv;
static std::thread g_maskThread;
static std::optional<RiverGrassMaskRequest> g_maskPending;
static std::atomic<bool> g_maskStop{false};
static std::atomic<u64> g_maskGeneration{0};
static std::mutex g_maskPublishMutex;

static void clearRiverGrassMaskState(void) {
    g_maskBuild = {};
    g_maskRequestedValid = false;
    g_maskRequestedAnchorX = g_maskRequestedAnchorZ = 0.0f;
    g_maskRequestedRadius = 0.0f;
}

static void riverGrassMaskLayout(float centerX, float centerZ, float fieldRadius,
                                 RiverGrassMaskBuild* out) {
    if (fieldRadius <= 0.0f) fieldRadius = AZGAAR_RIVER_GRASS_MASK_DEFAULT_FIELD_M;
    const float half = fieldRadius + AZGAAR_RIVER_GRASS_MASK_SLACK_M;
    const float size = half * 2.0f;
    // Keep texel centres world-anchored so incremental updates preserve the
    // deterministic coverage roll used by the grass generator.
    const float texel = fmaxf(AZGAAR_RIVER_GRASS_MASK_TEXEL_M,
                              size / static_cast<float>(AZGAAR_RIVER_GRASS_MASK_MAX_RES));
    u32 res = static_cast<u32>(ceilf(size / texel));
    if (res < AZGAAR_RIVER_GRASS_MASK_MIN_RES) res = AZGAAR_RIVER_GRASS_MASK_MIN_RES;
    if (res > AZGAAR_RIVER_GRASS_MASK_MAX_RES) res = AZGAAR_RIVER_GRASS_MASK_MAX_RES;
    const float maskSize = texel * static_cast<float>(res);
    out->res = res;
    out->texel = texel;
    out->minX = floorf((centerX - half) / texel) * texel;
    out->minZ = floorf((centerZ - half) / texel) * texel;
    out->maxX = out->minX + maskSize;
    out->maxZ = out->minZ + maskSize;
    out->centerX = centerX;
    out->centerZ = centerZ;
    out->fieldRadius = fieldRadius;
}

// Rasterize only an inclusive-exclusive pixel rectangle. Segments are found
// through the same carve index as the full rebuild, but their stamp loops are
// clipped to this rectangle.
static void rasterizeRiverGrassMaskRegion(RiverGrassMaskBuild* mask,
                                          const AzgaarWorld* world,
                                          i32 x0, i32 y0, i32 x1, i32 y1) {
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(static_cast<i32>(mask->res), x1);
    y1 = std::min(static_cast<i32>(mask->res), y1);
    if (x0 >= x1 || y0 >= y1) return;

    const AzgaarRiverCarveIndex& idx = world->riverCarve;
    if (idx.segs.empty() || idx.cellsX == 0u || idx.cellsZ == 0u || idx.cellSize <= 0.0f) return;

    const float regionMinX = mask->minX + static_cast<float>(x0) * mask->texel;
    const float regionMinZ = mask->minZ + static_cast<float>(y0) * mask->texel;
    const float regionMaxX = mask->minX + static_cast<float>(x1) * mask->texel;
    const float regionMaxZ = mask->minZ + static_cast<float>(y1) * mask->texel;
    i32 cx0 = static_cast<i32>(floorf((regionMinX - idx.minX) / idx.cellSize));
    i32 cx1 = static_cast<i32>(floorf((regionMaxX - idx.minX) / idx.cellSize));
    i32 cz0 = static_cast<i32>(floorf((regionMinZ - idx.minZ) / idx.cellSize));
    i32 cz1 = static_cast<i32>(floorf((regionMaxZ - idx.minZ) / idx.cellSize));
    cx0 = std::max(0, cx0);
    cz0 = std::max(0, cz0);
    cx1 = std::min(static_cast<i32>(idx.cellsX) - 1, cx1);
    cz1 = std::min(static_cast<i32>(idx.cellsZ) - 1, cz1);

    for (i32 cz = cz0; cz <= cz1; ++cz) {
        for (i32 cx = cx0; cx <= cx1; ++cx) {
            const size_t cell = static_cast<size_t>(cz) * idx.cellsX + static_cast<size_t>(cx);
            const u32 start = idx.cellStart[cell];
            const u32 end = idx.cellStart[cell + 1u];
            for (u32 k = start; k < end; ++k) {
                const u32 segmentIndex = idx.cellSegs[k];
                const AzgaarRiverCarveSeg& s = idx.segs[segmentIndex];
                const RiverSegmentWater water = segmentIndex < g_segmentWater.size()
                    ? g_segmentWater[segmentIndex] : RiverSegmentWater{};
                const float wMax = fmaxf(s.widthA, s.widthB);
                const float wetPad = 2.0f;
                const float pad = wMax * 0.5f * AZGAAR_RIVER_RIBBON_WIDTH_SCALE +
                                  mask->texel + wetPad;
                const float sMinX = fminf(s.ax, s.bx) - pad;
                const float sMaxX = fmaxf(s.ax, s.bx) + pad;
                const float sMinZ = fminf(s.az, s.bz) - pad;
                const float sMaxZ = fmaxf(s.az, s.bz) + pad;
                if (sMaxX < regionMinX || sMinX > regionMaxX ||
                    sMaxZ < regionMinZ || sMinZ > regionMaxZ) continue;

                i32 rx0 = static_cast<i32>(floorf((sMinX - mask->minX) / mask->texel));
                i32 rx1 = static_cast<i32>(ceilf((sMaxX - mask->minX) / mask->texel));
                i32 rz0 = static_cast<i32>(floorf((sMinZ - mask->minZ) / mask->texel));
                i32 rz1 = static_cast<i32>(ceilf((sMaxZ - mask->minZ) / mask->texel));
                rx0 = std::max(x0, rx0);
                rz0 = std::max(y0, rz0);
                rx1 = std::min(x1 - 1, rx1);
                rz1 = std::min(y1 - 1, rz1);
                if (rx0 > rx1 || rz0 > rz1) continue;

                const float ex = s.bx - s.ax;
                const float ez = s.bz - s.az;
                const float len2 = ex * ex + ez * ez;
                for (i32 z = rz0; z <= rz1; ++z) {
                    const float wz = mask->minZ + (static_cast<float>(z) + 0.5f) * mask->texel;
                    for (i32 x = rx0; x <= rx1; ++x) {
                        const float wx = mask->minX + (static_cast<float>(x) + 0.5f) * mask->texel;
                        float t = 0.0f;
                        if (len2 > 1e-8f) {
                            t = ((wx - s.ax) * ex + (wz - s.az) * ez) / len2;
                            t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                        }
                        const float dx = wx - (s.ax + ex * t);
                        const float dz = wz - (s.az + ez * t);
                        const float w = s.widthA + (s.widthB - s.widthA) * t;
                        const float hw = w * 0.5f * AZGAAR_RIVER_RIBBON_WIDTH_SCALE;
                        const float d2 = dx * dx + dz * dz;
                        const size_t maskIndex =
                            (static_cast<size_t>(z) * mask->res + static_cast<size_t>(x)) * 4u;
                        if (d2 <= hw * hw) mask->pixels[maskIndex] = 255u;

                        const float stampHw = hw + wetPad;
                        if (d2 > stampHw * stampHw || !water.valid) continue;
                        const float groundY = riverMaskGround(world, wx, wz);
                        const float waterY = water.a + (water.b - water.a) * t;
                        float wet = 1.0f - riverMaskSmoothstep(0.05f, 0.9f, groundY - waterY);
                        wet *= 1.0f - riverMaskSmoothstep(hw, stampHw, sqrtf(d2));
                        const u8 wetByte = riverMaskByte(wet);
                        if (wetByte > mask->pixels[maskIndex + 1u]) {
                            mask->pixels[maskIndex + 1u] = wetByte;
                        }
                    }
                }
            }
        }
    }
}

static bool copyRiverGrassMaskOverlap(const RiverGrassMaskBuild& oldMask,
                                      RiverGrassMaskBuild* newMask,
                                      i32* outDX, i32* outDZ) {
    if (!oldMask.valid || oldMask.res != newMask->res ||
        oldMask.texel != newMask->texel || oldMask.pixels.size() != newMask->pixels.size()) {
        return false;
    }

    const float dxF = (newMask->minX - oldMask.minX) / newMask->texel;
    const float dzF = (newMask->minZ - oldMask.minZ) / newMask->texel;
    if (fabsf(dxF) >= static_cast<float>(newMask->res) ||
        fabsf(dzF) >= static_cast<float>(newMask->res)) return false;
    const i32 dx = static_cast<i32>(llroundf(dxF));
    const i32 dz = static_cast<i32>(llroundf(dzF));
    const i32 adx = dx < 0 ? -dx : dx;
    const i32 adz = dz < 0 ? -dz : dz;
    if (adx >= static_cast<i32>(newMask->res) || adz >= static_cast<i32>(newMask->res)) return false;

    // new.min = old.min + delta, so old texel ox belongs at new x = ox - dx.
    const i32 dstX0 = std::max(0, -dx);
    const i32 dstY0 = std::max(0, -dz);
    const i32 srcX0 = std::max(0, dx);
    const i32 srcY0 = std::max(0, dz);
    const i32 width = static_cast<i32>(newMask->res) - adx;
    const i32 height = static_cast<i32>(newMask->res) - adz;
    for (i32 y = 0; y < height; ++y) {
        const size_t dst = (static_cast<size_t>(dstY0 + y) * newMask->res + dstX0) * 4u;
        const size_t src = (static_cast<size_t>(srcY0 + y) * oldMask.res + srcX0) * 4u;
        memcpy(newMask->pixels.data() + dst, oldMask.pixels.data() + src,
               static_cast<size_t>(width) * 4u);
    }
    *outDX = dx;
    *outDZ = dz;
    return true;
}

static RiverGrassMaskBuild buildRiverGrassMask(const RiverGrassMaskRequest& request) {
    static int hitchOn = -1;
    if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != nullptr;
    const double started = utils::nanos();
    RiverGrassMaskBuild next;
    riverGrassMaskLayout(request.centerX, request.centerZ, request.fieldRadius, &next);
    next.pixels.assign(static_cast<size_t>(next.res) * next.res * 4u, 0u);

    i32 dx = 0, dz = 0;
    const bool incremental = copyRiverGrassMaskOverlap(g_maskBuild, &next, &dx, &dz);
    if (!incremental) {
        rasterizeRiverGrassMaskRegion(&next, g_riverWorld, 0, 0,
                                      static_cast<i32>(next.res), static_cast<i32>(next.res));
    } else {
        // Copy the overlap above, then rasterize only the newly exposed strips.
        if (dx > 0) {
            rasterizeRiverGrassMaskRegion(&next, g_riverWorld,
                                          static_cast<i32>(next.res) - dx, 0,
                                          static_cast<i32>(next.res), static_cast<i32>(next.res));
        } else if (dx < 0) {
            rasterizeRiverGrassMaskRegion(&next, g_riverWorld, 0, 0, -dx,
                                          static_cast<i32>(next.res));
        }
        if (dz > 0) {
            rasterizeRiverGrassMaskRegion(&next, g_riverWorld, 0,
                                          static_cast<i32>(next.res) - dz,
                                          static_cast<i32>(next.res), static_cast<i32>(next.res));
        } else if (dz < 0) {
            rasterizeRiverGrassMaskRegion(&next, g_riverWorld, 0, 0,
                                          static_cast<i32>(next.res), -dz);
        }
    }
    next.valid = true;
    if (hitchOn) {
        utils::info("HITCH: river grass mask %s %ux%u in %.1f ms (worker)",
                    incremental ? "incremental" : "full", next.res, next.res,
                    (utils::nanos() - started) / 1e6);
    }
    return next;
}

static void riverGrassMaskWorkerMain(void) {
    utils::threadSetName("river-grass-mask");
    for (;;) {
        RiverGrassMaskRequest request;
        {
            std::unique_lock<std::mutex> lock(g_maskMutex);
            g_maskCv.wait(lock, [] {
                return g_maskStop.load(std::memory_order_acquire) || g_maskPending.has_value();
            });
            if (g_maskStop.load(std::memory_order_acquire)) return;
            request = std::move(*g_maskPending);
            g_maskPending.reset();
        }

        RiverGrassMaskBuild next = buildRiverGrassMask(request);
        g_maskBuild = std::move(next);
        std::lock_guard<std::mutex> publishLock(g_maskPublishMutex);
        if (!g_maskStop.load(std::memory_order_acquire) &&
            request.generation == g_maskGeneration.load(std::memory_order_acquire)) {
            engine::vulkanGrassSetRiverMask(g_maskBuild.pixels.data(),
                                            g_maskBuild.res, g_maskBuild.res,
                                            g_maskBuild.minX, g_maskBuild.minZ,
                                            g_maskBuild.maxX, g_maskBuild.maxZ);
        }
    }
}

static void startRiverGrassMaskWorker(void) {
    std::lock_guard<std::mutex> lock(g_maskMutex);
    if (g_maskThread.joinable()) return;
    g_maskStop.store(false, std::memory_order_release);
    g_maskThread = std::thread(riverGrassMaskWorkerMain);
}

static void stopRiverGrassMaskWorker(void) {
    {
        std::lock_guard<std::mutex> lock(g_maskMutex);
        g_maskStop.store(true, std::memory_order_release);
        g_maskPending.reset();
    }
    g_maskCv.notify_all();
    // Wait for any publish already in progress before the caller clears the
    // Vulkan mask or tears down the height source used by the worker.
    {
        std::lock_guard<std::mutex> publishLock(g_maskPublishMutex);
    }
    if (g_maskThread.joinable()) g_maskThread.join();
    g_maskGeneration.fetch_add(1, std::memory_order_acq_rel);
}

void azgaarRiverGrassMaskUpdate(float centerX, float centerZ, float fieldRadius) {
    if (!g_riverReady.load(std::memory_order_acquire) || !g_riverWorld) return;
    if (fieldRadius <= 0.0f) fieldRadius = AZGAAR_RIVER_GRASS_MASK_DEFAULT_FIELD_M;

    const float dx = centerX - g_maskRequestedAnchorX;
    const float dz = centerZ - g_maskRequestedAnchorZ;
    const bool needUpdate = !g_maskRequestedValid ||
                            fieldRadius != g_maskRequestedRadius ||
                            dx * dx + dz * dz >=
                                AZGAAR_RIVER_GRASS_MASK_REBUILD_M * AZGAAR_RIVER_GRASS_MASK_REBUILD_M;
    if (!needUpdate) return;

    startRiverGrassMaskWorker();
    RiverGrassMaskRequest request = {
        .centerX = centerX,
        .centerZ = centerZ,
        .fieldRadius = fieldRadius,
        .generation = g_maskGeneration.fetch_add(1, std::memory_order_acq_rel) + 1,
    };
    g_maskRequestedValid = true;
    g_maskRequestedAnchorX = centerX;
    g_maskRequestedAnchorZ = centerZ;
    g_maskRequestedRadius = fieldRadius;
    {
        std::lock_guard<std::mutex> lock(g_maskMutex);
        g_maskPending = request;
    }
    g_maskCv.notify_one();
}

static void appendIcebergMesh(const AzgaarWorld* world) {
    g_icebergWithGeom = g_icebergDeferred = 0;
    g_glacierMaskRecords = g_iceUnsupported = 0;
    g_iceVertCount = g_iceIdxCount = 0;

    const char* env = getenv("ENGINE_AZGAAR_ICE_DISABLED");
    if (env && atoi(env)) {
        utils::info("Azgaar ice: disabled via ENGINE_AZGAAR_ICE_DISABLED");
        return;
    }

    const float surfaceY = azgaarSeaLevelMeters(world);
    for (const AzgaarIce& ice : world->ice) {
        if (ice.kind == AZGAAR_ICE_GLACIER) {
            g_glacierMaskRecords++;
            continue;
        }
        if (ice.kind != AZGAAR_ICE_ICEBERG) {
            g_iceUnsupported++;
            continue;
        }

        std::vector<float> points;
        std::vector<u32> triangles;
        if (!azgaarIceTriangulatePolygon(ice.pointsPx, &points, &triangles)) {
            utils::warn("Azgaar iceberg %u has invalid polygon geometry; deferred", ice.id);
            g_icebergDeferred++;
            continue;
        }
        const size_t pointCount = points.size() / 2u;
        if (pointCount == 0u || triangles.empty() ||
            g_vertCount > 0xFFFFFFFFu - pointCount ||
            g_idxCount > 0xFFFFFFFFu - triangles.size()) {
            utils::warn("Azgaar iceberg %u exceeds the mesh index capacity; deferred", ice.id);
            g_icebergDeferred++;
            continue;
        }

        growVerts(g_vertCount + pointCount);
        growIndices(g_idxCount + triangles.size());
        const u32 vertexBase = static_cast<u32>(g_vertCount);
        for (size_t i = 0; i < pointCount; ++i) {
            engine::SceneVertex vertex = {};
            azgaarMapToWorld(world, points[i * 2u], points[i * 2u + 1u],
                             &vertex.position[0], &vertex.position[2]);
            vertex.position[1] = surfaceY;
            // The polygon-ice shader path does not use ribbon flow coordinates;
            // a finite tangent keeps the shared vertex shader's normalize safe.
            vertex.tangent[0] = 1.0f;
            vertex.joints = 2u;
            g_verts[g_vertCount++] = vertex;
        }
        for (u32 index : triangles) {
            g_indices[g_idxCount++] = vertexBase + index;
        }
        g_icebergWithGeom++;
        g_iceVertCount += static_cast<u32>(pointCount);
        g_iceIdxCount += static_cast<u32>(triangles.size());
    }
}

// ── Build entry point ────────────────────────────────────────────────────
// CPU-only construction. The caller must clear the previous rivers on the
// main thread and keep `world` alive until azgaarRiversPublish().
void azgaarRiversBuildCpu(const AzgaarWorld* world,
                          float (*groundAt)(void* userData, float wx, float wz),
                          void* groundUserData) {
    g_segmentWater.clear();
    g_maskGroundAt = nullptr;
    g_maskGroundUserData = nullptr;
    const char* env = getenv("ENGINE_AZGAAR_RIVERS_DISABLED");
    if (env && atoi(env)) {
        utils::info("Azgaar rivers: disabled via ENGINE_AZGAAR_RIVERS_DISABLED");
        return;
    }
    const bool hasRivers = !world->rivers.empty() && world->riverCount > 0u;
    if (!hasRivers && world->ice.empty()) {
        utils::info("Azgaar rivers: no river or ice geometry, skipping");
        return;
    }

    g_buildWorld = world;
    g_buildStartMs = utils::millies();
    if (!hasRivers) {
        appendIcebergMesh(world);
        return;
    }
    g_maskGroundAt = groundAt;
    g_maskGroundUserData = groundUserData;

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

    // Samples within a river are independent until the final tangent and
    // smoothing pass. Chunk them so long rivers do not become a single
    // critical-path job; each job writes a disjoint range of samples.
    std::vector<std::vector<RiverSample>> riverSamples(world->riverCount);
    std::vector<u32> resampledCounts(world->riverCount, 0u);
    std::vector<RiverResampleJob> resampleJobs;
    resampleJobs.reserve(world->riverCount * 4u);
    for (u32 i = 0; i < world->riverCount; ++i) {
        const AzgaarRiver* r = &world->rivers[i];
        u32 samples = sampleCounts[i];
        if (r->pointCount < 2u || samples < 2u || r->pointsPx.empty() ||
            g_centerlines[i].wx.size() < 2u) {
            continue;
        }
        riverSamples[i].resize(samples);
        resampledCounts[i] = samples;
        for (u32 begin = 0u; begin < samples; begin += AZGAAR_RIVER_SAMPLE_CHUNK) {
            u32 end = std::min(begin + AZGAAR_RIVER_SAMPLE_CHUNK, samples);
            resampleJobs.push_back(RiverResampleJob{
                .world = world,
                .river = r,
                .centerline = &g_centerlines[i],
                .samples = &riverSamples[i],
                .begin = begin,
                .end = end,
                .groundAt = groundAt,
                .groundUserData = groundUserData,
            });
        }
    }
    if (!resampleJobs.empty()) {
        for (RiverResampleJob& job : resampleJobs) {
            utils::threadPoolAddWork(nullptr, runRiverResampleJob, &job);
        }
        utils::threadPoolWait(nullptr);
    }
    for (u32 i = 0; i < world->riverCount; ++i) {
        if (resampledCounts[i] >= 2u) {
            finalizeRiverSamples(world, riverSamples[i].data(), resampledCounts[i]);
        }
    }
    u32 riverWithGeom = 0;
    u32 frozenWithGeom = 0;
    for (u32 i = 0; i < world->riverCount; ++i) {
        const AzgaarRiver* r = &world->rivers[i];
        u32 samples = sampleCounts[i];
        if (r->pointCount < 2u || samples < 2u) continue;
        riverWithGeom++;
        if (r->group == AZGAAR_RIVER_FROZEN) frozenWithGeom++;

        float flowFactor = maxDischarge > 0.0f ? r->discharge / maxDischarge : 0.0f;

        RiverSample* smp = riverSamples[i].data();
        u32 n = resampledCounts[i];
        if (n < 2u) continue;

        // Publish the ribbon's water surface (arc length -> height).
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
        const bool frozen = r->group == AZGAAR_RIVER_FROZEN;
        size_t vBase = g_vertCount;
        for (u32 k = 0; k < n; ++k) {
            RiverSample* s = &smp[k];
            // Miter-limited perpendicular offset; see riverRibbonMiterAt.
            float px, pz;
            riverRibbonMiterAt(smp, k, n, &px, &pz);
            float halfW = s->ribbonWidthM * 0.5f;
            // The ribbon carries the channel cross-section parameters the
            // fragment shader needs to rebuild a smooth depth profile far
            // from the camera (where the rendered bed is the coarse 4 m
            // lattice): carve width, bank noise and centre carve depth in
            // normal.x/y/z, and target water depth in tangent.y (tangent.xz is flow).
            float carveW = s->ribbonWidthM / AZGAAR_RIVER_RIBBON_WIDTH_SCALE;
            float bankNoiseV = azgaarRiverBankNoiseAt(s->wx, s->wz);
            float profileDep = azgaarRiverCarveDepth(world, s->wx, s->wz);
            for (u32 j = 0; j < vertsPerSample; ++j) {
                float across = (j == 0u ? -halfW : halfW);
                engine::SceneVertex* v = &g_verts[g_vertCount++];
                v->position[0] = s->wx + px * across;
                v->position[1] = s->wy;
                v->position[2] = s->wz + pz * across;
                v->normal[0] = carveW;
                v->normal[1] = bankNoiseV;
                v->normal[2] = profileDep;
                v->tangent[0] = s->tx; v->tangent[1] = s->waterDepth;
                v->tangent[2] = s->tz;
                // The river shader uses this signed across-channel distance
                // for stable, flow-aligned ripple coordinates.
                v->tangent[3] = across;
                v->uv[0] = s->arcLen; v->uv[1] = flowFactor;
                v->joints = frozen ? 1u : 0u;
                v->weights = 0u;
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

    g_riverVertCount = static_cast<u32>(g_vertCount);
    g_riverIdxCount = static_cast<u32>(g_idxCount);
    appendIcebergMesh(world);

    // Build the spatial hash from the collected centerline points.
    buildHash();
    buildSegmentWater(world);
    g_riverWithGeom = riverWithGeom;
    g_frozenWithGeom = frozenWithGeom;
}

void azgaarRiversPublish(void) {
    if (!g_buildWorld) return;
    g_riverWorld = g_buildWorld;
    g_buildWorld = nullptr;
    g_riverReady.store(true, std::memory_order_release);

    // Vulkan publication stays on the main thread; the CPU build above only
    // prepares the pending mesh and grass-mask data.
    if (g_vertCount && g_idxCount) {
        vulkanAzgaarRiverSetMesh(g_verts.data(), static_cast<u32>(g_vertCount), g_indices.data(), static_cast<u32>(g_idxCount));
    }

    if (g_riverWorld->riverCount > 0u) {
        float anchorX = 0.0f, anchorZ = 0.0f;
        engine::Entity* camEntity = engine::cameraGetEntity();
        if (camEntity) {
            engine::Transform* t = getComponent(camEntity->scene, engine::Transform, camEntity->id);
            if (t) { anchorX = t->pos[0]; anchorZ = t->pos[2]; }
        }
        azgaarRiverGrassMaskUpdate(anchorX, anchorZ);
    }

    utils::info("Azgaar rivers: %u rivers (%u with geometry, %u frozen), %u ribbon verts, %u indices, "
          "%u hash points, %u wet decals",
          g_riverWorld->riverCount, g_riverWithGeom, g_frozenWithGeom,
          g_riverVertCount, g_riverIdxCount, static_cast<u32>(g_hashCount), g_decalCount);
    utils::info("Azgaar ice: %u icebergs implemented, %u deferred, %u verts, %u indices; "
          "%u glacier terrain-mask records, %u unsupported; total mesh %u verts/%u indices, built in %.1f ms",
          g_icebergWithGeom, g_icebergDeferred, g_iceVertCount, g_iceIdxCount,
          g_glacierMaskRecords, g_iceUnsupported, static_cast<u32>(g_vertCount),
          static_cast<u32>(g_idxCount), utils::millies() - g_buildStartMs);
}

void azgaarRiversInit(const AzgaarWorld* world,
                      float (*groundAt)(void* userData, float wx, float wz),
                      void* groundUserData) {
    const char* env = getenv("ENGINE_AZGAAR_RIVERS_DISABLED");
    if (env && atoi(env)) {
        utils::info("Azgaar rivers: disabled via ENGINE_AZGAAR_RIVERS_DISABLED");
        return;
    }
    if ((world->rivers.empty() || world->riverCount == 0u) && world->ice.empty()) {
        utils::info("Azgaar rivers: no river or ice geometry, skipping");
        return;
    }
    azgaarRiversClear();
    azgaarRiversBuildCpu(world, groundAt, groundUserData);
    azgaarRiversPublish();
}
}  // namespace game

#include "azgaar/AzgaarLandmarks.h"
#include "azgaar/AzgaarProps.h"
#include "azgaar/AzgaarRivers.h"
#include "azgaar/AzgaarWorld.h"
#include "renderer/decal/Decal.h"
#include "renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.h"
#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/*
 * AzgaarLandmarks (workstream E)
 * -----------------------------------------------------------------
 * Landmark and route-crossing pass at load: each modelled marker kind becomes
 * deterministic props (seeded by map name + marker id) uploaded to the
 * azgaar_props pass' landmark slot; hot-springs/water-sources become pool
 * decals; sacred-forests publish 300 m density discs for the scatter's
 * azgaarLandmarksForestBoost query.
 *
 * Kill switch: ENGINE_AZGAAR_LANDMARKS_DISABLED=1.
 */

// ── Deterministic RNG (seeded by map name + marker id) ────────────────────

namespace game {
static u32 landHash3(u32 a, u32 b, u32 c) {
    u32 h = a * 0x8da6b343u ^ b * 0xc2b2ae35u ^ c * 0x27d4eb2fu;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return h ^ (h >> 15);
}

static u32 landMapSeed(const char* name) {
    u32 h = 2166136261u; // FNV-1a (same seed as the props scatter / settlements)
    if (name) {
        for (const char* p = name; *p; p++) {
            h ^= static_cast<u32>(static_cast<unsigned char>(*p));
            h *= 16777619u;
        }
    }
    return h ? h : 1u;
}

// Stable [0,1) random from (marker seed, salt).
static float landRand(u32 seed, u32 salt) {
    u32 h = landHash3(seed, salt, 0x85ebca6bu);
    return static_cast<float>(h >> 8) / 16777216.0f;
}

static float landClamp01Jit(u32 seed, u32 salt, float lo, float hi) {
    return lo + (hi - lo) * landRand(seed, salt);
}

// ── State ──────────────────────────────────────────────────────────────────

static const AzgaarWorld* g_world = nullptr;
static bool               g_disabled = false;
static u32                g_mapSeed;

static std::vector<engine::PropInstance>  g_instances;
static u32                        g_instanceCount = 0;
static std::vector<engine::PropTileRange> g_ranges;
static u32                        g_rangeCount = 0;

// Pool decal handles (hot-springs / water-sources).
static std::vector<u32> g_decals;

// Sacred-forest density discs.  `g_discCount` is published LAST (pool threads
// read it via azgaarLandmarksForestBoost while tiles stream).
struct LandDisc {
    float wx, wz;
};
static std::vector<LandDisc> g_discs;
static volatile u32 g_discCount = 0;
#define LANDMARK_FOREST_DISC_R 300.0f
#define LANDMARK_FOREST_BOOST 3.0f

// ── Instance staging ───────────────────────────────────────────────────────

static void landPush(engine::PropInstance* temp, u32 cap, u32* w,
                     float x, float y, float z, float yaw, float scale, u32 species,
                     float cr, float cg, float cb, float pitch = 0.0f, float roll = 0.0f,
                     float twist = 0.0f, float widthScale = 1.0f, u32 variant = 0u) {
    if (*w >= cap) return;
    engine::PropInstance* p = &temp[(*w)++];
    p->pos[0]   = x;
    p->pos[1]   = y;
    p->pos[2]   = z;
    p->yaw      = yaw;
    p->scale    = scale;
    p->color[0] = cr;
    p->color[1] = cg;
    p->color[2] = cb;
    p->phase    = 0.0f;
    if (species == AZGAAR_PROP_BRIDGE) {
        // Bridges are rigid (no wind sway); phase carries a deterministic
        // per-bridge wood-grain / bleaching seed from its world position.
        u32 h = static_cast<u32>(static_cast<i32>(floorf(x))) * 2654435761u ^
                static_cast<u32>(static_cast<i32>(floorf(z))) * 2246822519u;
        p->phase = 2.0f * static_cast<float>(M_PI) *
                   (static_cast<float>(h & 0xFFFFFFu) / 16777215.0f);
    }
    p->species  = species;
    p->pitch    = pitch;
    p->roll     = roll;
    p->twist    = twist;
    p->variant  = variant;
    p->widthScale = widthScale;
}

static float landGroundY(float (*groundAt)(void*, float, float), void* ud, float wx, float wz) {
    return groundAt ? groundAt(ud, wx, wz) : 0.0f;
}

// Automatic bridges are derived from the same world-space river centerlines
// used to carve the terrain.  The carve index already has a spatial grid, so
// route queries only inspect river segments in cells touched by the route.
#define LAND_BRIDGE_CROSSING_DEDUP_M 12.0f
#define LAND_BRIDGE_AUTHORED_DEDUP_M 60.0f
#define LAND_BRIDGE_BANK_MARGIN_M    4.0f
#define LAND_BRIDGE_MAX_SPAN_M       96.0f

struct LandBridgeCrossing {
    float x, z;
    float dirX, dirZ;  // unit route direction; the deck follows local +Z
    float span;
    float widthScale;
};

// The river ribbon and its road-exclusion mask extend beyond the carved
// channel. Cover that full footprint, plus a bank margin on each side, so the
// deck reaches the approach instead of ending inside the masked gap.
static float landBridgeBaseSpan(float carveWidth) {
    float span = carveWidth * AZGAAR_RIVER_RIBBON_WIDTH_SCALE + 2.0f * LAND_BRIDGE_BANK_MARGIN_M;
    if (span < 8.0f) span = 8.0f;
    if (span > LAND_BRIDGE_MAX_SPAN_M) span = LAND_BRIDGE_MAX_SPAN_M;
    return span;
}

// A shallow route/river intersection needs a longer deck along the route.
// Compensate the local X/Y scale so the deck keeps the same physical cross-section
// as a perpendicular crossing instead of becoming wide or tall as its span grows.
static float landBridgeCrossingSpan(float carveWidth,
                                    float routeX, float routeZ,
                                    float riverX, float riverZ,
                                    float* outWidthScale) {
    const float baseSpan = landBridgeBaseSpan(carveWidth);
    const float riverLen = sqrtf(riverX * riverX + riverZ * riverZ);
    float sinAngle = 1.0f;
    if (riverLen > 1e-6f) {
        sinAngle = fabsf(routeX * riverZ - routeZ * riverX) / riverLen;
        // Keep nearly parallel crossings bounded instead of creating an
        // unbounded deck; ordinary crossings use the exact angle.
        if (sinAngle < 0.25f) sinAngle = 0.25f;
        if (sinAngle > 1.0f) sinAngle = 1.0f;
    }
    float span = baseSpan / sinAngle;
    if (span > LAND_BRIDGE_MAX_SPAN_M) span = LAND_BRIDGE_MAX_SPAN_M;
    *outWidthScale = baseSpan / span;
    return span;
}

static bool landSegmentIntersection(float ax, float az, float bx, float bz,
                                    float cx, float cz, float dx, float dz,
                                    float* outX, float* outZ, float* outU) {
    float rx = bx - ax, rz = bz - az;
    float sx = dx - cx, sz = dz - cz;
    float denom = rx * sz - rz * sx;
    if (fabsf(denom) < 1e-6f) return false;  // parallel or degenerate

    float qx = cx - ax, qz = cz - az;
    float t = (qx * sz - qz * sx) / denom;
    float u = (qx * rz - qz * rx) / denom;
    if (t < 0.0f || t > 1.0f || u < 0.0f || u > 1.0f) return false;

    *outX = ax + rx * t;
    *outZ = az + rz * t;
    *outU = u;
    return true;
}

static void landFindBridgeCrossings(const AzgaarWorld* world,
                                    std::vector<LandBridgeCrossing>* out) {
    out->clear();
    if (!world || world->routes.empty()) return;

    const AzgaarRiverCarveIndex& idx = world->riverCarve;
    if (idx.segs.empty() || idx.cellSegs.empty() || idx.cellStart.empty() ||
        idx.cellSize <= 0.0f || idx.cellsX == 0u || idx.cellsZ == 0u) return;

    std::vector<u32> seen(idx.segs.size(), 0u);
    u32 stamp = 0u;
    std::vector<float> wx, wz;

    for (u32 r = 0; r < world->routeCount; ++r) {
        const AzgaarRoute* route = &world->routes[r];
        if (route->group == AZGAAR_ROUTE_SEAROUTE || route->pointCount < 2u) continue;
        u32 n = route->pointCount;
        if (route->points.size() < n) continue;

        wx.resize(n);
        wz.resize(n);
        for (u32 p = 0; p < n; ++p) {
            azgaarMapToWorld(world, route->points[p].x, route->points[p].y, &wx[p], &wz[p]);
        }

        for (u32 i = 0; i + 1u < n; ++i) {
            float ax = wx[i], az = wz[i];
            float bx = wx[i + 1u], bz = wz[i + 1u];
            float rx = bx - ax, rz = bz - az;
            float len = sqrtf(rx * rx + rz * rz);
            if (len < 1e-4f) continue;

            float minX = fminf(ax, bx), maxX = fmaxf(ax, bx);
            float minZ = fminf(az, bz), maxZ = fmaxf(az, bz);
            i32 x0 = static_cast<i32>(floorf((minX - idx.minX) / idx.cellSize));
            i32 x1 = static_cast<i32>(floorf((maxX - idx.minX) / idx.cellSize));
            i32 z0 = static_cast<i32>(floorf((minZ - idx.minZ) / idx.cellSize));
            i32 z1 = static_cast<i32>(floorf((maxZ - idx.minZ) / idx.cellSize));
            if (x1 < 0 || z1 < 0 || x0 >= static_cast<i32>(idx.cellsX) ||
                z0 >= static_cast<i32>(idx.cellsZ)) continue;
            if (x0 < 0) x0 = 0;
            if (z0 < 0) z0 = 0;
            if (x1 >= static_cast<i32>(idx.cellsX)) x1 = static_cast<i32>(idx.cellsX) - 1;
            if (z1 >= static_cast<i32>(idx.cellsZ)) z1 = static_cast<i32>(idx.cellsZ) - 1;

            ++stamp;
            if (stamp == 0u) {
                std::fill(seen.begin(), seen.end(), 0u);
                stamp = 1u;
            }

            for (i32 z = z0; z <= z1; ++z) {
                for (i32 x = x0; x <= x1; ++x) {
                    size_t cell = static_cast<size_t>(z) * idx.cellsX + static_cast<size_t>(x);
                    u32 begin = idx.cellStart[cell];
                    u32 end = idx.cellStart[cell + 1u];
                    for (u32 k = begin; k < end; ++k) {
                        u32 segmentIndex = idx.cellSegs[k];
                        if (seen[segmentIndex] == stamp) continue;
                        seen[segmentIndex] = stamp;

                        const AzgaarRiverCarveSeg& s = idx.segs[segmentIndex];
                        float xHit, zHit, u;
                        if (!landSegmentIntersection(ax, az, bx, bz,
                                                     s.ax, s.az, s.bx, s.bz,
                                                     &xHit, &zHit, &u)) continue;

                        float width = s.widthA + (s.widthB - s.widthA) * u;
                        float widthScale;
                        float span = landBridgeCrossingSpan(width, rx / len, rz / len,
                                                            s.bx - s.ax, s.bz - s.az,
                                                            &widthScale);
                        LandBridgeCrossing crossing = {
                            xHit, zHit, rx / len, rz / len, span, widthScale,
                        };
                        out->push_back(crossing);
                    }
                }
            }
        }
    }

    // A crossing at a shared route/river vertex can be found from both
    // adjoining segments.  Sort by X and remove only nearby duplicates; the
    // reverse scan is bounded by the dedup radius in X.
    std::sort(out->begin(), out->end(), [](const LandBridgeCrossing& a, const LandBridgeCrossing& b) {
        if (a.x != b.x) return a.x < b.x;
        return a.z < b.z;
    });
    std::vector<LandBridgeCrossing> unique;
    unique.reserve(out->size());
    const float dedup2 = LAND_BRIDGE_CROSSING_DEDUP_M * LAND_BRIDGE_CROSSING_DEDUP_M;
    for (const LandBridgeCrossing& c : *out) {
        bool duplicate = false;
        for (auto it = unique.rbegin();
             it != unique.rend() && c.x - it->x <= LAND_BRIDGE_CROSSING_DEDUP_M; ++it) {
            float dx = c.x - it->x, dz = c.z - it->z;
            if (dx * dx + dz * dz < dedup2) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) unique.push_back(c);
    }
    out->swap(unique);
}

static float landBridgeSurfaceY(const AzgaarWorld* world,
                                float (*groundAt)(void*, float, float), void* ud,
                                float wx, float wz) {
    // Use the rendered heightmap directly: the road corridor height comes from
    // coarse uncarved cell heights and is not flattened into the terrain, so
    // fitting a deck to it lifts the bridge off a carved river bank.
    float y = landGroundY(groundAt, ud, wx, wz);
    return fmaxf(y, azgaarSeaLevelMeters(world));
}

// Fit the deck top between the two approach surfaces.  The top at local
// z = +/-0.5 is y = 0; the underside extends into the bank. Pitch fits the
// centreline and roll/twist fit the cross-slope without moving that centreline.
static void landPushBridge(engine::PropInstance* temp, u32 cap, u32* w,
                           const AzgaarWorld* world,
                           float x, float z, float dirX, float dirZ, float span, float widthScale,
                           float (*groundAt)(void*, float, float), void* ud, u32 seed) {
    float halfSpan = span * 0.5f;
    float bankAX = x - dirX * halfSpan;
    float bankAZ = z - dirZ * halfSpan;
    float bankBX = x + dirX * halfSpan;
    float bankBZ = z + dirZ * halfSpan;
    float bankAY = landBridgeSurfaceY(world, groundAt, ud, bankAX, bankAZ);
    float bankBY = landBridgeSurfaceY(world, groundAt, ud, bankBX, bankBZ);
    float rise = bankBY - bankAY;
    float pitch = -atan2f(rise, span);
    float scale = sqrtf(span * span + rise * rise);
    float y = (bankAY + bankBY) * 0.5f;

    // Local +X is the width axis after yaw.  Fit roll independently at each
    // bank and interpolate it along the deck to follow changing cross-slopes.
    const float halfWidth = AZGAAR_BRIDGE_HALF_WIDTH * scale * widthScale;
    const float widthX = dirZ;
    const float widthZ = -dirX;
    const float aLeftY = landBridgeSurfaceY(world, groundAt, ud,
                                            bankAX + widthX * halfWidth,
                                            bankAZ + widthZ * halfWidth);
    const float aRightY = landBridgeSurfaceY(world, groundAt, ud,
                                             bankAX - widthX * halfWidth,
                                             bankAZ - widthZ * halfWidth);
    const float bLeftY = landBridgeSurfaceY(world, groundAt, ud,
                                            bankBX + widthX * halfWidth,
                                            bankBZ + widthZ * halfWidth);
    const float bRightY = landBridgeSurfaceY(world, groundAt, ud,
                                             bankBX - widthX * halfWidth,
                                             bankBZ - widthZ * halfWidth);
    const float rollA = atan2f(aLeftY - aRightY, 2.0f * halfWidth);
    const float rollB = atan2f(bLeftY - bRightY, 2.0f * halfWidth);
    const float twist = rollB - rollA;

    float jit = landClamp01Jit(seed, 1, 0.90f, 1.10f);
    const u32 variant = widthScale < 0.95f ? 1u : 0u;
    landPush(temp, cap, w, x, y, z, atan2f(dirX, dirZ), scale, AZGAAR_PROP_BRIDGE,
             0.42f * jit, 0.31f * jit, 0.19f * jit, pitch, rollA, twist, widthScale, variant);
}

static void landGenCrossingBridge(const AzgaarWorld* world, const LandBridgeCrossing& c, u32 seed,
                                  float (*groundAt)(void*, float, float), void* ud,
                                  engine::PropInstance* temp, u32 cap, u32* w) {
    landPushBridge(temp, cap, w, world, c.x, c.z, c.dirX, c.dirZ, c.span, c.widthScale,
                   groundAt, ud, seed);
}

// ── Per-kind generation ────────────────────────────────────────────────────

// Volcano: one cone+crater instance, 420..850 m tall (clamped to the species
// range), grey rock tinted with deterministic jitter.
static void landGenVolcano(const AzgaarMarker* m, u32 seed,
                           float (*groundAt)(void*, float, float), void* ud,
                           engine::PropInstance* temp, u32 cap, u32* w) {
    float jit   = landClamp01Jit(seed, 1, 0.90f, 1.10f);
    float scale = landClamp01Jit(seed, 2, 420.0f, 850.0f);
    if (scale > 900.0f) scale = 900.0f;
    float gy = landGroundY(groundAt, ud, m->wx, m->wz);
    landPush(temp, cap, w, m->wx, gy, m->wz,
             landRand(seed, 3) * 2.0f * M_PI, scale, AZGAAR_PROP_VOLCANO,
             0.42f * jit, 0.40f * jit, 0.38f * jit);
}

// Lighthouse v1: grey tower + near-white cap instance standing on its top
// (22% of the total height), reading as the lit lantern from afar.
static void landGenLighthouse(const AzgaarMarker* m, u32 seed,
                              float (*groundAt)(void*, float, float), void* ud,
                              engine::PropInstance* temp, u32 cap, u32* w) {
    float h   = landClamp01Jit(seed, 1, 22.0f, 30.0f);
    float jit = landClamp01Jit(seed, 2, 0.92f, 1.08f);
    float yaw = landRand(seed, 3) * 2.0f * M_PI;
    float gy  = landGroundY(groundAt, ud, m->wx, m->wz);
    landPush(temp, cap, w, m->wx, gy, m->wz, yaw, h, AZGAAR_PROP_LIGHTHOUSE,
             0.82f * jit, 0.80f * jit, 0.76f * jit);
    landPush(temp, cap, w, m->wx, gy + 0.78f * h, m->wz, yaw, 0.22f * h,
             AZGAAR_PROP_LIGHTHOUSE_CAP, 0.98f, 0.97f, 0.92f);
}

// Ruins: 3-5 half-buried broken columns/arches in a golden-angle cluster.
static void landGenRuins(const AzgaarMarker* m, u32 seed,
                         float (*groundAt)(void*, float, float), void* ud,
                         engine::PropInstance* temp, u32 cap, u32* w) {
    u32   n  = 3u + static_cast<u32>(landRand(seed, 1) * 3.0f); // 3..5
    float ga = 2.39996f;                              // golden angle
    for (u32 k = 0; k < n; k++) {
        u32   salt = 10u + k * 7u;
        float ang  = ga * static_cast<float>(k) + landRand(seed, salt) * 0.5f;
        float rad  = 4.0f + 18.0f * sqrtf(landRand(seed, salt + 1u));
        float px   = m->wx + cosf(ang) * rad;
        float pz   = m->wz + sinf(ang) * rad;
        float gy   = landGroundY(groundAt, ud, px, pz);
        float sink = 0.3f + 1.2f * landRand(seed, salt + 2u); // half-buried
        float jit  = landClamp01Jit(seed, salt + 3u, 0.85f, 1.15f);
        bool  col  = landRand(seed, salt + 4u) < 0.7f;
        float sc   = col ? landClamp01Jit(seed, salt + 5u, 2.5f, 4.5f)
                         : landClamp01Jit(seed, salt + 5u, 3.0f, 5.0f);
        landPush(temp, cap, w, px, gy - sink, pz,
                 landRand(seed, salt + 6u) * 2.0f * M_PI, sc,
                 col ? AZGAAR_PROP_RUIN_COLUMN : AZGAAR_PROP_RUIN_ARCH,
                 0.55f * jit, 0.53f * jit, 0.50f * jit);
    }
}

// Mine: timber headframe + 2-3 scattered rocks.
static void landGenMine(const AzgaarMarker* m, u32 seed,
                        float (*groundAt)(void*, float, float), void* ud,
                        engine::PropInstance* temp, u32 cap, u32* w) {
    float jit = landClamp01Jit(seed, 1, 0.90f, 1.10f);
    float sc  = landClamp01Jit(seed, 2, 4.0f, 6.0f);
    float gy  = landGroundY(groundAt, ud, m->wx, m->wz);
    landPush(temp, cap, w, m->wx, gy, m->wz,
             landRand(seed, 3) * 2.0f * M_PI, sc, AZGAAR_PROP_MINE_FRAME,
             0.45f * jit, 0.33f * jit, 0.20f * jit);
    u32   n  = 2u + static_cast<u32>(landRand(seed, 4) * 2.0f); // 2..3
    float ga = 2.39996f;
    for (u32 k = 0; k < n; k++) {
        u32   salt = 20u + k * 5u;
        float ang  = ga * static_cast<float>(k) + landRand(seed, salt);
        float rad  = 2.0f + 3.0f * landRand(seed, salt + 1u);
        float px   = m->wx + cosf(ang) * rad;
        float pz   = m->wz + sinf(ang) * rad;
        float rjit = landClamp01Jit(seed, salt + 2u, 0.85f, 1.15f);
        landPush(temp, cap, w, px, landGroundY(groundAt, ud, px, pz), pz,
                 landRand(seed, salt + 3u) * 2.0f * M_PI,
                 landClamp01Jit(seed, salt + 4u, 2.0f, 6.0f), AZGAAR_PROP_ROCK,
                 0.50f * rjit, 0.50f * rjit, 0.50f * rjit);
    }
}

// Bridge: one plank-bridge instance (deck authored unit-length along local
// +Z) across the river at the marker cell.  The river hash gives the span
// and the local flow direction sets the yaw.
static void landGenBridge(const AzgaarWorld* world, const AzgaarMarker* m, u32 seed,
                          float (*groundAt)(void*, float, float), void* ud,
                          engine::PropInstance* temp, u32 cap, u32* w) {
    AzgaarRiverNearHit hits[16];
    u32 nh = azgaarRiversNear(m->wx, m->wz, 60.0f, hits, 16);
    if (nh == 0) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            utils::warn("azgaarLandmarks: bridge marker %u has no river within 60 m; skipped", m->id);
        }
        return;
    }
    u32 nearest = 0;
    float bestD = -1.0f;
    for (u32 i = 0; i < nh; i++) {
        float dx = hits[i].wx - m->wx;
        float dz = hits[i].wz - m->wz;
        float d  = dx * dx + dz * dz;
        if (bestD < 0.0f || d < bestD) {
            bestD  = d;
            nearest = i;
        }
    }
    // Farthest point of the SAME river = local flow direction.
    u32 farthest = nearest;
    float farD = -1.0f;
    for (u32 i = 0; i < nh; i++) {
        if (hits[i].riverId != hits[nearest].riverId) continue;
        float dx = hits[i].wx - hits[nearest].wx;
        float dz = hits[i].wz - hits[nearest].wz;
        float d  = dx * dx + dz * dz;
        if (d > farD) {
            farD     = d;
            farthest = i;
        }
    }
    float dirX = hits[farthest].wx - hits[nearest].wx;
    float dirZ = hits[farthest].wz - hits[nearest].wz;
    float len  = sqrtf(dirX * dirX + dirZ * dirZ);
    if (len < 0.5f) {
        dirX = 1.0f;
        dirZ = 0.0f;
        len  = 1.0f;
    }
    dirX /= len;
    dirZ /= len;

    float span = landBridgeBaseSpan(hits[nearest].carveWidthM);

    // The deck runs perpendicular to the river; fit its endpoints to the
    // approach surfaces on either side rather than to the carved river bed.
    float deckX = -dirZ;
    float deckZ = dirX;
    landPushBridge(temp, cap, w, world, hits[nearest].wx, hits[nearest].wz,
                   deckX, deckZ, span, 1.0f, groundAt, ud, seed);
}

// Hot-spring / water-source: a small round pool decal (steam is skipped in
// v1 — the props pass has no billboarded alpha quads).
static void landGenPoolDecal(const AzgaarMarker* m, u32 seed, bool hot,
                             float (*groundAt)(void*, float, float), void* ud) {
    float r  = hot ? landClamp01Jit(seed, 1, 3.0f, 6.0f)
                   : landClamp01Jit(seed, 1, 4.0f, 8.0f);
    float gy = landGroundY(groundAt, ud, m->wx, m->wz);

    engine::DecalInstance d = {};
    d.position[0]   = m->wx;
    d.position[1]   = gy + 40.0f; // tall projector like the river decals
    d.position[2]   = m->wz;
    d.halfExtents[0] = r;
    d.halfExtents[1] = 140.0f;
    d.halfExtents[2] = r;
    glm_quat_identity(d.rotation);
    vec4 col = {hot ? 0.36f : 0.25f, hot ? 0.52f : 0.40f, 0.55f, hot ? 0.85f : 0.80f};
    glm_vec4_copy(col, d.color);
    d.textureId      = DECAL_PROCEDURAL_CIRCLE_TEXTURE;
    d.flags          = engine::DECAL_FLAG_GROUND_ONLY;
    d.opacity        = 1.0f;
    d.normalThreshold = 0.28f;
    d.edgeFeather    = 0.5f;
    d.uvScale[0]     = 1.0f;
    d.uvScale[1]     = 1.0f;
    u32 handle = engine::decalAdd(&d);
    if (handle != DECAL_INVALID_HANDLE) g_decals.push_back(handle);
}

// ── Public API ─────────────────────────────────────────────────────────────

void azgaarLandmarksInit(const AzgaarWorld* world,
                         float (*groundAt)(void* userData, float wx, float wz),
                         void* groundUserData,
                         float (*bridgeGroundAt)(void* userData, float wx, float wz),
                         void* bridgeGroundUserData) {
    if (!world) return;
    azgaarLandmarksClear();
    g_world    = world;
    g_mapSeed  = landMapSeed(world->mapName);
    g_disabled = getenv("ENGINE_AZGAAR_LANDMARKS_DISABLED") != nullptr;
    if (g_disabled) return;

    if (!bridgeGroundAt) {
        bridgeGroundAt = groundAt;
        bridgeGroundUserData = groundUserData;
    }

    std::vector<LandBridgeCrossing> crossings;
    landFindBridgeCrossings(world, &crossings);

    // Budget the temp buffer exactly: worst case per marker kind, plus one
    // upper-bound slot for each automatically detected crossing.
    u32 cap = static_cast<u32>(crossings.size());
    for (u32 i = 0; i < world->markerCount; i++) {
        switch (world->markers[i].kind) {
        case AZGAAR_MARKER_VOLCANO: cap += 1; break;
        case AZGAAR_MARKER_LIGHTHOUSE: cap += 2; break;
        case AZGAAR_MARKER_RUINS: cap += 5; break;
        case AZGAAR_MARKER_MINE: cap += 4; break; // frame + 3 rocks
        case AZGAAR_MARKER_BRIDGE: cap += 1; break;
        default: break; // decals / sacred discs add no instances
        }
    }
    if (cap == 0) return;

    std::vector<engine::PropInstance> temp(cap);
    u32 write = 0;
    u32 volcanoes = 0, lighthouses = 0, ruins = 0, mines = 0, bridges = 0, pools = 0,
        sacred = 0;
    for (u32 i = 0; i < world->markerCount; i++) {
        const AzgaarMarker* m = &world->markers[i];
        u32 seed = g_mapSeed ^ m->id * 374761393u;
        switch (m->kind) {
        case AZGAAR_MARKER_VOLCANO:
            landGenVolcano(m, seed, groundAt, groundUserData, temp.data(), cap, &write);
            volcanoes++;
            break;
        case AZGAAR_MARKER_LIGHTHOUSE:
            landGenLighthouse(m, seed, groundAt, groundUserData, temp.data(), cap, &write);
            lighthouses++;
            break;
        case AZGAAR_MARKER_RUINS:
            landGenRuins(m, seed, groundAt, groundUserData, temp.data(), cap, &write);
            ruins++;
            break;
        case AZGAAR_MARKER_MINE:
            landGenMine(m, seed, groundAt, groundUserData, temp.data(), cap, &write);
            mines++;
            break;
        case AZGAAR_MARKER_BRIDGE:
            landGenBridge(world, m, seed, bridgeGroundAt, bridgeGroundUserData, temp.data(), cap, &write);
            bridges++;
            break;
        case AZGAAR_MARKER_HOT_SPRING:
            landGenPoolDecal(m, seed, true, groundAt, groundUserData);
            pools++;
            break;
        case AZGAAR_MARKER_WATER_SOURCE:
            landGenPoolDecal(m, seed, false, groundAt, groundUserData);
            pools++;
            break;
        case AZGAAR_MARKER_SACRED_FOREST: {
            // Publish discs with the count LAST (pool threads poll it).
            g_discs.resize(sacred + 1u);
            g_discs[sacred].wx = m->wx;
            g_discs[sacred].wz = m->wz;
            sacred++;
            g_discCount = sacred;
            break;
        }
        default: break;
        }
    }
    const u32 authoredWrite = write;
    u32 autoBridges = 0;
    for (u32 i = 0; i < static_cast<u32>(crossings.size()); ++i) {
        const LandBridgeCrossing& c = crossings[i];
        bool duplicate = false;
        for (u32 j = 0; j < authoredWrite; ++j) {
            if (temp[j].species != AZGAAR_PROP_BRIDGE) continue;
            float dx = temp[j].pos[0] - c.x;
            float dz = temp[j].pos[2] - c.z;
            if (dx * dx + dz * dz < LAND_BRIDGE_AUTHORED_DEDUP_M * LAND_BRIDGE_AUTHORED_DEDUP_M) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;

        u32 seed = g_mapSeed ^ (i + 1u) * 374761393u;
        u32 before = write;
        landGenCrossingBridge(world, c, seed, bridgeGroundAt, bridgeGroundUserData, temp.data(), cap, &write);
        if (write != before) autoBridges++;
    }
    g_instanceCount = write;

    // Group the unsorted instances by species, then upload to the pass.
    u32 perSpecies[AZGAAR_PROP_COUNT] = {};
    for (u32 i = 0; i < g_instanceCount; i++) {
        u32 sp = temp[i].species;
        if (sp < AZGAAR_PROP_COUNT) perSpecies[sp]++;
    }
    if (g_instanceCount > 0) {
        g_instances.resize(g_instanceCount);
        u32 offsets[AZGAAR_PROP_COUNT] = {};
        u32 acc = 0;
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            offsets[s] = acc;
            acc += perSpecies[s];
        }
        u32 cursor[AZGAAR_PROP_COUNT] = {};
        for (u32 i = 0; i < g_instanceCount; i++) {
            u32 sp = temp[i].species;
            u32 dst = offsets[sp] + cursor[sp]++;
            g_instances[dst] = temp[i];
        }
        std::stable_sort(g_instances.begin(), g_instances.end(),
                         [](const engine::PropInstance& a, const engine::PropInstance& b) {
                             if (a.species != b.species) return a.species < b.species;
                             return a.variant < b.variant;
                         });
        g_ranges.clear();
        u32 start = 0;
        while (start < g_instanceCount) {
            u32 end = start + 1u;
            while (end < g_instanceCount &&
                   g_instances[end].species == g_instances[start].species &&
                   g_instances[end].variant == g_instances[start].variant) {
                end++;
            }
            g_ranges.push_back(engine::PropTileRange{
                .species = g_instances[start].species,
                .variant = g_instances[start].variant,
                .start = start,
                .count = end - start,
                .aabb = {},
            });
            start = end;
        }
        g_rangeCount = static_cast<u32>(g_ranges.size());

        float halfW = static_cast<float>(world->widthPx * 0.5) * static_cast<float>(world->metersPerPixel) + 40.0f;
        float halfH = static_cast<float>(world->heightPx * 0.5) * static_cast<float>(world->metersPerPixel) + 40.0f;
        float aabbMin[3] = {-halfW, -20.0f, -halfH};
        float aabbMax[3] = {halfW, world->maxLandHeightM + 900.0f + 20.0f, halfH};
        azgaarPropsRegisterGlobal(g_instances.data(), g_instanceCount,
                                      g_ranges.data(), g_rangeCount, aabbMin, aabbMax, true);
    }

    utils::info("azgaarLandmarks: %u instances in %u species ranges "
         "(volcanoes=%u lighthouses=%u ruins=%u mines=%u bridges=%u auto-bridges=%u pool-decals=%u sacred-forests=%u)",
         g_instanceCount, g_rangeCount, volcanoes, lighthouses, ruins, mines, bridges,
         autoBridges, pools, sacred);
    // TEMP DEBUG: dump the marquee landmark transforms for screenshot setup.
    // Keep the bridge dump bounded now that crossings can add many instances.
    u32 debugBridgeCount = 0;
    for (u32 i = 0; i < g_instanceCount; i++) {
        u32 sp = g_instances[i].species;
        bool isBridge = sp == AZGAAR_PROP_BRIDGE;
        if (isBridge && debugBridgeCount >= 8u) continue;
        if (isBridge) debugBridgeCount++;
        if (sp == AZGAAR_PROP_VOLCANO || sp == AZGAAR_PROP_LIGHTHOUSE || isBridge) {
            utils::info("TEMP landmark species=%u pos=(%.1f, %.1f, %.1f) yaw=%.1f scale=%.1f",
                 sp, g_instances[i].pos[0], g_instances[i].pos[1], g_instances[i].pos[2],
                 static_cast<double>(g_instances[i].yaw), g_instances[i].scale);
        }
    }
}

static void landFootprintAxes(float yaw, float axes[2][2]) {
    float c = cosf(yaw);
    float s = sinf(yaw);
    axes[0][0] = c;   axes[0][1] = -s;  // local X
    axes[1][0] = s;   axes[1][1] = c;   // local Z
}

static bool landFootprintsOverlap(float ax, float az, float ayaw, float ahx, float ahz,
                                  float bx, float bz, float byaw, float bhx, float bhz) {
    float a[2][2], b[2][2];
    landFootprintAxes(ayaw, a);
    landFootprintAxes(byaw, b);
    const float axes[4][2] = {
        {a[0][0], a[0][1]}, {a[1][0], a[1][1]},
        {b[0][0], b[0][1]}, {b[1][0], b[1][1]},
    };
    for (u32 i = 0; i < 4u; ++i) {
        float axisX = axes[i][0], axisZ = axes[i][1];
        float ar = ahx * fabsf(a[0][0] * axisX + a[0][1] * axisZ) +
                   ahz * fabsf(a[1][0] * axisX + a[1][1] * axisZ);
        float br = bhx * fabsf(b[0][0] * axisX + b[0][1] * axisZ) +
                   bhz * fabsf(b[1][0] * axisX + b[1][1] * axisZ);
        float distance = fabsf((bx - ax) * axisX + (bz - az) * axisZ);
        if (distance > ar + br) return false;
    }
    return true;
}

bool azgaarLandmarksBridgeFootprintOverlap(float wx, float wz, float yaw,
                                           float halfX, float halfZ) {
    // A small clearance keeps roof eaves and the bridge end posts from touching.
    constexpr float clearance = 0.5f;
    for (u32 i = 0; i < g_instanceCount; ++i) {
        const engine::PropInstance& bridge = g_instances[i];
        if (bridge.species != AZGAAR_PROP_BRIDGE) continue;
        float widthScale = bridge.widthScale > 0.0f ? bridge.widthScale : 1.0f;
        float bridgeHalfX = AZGAAR_BRIDGE_HALF_WIDTH * bridge.scale * widthScale + clearance;
        float bridgeHalfZ = bridge.scale * 0.5f + clearance;
        if (landFootprintsOverlap(wx, wz, yaw, halfX, halfZ,
                                  bridge.pos[0], bridge.pos[2], bridge.yaw,
                                  bridgeHalfX, bridgeHalfZ)) return true;
    }
    return false;
}

void azgaarLandmarksClear(void) {
    azgaarPropsClearGlobal(true);
    g_instances.clear();
    g_instanceCount = 0;
    g_ranges.clear();
    g_rangeCount = 0;
    if (!g_decals.empty()) {
        for (u32 i = 0; i < g_decals.size(); i++) {
            engine::decalRemove(g_decals[i]);
        }
    }
    g_discCount = 0; // before freeing: queries fall back to 1.0 immediately
    g_discs.clear();
    g_world     = nullptr;
    g_disabled  = false;
}

float azgaarLandmarksForestBoost(float wx, float wz) {
    u32 count = g_discCount; // published last by init
    if (count == 0 || g_discs.empty()) return 1.0f;
    for (u32 i = 0; i < count; i++) {
        float dx = wx - g_discs[i].wx;
        float dz = wz - g_discs[i].wz;
        if (dx * dx + dz * dz < LANDMARK_FOREST_DISC_R * LANDMARK_FOREST_DISC_R) {
            return LANDMARK_FOREST_BOOST;
        }
    }
    return 1.0f;
}
}  // namespace game

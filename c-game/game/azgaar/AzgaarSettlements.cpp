#include "azgaar/AzgaarSettlements.h"
#include "azgaar/AzgaarProps.h"
#include "azgaar/AzgaarLandmarks.h"
#include "azgaar/AzgaarRoadCorridor.h"
#include "azgaar/AzgaarWorld.h"
#include "renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/*
 * AzgaarSettlements (workstream D)
 * ---------------------------------------------------------------------
 * 1. azgaarSettlementsPrepare: builds the road hash and D8 terrain plateau.
 * 2. azgaarSettlementsInit: builds every settlement's building cluster after
 *    landmarks (deterministic: seeded by map name + settlement id), groups the
 *    instances by species, and uploads them to the azgaar_props pass' global
 *    whole-map instance buffer.
 * 3. azgaarSettlementsPlateauY: the D8 terrain plateau — blends the natural
 *    height toward the settlement's flatY so towns sit on level ground
 *    (y' = mix(y, flatY, 1 - smoothstep(0.55r, r, d)).
 * 4. azgaarSettlementsNearest: the closest settlement whose footprint
 *    (radiusM + 30 m) contains the query point (for the zone banner).
 *
 * Kill switch: ENGINE_AZGAAR_SETTLE_DISABLED=1 disables the instances and
 * the plateau (heightAt then returns the natural height).
 */

// Per-building target height ranges (metres).  Mirrors the kSpecies table in
// AzgaarProps.c (unit-height placeholder meshes: instance scale == height).
namespace game {
static const float kBuildH[AZGAAR_PROP_COUNT][2] = {
    [AZGAAR_PROP_HUT]    = {4.0f, 6.0f},
    [AZGAAR_PROP_HOUSE]  = {5.0f, 8.0f},
    [AZGAAR_PROP_TOWER]  = {8.0f, 15.0f},
    [AZGAAR_PROP_WALL]   = {4.0f, 6.0f},
    [AZGAAR_PROP_TEMPLE] = {6.0f, 10.0f},
    [AZGAAR_PROP_DOCK]   = {2.0f, 4.0f},
    [AZGAAR_PROP_GATE]   = {8.0f, 12.0f},
    [AZGAAR_PROP_MARKET] = {3.0f, 4.0f},
};

enum SettRejectReason : u32 {
    SETT_REJECT_NONE = 0,
    SETT_REJECT_CAP,
    SETT_REJECT_ROAD,
    SETT_REJECT_BRIDGE,
    SETT_REJECT_WATER,
    SETT_REJECT_RIVER,
    SETT_REJECT_POI,
    SETT_REJECT_OVERLAP,
    SETT_REJECT_MISSING_BURG,
};

static const char* settRejectName(u32 reason) {
    switch (reason) {
        case SETT_REJECT_CAP: return "instance-cap";
        case SETT_REJECT_ROAD: return "road";
        case SETT_REJECT_BRIDGE: return "bridge";
        case SETT_REJECT_WATER: return "water";
        case SETT_REJECT_RIVER: return "river";
        case SETT_REJECT_POI: return "poi";
        case SETT_REJECT_OVERLAP: return "building-overlap";
        case SETT_REJECT_MISSING_BURG: return "missing-burg";
        default: return "unknown";
    }
}

// ── Deterministic RNG (seeded by map name + settlement id) ─────────────────

static u32 settHash3(u32 a, u32 b, u32 c) {
    u32 h = a * 0x8da6b343u ^ b * 0xc2b2ae35u ^ c * 0x27d4eb2fu;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return h ^ (h >> 15);
}

static u32 settMapSeed(const char* name) {
    u32 h = 2166136261u; // FNV-1a (same seed as the props scatter)
    if (name) {
        for (const char* p = name; *p; p++) {
            h ^= static_cast<u32>(static_cast<unsigned char>(*p));
            h *= 16777619u;
        }
    }
    return h ? h : 1u;
}

// Stable [0,1) random from (settlement seed, salt).
static float settRand(u32 seed, u32 salt) {
    u32 h = settHash3(seed, salt, 0x9E3779B9u);
    return static_cast<float>(h >> 8) / 16777216.0f;
}

static float settSmoothstep01(float e0, float e1, float x) {
    float t = (x - e0) / (e1 - e0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static const AzgaarWorld* g_world = nullptr;

// Initial burg-group architecture rules.  Flags still come from the authored
// burg record; these rules only adjust the cluster layout and reuse the
// existing building meshes.  Culture type supplies a second, independent
// style adjustment when the optional population records are available.
struct SettGroupRule {
    float countScale;
    float houseScale;
    float heightScale;
    bool  plaza;
    bool  temple;
};

static const SettGroupRule kSettGroupRules[AZGAAR_BURG_GROUP_COUNT] = {
    [AZGAAR_BURG_CAPITAL]       = {1.00f, 1.00f, 1.15f, false, false},
    [AZGAAR_BURG_CITY]          = {1.00f, 1.00f, 1.10f, false, false},
    [AZGAAR_BURG_TOWN]          = {1.00f, 1.00f, 1.00f, false, false},
    [AZGAAR_BURG_VILLAGE]       = {0.85f, 0.75f, 0.90f, false, false},
    [AZGAAR_BURG_HAMLET]        = {0.50f, 0.25f, 0.80f, false, false},
    [AZGAAR_BURG_FORT]          = {0.75f, 0.50f, 1.10f, false, false},
    [AZGAAR_BURG_MONASTERY]     = {0.65f, 0.25f, 1.00f, false, true},
    [AZGAAR_BURG_CARAVANSERAI]  = {0.65f, 0.50f, 0.90f, true, false},
    [AZGAAR_BURG_TRADING_POST]  = {0.70f, 0.60f, 0.95f, true, false},
};

static const SettGroupRule& settGroupRule(const AzgaarSettlement* s) {
    if (s->group >= AZGAAR_BURG_GROUP_COUNT) return kSettGroupRules[AZGAAR_BURG_VILLAGE];
    return kSettGroupRules[s->group];
}

static const AzgaarNamedRegion* settCulture(const AzgaarSettlement* s) {
    if (!g_world || s->cultureId >= g_world->cultures.size()) return nullptr;
    return &g_world->cultures[s->cultureId];
}

static bool settCultureType(const AzgaarSettlement* s, const char* type) {
    const AzgaarNamedRegion* culture = settCulture(s);
    return culture && strcmp(culture->type, type) == 0;
}

static u32 settBuildingCount(const AzgaarSettlement* s) {
    u32 n = static_cast<u32>(2.0f + 9.0f * sqrtf(fmaxf(s->populationK, 0.0f)) + 0.5f);
    if (n < 3u) n = 3u;
    if (n > 220u) n = 220u;
    const float suitability = fmaxf(0.0f, fminf(1.0f, s->suitability));
    n = static_cast<u32>(static_cast<float>(n) * settGroupRule(s).countScale * suitability + 0.5f);
    if (n < 3u) n = 3u;
    if (n > 220u) n = 220u;
    return n;
}

static float settHouseChance(const AzgaarSettlement* s) {
    float p = fmaxf(0.0f, fminf(1.0f, s->populationK / 15.0f));
    p *= settGroupRule(s).houseScale;
    if (settCultureType(s, "Nomadic")) p *= 0.25f;
    else if (settCultureType(s, "Highland")) p *= 1.25f;
    return fmaxf(0.0f, fminf(1.0f, p));
}

static float settHeightScale(const AzgaarSettlement* s) {
    float scale = settGroupRule(s).heightScale;
    if (settCultureType(s, "Nomadic")) scale *= 0.85f;
    else if (settCultureType(s, "Highland")) scale *= 1.10f;
    return scale;
}

static bool settHasPlaza(const AzgaarSettlement* s) {
    return (s->flags & AZGAAR_SETT_FLAG_PLAZA) || settGroupRule(s).plaza;
}

static bool settHasTemple(const AzgaarSettlement* s) {
    return (s->flags & AZGAAR_SETT_FLAG_TEMPLE) || settGroupRule(s).temple;
}

// ── State ──────────────────────────────────────────────────────────────────

static bool               g_disabled = false;
static u32                g_mapSeed;

static std::vector<engine::PropInstance>  g_instances;
static u32            g_instanceCount = 0;
static std::vector<engine::PropTileRange> g_ranges;
static u32            g_rangeCount = 0;

// Plateau spatial grid (D8): 1024 m buckets over the map AABB.
struct SettGrid {
    float  invBucket;
    float  minX, minZ;
    u32    gridW, gridH;
    std::vector<u32> starts; // bucket -> start index into cells
    std::vector<u32> cells;  // settlement indices sorted by bucket
    u32    count;
};
static SettGrid g_grid = {};

// Road centreline hash (section-37 routes): 64 m buckets, used to align
// building street yaw to the nearest road.
struct SettRoadHash {
    float  invBucket;
    float  minX, minZ;
    u32    gridW, gridH;
    std::vector<u32>   starts;
    std::vector<u32>   cells; // point indices sorted by bucket
    std::vector<float>  pts;  // [x, z] pairs in world space
    u32    pointCount;
};
static SettRoadHash g_road = {};

// Nearest road point within `maxD` of (wx, wz); fills outRx/outRz.
static bool settRoadNear(float wx, float wz, float maxD, float* outRx, float* outRz) {
    if (g_road.pointCount == 0) return false;
    i32 bx = static_cast<i32>((wx - g_road.minX) * g_road.invBucket);
    i32 bz = static_cast<i32>((wz - g_road.minZ) * g_road.invBucket);
    float bestD = maxD * maxD;
    float bx0 = wx, bz0 = wz;
    bool found = false;
    for (i32 oz = -1; oz <= 1; oz++) {
        for (i32 ox = -1; ox <= 1; ox++) {
            i32 nx = bx + ox, nz = bz + oz;
            if (nx < 0 || nz < 0 || nx >= static_cast<i32>(g_road.gridW) || nz >= static_cast<i32>(g_road.gridH)) continue;
            u32 b = static_cast<u32>(nz) * g_road.gridW + static_cast<u32>(nx);
            u32 lo = g_road.starts[b];
            u32 hi = (b + 1 < g_road.gridW * g_road.gridH) ? g_road.starts[b + 1] : g_road.pointCount;
            for (u32 i = lo; i < hi; i++) {
                float px = g_road.pts[i * 2];
                float pz = g_road.pts[i * 2 + 1];
                float dx = px - wx, dz = pz - wz;
                float d2 = dx * dx + dz * dz;
                if (d2 < bestD) {
                    bestD = d2;
                    bx0 = px;
                    bz0 = pz;
                    found = true;
                }
            }
        }
    }
    if (found && outRx) *outRx = bx0;
    if (found && outRz) *outRz = bz0;
    return found;
}

// ── Cluster generation ─────────────────────────────────────────────────────

// Append one instance to the unsorted buffer (offset `w`, capacity `cap`).
static void settPush(engine::PropInstance* temp, u32 cap, u32* w,
                      float x, float y, float z, float yaw, float scale,
                      u32 species, float colorJit, const AzgaarSettlement* s,
                      const float tintOverride[3] = nullptr, u32* rejection = nullptr) {
    if (rejection) *rejection = SETT_REJECT_NONE;
    auto reject = [&](u32 reason) {
        if (rejection) *rejection = reason;
    };
    if (*w >= cap) {
        reject(SETT_REJECT_CAP);
        return;
    }
    scale *= settHeightScale(s);
    // Keep houses, huts, and market stalls off the road corridor. The corridor
    // includes the road edge blend, providing clearance for the footprint.
    if (species == AZGAAR_PROP_HOUSE || species == AZGAAR_PROP_HUT ||
        species == AZGAAR_PROP_MARKET) {
        float roadY;
        if (azgaarRoadCorridorSample(x, z, y, &roadY)) {
            reject(SETT_REJECT_ROAD);
            return;
        }

        // Use the roof/canopy footprint, including eaves, rather than just the centre.
        // Bridges are generated after the plateau is prepared but before the
        // building clusters are uploaded.
        float halfX, halfZ;
        if (species == AZGAAR_PROP_MARKET) {
            halfX = 0.62f * scale;
            halfZ = 0.42f * scale;
        } else {
            halfX = (species == AZGAAR_PROP_HOUSE ? 0.55f : 0.42f) * scale;
            halfZ = (species == AZGAAR_PROP_HOUSE ? 0.48f : 0.42f) * scale;
        }
        if (azgaarLandmarksBridgeFootprintOverlap(x, z, yaw, halfX, halfZ)) {
            reject(SETT_REJECT_BRIDGE);
            return;
        }
    }
    // Building Y is sampled after the river carve, so a settlement plateau
    // does not guarantee that the candidate is on dry ground.  Keep ordinary
    // structures out of the sea and carved river channel; docks are the
    // intentional exception.  Water settlements retain their stilt height.
    if (species != AZGAAR_PROP_DOCK && g_world) {
        if (y < azgaarSeaLevelMeters(g_world) + 0.05f) {
            reject(SETT_REJECT_WATER);
            return;
        }
        if (azgaarRiverCarveDepth(g_world, x, z) > 0.04f) {
            reject(SETT_REJECT_RIVER);
            return;
        }
    }

    // Landmarks are generated first; keep settlement buildings out of their
    // oriented Phase 3 POI footprints as well as out of bridge decks.
    float poiHalfX = 0.0f, poiHalfZ = 0.0f;
    switch (species) {
    case AZGAAR_PROP_HUT: poiHalfX = 0.42f * scale; poiHalfZ = 0.42f * scale; break;
    case AZGAAR_PROP_HOUSE: poiHalfX = 0.65f * scale; poiHalfZ = 0.50f * scale; break;
    case AZGAAR_PROP_TOWER: poiHalfX = 0.22f * scale; poiHalfZ = 0.22f * scale; break;
    case AZGAAR_PROP_WALL: poiHalfX = 0.85f * scale; poiHalfZ = 0.12f * scale; break;
    case AZGAAR_PROP_TEMPLE: poiHalfX = 0.55f * scale; poiHalfZ = 0.50f * scale; break;
    case AZGAAR_PROP_DOCK: poiHalfX = 0.55f * scale; poiHalfZ = 0.20f * scale; break;
    case AZGAAR_PROP_GATE: poiHalfX = 0.65f * scale; poiHalfZ = 0.15f * scale; break;
    case AZGAAR_PROP_MARKET: poiHalfX = 0.62f * scale; poiHalfZ = 0.42f * scale; break;
    default: break;
    }
    if (poiHalfX > 0.0f &&
        azgaarLandmarksPoiFootprintOverlap(x, z, yaw, poiHalfX, poiHalfZ)) {
        reject(SETT_REJECT_POI);
        return;
    }

    engine::PropInstance inst = {};
    inst.pos[0] = x;
    inst.pos[1] = y;
    inst.pos[2] = z;
    inst.yaw    = yaw;
    inst.scale  = scale;
    float tint[3];
    if (species == AZGAAR_PROP_HOUSE) {
        // Houses render in a fixed red: the map's state trim colours
        // (#fb8072, #fc8d62, ...) read as pinkish, which we don't want.
        tint[0] = 0.75f;
        tint[1] = 0.15f;
        tint[2] = 0.13f;
    } else {
        const AzgaarNamedRegion* culture = settCulture(s);
        const float* color = culture ? culture->color : s->stateColor;
        tint[0] = color[0];
        tint[1] = color[1];
        tint[2] = color[2];
    }
    if (tintOverride) {
        tint[0] = tintOverride[0];
        tint[1] = tintOverride[1];
        tint[2] = tintOverride[2];
    }
    inst.color[0] = tint[0] * colorJit;
    inst.color[1] = tint[1] * colorJit;
    inst.color[2] = tint[2] * colorJit;
    inst.phase   = 0.0f; // static structures: no wind sway
    inst.species = species;
    temp[(*w)++] = inst;
}

// From the settlement centre, ray-march up to 1.5r in 24 directions.  If the
// height grid reports water (cell height < 20) in any direction, return that
// direction (radians); otherwise return -1 (caller drops the port, plan D3).
static float settWaterDir(const AzgaarWorld* world, const AzgaarSettlement* s) {
    float invMpp = 1.0f / static_cast<float>(world->metersPerPixel);
    const float stepM = 8.0f;
    const u32 N = 24;
    float bestA = -1.0f;
    float bestDist = 1e9f;
    for (u32 k = 0; k < N; k++) {
        float a = static_cast<float>(k) / static_cast<float>(N) * 2.0f * static_cast<float>(M_PI);
        float dist = 0.0f;
        float limit = 1.5f * s->radiusM;
        while (dist < limit) {
            dist += stepM;
            float rx = s->wx + cosf(a) * dist;
            float rz = s->wz + sinf(a) * dist;
            float hx = static_cast<float>(world->widthPx) * 0.5f - rx * invMpp;
            float hy = static_cast<float>(world->heightPx) * 0.5f - rz * invMpp;
            if (azgaarWorldSampleHeightSmooth(world, hx, hy) < 20.0f) {
                if (dist < bestDist) {
                    bestDist = dist;
                    bestA = a;
                }
                break;
            }
        }
    }
    return bestA;
}

// Appends one settlement's buildings to the unsorted `temp` buffer (the
// caller passes the current write offset in `w`; returns the number of
// instances generated).  Placement is deterministic (seed, salt) so
// regeneration after streaming is bit-identical.
//
// Each building's Y comes from `groundAt` (the heightmap source' heightAt:
// natural + fBm detail + D8 plateau).  Tile filtering preserves the flat
// plateau interiors under building pads.  `flatY` is only the fallback when
// no callback.
static u32 settGenOne(const AzgaarWorld* world, const AzgaarSettlement* s, u32 seed,
                       engine::PropInstance* temp, u32 cap, u32* w,
                       float (*groundAt)(void* userData, float wx, float wz),
                       void* groundUd) {
    u32 start = *w;

    // Water settlements (centre below sea level): place the regular buildings
    // on stilts 1 m above the waterline; piers still go in the water.
    float seaY = azgaarSeaLevelMeters(world);
    bool  waterS = s->flatY < seaY;

    // Sample the source ground height at (x, z): natural + detail + plateau
    // (the source' heightAt).  Falls back to the natural centre height when no
    // callback is provided.
    #define SETT_GROUND(x, z) (groundAt ? groundAt(groundUd, x, z) : s->flatY)

    // Regular buildings: jittered golden-angle spiral, radius grows with sqrt
    // (plan's building count formula: clamp(round(2 + 9*sqrt(popK)), 3, 220)).
    u32 n = settBuildingCount(s);
    float pHouse = settHouseChance(s);
    const bool plaza = settHasPlaza(s);
    const float plazaRadius = plaza ? s->radiusM * 0.28f : 0.0f;
    for (u32 i = 0; i < n; i++) {
        float r = s->radiusM * sqrtf(static_cast<float>(i + 1u) / static_cast<float>(n));
        r *= 0.8f + 0.4f * settRand(seed, 0xA1u + i);
        if (plaza) {
            // Keep a real open centre: remap the radial distribution outside
            // the plaza instead of merely skipping random buildings.
            r = plazaRadius + (s->radiusM - plazaRadius) * (r / s->radiusM);
        }
        float theta = i * 2.399963f + settRand(seed, 0xA2u + i) * 0.9f;
        float x = s->wx + cosf(theta) * r;
        float z = s->wz + sinf(theta) * r;
        u32 sp = (settRand(seed, 0xA3u + i) < pHouse) ? AZGAAR_PROP_HOUSE : AZGAAR_PROP_HUT;
        float hMin = kBuildH[sp][0], hMax = kBuildH[sp][1];
        float scale = hMin + (hMax - hMin) * settRand(seed, 0xA4u + i);
        float yaw = settRand(seed, 0xA5u + i) * 2.0f * static_cast<float>(M_PI);
        float rx, rz;
        if (settRoadNear(x, z, s->radiusM + 30.0f, &rx, &rz)) {
            yaw = atan2f(rz - s->wz, rx - s->wx); // streets point at the road
        }
        float cj = 0.85f + 0.3f * settRand(seed, 0xA6u + i);
        float gy = SETT_GROUND(x, z);
        if (waterS) gy = seaY + 1.0f;
        settPush(temp, cap, w, x, gy, z, yaw, scale, sp, cj, s);
    }

    // Fortifications + landmarks (plan D3 flags).
    if (s->flags & AZGAAR_SETT_FLAG_WALLS) {
        // 12 wall segments on a 0.9 r ring, tangential yaw.
        for (u32 k = 0; k < 12; k++) {
            float a = static_cast<float>(k) / 12.0f * 2.0f * static_cast<float>(M_PI) + 0.05f * settRand(seed, 0xB1u + k);
            float r = s->radiusM * 0.9f;
            float x = s->wx + cosf(a) * r;
            float z = s->wz + sinf(a) * r;
            float scale = kBuildH[AZGAAR_PROP_WALL][0] +
                          (kBuildH[AZGAAR_PROP_WALL][1] - kBuildH[AZGAAR_PROP_WALL][0]) *
                          settRand(seed, 0xB2u + k);
            float cj = 0.85f + 0.3f * settRand(seed, 0xB3u + k);
            float gy = SETT_GROUND(x, z);
            if (waterS) gy = seaY + 1.0f;
            settPush(temp, cap, w, x, gy, z, a + static_cast<float>(M_PI) * 0.5f, scale,
                 AZGAAR_PROP_WALL, cj, s);
        }
    }
    if (s->flags & AZGAAR_SETT_FLAG_CITADEL) {
        // Citadel tower near the centre.
        float tx = s->wx + (settRand(seed, 0xC1u) - 0.5f) * 4.0f;
        float tz = s->wz + (settRand(seed, 0xC2u) - 0.5f) * 4.0f;
        float ts = kBuildH[AZGAAR_PROP_TOWER][0] +
                    (kBuildH[AZGAAR_PROP_TOWER][1] - kBuildH[AZGAAR_PROP_TOWER][0]) *
                    settRand(seed, 0xC3u);
        float cj = 0.85f + 0.3f * settRand(seed, 0xC4u);
        float gy = SETT_GROUND(tx, tz);
        if (waterS) gy = seaY + 1.0f;
        settPush(temp, cap, w, tx, gy, tz,
             settRand(seed, 0xC5u) * 2.0f * static_cast<float>(M_PI), ts, AZGAAR_PROP_TOWER, cj, s);
        // Its gate, on the wall ring (east side).
        if (s->flags & AZGAAR_SETT_FLAG_WALLS) {
            float gx = s->wx + s->radiusM * 0.9f;
            float gs = kBuildH[AZGAAR_PROP_GATE][0] +
                       (kBuildH[AZGAAR_PROP_GATE][1] - kBuildH[AZGAAR_PROP_GATE][0]) *
                       settRand(seed, 0xC6u);
            float cj2 = 0.85f + 0.3f * settRand(seed, 0xC7u);
            float gy = SETT_GROUND(gx, s->wz);
            if (waterS) gy = seaY + 1.0f;
            settPush(temp, cap, w, gx, gy, s->wz, static_cast<float>(M_PI) * 0.5f, gs,
                 AZGAAR_PROP_GATE, cj2, s);
        }
    }
    if (settHasTemple(s)) {
        float tx = s->wx + s->radiusM * 0.3f;
        float tz = s->wz + s->radiusM * 0.3f;
        float ts = kBuildH[AZGAAR_PROP_TEMPLE][0] +
                    (kBuildH[AZGAAR_PROP_TEMPLE][1] - kBuildH[AZGAAR_PROP_TEMPLE][0]) *
                    settRand(seed, 0xD1u);
        float cj = 0.85f + 0.3f * settRand(seed, 0xD2u);
        float gy = SETT_GROUND(tx, tz);
        if (waterS) gy = seaY + 1.0f;
        settPush(temp, cap, w, tx, gy, tz,
             settRand(seed, 0xD3u) * 2.0f * static_cast<float>(M_PI), ts, AZGAAR_PROP_TEMPLE, cj, s);
    }
    if (s->flags & AZGAAR_SETT_FLAG_PORT) {
        // Plan D3: search the height grid for the nearest water within 1.5r;
        // if found, place 2-3 piers (dock instances) toward it, otherwise
        // drop the port (log once).
        float dir = settWaterDir(world, s);
        if (dir < 0.0f) {
            static bool portLogged = false;
            if (!portLogged) {
                portLogged = true;
                utils::warn("azgaarSettlements: '%s' has a port but no water within 1.5r — piers omitted",
                     s->name);
            }
        } else {
            const float fracs[3] = {0.7f, 0.9f, 1.1f};
            u32 nPiers = (s->populationK >= 10.0f) ? 3u : 2u;
            for (u32 k = 0; k < nPiers; k++) {
                float r = s->radiusM * fracs[k];
                float x = s->wx + cosf(dir) * r;
                float z = s->wz + sinf(dir) * r;
                float ds = kBuildH[AZGAAR_PROP_DOCK][0] +
                           (kBuildH[AZGAAR_PROP_DOCK][1] - kBuildH[AZGAAR_PROP_DOCK][0]) *
                           settRand(seed, 0xE1u + k);
                float cj = 0.85f + 0.3f * settRand(seed, 0xE2u + k);
                // Piers sit in the water: base at the natural centre height.
                settPush(temp, cap, w, x, s->flatY, z, dir + static_cast<float>(M_PI) * 0.5f, ds,
                     AZGAAR_PROP_DOCK, cj, s);
            }
        }
    }
    if (s->flags & AZGAAR_SETT_FLAG_SHANTY) {
        // Poorer outskirts: a few small huts at the edge.
        for (u32 k = 0; k < 4; k++) {
            float a = static_cast<float>(k) / 4.0f * 2.0f * static_cast<float>(M_PI) + settRand(seed, 0xF1u + k) * 0.6f;
            float r = s->radiusM * (0.88f + 0.1f * settRand(seed, 0xF2u + k));
            float x = s->wx + cosf(a) * r;
            float z = s->wz + sinf(a) * r;
            float scale = 4.0f + 1.0f * settRand(seed, 0xF3u + k);
            float cj = 0.85f + 0.3f * settRand(seed, 0xF4u + k);
            float gy = SETT_GROUND(x, z);
            if (waterS) gy = seaY + 1.0f;
            settPush(temp, cap, w, x, gy, z, a, scale, AZGAAR_PROP_HUT, cj, s);
        }
    }
    return *w - start;
}

static float settInstanceRadius(const engine::PropInstance& instance) {
    const float scale = instance.scale;
    switch (instance.species) {
        case AZGAAR_PROP_HUT: return 0.42f * scale;
        case AZGAAR_PROP_HOUSE: return 0.75f * scale;
        case AZGAAR_PROP_TOWER: return 0.22f * scale;
        case AZGAAR_PROP_WALL: return 0.85f * scale;
        case AZGAAR_PROP_TEMPLE: return 0.55f * scale;
        case AZGAAR_PROP_DOCK: return 0.55f * scale;
        case AZGAAR_PROP_GATE: return 0.65f * scale;
        case AZGAAR_PROP_MARKET: return 0.62f * scale;
        default: return 0.50f * scale;
    }
}

static bool settMarketOverlap(const engine::PropInstance* instances, u32 count,
                              float x, float z, float radius) {
    for (u32 i = 0u; i < count; ++i) {
        const float dx = instances[i].pos[0] - x;
        const float dz = instances[i].pos[2] - z;
        const float minimum = radius + settInstanceRadius(instances[i]) + 0.5f;
        if (dx * dx + dz * dz < minimum * minimum) return true;
    }
    return false;
}

static bool settMarketPlace(const AzgaarWorld* world, const AzgaarMarket* market,
                            engine::PropInstance* temp, u32 cap, u32* w,
                            float (*groundAt)(void* userData, float wx, float wz),
                            void* groundUd, u32* outReason) {
    const AzgaarSettlement* settlement = nullptr;
    for (const AzgaarSettlement& candidate : world->settlements) {
        if (candidate.sourceId == market->centerBurgId) {
            settlement = &candidate;
            break;
        }
    }
    if (!settlement) {
        // Compatibility for synthetic/older worlds that predate sourceId.
        for (const AzgaarSettlement& candidate : world->settlements) {
            if (candidate.sourceId == 0u && candidate.id == market->centerBurgId) {
                settlement = &candidate;
                break;
            }
        }
    }
    if (!settlement) {
        if (outReason) *outReason = SETT_REJECT_MISSING_BURG;
        return false;
    }
    const float seaY = azgaarSeaLevelMeters(world);
    const bool waterSettlement = settlement->flatY < seaY;

    const u32 sourceId = settlement->sourceId ? settlement->sourceId : settlement->id;
    u32 seed = azgaarWorldContentSeed(world) ^ market->id * 374761393u ^
               sourceId * 668265263u;
    if (seed == 0u) seed = 1u;
    u32 lastReason = SETT_REJECT_OVERLAP;
    for (u32 attempt = 0u; attempt < 16u; ++attempt) {
        const float angle = attempt == 0u
            ? settRand(seed, 0x10u) * 2.0f * static_cast<float>(M_PI)
            : static_cast<float>(attempt - 1u) * 2.399963f +
              settRand(seed, 0x11u + attempt) * 0.35f;
        const float fraction = attempt == 0u ? 0.0f :
            0.25f + 0.60f * static_cast<float>(attempt - 1u) / 14.0f;
        const float radius = settlement->radiusM * fraction;
        const float x = settlement->wx + cosf(angle) * radius;
        const float z = settlement->wz + sinf(angle) * radius;
        float y = groundAt ? groundAt(groundUd, x, z) : settlement->flatY;
        if (waterSettlement) y = seaY + 1.0f;
        const float scale = kBuildH[AZGAAR_PROP_MARKET][0] +
            (kBuildH[AZGAAR_PROP_MARKET][1] - kBuildH[AZGAAR_PROP_MARKET][0]) *
            settRand(seed, 0x20u + attempt);
        const float yaw = settRand(seed, 0x30u + attempt) * 2.0f * static_cast<float>(M_PI);
        const float finalScale = scale * settHeightScale(settlement);
        if (settMarketOverlap(temp, *w, x, z, finalScale * 0.62f)) {
            lastReason = SETT_REJECT_OVERLAP;
            continue;
        }
        u32 reason = SETT_REJECT_NONE;
        const u32 before = *w;
        settPush(temp, cap, w, x, y, z, yaw, scale, AZGAAR_PROP_MARKET, 1.0f,
                 settlement, market->color, &reason);
        if (*w > before) return true;
        lastReason = reason;
    }
    if (outReason) *outReason = lastReason;
    return false;
}

// ── Grid + road hash builders ─────────────────────────────────────────────

// Builds the plateau grid into `out` (caller zeroed).  `out->count` is set
// LAST so a concurrent reader (the heightmap build thread, which calls
// azgaarHeightmapHeightAt -> azgaarSettlementsPlateauY while tiles are still
// streaming) only ever sees either count==0 (returns the natural height) or
// a fully built grid.  Publishing `count` last makes the publication safe.
static void settGridBuild(const AzgaarWorld* world, SettGrid* out) {
    *out = SettGrid{};
    if (!world || world->settlementCount == 0) return;

    const float BUCKET = 1024.0f;
    float halfW = static_cast<float>(world->widthPx * 0.5) * static_cast<float>(world->metersPerPixel) + 40.0f;
    float halfH = static_cast<float>(world->heightPx * 0.5) * static_cast<float>(world->metersPerPixel) + 40.0f;
    out->invBucket = 1.0f / BUCKET;
    out->minX      = -halfW;
    out->minZ      = -halfH;
    out->gridW     = static_cast<u32>(2.0f * halfW / BUCKET) + 1u;
    out->gridH     = static_cast<u32>(2.0f * halfH / BUCKET) + 1u;
    u32 buckets = out->gridW * out->gridH;
    out->starts.resize(buckets + 1u);
    out->cells.resize(world->settlementCount);

    std::vector<u32> counts(buckets, 0u);
    for (u32 i = 0; i < world->settlementCount; i++) {
        const AzgaarSettlement* s = &world->settlements[i];
        i32 bx = static_cast<i32>((s->wx - out->minX) * out->invBucket);
        i32 bz = static_cast<i32>((s->wz - out->minZ) * out->invBucket);
        if (bx < 0) bx = 0;
        if (bz < 0) bz = 0;
        if (bx >= static_cast<i32>(out->gridW)) bx = static_cast<i32>(out->gridW) - 1;
        if (bz >= static_cast<i32>(out->gridH)) bz = static_cast<i32>(out->gridH) - 1;
        counts[static_cast<u32>(bz) * out->gridW + static_cast<u32>(bx)]++;
    }
    u32 acc = 0;
    for (u32 b = 0; b < buckets; b++) {
        out->starts[b] = acc;
        acc += counts[b];
    }
    out->starts[buckets] = acc;
    std::vector<u32> cursor(out->starts.begin(), out->starts.end() - 1);
    for (u32 i = 0; i < world->settlementCount; i++) {
        const AzgaarSettlement* s = &world->settlements[i];
        i32 bx = static_cast<i32>((s->wx - out->minX) * out->invBucket);
        i32 bz = static_cast<i32>((s->wz - out->minZ) * out->invBucket);
        if (bx < 0) bx = 0;
        if (bz < 0) bz = 0;
        if (bx >= static_cast<i32>(out->gridW)) bx = static_cast<i32>(out->gridW) - 1;
        if (bz >= static_cast<i32>(out->gridH)) bz = static_cast<i32>(out->gridH) - 1;
        u32 b = static_cast<u32>(bz) * out->gridW + static_cast<u32>(bx);
        out->cells[cursor[b]++] = i;
    }
    // Publish last: concurrent readers only see count==0 or the finished grid.
    out->count = world->settlementCount;
}

static void settRoadBuild(const AzgaarWorld* world) {
    g_road = SettRoadHash{};
    if (!world || world->routeCount == 0) return;

    const float BUCKET = 64.0f;
    u32 totalPoints = 0;
    for (u32 r = 0; r < world->routeCount; r++) {
        const AzgaarRoute* route = &world->routes[r];
        if (route->group == AZGAAR_ROUTE_SEAROUTE) continue;
        totalPoints += route->pointCount;
    }
    if (totalPoints == 0) return;
    float halfW = static_cast<float>(world->widthPx * 0.5) * static_cast<float>(world->metersPerPixel) + 40.0f;
    float halfH = static_cast<float>(world->heightPx * 0.5) * static_cast<float>(world->metersPerPixel) + 40.0f;
    g_road.invBucket = 1.0f / BUCKET;
    g_road.minX      = -halfW;
    g_road.minZ      = -halfH;
    g_road.gridW     = static_cast<u32>(2.0f * halfW / BUCKET) + 1u;
    g_road.gridH     = static_cast<u32>(2.0f * halfH / BUCKET) + 1u;
    u32 buckets       = g_road.gridW * g_road.gridH;
    g_road.pointCount = totalPoints;
    g_road.pts.resize(2 * totalPoints);
    g_road.starts.resize(buckets + 1u);
    g_road.cells.resize(totalPoints);

    std::vector<u32> counts(buckets, 0u);
    u32 write = 0;
    for (u32 r = 0; r < world->routeCount; r++) {
        const AzgaarRoute* route = &world->routes[r];
        if (route->group == AZGAAR_ROUTE_SEAROUTE) continue;
        for (u32 p = 0; p < route->pointCount; p++) {
            float wx, wz;
            azgaarMapToWorld(world, route->points[p].x, route->points[p].y, &wx, &wz);
            i32 bx = static_cast<i32>((wx - g_road.minX) * g_road.invBucket);
            i32 bz = static_cast<i32>((wz - g_road.minZ) * g_road.invBucket);
            if (bx < 0) bx = 0;
            if (bz < 0) bz = 0;
            if (bx >= static_cast<i32>(g_road.gridW)) bx = static_cast<i32>(g_road.gridW) - 1;
            if (bz >= static_cast<i32>(g_road.gridH)) bz = static_cast<i32>(g_road.gridH) - 1;
            u32 b = static_cast<u32>(bz) * g_road.gridW + static_cast<u32>(bx);
            g_road.pts[write * 2]     = wx;
            g_road.pts[write * 2 + 1] = wz;
            counts[b]++;
            write++;
        }
    }
    u32 acc = 0;
    for (u32 b = 0; b < buckets; b++) {
        g_road.starts[b] = acc;
        acc += counts[b];
    }
    g_road.starts[buckets] = acc;
    std::vector<u32> cursor(g_road.starts.begin(), g_road.starts.end() - 1);
    write = 0;
    for (u32 r = 0; r < world->routeCount; r++) {
        const AzgaarRoute* route = &world->routes[r];
        if (route->group == AZGAAR_ROUTE_SEAROUTE) continue;
        for (u32 p = 0; p < route->pointCount; p++) {
            float wx, wz;
            azgaarMapToWorld(world, route->points[p].x, route->points[p].y, &wx, &wz);
            i32 bx = static_cast<i32>((wx - g_road.minX) * g_road.invBucket);
            i32 bz = static_cast<i32>((wz - g_road.minZ) * g_road.invBucket);
            if (bx < 0) bx = 0;
            if (bz < 0) bz = 0;
            if (bx >= static_cast<i32>(g_road.gridW)) bx = static_cast<i32>(g_road.gridW) - 1;
            if (bz >= static_cast<i32>(g_road.gridH)) bz = static_cast<i32>(g_road.gridH) - 1;
            u32 b = static_cast<u32>(bz) * g_road.gridW + static_cast<u32>(bx);
            g_road.cells[cursor[b]++] = write;
            write++;
        }
    }
}

// ── Public API ─────────────────────────────────────────────────────────────

// NOTE: this runs on the game thread while the heightmap build thread may be
// concurrently calling azgaarSettlementsPlateauY (heightAt) while tiles are
// still streaming.  So we do NOT clear/zero the grid up front (an in-flight
// plateau call could be mid-loop over the old grid).  The new grid is built
// into a local struct and swapped in with `count` published last (see
// settGridBuild).  The old grid's arrays are freed only after the swap.
static void settPrepare(const AzgaarWorld* world) {
    g_world    = world;
    g_mapSeed  = settMapSeed(world->mapName);
    g_disabled = getenv("ENGINE_AZGAAR_SETTLE_DISABLED") != nullptr;
    settRoadBuild(world);
    if (g_disabled || world->settlementCount == 0) return;

    // Publish the plateau grid BEFORE generating instances: groundAt (the
    // heightmap source' heightAt) applies the D8 plateau, and each building's
    // Y is sampled through it — this only works once the new grid is live.
    SettGrid newGrid = {};
    settGridBuild(world, &newGrid);
    g_grid = newGrid;
}

void azgaarSettlementsPrepare(const AzgaarWorld* world) {
    if (world) settPrepare(world);
}

void azgaarSettlementsInit(const AzgaarWorld* world,
                            float (*groundAt)(void* userData, float wx, float wz),
                            void* groundUserData) {
    if (!world) return;
    if (g_world != world) settPrepare(world);
    if (g_disabled || world->settlementCount == 0) return;

    // Budget the temp buffer exactly (n per the plan's formula + specials).
    u32 cap = 0;
    for (u32 i = 0; i < world->settlementCount; i++) {
        const AzgaarSettlement* s = &world->settlements[i];
        u32 n = settBuildingCount(s);
        cap += n;
        if (s->flags & AZGAAR_SETT_FLAG_WALLS) cap += 12;
        if (s->flags & AZGAAR_SETT_FLAG_CITADEL) cap += 2;
        if (settHasTemple(s)) cap += 1;
        if (s->flags & AZGAAR_SETT_FLAG_PORT) cap += 3; // up to 3 piers
        if (s->flags & AZGAAR_SETT_FLAG_SHANTY) cap += 4;
    }
    if (getenv("ENGINE_AZGAAR_ECONOMIC_DISABLED") == nullptr)
        cap += static_cast<u32>(world->markets.size());
    std::vector<engine::PropInstance> temp(cap);
    u32 write = 0;
    for (u32 i = 0; i < world->settlementCount; i++) {
        const AzgaarSettlement* s = &world->settlements[i];
        u32 seed = g_mapSeed ^ s->id * 374761393u;
        settGenOne(world, s, seed, temp.data(), cap, &write, groundAt, groundUserData);
    }
    u32 marketsPlaced = 0u;
    u32 marketsDeferred = 0u;
    // The procedural market mesh is built by azgaarPropsInit later in the load
    // lifecycle, just like the existing settlement meshes. Generate instances
    // now so they are present when that mesh arena is uploaded.
    if (getenv("ENGINE_AZGAAR_ECONOMIC_DISABLED") == nullptr) {
        for (const AzgaarMarket& market : world->markets) {
            u32 reason = SETT_REJECT_NONE;
            if (settMarketPlace(world, &market, temp.data(), cap, &write,
                                groundAt, groundUserData, &reason)) {
                marketsPlaced++;
            } else {
                utils::info("azgaarSettlements: market %u burg=%u deferred (%s)",
                            market.id, market.centerBurgId, settRejectName(reason));
                marketsDeferred++;
            }
        }
    }
    utils::info("azgaarSettlements: markets placed=%u deferred=%u",
                marketsPlaced, marketsDeferred);
    g_instanceCount = write;

    // Group the unsorted instances by species, then upload to the pass.
    u32 perSpecies[AZGAAR_PROP_COUNT] = {};
    for (u32 i = 0; i < g_instanceCount; i++) {
        u32 sp = temp[i].species;
        if (sp < AZGAAR_PROP_COUNT) perSpecies[sp]++;
    }
    if (g_instanceCount > 0) {
        // The pass keeps its own GPU copy; the CPU arrays are ours to replace.
        g_instances.resize(g_instanceCount);
        u32 offsets[AZGAAR_PROP_COUNT] = {};
        u32 acc = 0;
        for (u32 s2 = 0; s2 < AZGAAR_PROP_COUNT; s2++) {
            offsets[s2] = acc;
            acc += perSpecies[s2];
        }
        u32 cursor[AZGAAR_PROP_COUNT] = {};
        for (u32 i = 0; i < g_instanceCount; i++) {
            u32 sp = temp[i].species;
            u32 dst = offsets[sp] + cursor[sp]++;
            g_instances[dst] = temp[i];
        }
        g_ranges.clear();
        u32 rc = 0;
        for (u32 s2 = 0; s2 < AZGAAR_PROP_COUNT; s2++) {
            if (perSpecies[s2] > 0) {
                g_ranges.push_back(engine::PropTileRange{.species = s2, .variant = 0, .start = offsets[s2], .count = perSpecies[s2], .aabb = {}});
                rc++;
            }
        }
        g_rangeCount = rc;

        float halfW = static_cast<float>(world->widthPx * 0.5) * static_cast<float>(world->metersPerPixel) + 40.0f;
        float halfH = static_cast<float>(world->heightPx * 0.5) * static_cast<float>(world->metersPerPixel) + 40.0f;
        float aabbMin[3] = {-halfW, -20.0f, -halfH};
        float aabbMax[3] = {halfW, world->maxLandHeightM + 20.0f, halfH};
        azgaarPropsRegisterGlobal(g_instances.data(), g_instanceCount,
                                    g_ranges.data(), g_rangeCount, aabbMin, aabbMax, false);
        if (getenv("ENGINE_AZGAAR_PROPS_DUMP")) {
            FILE* f = fopen("/tmp/cpu_settle_inst.bin", "wb");
            if (f) {
                fwrite(g_instances.data(), sizeof(engine::PropInstance), g_instances.size(), f);
                fclose(f);
            }
        }
        u32 plazas = 0u;
        for (u32 i = 0u; i < world->settlementCount; ++i) {
            if (settHasPlaza(&world->settlements[i])) plazas++;
        }
        utils::info("azgaarSettlements: uploaded %u building instances in %u species ranges (%u plazas)",
             g_instanceCount, g_rangeCount, plazas);

        /* TEMP DEBUG: dump instance positions for camera placement. */
        if (getenv("AZGAAR_DEBUG_DUMP_BUILDINGS")) {
            for (u32 i = 0; i < g_instanceCount; i++) {
                const engine::PropInstance* p = &g_instances[i];
                utils::info("bldg %u sp=%u pos=(%.1f,%.1f,%.1f) yaw=%.2f scale=%.2f", i, p->species,
                     (double)p->pos[0], (double)p->pos[1], (double)p->pos[2],
                     (double)p->yaw, (double)p->scale);
            }
        }
    }
}

void azgaarSettlementsClear(void) {
    azgaarPropsClearGlobal(false);
    g_instances.clear();
    g_instanceCount = 0;
    g_ranges.clear();
    g_rangeCount = 0;
    g_grid = SettGrid{};
    g_road = SettRoadHash{};
    g_world    = nullptr;
    g_disabled = false;
}

float azgaarSettlementsPlateauY(const AzgaarWorld* world, float wx, float wz, float naturalY) {
    if (g_disabled || !world) return naturalY;

    // Snapshot the grid state at entry: an in-flight call keeps its snapshot
    // even if the game thread swaps in a fresh grid mid-call.
    u32   count    = g_grid.count;
    const u32*  starts   = g_grid.starts.empty() ? nullptr : g_grid.starts.data();
    const u32*  cells    = g_grid.cells.empty() ? nullptr : g_grid.cells.data();
    if (count == 0 || !starts || !cells) return naturalY;
    float invBucket = g_grid.invBucket;
    float minX      = g_grid.minX;
    float minZ      = g_grid.minZ;
    u32   gridW     = g_grid.gridW;
    u32   gridH     = g_grid.gridH;
    u32   buckets   = gridW * gridH;

    float y = naturalY;
    i32 bx = static_cast<i32>((wx - minX) * invBucket);
    i32 bz = static_cast<i32>((wz - minZ) * invBucket);
    for (i32 oz = -1; oz <= 1; oz++) {
        for (i32 ox = -1; ox <= 1; ox++) {
            i32 nx = bx + ox, nz = bz + oz;
            if (nx < 0 || nz < 0 || nx >= static_cast<i32>(gridW) || nz >= static_cast<i32>(gridH)) continue;
            u32 b = static_cast<u32>(nz) * gridW + static_cast<u32>(nx);
            u32 lo = starts[b];
            u32 hi = (b + 1 < buckets) ? starts[b + 1] : count;
            for (u32 i = lo; i < hi; i++) {
                const AzgaarSettlement* s = &world->settlements[cells[i]];
                float dx = wx - s->wx;
                float dz = wz - s->wz;
                float d = sqrtf(dx * dx + dz * dz);
                if (d < s->radiusM) {
                    // D8: y' = mix(y, flatY, 1 - smoothstep(0.55r, r, d))
                    float t = 1.0f - settSmoothstep01(0.55f * s->radiusM, s->radiusM, d);
                    if (t > 0.0f) y += (s->flatY - y) * t;
                }
            }
        }
    }
    return y;
}

const AzgaarSettlement* azgaarSettlementsNearest(const AzgaarWorld* world, float wx, float wz) {
    if (g_disabled || !world || world->settlementCount == 0) return nullptr;
    const AzgaarSettlement* best = nullptr;
    float bestD = 0.0f;
    for (u32 i = 0; i < world->settlementCount; i++) {
        const AzgaarSettlement* s = &world->settlements[i];
        float dx = wx - s->wx;
        float dz = wz - s->wz;
        float d = sqrtf(dx * dx + dz * dz);
        if (d <= s->radiusM + 30.0f) {
            if (!best || d < bestD) {
                best = s;
                bestD = d;
            }
        }
    }
    return best;
}
}  // namespace game

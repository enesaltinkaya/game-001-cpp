#include "azgaar/AzgaarRoadDecals.h"
#include "azgaar/AzgaarRoadCorridor.h"
#include "azgaar/AzgaarSettlements.h"
#include "renderer/decal/Decal.h"
#include "renderer/texture/TextureManager.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include <math.h>

#define AZGAAR_ROAD_DECAL_MAX_HANDLES 8192u

namespace game {
static vec3 Y_UP = {0.0f, 1.0f, 0.0f};

static u32  handles[AZGAAR_ROAD_DECAL_MAX_HANDLES];
static u32  handleCount;
static bool visible = true;

static u32 roadAlbedoTextureId;
static u32 roadNormalTextureId;
static u32 trailAlbedoTextureId;
static u32 trailNormalTextureId;

static float routeWidth(AzgaarRouteGroup group) {
    switch (group) {
        case AZGAAR_ROUTE_ROAD: return 8.0f;
        case AZGAAR_ROUTE_TRAIL: return 4.0f;
        default: return 0.0f;
    }
}

static float routeMaxLen(AzgaarRouteGroup group) {
    return group == AZGAAR_ROUTE_ROAD ? 260.0f : 180.0f;
}

static void routeColor(AzgaarRouteGroup group, vec4 out) {
    if (group == AZGAAR_ROUTE_ROAD) {
        vec4 c = {0.42f, 0.30f, 0.18f, 0.42f};
        glm_vec4_copy(c, out);
    } else {
        vec4 c = {0.36f, 0.27f, 0.16f, 0.34f};
        glm_vec4_copy(c, out);
    }
}

static u32 roadTextureId(const char* path) {
    engine::Texture* texture = engine::getTextureByName(path);
    return texture ? texture->id : 0u;
}

void azgaarRoadDecalsClear(void) {
    for (u32 i = 0; i < handleCount; ++i) engine::decalRemove(handles[i]);
    handleCount = 0;
}

void azgaarRoadDecalsSetVisible(bool isVisible) {
    visible = isVisible;
    if (!visible) azgaarRoadDecalsClear();
}

static constexpr float kRoadDetailTile = 2048.0f / 7000.0f;
static constexpr float kRouteMinNormalY = 0.70710678f;  // cos(45°), matching the character controller.

static void worldXZ(const AzgaarWorld* world, const AzgaarRoutePoint* pt, float* wx, float* wz) {
    azgaarMapToWorld(world, pt->x, pt->y, wx, wz);
}

static float addRouteSegment(const AzgaarWorld* world,
                             const AzgaarRoute* route,
                             u32 segIndex,
                             float cumulativeStart) {
    const AzgaarRoutePoint* pa = &route->points[segIndex];
    const AzgaarRoutePoint* pb = &route->points[segIndex + 1u];
    float awx, awz, bwx, bwz;
    worldXZ(world, pa, &awx, &awz);
    worldXZ(world, pb, &bwx, &bwz);

    float dx = bwx - awx;
    float dz = bwz - awz;
    float len = sqrtf(dx * dx + dz * dz);
    if (len < 1.0f || handleCount >= AZGAAR_ROAD_DECAL_MAX_HANDLES) return len;

    float ux = dx / len;
    float uz = dz / len;
    float width = routeWidth(route->group);
    float halfW = width * 0.5f;
    float maxLen = routeMaxLen(route->group);

    u32 pieces = static_cast<u32>(ceilf(len / maxLen));
    if (pieces < 1u) pieces = 1u;

    for (u32 p = 0; p < pieces && handleCount < AZGAAR_ROAD_DECAL_MAX_HANDLES; ++p) {
        float t0 = static_cast<float>(p) / static_cast<float>(pieces);
        float t1 = static_cast<float>(p + 1u) / static_cast<float>(pieces);
        float lp = len * (t1 - t0);
        if (lp < 1e-4f) continue;

        // The projector box includes one half-width on each end so the
        // capsule's rounded join cap is fully inside the box volume.
        float boxLen = lp + 2.0f * halfW;
        float halfLen = boxLen * 0.5f;
        float invHalfLen = halfLen > 1e-6f ? 1.0f / halfLen : 0.0f;

        float pieceMidT = (t0 + t1) * 0.5f;
        float boxWx = awx + dx * pieceMidT;
        float boxWz = awz + dz * pieceMidT;

        float mapX = static_cast<float>(world->widthPx) * 0.5f -
                     boxWx / static_cast<float>(world->metersPerPixel);
        float mapY = static_cast<float>(world->heightPx) * 0.5f -
                     boxWz / static_cast<float>(world->metersPerPixel);
        // The decal's natural height follows the heightmap surface (the same
        // source the terrain tiles bake, so decals stay glued through
        // streaming). While tiles are still generating the sample falls back
        // to the source height, which is the identical value.  The fallback
        // applies the settlement plateau (workstream D) so road decals that
        // run through a town stay glued to the flattened ground.
        engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
        float naturalH = ht ? engine::heightmapTerrainSample(ht, boxWx, boxWz)
                            : azgaarSettlementsPlateauY(world, boxWx, boxWz,
                                                         azgaarHeightToMeters(world, azgaarWorldSampleHeightSmooth(world, mapX, mapY)));
        // The decal sits on the road centerline, so sample the corridor
        // (grade-limited) surface height when available; otherwise fall back
        // to the natural terrain height above.
        float h;
        if (!azgaarRoadCorridorSample(boxWx, boxWz, naturalH, &h)) h = naturalH;
        float yaw = atan2f(ux, uz);

        engine::DecalInstance d = {};
        d.position[0] = boxWx;
        // Tall projector so the box always covers the rendered terrain even
        // when the sampled height h is slightly off. The shader keeps only
        // back faces (one fragment per pixel per decal), so a tall volume no
        // longer causes double-blend bands when the camera is near.
        d.position[1] = h + 40.0f;
        d.position[2] = boxWz;
        d.halfExtents[0] = halfW;
        d.halfExtents[1] = 140.0f;
        d.halfExtents[2] = halfLen;
        glm_quatv(d.rotation, yaw, Y_UP);
        routeColor(route->group, d.color);

        // Round caps overlap at real route joins; the weighted road layer
        // blends them. Only artificial split-piece boundaries are partitioned.
        float zEnd = (lp * 0.5f) * invHalfLen;
        d.clip[0] = 0.0f;
        d.clip[1] = p == 0u ? -1.0f : -zEnd;
        d.clip[2] = 0.0f;
        d.clip[3] = p + 1u == pieces ? 1.0f : zEnd;
        d.capsule[0] = zEnd;
        d.capsule[1] = halfLen / halfW;

        u32 albedoId = route->group == AZGAAR_ROUTE_ROAD ? roadAlbedoTextureId : trailAlbedoTextureId;
        u32 normalId = route->group == AZGAAR_ROUTE_ROAD ? roadNormalTextureId : trailNormalTextureId;
        bool textured = albedoId != 0u && normalId != 0u;
        if (textured) {
            d.textureId = albedoId;
            d.normalTextureId = normalId;
            d.color[0] = 1.0f;
            d.color[1] = 1.0f;
            d.color[2] = 1.0f;
            d.color[3] = 1.0f;
            // Keep texel density continuous along the route even though the
            // projector box includes the round-join cap radius at each end.
            float pieceStartDist = cumulativeStart + len * t0;
            float uvOffset = (pieceStartDist - halfW) * kRoadDetailTile;
            uvOffset -= floorf(uvOffset);  // keep the offset small for texel precision
            d.uvScale[0] = width * kRoadDetailTile;
            d.uvScale[1] = boxLen * kRoadDetailTile;
            d.uvOffset[0] = 0.0f;
            d.uvOffset[1] = uvOffset;
        } else {
            d.textureId = DECAL_PROCEDURAL_CIRCLE_TEXTURE;
            d.uvScale[0] = 1.0f;
            d.uvScale[1] = fmaxf(1.0f, lp / width);
        }
        d.flags = engine::DECAL_FLAG_GROUND_ONLY | engine::DECAL_FLAG_ROAD;
        d.opacity = 1.0f;
        d.normalThreshold = kRouteMinNormalY;
        d.edgeFeather = route->group == AZGAAR_ROUTE_ROAD ? 0.30f : 0.38f;

        u32 handle = engine::decalAdd(&d);
        if (handle != DECAL_INVALID_HANDLE) handles[handleCount++] = handle;
    }
    return len;
}

void azgaarRoadDecalsBuild(const AzgaarWorld* world) {
    azgaarRoadDecalsClear();
    if (!visible || !world || world->routes.empty()) return;

    roadAlbedoTextureId = roadTextureId("images/terrain/Damaged Painted Concrete_Albedo.png/albedo.ktx2");
    roadNormalTextureId = roadTextureId("images/terrain/Damaged Painted Concrete_Albedo.png/normal.ktx2");
    trailAlbedoTextureId = roadTextureId("images/terrain/mud_Albedo.png/albedo.ktx2");
    trailNormalTextureId = roadTextureId("images/terrain/mud_Albedo.png/normal.ktx2");

    u32 roads = 0, trails = 0, skipped = 0;
    for (u32 r = 0; r < world->routeCount; ++r) {
        const AzgaarRoute* route = &world->routes[r];
        if (route->pointCount < 2u) continue;
        if (route->group == AZGAAR_ROUTE_SEAROUTE) { skipped++; continue; }
        if (route->group == AZGAAR_ROUTE_ROAD) roads++; else trails++;
        float cumulative = 0.0f;
        for (u32 i = 0; i + 1u < route->pointCount; ++i) {
            cumulative += addRouteSegment(world, route, i, cumulative);
        }
    }

    utils::info("Azgaar road decals: %u decals from %u roads, %u trails (%u searoutes skipped)",
         handleCount,
         roads,
         trails,
         skipped);
}
}  // namespace game

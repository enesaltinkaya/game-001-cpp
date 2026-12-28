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
        case AZGAAR_ROUTE_ROAD: return 34.0f;
        case AZGAAR_ROUTE_TRAIL: return 12.0f;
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
// Miter joins extend the corner slightly past the vertex. Cap the extension
// (six road half-widths) so a hairpin never paints a long spike; the miter
// plane is still the exact bisector for every bend below this limit.
static constexpr float kRoadMiterLimit = 6.0f;

static void worldXZ(const AzgaarWorld* world, const AzgaarRoutePoint* pt, float* wx, float* wz) {
    azgaarMapToWorld(world, pt->x, pt->y, wx, wz);
}

// Miter plane normal is the bisector (u + neighbor). In the current segment's
// local frame the boundary is z = -x * ratio + const, where
// ratio = dot(b, right) / dot(b, forward). `u` and `neighbor` are normalized
// world XZ travel directions.
static float miterRatio(float ux, float uz, float nx, float nz) {
    float bx = ux + nx;
    float bz = uz + nz;
    float bu = bx * ux + bz * uz;
    if (bu <= 1e-4f) return 0.0f;
    float ratio = (bx * uz - bz * ux) / bu;
    if (fabsf(ratio) > kRoadMiterLimit) return 0.0f;
    return ratio;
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

    // Miter planes at the route bends. Interior piece boundaries stay
    // perpendicular to the segment so the split pieces share an exact plane.
    float startRatio = 0.0f;
    if (segIndex > 0u) {
        float px, pz;
        worldXZ(world, &route->points[segIndex - 1u], &px, &pz);
        float pdx = awx - px;
        float pdz = awz - pz;
        float plen = sqrtf(pdx * pdx + pdz * pdz);
        if (plen >= 1.0f) startRatio = miterRatio(ux, uz, pdx / plen, pdz / plen);
    }
    float endRatio = 0.0f;
    if (segIndex + 2u < route->pointCount) {
        float nx, nz;
        worldXZ(world, &route->points[segIndex + 2u], &nx, &nz);
        float ndx = nx - bwx;
        float ndz = nz - bwz;
        float nlen = sqrtf(ndx * ndx + ndz * ndz);
        if (nlen >= 1.0f) endRatio = miterRatio(ux, uz, ndx / nlen, ndz / nlen);
    }

    u32 pieces = static_cast<u32>(ceilf(len / maxLen));
    if (pieces < 1u) pieces = 1u;

    for (u32 p = 0; p < pieces && handleCount < AZGAAR_ROAD_DECAL_MAX_HANDLES; ++p) {
        float t0 = static_cast<float>(p) / static_cast<float>(pieces);
        float t1 = static_cast<float>(p + 1u) / static_cast<float>(pieces);
        float lp = len * (t1 - t0);
        if (lp < 1e-4f) continue;

        float ratioStart = p == 0u ? startRatio : 0.0f;
        float ratioEnd = p + 1u == pieces ? endRatio : 0.0f;
        float extStart = halfW * fabsf(ratioStart);
        float extEnd = halfW * fabsf(ratioEnd);
        float centerOffset = (extEnd - extStart) * 0.5f;
        float boxLen = lp + extStart + extEnd;
        float halfLen = boxLen * 0.5f;
        float invHalfLen = halfLen > 1e-6f ? 1.0f / halfLen : 0.0f;

        float pieceMidT = (t0 + t1) * 0.5f;
        float midWx = awx + dx * pieceMidT;
        float midWz = awz + dz * pieceMidT;
        // Shift the projector box along the segment so it covers the whole
        // mitered trapezoid (including the slanted corner extension).
        float boxWx = midWx + ux * centerOffset;
        float boxWz = midWz + uz * centerOffset;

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

        // Local normalized XZ clip planes. Adjacent road pieces meet exactly
        // on these planes, so bends get a miter corner with no wedge gap and
        // no double-painted overlap through the junction.
        d.clip[0] = -(halfW * ratioStart) * invHalfLen;
        d.clip[1] = (-lp * 0.5f - centerOffset) * invHalfLen;
        d.clip[2] = -(halfW * ratioEnd) * invHalfLen;
        d.clip[3] = (lp * 0.5f - centerOffset) * invHalfLen;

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
            // projector box is extended to cover its mitered corner.
            float pieceStartDist = cumulativeStart + len * t0;
            float uvOffset = (pieceStartDist - extStart) * kRoadDetailTile;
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
        d.normalThreshold = 0.28f;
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

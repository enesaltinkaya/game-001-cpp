// ── Impostor card geometry include (plans/proctree-impostors.md Phase 3) ───
// Shared by the colour card vertex shader (azgaar_props_impostor.vert), the
// shadow card vertex shader (azgaar_props_impostor_shadow.vert) and the
// velocity pre-pass vertex shader (azgaar_props_impostor_depth.vert), so the
// card silhouette, framing, tile selection and wind sway are identical in the
// colour, shadow and velocity paths.
//
// The atlas was baked from `grid x grid` orthographic views around the variant
// AABB (azimuth x elevation lattice, `-10..70` degrees elevation, azimuths
// spaced `360/grid`).  At draw time the card faces the camera (`camRight` /
// `camUp` from the eye direction), selects the nearest view tile (and the four
// bilinear neighbour tiles when frame blending is on), and maps the card plane
// onto each tile through that tile's own view basis (`dot(point, tileRight)`),
// which reproduces the captured silhouette as seen from the camera.

#include "globalset.shader"
#include "impostor_atlas.shader"

#ifndef IMPOSTOR_CARD_SHADER
#define IMPOSTOR_CARD_SHADER

// Grows the camera-plane card extents so the projected silhouette of one baked
// tile fits.  The tile stores content in tile-basis coordinates q = (u, v)
// spanning [-ex, ex] x [-ey, ey] (normalized by the capture radius); the card
// plane samples it with q = M * camCoord, so the card must cover M^-1 * q.
void impostorExtendTileExtents(vec2 tileCoord,
                               vec3 halfExtAbs,
                               float radius,
                               vec3 camRight,
                               vec3 camUp,
                               inout float extX,
                               inout float extY) {
    vec3 d = impostorTileDirection(tileCoord);
    vec3 r = normalize(cross(vec3(0.0, 1.0, 0.0), d));
    vec3 u = cross(d, r);
    float ex = (abs(r.x) * halfExtAbs.x + abs(r.y) * halfExtAbs.y +
                abs(r.z) * halfExtAbs.z) / radius;
    float ey = (abs(u.x) * halfExtAbs.x + abs(u.y) * halfExtAbs.y +
                abs(u.z) * halfExtAbs.z) / radius;
    float a = dot(camRight, r);
    float b = dot(camUp, r);
    float c = dot(camRight, u);
    float e = dot(camUp, u);
    float det = a * e - b * c;
    if (abs(det) < 1e-4) det = det < 0.0 ? -1e-4 : 1e-4;
    float inv = 1.0 / abs(det);
    extX = max(extX, (abs(e) * ex + abs(b) * ey) * inv);
    extY = max(extY, (abs(c) * ex + abs(a) * ey) * inv);
}

struct ImpostorCardGeom {
    vec3  worldCenter;
    vec3  worldPos;
    vec2  q;            // card-plane coordinate along camRight/camUp, / radius
    vec2  tile;         // nearest tile (col, row)
    vec2  blend;        // continuous (col, row) in grid units
    vec3  tileDir;      // nearest tile view direction (toward camera)
    vec3  viewDir;      // unit camera direction, variant space
    vec2  lodRange;     // dithered LOD survival interval
    float distanceOpacity; // cull-distance opacity ramp
    vec2  uv;           // nearest tile atlas UV at the card corner
};

// `camPos`/`timeSec` are the camera position and animation time used to build
// the card; the colour path passes the current frame's values, the velocity
// pre-pass passes the previous frame's values for its previous clip vertex.
// `visScaleOverride` < 0 keeps the LOD-derived visibility scale; the velocity
// pre-pass forces the current scale so the previous card quad stays visible
// when the tree crossed the mesh/impostor switch this frame.
ImpostorCardGeom impostorCardGeometryFrom(vec3 inPos, float inYaw, float inScale, float inPhase,
                                          vec3 camPos, float timeSec, float visScaleOverride) {
    ImpostorCardGeom g;

    float dist     = length(inPos.xz - camPos.xz);
    vec2  lodRange = propsLodRange(dist, pc.lodRole);
    float visScale = (lodRange.y > lodRange.x) ? 1.0 : 0.0;
    if (visScaleOverride >= 0.0) visScale = visScaleOverride;

    vec3  center  = (pc.boundsMin.xyz + pc.boundsMax.xyz) * 0.5;
    vec3  halfExt = (pc.boundsMax.xyz - pc.boundsMin.xyz) * 0.5;
    float radius  = length(halfExt);
    if (radius < 1e-4) radius = 1e-4;
    radius *= 1.04;  // matches the bake framing (silhouette off the tile border)

    float cy  = cos(inYaw);
    float sy  = sin(inYaw);
    mat3  rot = mat3(cy, 0.0, -sy,
                     0.0, 1.0, 0.0,
                     sy, 0.0, cy);
    g.worldCenter = inPos + rot * (center * inScale);

    // Camera direction from the tree in world space, then in variant space.
    vec3 toCamW = normalize(camPos - g.worldCenter);
    vec3 toCamL = vec3(cy * toCamW.x - sy * toCamW.z,
                       toCamW.y,
                       sy * toCamW.x + cy * toCamW.z);

    // Continuous view coordinate in grid units, and the nearest baked tile.
    float grid    = float(pc.impostorGrid);
    float azUnit  = fract(atan(toCamL.x, toCamL.z) / (2.0 * PI)) * grid;
    float elDeg   = degrees(asin(clamp(toCamL.y, -1.0, 1.0)));
    float elStep  = grid > 1.5 ? 80.0 / (grid - 1.0) : 0.0;
    float elUnit  = grid > 1.5 ? clamp((elDeg + 10.0) / elStep, 0.0, grid - 1.0) : 0.0;
    float colF    = mod(floor(azUnit + 0.5), grid);
    float rowF    = grid > 1.5 ? clamp(floor(elUnit + 0.5), 0.0, grid - 1.0) : 0.0;

    g.tile    = vec2(colF, rowF);
    g.blend   = vec2(azUnit, elUnit);
    g.tileDir = impostorTileDirection(g.tile);
    g.viewDir = toCamL;

    // Camera-facing card axes (same basis as the bake, rotated to the eye).
    vec3 camRight = abs(toCamL.y) > 0.99999
                        ? vec3(1.0, 0.0, 0.0)
                        : normalize(cross(vec3(0.0, 1.0, 0.0), toCamL));
    vec3 camUp = cross(toCamL, camRight);

    // Card extents: cover the projected silhouette of every tile that will be
    // sampled (one tile for nearest, up to four for the bilinear blend).
    vec3 ah = abs(halfExt);
    float extX = 0.0;
    float extY = 0.0;
    bool blend = (pc.impostorFlags & 1u) != 0u;
    if (blend) {
        float c0 = floor(azUnit);
        float fx = azUnit - c0;
        float c0m = mod(c0, grid);
        float c1m = mod(c0m + 1.0, grid);
        float r0 = clamp(floor(elUnit), 0.0, grid - 1.0);
        float fy = elUnit - r0;
        float r1 = min(r0 + 1.0, grid - 1.0);
        if (r1 == r0) fy = 0.0;
        impostorExtendTileExtents(vec2(c0m, r0), ah, radius, camRight, camUp, extX, extY);
        impostorExtendTileExtents(vec2(c1m, r0), ah, radius, camRight, camUp, extX, extY);
        if (fy > 0.0) {
            impostorExtendTileExtents(vec2(c0m, r1), ah, radius, camRight, camUp, extX, extY);
            impostorExtendTileExtents(vec2(c1m, r1), ah, radius, camRight, camUp, extX, extY);
        }
    } else {
        impostorExtendTileExtents(g.tile, ah, radius, camRight, camUp, extX, extY);
    }
    if (extX < 1e-4) extX = 1e-4;
    if (extY < 1e-4) extY = 1e-4;

    // Two triangles from gl_VertexIndex (non-indexed draw, 6 vertices).
    vec2 corner = vec2[4](vec2(-1.0, -1.0), vec2(1.0, -1.0),
                          vec2(-1.0, 1.0), vec2(1.0, 1.0))
                      [int[6](0, 1, 2, 2, 1, 3)[gl_VertexIndex]];

    vec3 camRightW = rot * camRight;
    vec3 camUpW    = rot * camUp;
    float halfX    = extX * radius * inScale * visScale;
    float halfY    = extY * radius * inScale * visScale;
    vec3 worldPos  = g.worldCenter + camRightW * (corner.x * halfX) +
                     camUpW * (corner.y * halfY);

    // Whole-card wind sway, top-weighted (same phase / sway formula as
    // azgaar_props.vert, no leaf-level motion at impostor range).
    vec4  wind   = sceneBuffer.props.wind;
    float span   = max(pc.boundsMax.y - pc.boundsMin.y, 1e-3);
    float localY = center.y + corner.y * halfExt.y;
    float hN     = clamp((localY - pc.boundsMin.y) / span, 0.0, 1.0);
    float swayW  = hN * hN * pc.swayFactor;
    float t      = timeSec;
    float sway   = sin(t * wind.z + inPhase) * wind.w * swayW;
    worldPos.xz += wind.xy * sway * visScale;

    g.worldPos    = worldPos;
    g.q           = vec2(corner.x * extX, corner.y * extY);
    g.lodRange    = lodRange;
    g.distanceOpacity = propsDistanceOpacity(dist, pc.cullDistance);

    // Nearest-tile UV for the corner (the fragment projects onto each tile's
    // basis when blending; this is the nearest tile's value and is used for
    // the screen-space mip gradients).
    float tilePx  = float(pc.impostorTile);
    float pad     = (pc.impostorTile >= 8u) ? 2.0 : 0.0;
    float content = tilePx - 2.0 * pad;
    vec2  frac    = vec2(0.5 + 0.5 * g.q.x, 0.5 - 0.5 * g.q.y);
    vec2  uvLocal = (vec2(pad) + frac * content) / tilePx;
    g.uv          = (g.tile + uvLocal) / grid;
    return g;
}

ImpostorCardGeom impostorCardGeometry(vec3 inPos, float inYaw, float inScale, float inPhase) {
    return impostorCardGeometryFrom(inPos, inYaw, inScale, inPhase,
                                    sceneBuffer.cameras[0].position.xyz,
                                    float(sceneBuffer.time) / 1000.0, -1.0);
}

#endif  // IMPOSTOR_CARD_SHADER

// ── Impostor atlas sampling helpers (plans/proctree-impostors.md Phase 3) ───
// Shared by the card vertex geometry (impostor_card.shader), the card colour
// fragment (azgaar_props.frag) and the card depth/velocity pre-pass fragment
// (azgaar_props_impostor_depth.frag), so tile UVs, tile bases and the Bayer
// cutout rank stay identical across the colour and velocity paths.
//
// Requires globalset.shader (the Texture/sampler arrays and camera buffer) to
// be included first.  The push-constant block must match PropPushConstants in
// VulkanAzgaarPropsPass.cpp (std430).

#ifndef IMPOSTOR_ATLAS_SHADER
#define IMPOSTOR_ATLAS_SHADER

layout(push_constant) uniform PropPush {
    vec4  boundsMin;      // xyz = baked variant AABB min (metres)
    vec4  boundsMax;      // xyz = baked variant AABB max (metres)
    float swayFactor;     // 0..1, how much this species sways
    float lodRole;        // PROPS_LOD_ROLE_* (globalset.shader)
    float playerPush;     // 0..1, reaction to the player brushing past
    float mineralClarity;
    float mineralMetal;
    float mineralRough;
    uint  flags;
    uint  impostorAlbedo; // atlas texture ids (0xFFFFFFFF = no atlas)
    uint  impostorNormal;
    uint  impostorDepth;
    uint  impostorGrid;   // views per axis
    uint  impostorTile;   // tile size in pixels
    uint  impostorFlags;  // bit0 = bilinear frame blend
    uint  impostorParallaxSteps; // 0 = fragment only
    uint  cascadeIndex;   // shadow card pass only
    uint  impostorCutoffMilli; // coverage cutout threshold, /1000
    uint  impostorDitherMilli; // dither width around the cutoff, /1000
    float cullDistance;        // opacity reaches zero at this XZ distance
    uint  detailNormalTex;     // tangent-space normal (rgb) + roughness (a), 0xFFFFFFFF = none
} pc;

// Direction from the variant pivot toward the camera for one baked tile.
vec3 impostorTileDirection(vec2 tileCoord) {
    float grid   = float(pc.impostorGrid);
    float az     = tileCoord.x * 2.0 * PI / grid;
    float elDeg  = grid > 1.5 ? (-10.0 + tileCoord.y * (80.0 / (grid - 1.0))) : 30.0;
    float el     = radians(elDeg);
    float ce     = cos(el);
    return vec3(ce * sin(az), sin(el), ce * cos(az));
}

// Atlas UV inside one tile's padded content rect.  `tileCoord` is the integer
// tile (col, row), `frac` the card content UV in [0,1] (v=0 is the tile's top
// row, matching the bake's upright viewport).
vec2 impostorTileUV(vec2 tileCoord, vec2 frac) {
    float tile    = float(pc.impostorTile);
    float pad     = (pc.impostorTile >= 8u) ? 2.0 : 0.0;
    float content = tile - 2.0 * pad;
    vec2  uvLocal = (vec2(pad) + frac * content) / tile;
    return (tileCoord + uvLocal) / float(pc.impostorGrid);
}

// Card-plane point (in the captured view's normalized tile coordinates
// q = (u, v) along tileRight/tileUp) -> tile content UV.  Projects the 3D
// card-plane point onto the tile's own capture basis so the captured
// silhouette is reproduced with the correct foreshortening.
vec2 impostorTileFrac(vec2 tileCoord, vec3 pointCam) {
    vec3 d = impostorTileDirection(tileCoord);
    vec3 r = normalize(cross(vec3(0.0, 1.0, 0.0), d));
    vec3 u = cross(d, r);
    return vec2(0.5 + 0.5 * dot(pointCam, r), 0.5 - 0.5 * dot(pointCam, u));
}

float impostorBayer2(vec2 p) {
    vec2 i = mod(floor(p), 2.0);
    return 2.0 * i.x + 3.0 * i.y - 4.0 * i.x * i.y;
}

#endif  // IMPOSTOR_ATLAS_SHADER

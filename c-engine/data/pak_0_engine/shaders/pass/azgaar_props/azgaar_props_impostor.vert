#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar props impostor card vertex shader (plans/proctree-impostors.md) ──
// One instanced quad per (tile, species, variant) impostor range, drawn over
// the same PropInstance buffer the mesh tiers use (non-indexed: 6 vertices per
// instance, the corner comes from gl_VertexIndex).  The card geometry lives in
// ../../includes/impostor_card.shader, shared with the shadow card pass.
//
// Phase 3: the card faces the camera and covers the projected silhouettes of
// the nearest view tile (and its bilinear neighbours when frame blending is
// on); the fragment shader (azgaar_props.frag, lodRole ==
// PROPS_LOD_ROLE_IMPOSTOR) blends the tiles, runs parallax steps against the
// baked depth field and relights the channels with the shared props lighting.

layout(location = 2) in vec3 inPos;      // instance world position (ground)
layout(location = 3) in float inYaw;     // 0..2pi
layout(location = 4) in float inScale;   // target height (metres)
layout(location = 5) in vec3 inColor;    // per-instance tint
layout(location = 6) in float inPhase;   // 0..2pi wind de-sync
layout(location = 7) in uint inSpecies;

#include "../../includes/utils.shader"
#include "../../includes/impostor_card.shader"

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outColor;
layout(location = 3) out vec2 outUV;
layout(location = 4) flat out uint outSpecies;
layout(location = 5) flat out uint outTexId;
layout(location = 6) out vec3 outVertColor;
layout(location = 7) flat out vec2 outLodRange;          // dithered LOD survival interval
layout(location = 8) flat out float outImpostorYaw;     // instance yaw (variant -> world)
layout(location = 9)  flat out vec3 outImpostorViewDir; // unit camera dir, variant space
layout(location = 10) out vec2      outImpostorQ;       // card-plane coord / radius
layout(location = 11) flat out vec2 outImpostorTile;    // nearest tile (col, row)
layout(location = 12) flat out vec2 outImpostorBlend;   // continuous (col, row) grid units
layout(location = 13) flat out vec3 outImpostorTileDir; // nearest tile view dir (toward camera)
layout(location = 14) flat out float outDistanceOpacity;
layout(location = 15) flat out float outWearSeed; // unused on card path; matches mesh vertex interface

void main() {
    ImpostorCardGeom g = impostorCardGeometry(inPos, inYaw, inScale, inPhase);

    vec3 relPos = worldToAnchor(g.worldPos);
    gl_Position = sceneBuffer.cameras[0].viewProjectionRender * vec4(relPos, 1.0);

    outWorldPos   = anchorToWorld(relPos);
    outNormal     = g.tileDir;   // unused: the card fragment reads the atlas normal
    outColor      = inColor;
    outUV         = g.uv;
    outSpecies    = inSpecies;
    outTexId      = 0xFFFFFFFFu; // no mesh texture on the card path
    outVertColor  = vec3(1.0);
    outLodRange   = g.lodRange;
    outDistanceOpacity = g.distanceOpacity;
    outImpostorYaw = inYaw;
    outImpostorViewDir = g.viewDir;
    outImpostorQ       = g.q;
    outImpostorTile    = g.tile;
    outImpostorBlend   = g.blend;
    outImpostorTileDir = g.tileDir;
    outWearSeed = inPhase / (2.0 * 3.14159265);
}

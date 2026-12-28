#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar props impostor card shadow vertex shader ─────────────────────────
// Casts the impostor card tier into the sun cascade shadow maps
// (plans/proctree-impostors.md Phase 3).  The card geometry, tile selection,
// framing and wind sway are the shared impostor_card.shader, so the shadow
// silhouette matches the colour card; only the projection differs (the active
// cascade's light view-projection instead of the camera's) and the fragment
// alpha-tests the baked coverage from the albedo atlas.

layout(location = 2) in vec3 inPos;
layout(location = 3) in float inYaw;
layout(location = 4) in float inScale;
layout(location = 6) in float inPhase;

#include "../../includes/utils.shader"
#include "../../includes/impostor_card.shader"

// Only the outputs the shadow fragment reads (avoids unused-interface warnings).
layout(location = 7) flat out vec2 outLodRange;          // dithered LOD survival interval
layout(location = 9)  flat out vec3 outImpostorViewDir;  // unit camera dir, variant space
layout(location = 10) out vec2      outImpostorQ;        // card-plane coord / radius
layout(location = 11) flat out vec2 outImpostorTile;     // nearest tile (col, row)
layout(location = 12) flat out vec2 outImpostorBlend;    // continuous (col, row) grid units
layout(location = 13) flat out float outDistanceOpacity;

void main() {
    ImpostorCardGeom g = impostorCardGeometry(inPos, inYaw, inScale, inPhase);

    gl_Position = sceneBuffer.shadow.shadowViewProjection[pc.cascadeIndex] *
                  vec4(g.worldPos, 1.0);

    outLodRange        = g.lodRange;
    outImpostorViewDir = g.viewDir;
    outImpostorQ       = g.q;
    outImpostorTile    = g.tile;
    outImpostorBlend   = g.blend;
    outDistanceOpacity = g.distanceOpacity;
}

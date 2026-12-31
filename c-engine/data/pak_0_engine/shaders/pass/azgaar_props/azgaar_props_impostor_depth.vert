#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar props impostor card depth/velocity pre-pass vertex shader ──────
// Mirrors azgaar_props_impostor.vert so card pixels get their own motion
// vector (camera motion plus whole-card wind sway) instead of the background
// terrain / sky velocity.  The colour card pass is unchanged; this pass only
// writes velocity (the pipeline masks the view-normal attachment off and
// depth-tests without writing depth, so contact shadow / HiZ / AO keep seeing
// the background surface behind the card, as before).

layout(location = 2) in vec3 inPos;      // instance world position (ground)
layout(location = 3) in float inYaw;     // 0..2pi
layout(location = 4) in float inScale;   // target height (metres)
layout(location = 6) in float inPhase;   // 0..2pi wind de-sync
layout(location = 7) in uint inSpecies;

#include "../../includes/utils.shader"
#include "../../includes/impostor_card.shader"

layout(location = 0) out vec4 outClipCurrent;
layout(location = 1) out vec4 outClipPrev;
layout(location = 2) out vec2 outUV;
layout(location = 3) flat out vec2 outLodRange;
layout(location = 4) flat out vec3 outImpostorViewDir;
layout(location = 5) out vec2 outImpostorQ;
layout(location = 6) flat out vec2 outImpostorTile;
layout(location = 7) flat out vec2 outImpostorBlend;
layout(location = 8) flat out vec3 outImpostorTileDir;
layout(location = 9) flat out float outDistanceOpacity;

void main() {
    ImpostorCardGeom g = impostorCardGeometry(inPos, inYaw, inScale, inPhase);

    // Previous-frame card vertex: rebuild the billboard with the previous
    // camera position and previous wind time, so translation, rotation and
    // whole-card sway all match the previous frame's rasterisation.  Keep the
    // current visibility scale so the quad does not collapse when the tree
    // crossed the mesh/impostor switch this frame.
    float visScale = (g.lodRange.y > g.lodRange.x) ? 1.0 : 0.0;
    ImpostorCardGeom gp = impostorCardGeometryFrom(inPos, inYaw, inScale, inPhase,
                                                   sceneBuffer.cameras[0].prevPosition.xyz,
                                                   float(sceneBuffer.prevTime) / 1000.0,
                                                   visScale);

    vec3 relPos  = worldToAnchor(g.worldPos);
    vec3 relPrev = prevWorldToAnchor(gp.worldPos);
    gl_Position    = sceneBuffer.cameras[0].viewProjectionRender * vec4(relPos, 1.0);
    outClipCurrent = sceneBuffer.cameras[0].viewProjectionNoJitterRender * vec4(relPos, 1.0);
    outClipPrev    = sceneBuffer.cameras[0].prevViewProjectionNoJitterRender * vec4(relPrev, 1.0);

    outUV              = g.uv;
    outLodRange        = g.lodRange;
    outImpostorViewDir = g.viewDir;
    outImpostorQ       = g.q;
    outImpostorTile    = g.tile;
    outImpostorBlend   = g.blend;
    outImpostorTileDir = g.tileDir;
    outDistanceOpacity = g.distanceOpacity;
}

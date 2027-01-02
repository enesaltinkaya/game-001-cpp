#version 460
#extension GL_ARB_shading_language_include : enable

// ── Azgaar impostor bake vertex shader (plans/proctree-impostors.md Phase 0) ──
// Draws one prop variant's near-LOD mesh (the azgaar_props PropsVertex layout)
// from one fixed orthographic view.  There is no instancing, no wind sway and
// no LOD fade: the bake captures the mesh as authored, in variant-local space.

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 8) in vec2 inUV;
layout(location = 9) in uint inTexId;
layout(location = 10) in vec3 inVertColor;

// Must match ImpostorBakePush in VulkanAzgaarImpostorPass.cpp (std430).
layout(push_constant) uniform BakePush {
    mat4  viewProjection;   // variant-local -> clip (orthographic, RH, z in [0,1])
    vec4  center;           // xyz = variant AABB centre (local space)
    vec4  viewFwdRadius;    // xyz = view forward (camera -> pivot), w = capture radius
    float roughness;
    uint flags;
    float pad1;
    float pad2;
} pc;

layout(location = 0) out vec3 outNormal;
layout(location = 1) out vec2 outUV;
layout(location = 2) flat out uint outTexId;
layout(location = 3) out vec3 outVertColor;
layout(location = 4) out float outDepth;

void main() {
    gl_Position = pc.viewProjection * vec4(inPosition, 1.0);

    // Linear depth across the capture sphere: 0 at the near plane (closest to
    // the camera), 1 at the far plane.  The capture camera sits 2*radius from
    // the pivot and the ortho near/far planes are [radius, 3*radius], so the
    // offset along the view forward axis maps exactly onto [0,1].
    float rel = dot(inPosition - pc.center.xyz, pc.viewFwdRadius.xyz);
    outDepth = clamp(rel / (2.0 * max(pc.viewFwdRadius.w, 1e-4)) + 0.5, 0.0, 1.0);

    outNormal    = inNormal;
    outUV        = inUV;
    outTexId     = inTexId;
    outVertColor = inVertColor;
}

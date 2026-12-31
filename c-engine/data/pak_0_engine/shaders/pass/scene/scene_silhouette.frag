#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

layout(location = 1) in vec2 inUV;
layout(location = 2) in flat uint inMaterialId;
layout(location = 5) in flat uint inEntity;

layout(location = 0) out vec4 outColor;

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"

// Push constant layout must match scene.vert (same leading fields) followed by
// the silhouette entity list pushed by VulkanSilhouettePass.
layout(push_constant) uniform PushConstants {
    uint64_t transformBufferAddress;
    uint64_t drawInstanceBufferAddress;
    uint64_t culledBufferAddress;
    uint64_t jointMatrixBufferAddress;
    uint64_t entitySkinMapBufferAddress;
    uint64_t prevJointMatrixBufferAddress;
    uint silhouetteCount;
    uint silhouetteEntities[MAX_SILHOUETTE_ENTITIES];
    uint sceneDepthIndex;
    uint64_t silhouetteStatsBufferAddress;
};

layout(buffer_reference, std430) buffer SilhouetteStatsBuffer {
    uint values[];
};

// Drawn with an EQUAL depth test against the entity-only depth image written
// by scene_silhouette_depth.frag, so only the entity's own front-most fragment
// reaches this shader (self-occluded fragments behind it are rejected).  The
// scene depth is sampled here: in reversed-Z, a larger scene depth means
// another surface sits in front of the entity. Black output is enabled only
// when strictly more than half of the registered silhouette pixels are hidden.
void main() {
    bool isSilhouette = false;
    uint count = min(silhouetteCount, uint(MAX_SILHOUETTE_ENTITIES));
    for (uint i = 0u; i < count; i++) {
        if (silhouetteEntities[i] == inEntity) {
            isSilhouette = true;
            break;
        }
    }
    if (!isSilhouette) discard;

    SilhouetteStatsBuffer stats = SilhouetteStatsBuffer(silhouetteStatsBufferAddress);
    uint totalPixels            = stats.values[0];
    uint occludedPixels         = stats.values[1];
    if (totalPixels == 0u || occludedPixels * 2u <= totalPixels) discard;

    Material material = materialBuffer.materials[inMaterialId];

    // Match the opaque scene pass' alpha cutout so the silhouette outline has
    // the same shape as the visible one (hair/card cutouts stay cut out).
    vec4 baseColor = material.baseColor;
    if ((material.featureMask & (1u << MAT_HAS_TEXTURE_COLOR)) != 0u) {
        vec2 uv = inUV * material.baseColorOffsetScale.zw + material.baseColorOffsetScale.xy;
        if ((material.featureMask & (1u << MAT_ALPHA_MASK)) != 0u) {
            vec2 jitterPx = -vec2(sceneBuffer.cameras[0].jitterX,
                                  sceneBuffer.cameras[0].jitterY) *
                            sceneBuffer.cameras[0].viewport;
            uv += dFdx(uv) * jitterPx.x + dFdy(uv) * jitterPx.y;
        }
        baseColor *= texture(
            sampler2D(textures[nonuniformEXT(material.colorTexture)],
                      samplers[nonuniformEXT(material.colorTextureSampler)]),
            uv);
    }

    if ((material.featureMask & (1u << MAT_ALPHA_MASK)) != 0u) {
        if (stochasticAlphaDiscard(baseColor.a, material.rmas.z, gl_FragCoord.xy, 0u)) discard;
    }

    // A camera occluder faded out to transparency is not visible geometry, so
    // it does not cast a silhouette either.
    if (cameraOccluderAlpha(inEntity) < CAMERA_OCCLUDER_OPAQUE_UNDERLAY_ALPHA) discard;

    float sceneDepth = texelFetch(
        sampler2D(textures[nonuniformEXT(sceneDepthIndex)], samplers[SAMPLER_NEAREST]),
        ivec2(gl_FragCoord.xy),
        0).r;
    // Reversed-Z: scene depth greater than our own depth means the entity is
    // hidden behind another surface. Equal (or nearer) means the entity is
    // the visible surface at this pixel, so no silhouette.
    if (gl_FragCoord.z >= sceneDepth - 1e-6) discard;

    outColor = vec4(0.0, 0.0, 0.0, 1.0);
}

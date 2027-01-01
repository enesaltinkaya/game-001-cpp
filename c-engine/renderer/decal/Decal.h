#pragma once

#include "Utils.h"

namespace engine {
enum DecalProjectionAxis {
    DECAL_PROJECT_Y_DOWN = 0,
    DECAL_PROJECT_Z_FORWARD = 1,
    DECAL_PROJECT_CUSTOM = 2,
};

enum DecalFlags {
    DECAL_FLAG_NONE        = 0,
    DECAL_FLAG_GROUND_ONLY = 1u << 0,
    DECAL_FLAG_EMISSIVE    = 1u << 1,
    DECAL_FLAG_DEPTH_FADE  = 1u << 2,
    DECAL_FLAG_WORLD_UV    = 1u << 3,
    // Route decals (e.g. Azgaar roads/trails). Routed to a dedicated
    // coverage-weighted road layer and composited once over the scene. Road
    // instances use clip[4] for artificial split-piece boundaries and
    // capsule[2] for rounded caps at route ends and joins.
    DECAL_FLAG_ROAD        = 1u << 4,
    DECAL_FLAG_SNOW_ONLY   = 1u << 5,
    DECAL_FLAG_FOOTPRINT   = 1u << 6,
};

struct DecalInstance {
    vec3 position;
    vec3 halfExtents;
    versor rotation;
    vec4 color;
    u32 textureId;
    u32 normalTextureId;
    u32 flags;
    float opacity;
    float normalThreshold;
    float edgeFeather;
    float uvScale[2];
    float time;  // Footprint expiry in scene seconds; unused by other decal types.
    // Road split-piece clip in the normalized decal-local XZ frame:
    //   z >= clip[0] * x + clip[1]   (start boundary)
    //   z <= clip[2] * x + clip[3]   (end boundary)
    // Real route joins leave the corresponding cap open for blending.
    // Unused by non-road decals.
    float clip[4];
    // Road round-join capsule in normalized local XZ:
    //   capsule[0] = segment endpoint |z| (box includes the cap radius)
    //   capsule[1] = box half-length / road half-width
    // The road decal is clipped to a capsule around the segment, giving
    // rounded caps at route ends and joins. Overlapping caps are blended by
    // the coverage-weighted road layer.
    float capsule[2];
    // Road texture UV offset added after duv * uvScale.
    float uvOffset[2];
};

#define DECAL_INVALID_HANDLE UINT32_MAX
#define DECAL_PROCEDURAL_CIRCLE_TEXTURE UINT32_MAX

u32 decalAdd(const DecalInstance* decal);
void decalRemove(u32 handle);
void decalClearPersistent(void);
void decalClearTransient(void);
void decalSubmitTransient(const DecalInstance* decal);

const DecalInstance* decalGetPersistent(size_t* count);
const DecalInstance* decalGetTransient(size_t* count);
}  // namespace engine

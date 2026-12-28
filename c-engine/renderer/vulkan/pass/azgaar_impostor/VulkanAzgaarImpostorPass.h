#pragma once

#include "ecs/system/System.h"

/*
 * VulkanAzgaarImpostorPass
 * ------------------------
 * Runtime tree impostor atlas bake + cache (plans/proctree-impostors.md).
 *
 * The pass renders one prop variant's lowest-LOD mesh row (far2 for the
 * multi-LOD trees, the row itself for single-LOD trees; see
 * ImpostorBakeParams::meshSpecies) from a `grid x grid` orthographic view
 * lattice (azimuth x elevation, framing the variant AABB)
 * into three channel atlases:
 *   attachment 0  albedo RGB + coverage A   (RGBA8_SRGB)
 *   attachment 1  object-space normal XY    (RGBA8_UNORM, OctEncode(N) * 0.5 + 0.5)
 *   attachment 2  linear depth + roughness  (RGBA8_UNORM)
 *
 * Phase 1 adds the CPU side: tile-local mips (padding at the tile border, no
 * filtering across tiles), BC7/BC5 KTX2 encoding through libktx, a versioned
 * cache under `cache/trees/impostors/`, a memory budget and an uncompressed
 * RGBA8 debug/fallback path.
 *
 * Bake requests are queued from the game thread and consumed asynchronously
 * on the render thread: the GPU bake command is submitted without waiting and
 * the encode + cache write run on a worker thread.  A request whose cache
 * file is valid is served from disk (warm boot: no bake, no encode).
 */

namespace engine {
class VulkanAzgaarImpostorPass : public System {
public:
    VulkanAzgaarImpostorPass();
    void added() override;
    void removed() override;
    void update() override;
};

extern VulkanAzgaarImpostorPass vulkanAzgaarImpostorPass;

struct ImpostorBakeParams {
    u32 species           = 0;    // prop species id (azgaar_props variant row)
    u32 variant           = 0;    // variant index within the species
    u32 grid              = 3;    // views per axis (3 -> 3 x 3)
    u32 tile              = 96;   // atlas tile size in pixels (rounded to 4)
    u32 seed              = 0;    // variant seed (part of the cache key)
    u32 generatorVersion  = 0;    // kTreeGeneratorVersion (part of the cache key)
    u32 budgetMb          = 64;   // atlas memory cap, MiB
    bool debugUncompressed = false;  // keep RGBA8 atlases (no BC)
    bool blend            = false;   // bilinear frame blend across tiles
    u32 parallaxSteps     = 0;       // parallax ray steps (0 = off)
    u32 cutoffMilli       = 350;     // coverage cutout threshold, /1000
    u32 ditherMilli       = 250;     // ordered-dither width around cutoff, /1000
    u32 meshSpecies       = 0;      // mesh LOD row rendered by the bake (0 = species);
                                    // lets the atlas be baked from a group's low LOD row
                                    // while the atlas key stays the near species
    bool bakeNearMesh     = false;  // bake renders the near LOD row (near-only mode):
                                    // part of the cache key (`;near` meta + `-near` file)
    float priority        = 0.0f;    // metres to the camera (smaller = bake sooner)
    const char* dumpPrefix = nullptr;  // non-null -> dump atlas jpgs under it
};

// Queue a bake (or warm cache load) of one (species, variant) row.  Requests
// are deduplicated per (species, variant, grid, tile) and consumed lazily by
// the render pass under a per-frame CPU budget (nearest priority first).
// Thread-safe.
void vulkanAzgaarImpostorRequestBake(ImpostorBakeParams params);

// Resolved GPU atlas for one (species, variant) row.  Render-thread only.
// Texture ids are sampled-pool indices usable as `textures[id]` in shaders;
// 0xFFFFFFFF means the atlas is not ready.
struct ImpostorAtlasInfo {
    u32 species = 0;
    u32 variant = 0;
    u32 grid    = 0;
    u32 tile    = 0;
    u32 levels  = 0;
    u32 albedoTextureId     = 0xFFFFFFFFu;
    u32 normalTextureId     = 0xFFFFFFFFu;
    u32 depthRoughTextureId = 0xFFFFFFFFu;
    u64 bytes               = 0;
    bool compressed         = false;
    // Draw-time sampling mode (not part of the cache key: the baked pixels are
    // the same, only the playback differs).
    bool blend              = false;  // bilinear frame blend across tiles
    u32 parallaxSteps       = 0;      // parallax ray steps (0 = off)
    u32 cutoffMilli         = 350;    // coverage cutout threshold, /1000
    u32 ditherMilli         = 250;    // ordered-dither width around cutoff, /1000
    // Variant AABB the atlas was baked from (unit-height local space).  The
    // card draw path uses it for the card framing (centre, circumsphere
    // radius, tight box extents) so the tile maps 1:1 onto the card.
    float boundsMin[3] = {};
    float boundsMax[3] = {};
    // Cache identity: the caller validates that the atlas matches the active
    // world's variant seed and generator version (a stale record from another
    // world is treated as missing and re-requested).
    u32 seed             = 0;
    u32 generatorVersion = 0;
    // LRU bookkeeping (render pass internal; exposed for the request scan).
    float lastDist  = 0.0f;  // camera distance of the last request (m)
    u64   lastUseTick = 0;
};
bool vulkanAzgaarImpostorGetAtlas(u32 species, u32 variant, ImpostorAtlasInfo* out);

// Marks an atlas as recently drawn (LRU recency).  Render thread only.
void vulkanAzgaarImpostorTouchAtlas(u32 species, u32 variant);

// Atlas memory accounting (uploaded atlases only, bytes incl. mips).
u64 vulkanAzgaarImpostorAtlasBytes(void);
u64 vulkanAzgaarImpostorBudgetBytes(void);
}  // namespace engine

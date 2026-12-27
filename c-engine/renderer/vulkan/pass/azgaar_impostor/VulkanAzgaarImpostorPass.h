#pragma once

#include "ecs/system/System.h"

/*
 * VulkanAzgaarImpostorPass
 * ------------------------
 * Runtime tree impostor atlas bake + cache (plans/proctree-impostors.md).
 *
 * The pass renders one prop variant's near-LOD mesh from a `grid x grid`
 * orthographic view lattice (azimuth x elevation, framing the variant AABB)
 * into three channel atlases:
 *   attachment 0  albedo RGB + coverage A   (RGBA8_SRGB)
 *   attachment 1  object-space normal XY    (RGBA8_UNORM, xy*0.5+0.5)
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
    const char* dumpPrefix = nullptr;  // non-null -> dump atlas jpgs under it
};

// Queue a bake (or warm cache load) of one (species, variant) row for the next
// render frame.  Thread-safe.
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
};
bool vulkanAzgaarImpostorGetAtlas(u32 species, u32 variant, ImpostorAtlasInfo* out);

// Atlas memory accounting (uploaded atlases only, bytes incl. mips).
u64 vulkanAzgaarImpostorAtlasBytes(void);
u64 vulkanAzgaarImpostorBudgetBytes(void);
}  // namespace engine

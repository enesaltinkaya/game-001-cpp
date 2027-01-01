#pragma once

#include "ecs/system/System.h"

/*
 * VulkanHeightmapTerrainPass
 * -------------------------
 * Renders the engine's HeightmapTerrain (see ecs/system/heightmap/) from a
 * precomputed per-tile indexed corner VBO/IBO: a bounded upload worker
 * generates the tile's 512^2 render-lattice corners (world pos + normal,
 * replicating the old implicit-lattice VS float-for-float), creates the GPU
 * resources, and submits their copies asynchronously. The pass shares one
 * 511-segment lattice IBO across all tiles.  The vertex shader
 * is a thin transform of those corners — no lattice enumeration, no
 * height-texel fetches.  The rasterized surface is still exactly the
 * tensor-product bilinear surface the CPU/physics grids define (same
 * texel-centre heights and border-aware stencil normals as the old
 * implicit pass: geometry-identical).
 * Per-tile descriptor sets carry the tile's height texture (still uploaded
 * and bound; nothing samples it from the VS any more); per-tile push
 * constants carry origin/size and the ring-based LOD segment count
 * (uniform 511 for all rings; a per-ring ladder would need per-ring
 * corner data instead of the shared VBO/IBO pair).
 *
 * One depth/velocity pre-pass pipe renders the same lattice into the
 * depth/velocity/view-normal attachments so downstream passes (contact
 * shadows, HiZ) and FSR see the same surface as the scene pass.
 * This is the Azgaar world's terrain backend (the experimental full-mesh pass
 * was removed in the heightmap cutover).
 */

namespace engine {
struct VulkanImage;
struct HeightmapTerrain;

class VulkanHeightmapTerrainPass : public System {
public:
    VulkanHeightmapTerrainPass();
    void added() override;
    void removed() override;
    // Stop asynchronous tile uploads before Vulkan device teardown.
    void shutdown();
    void preUpdate() override;
    void update() override;
};

extern VulkanHeightmapTerrainPass vulkanHeightmapTerrainPass;

bool vulkanHeightmapTerrainIsWireFrameEnabled(void);
void vulkanHeightmapTerrainSetWireFrameEnabled(bool enabled);

bool vulkanHeightmapTerrainIsDebugHeightRampEnabled(void);
void vulkanHeightmapTerrainSetDebugHeightRampEnabled(bool enabled);

// Pre-upload ready tiles from a heightmap host while a loading screen is up,
// without making it the active world (streaming/draws stay off until
// heightmapTerrainSetActive). `anchorX`/`anchorZ` select nearest tiles first.
// Pass nullptr to clear the prewarm pointer before destroying the host.
void vulkanHeightmapTerrainPrewarm(HeightmapTerrain* ht, float anchorX, float anchorZ);

// Render the heightmap tiles into the CURRENT render pass' depth/velocity/
// view-normal attachments.  Called by the depth pre-pass (VulkanDepthPass)
// after it has begun its render pass.  No-op unless an active HeightmapTerrain
// exists with uploaded tiles.
void vulkanHeightmapTerrainDrawPrepass(void);

// One tile that currently has a GPU height texture.  Consumers that sample the
// height field directly (instead of drawing the lattice) go through the bindless
// sampled-pool index: the grass pass lifts its tufts off the very same surface
// the terrain renders, and tints them with the terrain surface chain.
struct HeightmapGpuTileInfo {
    u32   heightIndex; // bindless sampled-pool index of the R32F height texture
    float originX;
    float originZ;
    float sizeMeters;
};

// Snapshot of the uploaded tile cache (renderer-thread state: call from a
// render pass, like the draw hooks above).  Returns the number of entries
// written (tiles still generating are not in the cache and simply not listed).
u32 heightmapTerrainSnapshotGpuTiles(HeightmapGpuTileInfo* out, u32 cap);
}  // namespace engine

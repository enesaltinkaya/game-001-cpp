#pragma once

#include "ecs/system/System.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"

// Sentinel for "no texture" (procedural species). The index otherwise selects
// textures[id] in the global set 0 (see globalset.shader).
#define NO_PROPS_TEX 0xFFFFFFFFu

// Props vertex = position/normal/uv + a per-vertex texture-array index (4 B)
// + a per-vertex part color (12 B).  The index selects the base-color
// texture in the global descriptor set 0, which the props pipeline already
// binds (vulkanCreatePipe auto-includes globalSet0.layout).  Procedural
// species use NO_PROPS_TEX.
//
// The tangent/joints/weights slots SceneVertex carries are not read by any
// props shader (the pass is instanced vegetation, no skinning, no normal
// maps), so they are omitted: the compact 48 B stride cuts vertex fetch
// bandwidth by a third on a pass that draws millions of instanced triangles.
//
// `color` is a per-part albedo multiplier: white (1,1,1) marks a part as
// "tintable" (receives the per-instance biome tint, e.g. leaves); a baked
// non-white color (e.g. brown trunk) keeps its own colour and is NOT tinted.
namespace engine {
typedef struct PropsVertex {
    float position[3];   // 12 bytes
    float normal[3];     // 12 bytes
    float uv[2];         // 8 bytes
    uint32_t texId;      // 4 bytes — texture-array index (NO_PROPS_TEX = none)
    float color[3];      // 12 bytes — per-part colour (white = tintable)
} PropsVertex;           // 48 bytes
static_assert(sizeof(PropsVertex) == 48, "PropsVertex must be 48 bytes");

/*
 * VulkanAzgaarPropsPass
 * ---------------------
 * Instanced renderer for the Azgaar world's vegetation / landmarks.
 * The pass is intentionally
 * domain-agnostic: it only knows a merged species-mesh buffer, a per-tile
 * instance buffer (instances grouped by (species, variant)), and a per-frame
 * data block (wind / density).  All scatter / species / variant logic lives in
 * the game (AzgaarProps) and is pushed through the Set* API below.
 *
 * One instanced draw per (tile, species, variant) range: the merged mesh's
 * per-variant index range is bound, the tile's instance buffer is bound at the
 * range's offset, and per-variant push constants carry the mesh bounds + sway
 * weight so the wind animation is identical for procedural placeholders and the
 * hand-authored .dat models (D11).  Per-tile CPU frustum culling (v1).
 *
 * Depth prepass writes opaque props only; the colour pass is depth-test-only
 * and alpha-blends the cull-distance opacity fade over the terrain.  Registered
 * right after vulkanHeightmapTerrainPass so props occlude correctly against
 * terrain.
 */

// One scatter instance (CPU/GPU identical, 60 B).  `pos` is the world position
// on the tile's CPU height grid (y == ground height, flush placement).  `color`
// is the per-instance tint (biome colour x jitter; buildings would use
// state/culture colour).  `phase` de-syncs the wind sway per instance.  `pitch`
// and `roll` rotate around local X and Z before yaw so bridges can follow both
// bank slopes.  `twist` interpolates roll along the deck.  `variant`
// is the per-species mesh-variant index (CPU-side grouping key only; the engine
// pass binds the matching variant's index sub-range, so no new GPU attribute).
typedef struct PropInstance {
    float pos[3];
    float yaw;      // 0..2 pi
    float scale;    // target meters (uniform except bridge widthScale)
    float color[3]; // [0,1]
    float phase;    // 0..2 pi
    u32   species;  // id (selects the PropVariantRange rows for this species)
    u32   variant; // mesh-variant index within the species (0 for single-variant species)
    float pitch;   // radians, local X rotation before yaw
    float roll;    // radians at local z=-0.5, before pitch and yaw
    float twist;   // roll change from local z=-0.5 to z=+0.5
    float widthScale; // local X multiplier; 0 defaults to 1
} PropInstance;

static_assert(sizeof(PropInstance) == 60, "PropInstance must be 60 bytes");

// Per-(species, variant) mesh metadata, flattened to what the shader needs.
// `indexOffset`/`indexCount` select this variant's sub-range of the merged mesh
// index buffer.  `boundsMin/Max` are the local-space AABB used to normalise the
// sway weight (trunk ~ 0, canopy == 1).  `swayFactor` is how much this species
// sways (0 = rock/building).  The table
// is flat: one row per (species, variant) pair.  A species with N authored
// objects contributes N rows; single-variant species contribute one row.

// PropVariantRange.flags bits.
#define PROPS_VARIANT_FLAG_ALPHA_TEST     (1u << 0)  // alpha-masked cards (flowers)
#define PROPS_VARIANT_FLAG_MINERAL        (1u << 1)  // mineral / crystal material
#define PROPS_VARIANT_FLAG_MINERAL_PAGES  (1u << 2)  // crystal pages atlas (non-whole layouts)
#define PROPS_VARIANT_FLAG_MINERAL_FACETS (1u << 3)  // true crystal facets (not rounded / sawn)
#define PROPS_VARIANT_FLAG_VERTEX_COLOR   (1u << 4)  // texture * per-vertex colour (nature)
#define PROPS_VARIANT_FLAG_SNOW           (1u << 5)  // snow-covered conifer canopy

typedef struct PropVariantRange {
    u32   species;
    u32   variant;
    u32   indexOffset;
    u32   indexCount;
    float boundsMin[3];
    float boundsMax[3];
    float swayFactor;
    u32   flags;   // PROPS_VARIANT_FLAG_* bits
    u32   lodRole; // 0 near, 1 far, 2 always, 3 far2, 4 far-only
    // 0..1 reaction to the player brushing past (0 = trees / rigid props).
    // Independent of swayFactor: trees sway in the wind but are not pushed by
    // a person running against them.
    float playerPush;
    // Mineral / crystal material look (upstream rocks/minerals/shader.js).
    // Only read when flags has PROPS_VARIANT_FLAG_MINERAL; all zero for the
    // matte vegetation / rock / building variants.
    float mineralClarity;  // 0..1 crystal clarity (gem / translucency)
    float mineralMetal;    // 0..1 metalness factor
    float mineralRough;    // 0..1 roughness factor
    // Camera XZ distance at which this variant is culled.  The shader fades
    // opacity to zero over the final portion of this range, before the cull
    // stage removes the instance.
    float cullDistance;
    // Optional tangent-space normal+roughness detail map (alpha = roughness),
    // sampled on the mesh path when the material has fine surface relief.
    // NO_PROPS_TEX (= 0xFFFFFFFF) disables it.
    u32   detailNormalTex;
} PropVariantRange;

// Within a tile's instance array, instances are grouped by (species, variant).
// Each range is one instanced draw: bind the variant's mesh sub-range + the
// instance buffer at `start`, draw `count` instances.
typedef struct PropTileRange {
    u32 species; // PropVariantRange species
    u32 variant; // mesh-variant index within the species
    u32 start;   // index into the tile's instance array
    u32 count;   // instance count
    // World-space AABB (min xyz, max xyz) of this range's instances, inflated
    // by each instance's variant bounding sphere (scale * reach).  Filled by
    // the cull stage; all-zero means "unavailable" (initial uploads), in which
    // case per-range culling must treat the range as always visible.
    float aabb[6];
} PropTileRange;

class VulkanAzgaarPropsPass : public System {
public:
    VulkanAzgaarPropsPass();
    void added() override;
    void removed() override;
    void preUpdate() override;
    void update() override;
};

extern VulkanAzgaarPropsPass vulkanAzgaarPropsPass;

// ── Mesh + variant table (uploaded once per world load, or never for non-Azgaar
//    scenes) ─────────────────────────────────────────────────────────
// `verts` / `idx` are the merged species-mesh buffers (PropsVertex[] / u32[]).
// `vertCapacity` / `idxCapacity` reserve room for variants appended later via
// vulkanAzgaarPropsAppendMeshes (runtime ProcThreeTree variants stream in while
// the world is already running).  `variants` / `variantCount` is the flat
// per-(species, variant) metadata table (bounds, sway, mesh sub-ranges).
void vulkanAzgaarPropsSetMeshes(const void* verts, u32 vertCount, u32 vertCapacity,
                                const void* idx, u32 idxCount, u32 idxCapacity);
void vulkanAzgaarPropsSetVariants(const PropVariantRange* variants, u32 variantCount);

// Append one variant's geometry at the end of the merged mesh arena.  The
// offsets must equal the arena's current used vertex/index counts and the
// indices must already be absolute vertex indices into the arena.  The copy is
// submitted on the graphics queue without waiting: submission order guarantees
// it lands before this frame's draws.  The arena grows on demand (old buffers
// are retired for FRAMES_IN_FLIGHT frames).
void vulkanAzgaarPropsAppendMeshes(const void* verts, u32 vertOffset, u32 vertCount,
                                   const void* idx, u32 idxOffset, u32 idxCount);

// ── Impostor bake source (plans/proctree-impostors.md Phase 0) ──────────────
// Live mesh-arena slice for one (species, variant) row.  Render-thread only:
// the impostor bake pass reads the arena while the props pass is not drawing
// from it (a mesh append can grow the arena and retire the old buffers).
struct PropsVariantMesh {
    VulkanBuffer* vbo = nullptr;
    VulkanBuffer* ibo = nullptr;
    u32 indexOffset = 0;
    u32 indexCount  = 0;
    float boundsMin[3] = {};
    float boundsMax[3] = {};
    float roughness = 0.9f;  // 0..1 matte vegetation / mineral roughness
    u32 flags = 0;           // PROPS_VARIANT_FLAG_* for bake-time materials
};
bool vulkanAzgaarPropsGetVariantMesh(u32 species, u32 variant, PropsVariantMesh* out);

// ── Per-tile instance buffers (uploaded by the game after a scatter job) ──
// Enqueues a thread-safe upload consumed on the render thread.  `instances` /
// `ranges` are owned by the caller and only read (copied under the lock).
void vulkanAzgaarPropsSetTile(i32 tileX, i32 tileZ, u64 readyStamp,
                               const PropInstance* instances, u32 instanceCount,
                               const PropTileRange* ranges, u32 rangeCount);
void vulkanAzgaarPropsClearTile(i32 tileX, i32 tileZ);
void vulkanAzgaarPropsClearAll(void);
// World-space Y range of the per-tile frustum-cull AABBs.  The pass only knows
// the tile XZ footprint; the vertical extent of a world's terrain (and thus of
// its props) is scene-specific.  A box too low is culled whenever the bottom
// frustum plane passes between its top and the actual ground, which made whole
// highland tiles (terrain well above the default 40 m ceiling) vanish without
// warning.  Called by the owning scene at load/teardown.
void vulkanAzgaarPropsSetTileYBounds(float yMin, float yMax);

// ── Whole-map global instance buffer (settlement buildings, workstream D) ──
// Unlike tiles (streaming, per-tile buffers), settlement buildings are one
// fixed map-wide set, so they live in a single instance buffer cullled by
// one whole-map AABB (`aabbMin`/`aabbMax`, local-space reach is folded in via
// the per-species push constants).  Same thread-safe pending-upload pattern
// as the tiles.
void vulkanAzgaarPropsSetGlobal(const PropInstance* instances, u32 instanceCount,
                                const PropTileRange* ranges, u32 rangeCount,
                                const float aabbMin[3], const float aabbMax[3]);
void vulkanAzgaarPropsClearGlobal(void);

// ── Second whole-map slot (landmark props, workstream E) ───────────────────
// Identical layout and thread-safety to the global slot above, kept separate
// so landmarks (AzgaarLandmarks) and settlement buildings can both be live
// without one upload clobbering the other's buffer.
void vulkanAzgaarPropsSetLandmarks(const PropInstance* instances, u32 instanceCount,
                                   const PropTileRange* ranges, u32 rangeCount,
                                   const float aabbMin[3], const float aabbMax[3]);
void vulkanAzgaarPropsClearLandmarks(void);

// Dynamic gameplay-agent instances (Phase 5). Unlike the static whole-map
// sets, this slot coalesces unsent updates and uses asynchronous copies.
void vulkanAzgaarPropsSetAgents(const PropInstance* instances, u32 instanceCount,
                                const PropTileRange* ranges, u32 rangeCount,
                                const float aabbMin[3], const float aabbMax[3]);
void vulkanAzgaarPropsClearAgents(void);

// Kill switch (draws nothing; also the default for non-Azgaar scenes).
void vulkanAzgaarPropsSetEnabled(bool enabled);

// Depth/velocity pre-pass hook (called by VulkanDepthPass).  Renders the
// animated props into the velocity + view-normal attachments so FSR gets
// valid per-pixel motion vectors, and writes their DEPTH into the main depth
// buffer so pre-colour consumers (contact shadow, HiZ) see prop
// geometry.  No-op when props are not active.
void vulkanAzgaarPropsDrawPrepass(void);

// Shadow pass hook (called by VulkanShadowPass once per cascade, INSIDE the
// shadow map's render pass).  Draws the culled props with the cascade's light
// view-projection so vegetation / settlement buildings / landmarks cast sun
// shadows.  No-op when props are not active.
// `cascadePlanes` are the 6 world-space planes of this cascade's light-frustum
// (near/far included): a range whose AABB is outside any of them cannot project
// into this cascade's shadow map, so it is not drawn for this cascade.
void vulkanAzgaarPropsDrawShadow(struct VulkanCommand* cmd, u32 cascadeIndex,
                                 const vec4* cascadePlanes);
}  // namespace engine

#include "renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.h"
#include <iterator>
#include "renderer/Renderer.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pass/azgaar_impostor/VulkanAzgaarImpostorPass.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanFrameResources.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"
#include "renderer/vulkan/scene/VulkanScene.h"
#include "ecs/system/camera/CameraComponent.h"
#include "ecs/system/camera/CameraSystem.h"
#include "thread/Thread.h"

namespace engine {

VulkanAzgaarPropsPass vulkanAzgaarPropsPass;

VulkanAzgaarPropsPass::VulkanAzgaarPropsPass() : System("azgaar_props") {}

// Must match the GLSL `PropPush` block (std430).
typedef struct PropPushConstants {
    float boundsMin[4]; // xyz = local AABB min (metres), w unused
    float boundsMax[4]; // xyz = local AABB max (metres), w unused
    float swayFactor;   // 0..1, how much this species sways in wind
    float lodRole;      // PROPS_LOD_ROLE_* (globalset.shader)
    float playerPush;   // 0..1, reaction to the player brushing past (0 = trees)
    // Mineral / crystal material (see PROPS_VARIANT_FLAG_MINERAL).
    float mineralClarity; // 0..1 crystal clarity
    float mineralMetal;   // 0..1 metalness factor
    float mineralRough;   // 0..1 roughness factor
    u32   flags;          // PROPS_VARIANT_FLAG_* bits (fragment material branch)
    // Impostor atlas (plans/proctree-impostors.md Phase 2): sampled only by the
    // card draw path (lodRole == PROPS_LOD_ROLE_IMPOSTOR); the mesh path
    // ignores them.  0xFFFFFFFF means "no atlas".
    u32   impostorAlbedo;
    u32   impostorNormal;
    u32   impostorDepth;
    u32   impostorGrid;   // views per axis
    u32   impostorTile;   // tile size in pixels
    u32   impostorFlags;  // bit0 = bilinear frame blend
    u32   impostorParallaxSteps; // 0 = off
    u32   cascadeIndex;   // shadow card pass only
    u32   impostorCutoffMilli; // coverage cutout threshold, /1000
    u32   impostorDitherMilli; // dither width around the cutoff, /1000
    float cullDistance;        // opacity reaches zero at this XZ distance
    u32   detailNormalTex;     // tangent-space normal (rgb) + roughness (a), 0xFFFFFFFF = none
} PropPushConstants;
static_assert(sizeof(PropPushConstants) == 108, "PropPushConstants must be 108 bytes");

// PropVariantRange.lodRole values; keep in sync with PROPS_LOD_ROLE_* in
// globalset.shader.
#define PROPS_LOD_ROLE_NEAR             0.0f
#define PROPS_LOD_ROLE_FAR              1.0f
#define PROPS_LOD_ROLE_ALWAYS           2.0f
#define PROPS_LOD_ROLE_FAR2             3.0f
#define PROPS_LOD_ROLE_FAR_ONLY         4.0f
#define PROPS_LOD_ROLE_IMPOSTOR         5.0f
#define PROPS_LOD_ROLE_MESH_TO_IMPOSTOR 6.0f
#define PROPS_LOD_ROLE_FAR2_FALLBACK    7.0f

static PropPushConstants propsPushFromVariant(const PropVariantRange* v, float lodRole) {
    PropPushConstants pc = {};
    pc.boundsMin[0]       = v->boundsMin[0];
    pc.boundsMin[1]       = v->boundsMin[1];
    pc.boundsMin[2]       = v->boundsMin[2];
    pc.boundsMin[3]       = 0.0f;
    pc.boundsMax[0]       = v->boundsMax[0];
    pc.boundsMax[1]       = v->boundsMax[1];
    pc.boundsMax[2]       = v->boundsMax[2];
    pc.boundsMax[3]       = 0.0f;
    pc.swayFactor         = v->swayFactor;
    pc.lodRole            = lodRole;
    pc.playerPush         = v->playerPush;
    pc.mineralClarity     = v->mineralClarity;
    pc.mineralMetal       = v->mineralMetal;
    pc.mineralRough       = v->mineralRough;
    pc.flags              = v->flags;
    pc.impostorAlbedo     = 0xFFFFFFFFu;
    pc.impostorNormal     = 0xFFFFFFFFu;
    pc.impostorDepth      = 0xFFFFFFFFu;
    pc.impostorGrid       = 0;
    pc.impostorTile       = 0;
    pc.impostorFlags      = 0;
    pc.impostorParallaxSteps = 0;
    pc.cascadeIndex       = 0;
    pc.impostorCutoffMilli = 500;
    pc.impostorDitherMilli = 0;
    pc.cullDistance        = v->cullDistance;
    pc.detailNormalTex     = v->detailNormalTex;
    return pc;
}

static PropPushConstants propsPushFromVariant(const PropVariantRange* v) {
    return propsPushFromVariant(v, (float)v->lodRole);
}

// Impostor card push constants: the atlas bounds (the variant AABB the tile was
// baked from) frame the card, so tile UVs map 1:1 onto the quad.
static PropPushConstants propsCardPushFromVariant(const PropVariantRange* v,
                                                  const ImpostorAtlasInfo& atlas) {
    PropPushConstants pc = propsPushFromVariant(v, PROPS_LOD_ROLE_IMPOSTOR);
    for (u32 c = 0; c < 3; c++) {
        pc.boundsMin[c] = atlas.boundsMin[c];
        pc.boundsMax[c] = atlas.boundsMax[c];
    }
    pc.impostorAlbedo = atlas.albedoTextureId;
    pc.impostorNormal = atlas.normalTextureId;
    pc.impostorDepth  = atlas.depthRoughTextureId;
    pc.impostorGrid   = atlas.grid;
    pc.impostorTile   = atlas.tile;
    pc.impostorFlags  = atlas.blend ? 1u : 0u;
    pc.impostorParallaxSteps = atlas.parallaxSteps;
    pc.impostorCutoffMilli = atlas.cutoffMilli;
    pc.impostorDitherMilli = atlas.ditherMilli;
    return pc;
}

// Same data as PropPushConstants plus the active cascade index, for the CSM
// shadow pipe.  Must match the GLSL `PropShadowPush` block (std430).
typedef struct PropShadowPushConstants {
    float boundsMin[4]; // xyz = local AABB min (metres), w unused
    float boundsMax[4]; // xyz = local AABB max (metres), w unused
    float swayFactor;   // 0..1, how much this species sways in wind
    float lodRole;      // 0 near, 1 far, 2 always, 3 far2, 4 far-only
    u32   cascadeIndex; // selects sceneBuffer.shadow.shadowViewProjection[i]
    float playerPush;   // 0..1, reaction to the player brushing past (0 = trees)
    float cullDistance; // opacity reaches zero at this XZ distance
} PropShadowPushConstants;
static_assert(sizeof(PropShadowPushConstants) == 52, "PropShadowPushConstants must be 52 bytes");

// ── State ─────────────────────────────────────────────────────────────────

static VulkanPipe pipe;
static VulkanPipe prepassPipe;
static VulkanPipe shadowPipe;
static VulkanPipe impostorPipe;
static VulkanPipe impostorShadowPipe;
static VulkanPipe impostorPrepassPipe;
static bool pipeRecreated = false;

// Merged species-mesh buffer (all species + variants concatenated; per-variant
// sub-ranges selected by PropVariantRange.indexOffset/indexCount).
static VulkanBuffer meshVbo;
static VulkanBuffer meshIbo;
static u32 meshVertCount = 0;
static u32 meshIdxCount  = 0;
static u32 meshVertCapacity = 0;
static u32 meshIdxCapacity  = 0;

// Non-blocking arena appends submitted on the graphics queue: polled on the
// render thread and reaped once their fence signals.
static std::vector<VulkanCommand*> pendingMeshUploads = {};

// Mesh arena buffers replaced by a grow: retired for FRAMES_IN_FLIGHT frames
// before destruction, because earlier frames may still be drawing from them.
struct RetiredMeshBuffer {
    VulkanBuffer buf;
    u32 retireFrame;
};
static std::vector<RetiredMeshBuffer> retiredMeshes = {};
static u32 meshRetireFrame = 0;

static void finishPendingMeshUploads(void) {
    for (size_t i = 0; i < pendingMeshUploads.size();) {
        VulkanCommand* cmd = pendingMeshUploads[i];
        if (vkGetFenceStatus(vulkan.device, cmd->fence) == VK_SUCCESS) {
            vulkanTransientFinish(cmd);
            pendingMeshUploads.erase(pendingMeshUploads.begin() + i);
        } else {
            i++;
        }
    }
}

static void retireMeshFlush(void) {
    for (size_t i = 0; i < retiredMeshes.size();) {
        if (meshRetireFrame - retiredMeshes[i].retireFrame >= FRAMES_IN_FLIGHT) {
            VulkanBuffer b = retiredMeshes[i].buf;
            retiredMeshes.erase(retiredMeshes.begin() + i);
            vulkanDestroyBuffer(&b, VK_NULL_HANDLE);
        } else {
            i++;
        }
    }
}

// Per-(species, variant) metadata table (owned copy).
static std::vector<PropVariantRange> variants;

// ── Impostor card tiers (plans/proctree-impostors.md Phase 2) ───────────────
// Tree rows whose per-tile instances feed a baked impostor atlas:
//   27 CONIFER_FAR2   -> atlas baked from 1 CONIFER (near LOD)
//   39 CONIFER_SNOW_FAR2 -> atlas baked from 37 CONIFER_SNOW
//   28 DECIDUOUS_FAR2 -> atlas baked from 3 DECIDUOUS
//    5 ACACIA, 6 PALM, 8 DEAD_TREE -> atlas baked from themselves
// (keep in sync with impostorAtlasSpecies() in game/azgaar/AzgaarProps.cpp).
static u32 impostorAtlasSpecies(u32 species) {
    switch (species) {
        case 27: return 1;  // CONIFER_FAR2   -> CONIFER
        case 39: return 37; // CONIFER_SNOW_FAR2 -> CONIFER_SNOW
        case 28: return 3;  // DECIDUOUS_FAR2 -> DECIDUOUS
        case 5:
        case 6:
        case 8:
            return species;
        default:
            return 0xFFFFFFFFu;
    }
}

// Per-row atlas resolution, refreshed once per frame in preUpdate() (parallel
// to `variants`).
static std::vector<ImpostorAtlasInfo> rowAtlas = {};
static std::vector<u8> rowHasAtlas = {};

static void refreshRowAtlases(void) {
    rowAtlas.assign(variants.size(), ImpostorAtlasInfo{});
    rowHasAtlas.assign(variants.size(), 0);
    for (u32 i = 0; i < variants.size(); i++) {
        const u32 src = impostorAtlasSpecies(variants[i].species);
        if (src == 0xFFFFFFFFu) continue;
        ImpostorAtlasInfo info = {};
        if (vulkanAzgaarImpostorGetAtlas(src, variants[i].variant, &info)) {
            rowAtlas[i]    = info;
            rowHasAtlas[i] = 1;
        }
    }
}

// Direct (species, variant) -> variants[] row lookup, rebuilt whenever the
// table is replaced.  The render loop resolves one row per range; the linear
// scan this replaces cost ~86 comparisons per range per pass on a props scene
// with ~1000 ranges.  40 species * 32 variants covers the game's tables
// (AZGAAR_PROP_COUNT = 40, kTreeVariants = 32).
static const u32 kPropLookupSpecies = 40;
static const u32 kPropLookupVariants = 32;
static std::vector<i32> variantLookup;
static void rebuildVariantLookup(void) {
    variantLookup.assign(kPropLookupSpecies * kPropLookupVariants, -1);
    for (u32 i = 0; i < variants.size(); i++) {
        const PropVariantRange& v = variants[i];
        if (v.species < kPropLookupSpecies && v.variant < kPropLookupVariants) {
            variantLookup[v.species * kPropLookupVariants + v.variant] = (i32)i;
        }
    }
}

// Card-tier row that covers a near mesh row's variant: the far2 twin of the
// two-LOD trees (conifer 1 -> 27, snow conifer 37 -> 39, deciduous 3 -> 28).
// -1 for rows no card
// covers (shrubs, single-tier trees).
static i32 cardRowForNearRow(const PropVariantRange* v) {
    u32 cardSp = 0u;
    if (v->species == 1u) cardSp = 27u;
    else if (v->species == 37u) cardSp = 39u;
    else if (v->species == 3u) cardSp = 28u;
    else return -1;
    if (cardSp >= kPropLookupSpecies || v->variant >= kPropLookupVariants ||
        variantLookup.size() != kPropLookupSpecies * kPropLookupVariants) {
        return -1;
    }
    return variantLookup[cardSp * kPropLookupVariants + v->variant];
}

// Mesh-tier lodRole for a variant row, adjusted for the impostor switch:
//  - far2 rows (role 3, [t3,t2)) hand their far ring over to the card tier;
//    without a ready atlas they keep the old far2 interval [0,t2) (role 7) so
//    a variant never vanishes past the switch.
//  - single-tier rows (role 2, always visible) that get a card die at the
//    impostor switch instead (role 6, [t3,1)).
//  - near-only mode (card switch inside the far2 tier, see
//    ENGINE_AZGAAR_IMPOSTOR_NEAR_ONLY_M): the far and far2 mesh rows never draw
//    (the far2 instances still feed the cards), a near tree row dies at the
//    card switch once its card atlas is loaded, and stays an always-visible
//    mesh (fallback) until then.
static float meshLodRoleForRow(const PropVariantRange* v, bool hasAtlas, bool nearOnly) {
    if (nearOnly) {
        if (v->lodRole == 0u) {
            const i32 crow = cardRowForNearRow(v);
            if (crow < 0) return (float)v->lodRole;  // shrubs keep their tiers
            const bool covered = static_cast<u32>(crow) < rowHasAtlas.size() &&
                                 rowHasAtlas[static_cast<u32>(crow)] != 0;
            return covered ? PROPS_LOD_ROLE_MESH_TO_IMPOSTOR : PROPS_LOD_ROLE_ALWAYS;
        }
        if (v->lodRole == 1u || v->lodRole == 3u) {
            // The card switch sits below the far2 switch, so [t3,t2) is empty
            // everywhere: the mesh collapses in the vertex shader.
            return PROPS_LOD_ROLE_FAR2;
        }
        return (float)v->lodRole;
    }
    if (v->lodRole == 3u) return hasAtlas ? PROPS_LOD_ROLE_FAR2 : PROPS_LOD_ROLE_FAR2_FALLBACK;
    if (v->lodRole == 2u && hasAtlas) return PROPS_LOD_ROLE_MESH_TO_IMPOSTOR;
    return (float)v->lodRole;
}

// Per-tile GPU instance buffers (one entry per resident props tile).
typedef struct PropGpuTile {
    i32   tileX, tileZ;
    u64   readyStamp;
    bool  inUse;
    VulkanBuffer ibo;
    u32     instanceCount;
    std::vector<PropTileRange> ranges = {};
    u32     rangeCount;
} PropGpuTile;
static std::vector<PropGpuTile>   gpuTiles   = {};

// World-space Y range of the per-tile frustum-cull AABBs (the pass only knows
// the tile XZ footprint; the terrain height span is scene-specific).  A box
// whose top sits below the actual ground is wrongly culled whenever the bottom
// frustum plane passes between the two, so the owning scene must set a range
// that covers its terrain (vulkanAzgaarPropsSetTileYBounds).
static float tileAabbYMin = -20.0f;
static float tileAabbYMax = 40.0f;

// Pending tile uploads.  The instance buffer is BUILT (VMA alloc + staging
// copy) on the enqueueing thread (props pool worker, or the main thread at
// world load); the copy is submitted non-blocking (vulkanTransientEndAsync)
// so workers never stall behind the graphics queue.  The render thread polls
// the entry's fence in preUpdate and adopts the buffer only once the GPU
// copy has completed; unfinished entries are re-queued for the next frame.
struct PendingTileUpload {
    i32   tileX = 0, tileZ = 0;
    u64   readyStamp = 0;
    bool  clear = false; // clear == drop this tile's buffer
    VulkanBuffer ibo = {};      // pre-built (zero when clear / count 0)
    VulkanCommand* cmd = nullptr;    // owns the in-flight transient copy (NULL once adopted)
    u32     instanceCount = 0;
    std::vector<PropTileRange> ranges = {};
    u32     rangeCount = 0;
};
static std::vector<PendingTileUpload> pendingTiles = {};
static bool                     clearAllFlag = false; // drained on render thread
static utils::Thread uploadLock = {.mutex = PTHREAD_MUTEX_INITIALIZER};

// IBOs displaced by a newer upload (or a tile clear): the GPU may still be
// drawing them for up to FRAMES_IN_FLIGHT frames (the render loop does not
// fence per frame), so destruction is deferred by that many preUpdates.
static std::vector<VulkanBuffer> retiredIbos = {};

static void retireIbo(VulkanBuffer* ibo) {
    if (ibo->buf) {
        retiredIbos.push_back(*ibo);
        *ibo = VulkanBuffer{};
    }
}

static void retireFlush(void) {
    while (static_cast<i32>(retiredIbos.size()) > FRAMES_IN_FLIGHT) {
        VulkanBuffer b  = retiredIbos[0];
        retiredIbos.erase(retiredIbos.begin() + 0u);
        vulkanDestroyBuffer(&b, VK_NULL_HANDLE);
    }
}

// Whole-map global instance buffer (settlement buildings, workstream D).
typedef struct PropGpuGlobal {
    bool  inUse;
    VulkanBuffer ibo;
    u32  instanceCount;
    std::vector<PropTileRange> ranges = {};
    u32  rangeCount;
    float aabbMin[3];
    float aabbMax[3];
} PropGpuGlobal;
static PropGpuGlobal gpuGlobal = {};

// Pending global uploads (pre-built instance buffer, see PendingTileUpload).
struct PendingGlobalUpload {
    bool  clear = false;
    VulkanBuffer ibo = {};         // pre-built (zero when clear / count 0)
    VulkanCommand* cmd = nullptr;  // asynchronous copy owned by this entry
    u32     instanceCount = 0;
    std::vector<PropTileRange> ranges = {};
    u32     rangeCount = 0;
    float   aabbMin[3] = {};
    float   aabbMax[3] = {};
};
static std::vector<PendingGlobalUpload> pendingGlobals = {};

// Second whole-map slot (landmark props, workstream E): same layout as the
// settlements' global slot.
static PropGpuGlobal gpuLandmarks = {};
static std::vector<PendingGlobalUpload> pendingLandmarks = {};

// Third whole-map slot for bounded, moving gameplay agents (Phase 5).
static PropGpuGlobal gpuAgents = {};
static std::vector<PendingGlobalUpload> pendingAgents = {};

struct RetiredGlobalUpload {
    VulkanCommand* cmd;
    VulkanBuffer ibo;
};
static std::vector<RetiredGlobalUpload> retiredGlobalUploads = {};

static void finishReadyGlobalUploads(void) {
    for (size_t i = 0; i < retiredGlobalUploads.size();) {
        RetiredGlobalUpload& retired = retiredGlobalUploads[i];
        if (vkGetFenceStatus(vulkan.device, retired.cmd->fence) != VK_SUCCESS) {
            ++i;
            continue;
        }
        vulkanTransientFinish(retired.cmd);
        if (retired.ibo.buf) vulkanDestroyBuffer(&retired.ibo, VK_NULL_HANDLE);
        retiredGlobalUploads.erase(retiredGlobalUploads.begin() + i);
    }
}

static bool enabled = true; // master switch (vulkanAzgaarPropsSetEnabled)

// Optional per-pass draw statistics (ENGINE_PROPS_STATS=1): one averaged line
// every 600 frames per pass, to see how many ranges / draws the props cost.
struct PropsDrawStats {
    u64 ranges = 0, drawn = 0, instances = 0, triangles = 0, tiles = 0, tileTotal = 0;
    u64 cardInstances = 0, cardTriangles = 0; // impostor card draws (colour pass)
    u64 spTri[kPropLookupSpecies] = {};
    u64 spInst[kPropLookupSpecies] = {};
};
static PropsDrawStats drawStats[3]; // 0 colour, 1 shadow, 2 prepass
static u64 statSpTri[3][kPropLookupSpecies] = {};
static u64 statSpInst[3][kPropLookupSpecies] = {};

static void propsStatsLogSlot(u32 slot, const char* label, const PropsDrawStats& frame) {
    static bool init = false, on = false;
    static u32 frames[3] = {};
    if (!init) {
        init = true;
        const char* env = getenv("ENGINE_PROPS_STATS");
        on = env && *env && atoi(env);
    }
    if (!on) return;
    drawStats[slot].ranges += frame.ranges;
    drawStats[slot].drawn += frame.drawn;
    drawStats[slot].instances += frame.instances;
    drawStats[slot].triangles += frame.triangles;
    drawStats[slot].tiles += frame.tiles;
    drawStats[slot].tileTotal += frame.tileTotal;
    drawStats[slot].cardInstances += frame.cardInstances;
    drawStats[slot].cardTriangles += frame.cardTriangles;
    for (u32 s = 0; s < kPropLookupSpecies; s++) {
        statSpTri[slot][s] += frame.spTri[s];
        statSpInst[slot][s] += frame.spInst[s];
    }
    frames[slot]++;
    if (frames[slot] == 600) {
        const PropsDrawStats& s = drawStats[slot];
        utils::info("props-stats %-8s gpuTiles=%llu drawnTiles=%llu ranges=%llu drawn=%llu instances=%llu tris=%llu cards=%llu",
                    label,
                    (unsigned long long)(s.tileTotal / 600u),
                    (unsigned long long)(s.tiles / 600u),
                    (unsigned long long)(s.ranges / 600u),
                    (unsigned long long)(s.drawn / 600u),
                    (unsigned long long)(s.instances / 600u),
                    (unsigned long long)(s.triangles / 600u),
                    (unsigned long long)(s.cardInstances / 600u));
        if (slot == 0) {
            for (u32 sp = 0; sp < kPropLookupSpecies; sp++) {
                if (statSpTri[slot][sp] == 0) continue;
                utils::info("props-stats   species %2u: instances=%llu tris=%llu",
                            sp,
                            (unsigned long long)(statSpInst[slot][sp] / 600u),
                            (unsigned long long)(statSpTri[slot][sp] / 600u));
            }
        }
        drawStats[slot] = PropsDrawStats{};
        for (u32 sp = 0; sp < kPropLookupSpecies; sp++) {
            statSpTri[slot][sp] = 0;
            statSpInst[slot][sp] = 0;
        }
        frames[slot] = 0;
    }
}

// ── Pipeline management ───────────────────────────────────────────────────

// Mesh vertices (PropsVertex layout, 48 B) carry position (loc 0), normal
// (loc 1), uv (loc 8, for the flower alpha test) and a per-vertex texture-array
// index (loc 9, selects textures[id] in the global set 0).  Instances
// (PropInstance, 60 B) are binding 1 at instance rate: pos (loc 2), yaw (loc 3),
// scale (loc 4), color (loc 5), phase (loc 6), species (loc 7), pitch (loc 11),
// roll (loc 15), twist (loc 14), widthScale (loc 16).
// The `variant` field (offset 40) is a CPU-side grouping key only — the pass binds
// the matching variant's index sub-range, so no GPU vertex attribute is added for it.
static VkVertexInputBindingDescription vertexBindings[] = {
    {.binding = 0, .stride = sizeof(PropsVertex), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX},
    {.binding = 1, .stride = sizeof(PropInstance), .inputRate = VK_VERTEX_INPUT_RATE_INSTANCE},
};
static VkVertexInputAttributeDescription vertexAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
    {.location = 8, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = 24},
    {.location = 9, .binding = 0, .format = VK_FORMAT_R32_UINT, .offset = 32},
    {.location = 10, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 36},
    {.location = 2, .binding = 1, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 3, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 12},
    {.location = 4, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 16},
    {.location = 5, .binding = 1, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 20},
    {.location = 6, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 32},
    {.location = 7, .binding = 1, .format = VK_FORMAT_R32_UINT, .offset = 36},
    {.location = 11, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 44},
    {.location = 14, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 52},
    {.location = 15, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 48},
    {.location = 16, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 56},
};

// Per-pipeline subsets of the full attribute list, matching each vertex
// shader's actual interface.  Extra attributes are legal but the driver's
// performance layer warns about every attribute not consumed by the shader,
// so each pipe only declares what its .vert actually reads.
static VkVertexInputAttributeDescription depthPrepassAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
    {.location = 8, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT,       .offset = 24},
    {.location = 9, .binding = 0, .format = VK_FORMAT_R32_UINT,             .offset = 32},
    {.location = 2, .binding = 1, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 3, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 12},
    {.location = 4, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 16},
    {.location = 6, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 32},
    {.location = 7, .binding = 1, .format = VK_FORMAT_R32_UINT, .offset = 36},
    {.location = 11, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 44},
    {.location = 14, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 52},
    {.location = 15, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 48},
    {.location = 16, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 56},
};
static VkVertexInputAttributeDescription shadowAttrs[] = { // only what azgaar_props_shadow.vert reads
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 8, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = 24},
    {.location = 9, .binding = 0, .format = VK_FORMAT_R32_UINT, .offset = 32},
    {.location = 2, .binding = 1, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 3, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 12},
    {.location = 4, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 16},
    {.location = 6, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 32},
    {.location = 11, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 44},
    {.location = 14, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 52},
    {.location = 15, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 48},
    {.location = 16, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 56},
};
// Impostor card vertex input: instance attributes only.  The quad corners come
// from gl_VertexIndex (non-indexed draw), so no mesh attribute is read; binding
// 0 stays declared so the pass' mesh vertex buffer bind stays valid.
static VkVertexInputAttributeDescription impostorAttrs[] = {
    {.location = 2, .binding = 1, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 3, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 12},
    {.location = 4, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 16},
    {.location = 5, .binding = 1, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 20},
    {.location = 6, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 32},
    {.location = 7, .binding = 1, .format = VK_FORMAT_R32_UINT, .offset = 36},
};

static VkVertexInputAttributeDescription impostorShadowAttrs[] = {
    {.location = 2, .binding = 1, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 3, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 12},
    {.location = 4, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 16},
    {.location = 6, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 32},
};
// Impostor card depth/velocity prepass: instance attributes only (corners from
// gl_VertexIndex), no mesh texture colour needed.
static VkVertexInputAttributeDescription impostorDepthAttrs[] = {
    {.location = 2, .binding = 1, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 3, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 12},
    {.location = 4, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 16},
    {.location = 6, .binding = 1, .format = VK_FORMAT_R32_SFLOAT, .offset = 32},
    {.location = 7, .binding = 1, .format = VK_FORMAT_R32_UINT, .offset = 36},
};

static void recreatePipelines(void) {
    if (pipe.pipe) vulkanDestroyPipe(&pipe);
    if (prepassPipe.pipe) vulkanDestroyPipe(&prepassPipe);
    if (shadowPipe.pipe) vulkanDestroyPipe(&shadowPipe);
    if (impostorPipe.pipe) vulkanDestroyPipe(&impostorPipe);
    if (impostorShadowPipe.pipe) vulkanDestroyPipe(&impostorShadowPipe);
    if (impostorPrepassPipe.pipe) vulkanDestroyPipe(&impostorPrepassPipe);

    // Opaque, depth-write on (like the terrain pass) so props occlude against
    // and are occluded by the heightmap terrain.  Scene colour + depth +
    // G-buffer (normals + material) attachments are bound so the props
    // overwrite the terrain's stale G-buffer data (fixes road decals bleeding
    // onto tree trunks via the decal pass' GROUND_ONLY normal check).
    pipe = vulkanCreatePipe(
        .name                 = "azgaar_props",
        .vs                   = "shaders/pass/azgaar_props/spv/azgaar_props.vert.spv",
        .fs                   = "shaders/pass/azgaar_props/spv/azgaar_props.frag.spv",
        .colorFormat1         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat3         = VK_FORMAT_R8G8B8A8_UNORM,
        .colorFormat4         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .noCull               = 1, // low-poly props: avoid back-face pops
        .blend                = 1, // distance opacity fade; alpha=1 preserves opaque props
        .blendPreserveAlpha   = 1,
        // Opaque props already wrote depth in the prepass.  Partial props are
        // intentionally absent from the prepass (see azgaar_props_depth.frag)
        // and must not write depth here, or they would black out the terrain
        // behind them while blending.
        .depthTestOnly        = 1,
        .depthCompareOp       = VK_COMPARE_OP_GREATER_OR_EQUAL,
        .clearColor1          = {0, 0, 0, 0}, .clearColor1Enabled = 0,
        .clearColor2          = {0, 0, 0, 0}, .clearColor2Enabled = 0, // terrain pass clears; props load on top
        .clearColor3          = {0, 0, 0, 0}, .clearColor3Enabled = 0,
        .clearColor4          = {0, 0, 0, 0}, .clearColor4Enabled = 0, // terrain pass clears; props load on top
        .clearDepth           = {0, 0}, .clearDepthEnabled = 0,
        .vertexAttributes     = vertexAttrs,
        .vertexAttributeCount = 15,
        .vertexBindings       = vertexBindings,
        .vertexBindingCount   = 2);

    // Depth/velocity pre-pass pipe: writes motion vectors (velocity) and
    // view-space normal XY into the same attachments the depth pass owns,
    // so FSR gets valid per-pixel motion vectors for animated props.
    //
    // It must ALSO write depth (not depth-test-only): contact shadow and
    // HiZ all run BEFORE this pass' colour draws and consume the main
    // depth buffer.  Without prop depth in that buffer they reconstruct a
    // surface that ignores the props (a building's pixels read as the grass
    // behind it, while viewNormal carries the building's normal) and emit
    // phantom occlusion blobs shaped like the props themselves; the
    // geometry shaders then multiply those blobs into their shading and the
    // props look see-through (e.g. a character silhouette shows up on a
    // building wall behind the character).  Safe to write here: the
    // pre-pass rasterizes with the exact same jittered projection, wind
    // sway and dithered LOD fade as the colour pass, so the colour pass' depth
    // test (GREATER_OR_EQUAL) passes on equal values.
    prepassPipe = vulkanCreatePipe(
        .name                 = "azgaar_props_depth_prepass",
        .vs                   = "shaders/pass/azgaar_props/spv/azgaar_props_depth.vert.spv",
        .fs                   = "shaders/pass/azgaar_props/spv/azgaar_props_depth.frag.spv",
        .colorFormat1         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SNORM,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .noCull               = 1,
        .vertexAttributes     = depthPrepassAttrs,
        .vertexAttributeCount = 13,
        .vertexBindings       = vertexBindings,
        .vertexBindingCount   = 2);

    // Sun-shadow (CSM) pipe: draws the props into the shadow pass' D32 cascade
    // maps so vegetation / buildings / landmarks cast shadows.  Mirrors the
    // shadow CSM pipes' depth setup (reverse-Z 1.0 clear, LESS_OR_EQUAL,
    // clamp, slope bias, double-sided) so prop casters behave like scene
    // casters.  It is drawn INSIDE the shadow pass' own render pass (see
    // vulkanAzgaarPropsDrawShadow) and never begins a render itself.
    shadowPipe = vulkanCreatePipe(
        .name                    = "azgaar_props_shadow",
        .vs                      = "shaders/pass/azgaar_props/spv/azgaar_props_shadow.vert.spv",
        .fs                      = "shaders/pass/azgaar_props/spv/azgaar_props_shadow.frag.spv",
        .depthFormat             = VK_FORMAT_D32_SFLOAT,
        .clearDepth              = {1.0f, 0},
        .clearDepthEnabled       = 1,
        .depthClamp              = 1,
        .noCull                  = 1, // low-poly props: avoid back-face pops
        .depthCompareOp          = VK_COMPARE_OP_LESS_OR_EQUAL,
        .depthBiasEnable         = 1,
        .depthBiasConstantFactor = 0.0f,
        .depthBiasSlopeFactor    = 0.8f,
        .depthBiasClamp          = 0.0f,
        .vertexAttributes        = shadowAttrs,
        .vertexAttributeCount    = 11,
        .vertexBindings          = vertexBindings,
        .vertexBindingCount      = 2);

    // Impostor card pipe (plans/proctree-impostors.md Phase 2): one instanced
    // quad per impostor range, drawn over the same per-tile instance buffer as
    // the far2 mesh tier.  Shares azgaar_props.frag, whose lodRole ==
    // PROPS_LOD_ROLE_IMPOSTOR branch samples the baked atlases and relights
    // them with the shared props lighting, so only the vertex shader and the
    // vertex input differ (instance attributes only, corners from
    // gl_VertexIndex).  Same colour/depth state as the mesh pipe.
    impostorPipe = vulkanCreatePipe(
        .name                 = "azgaar_props_impostor",
        .vs                   = "shaders/pass/azgaar_props/spv/azgaar_props_impostor.vert.spv",
        .fs                   = "shaders/pass/azgaar_props/spv/azgaar_props.frag.spv",
        .colorFormat1         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat3         = VK_FORMAT_R8G8B8A8_UNORM,
        .colorFormat4         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .noCull               = 1, // billboard card: keep it double-sided
        .blend                = 1, // distance opacity fade; cutout remains an alpha discard
        .blendPreserveAlpha   = 1,
        // Same depth contract as the mesh pipe: partial cards blend over the
        // terrain and never write depth.
        .depthTestOnly        = 1,
        .depthCompareOp       = VK_COMPARE_OP_GREATER_OR_EQUAL,
        .clearColor1          = {0, 0, 0, 0}, .clearColor1Enabled = 0,
        .clearColor2          = {0, 0, 0, 0}, .clearColor2Enabled = 0,
        .clearColor3          = {0, 0, 0, 0}, .clearColor3Enabled = 0,
        .clearColor4          = {0, 0, 0, 0}, .clearColor4Enabled = 0,
        .clearDepth           = {0, 0}, .clearDepthEnabled = 0,
        .vertexAttributes     = impostorAttrs,
        .vertexAttributeCount = 6,
        .vertexBindings       = vertexBindings,
        .vertexBindingCount   = 2);

    // Impostor card shadow pipe (plans/proctree-impostors.md Phase 3): casts
    // the card tier into the CSM cascades over the same instance buffer the
    // colour card uses.  Mirrors the shadow pipe's reverse-Z setup; the
    // fragment alpha-tests the baked atlas coverage and the dithered LOD
    // interval, so the card shadow dissolves where the far2 mesh shadow takes
    // over.  Instance attributes only (corners from gl_VertexIndex).
    impostorShadowPipe = vulkanCreatePipe(
        .name                    = "azgaar_props_impostor_shadow",
        .vs                      = "shaders/pass/azgaar_props/spv/azgaar_props_impostor_shadow.vert.spv",
        .fs                      = "shaders/pass/azgaar_props/spv/azgaar_props_impostor_shadow.frag.spv",
        .depthFormat             = VK_FORMAT_D32_SFLOAT,
        .clearDepth              = {1.0f, 0},
        .clearDepthEnabled       = 1,
        .depthClamp              = 1,
        .noCull                  = 1,
        .depthCompareOp          = VK_COMPARE_OP_LESS_OR_EQUAL,
        .depthBiasEnable         = 1,
        .depthBiasConstantFactor = 0.0f,
        .depthBiasSlopeFactor    = 0.8f,
        .depthBiasClamp          = 0.0f,
        .vertexAttributes        = impostorShadowAttrs,
        .vertexAttributeCount    = 4,
        .vertexBindings          = vertexBindings,
        .vertexBindingCount      = 2);

    // Impostor card depth/velocity pre-pass pipe: writes the card's own motion
    // vector into the shared velocity attachment (TAA / FSR / DittoSR).  The
    // view-normal attachment write is masked off (colorWriteMask2 = 0) and the
    // depth test does not write depth, so contact shadow / HiZ / AO keep seeing
    // the background surface behind the card, exactly as before.
    impostorPrepassPipe = vulkanCreatePipe(
        .name                 = "azgaar_props_impostor_depth_prepass",
        .vs                   = "shaders/pass/azgaar_props/spv/azgaar_props_impostor_depth.vert.spv",
        .fs                   = "shaders/pass/azgaar_props/spv/azgaar_props_impostor_depth.frag.spv",
        .colorFormat1         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SNORM,
        .colorWriteMask2      = 0,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .noCull               = 1,
        .depthTestOnly        = 1,
        .depthCompareOp       = VK_COMPARE_OP_GREATER_OR_EQUAL,
        .vertexAttributes     = impostorDepthAttrs,
        .vertexAttributeCount = 5,
        .vertexBindings       = vertexBindings,
        .vertexBindingCount   = 2);
    pipeRecreated = true;
}

static void swapchainCreated(void*) {
    recreatePipelines();
}

// ── Mesh + species table (game thread) ───────────────────────────────────

void vulkanAzgaarPropsSetMeshes(const void* verts, u32 vertCount, u32 vertCapacity,
                                const void* idx, u32 idxCount, u32 idxCapacity) {
    utils::threadLock(&uploadLock);
    finishPendingMeshUploads();
    if (meshVbo.buf) vulkanDestroyBuffer(&meshVbo, VK_NULL_HANDLE);
    if (meshIbo.buf) vulkanDestroyBuffer(&meshIbo, VK_NULL_HANDLE);
    meshVertCount    = vertCount;
    meshIdxCount     = idxCount;
    meshVertCapacity = vertCapacity > vertCount ? vertCapacity : vertCount;
    meshIdxCapacity  = idxCapacity > idxCount ? idxCapacity : idxCount;
    if (vertCount > 0 && idxCount > 0) {
        meshVbo = vulkanCreateGpuBuffer(
            utils::strtmp("azgaar_props_mesh_vbo"),
            static_cast<u64>(meshVertCapacity) * sizeof(PropsVertex),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        meshIbo = vulkanCreateGpuBuffer(
            utils::strtmp("azgaar_props_mesh_ibos"),
            static_cast<u64>(meshIdxCapacity) * sizeof(u32),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        VulkanCommand* cmd = vulkanTransientBegin();
        vulkanCopy(.cmd = cmd, .source.data = (void*)verts, .target.buf = &meshVbo,
                   .size = static_cast<u32>(vertCount * sizeof(PropsVertex)));
        vulkanCopy(.cmd = cmd, .source.data = (void*)idx, .target.buf = &meshIbo,
                   .size = static_cast<u32>(idxCount * sizeof(u32)));
        vulkanTransientEnd(cmd, 1);
        // [TEMP DEBUG] read the device buffers back to verify the upload.
        if (getenv("ENGINE_PROPS_READBACK")) {
            VulkanBuffer rbIbo = vulkanCreateCpuBuffer(utils::strtmp("azgaar_props_rb_ibo"), idxCount * sizeof(u32),
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            VulkanBuffer rbVbo = vulkanCreateCpuBuffer(utils::strtmp("azgaar_props_rb_vbo"), vertCount * sizeof(PropsVertex),
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            VulkanCommand* rc = vulkanTransientBegin();
            vulkanCopy(.cmd = rc, .source.buf = &meshIbo, .target.buf = &rbIbo, .size = static_cast<u32>(idxCount * sizeof(u32)));
            vulkanCopy(.cmd = rc, .source.buf = &meshVbo, .target.buf = &rbVbo, .size = static_cast<u32>(vertCount * sizeof(PropsVertex)));
            vulkanTransientEnd(rc, 1);  // waits: data now in host memory
            FILE* fi = fopen("/tmp/gpu_readback_ibo.bin", "wb");
            if (fi) {
                fwrite(rbIbo.vmaInfo.pMappedData, 1, idxCount * sizeof(u32), fi);
                fclose(fi);
            }
            FILE* fv = fopen("/tmp/gpu_readback_vbo.bin", "wb");
            if (fv) {
                fwrite(rbVbo.vmaInfo.pMappedData, 1, vertCount * sizeof(PropsVertex), fv);
                fclose(fv);
            }
            utils::info("azgaarProps: READBACK wrote /tmp/gpu_readback_{ibo,vbo}.bin (%u idx, %u verts)", idxCount, vertCount);
            vulkanDestroyBuffer(&rbIbo, NULL);
            vulkanDestroyBuffer(&rbVbo, NULL);
        }
    } else {
        meshVbo          = VulkanBuffer{};
        meshIbo          = VulkanBuffer{};
        meshVertCapacity = 0;
        meshIdxCapacity  = 0;
    }
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarPropsAppendMeshes(const void* verts, u32 vertOffset, u32 vertCount,
                                   const void* idx, u32 idxOffset, u32 idxCount) {
    if (vertCount == 0 && idxCount == 0) return;
    utils::threadLock(&uploadLock);
    if (vertOffset != meshVertCount || idxOffset != meshIdxCount || !meshVbo.buf ||
        !meshIbo.buf) {
        utils::warn("azgaarProps: mesh append (%u,%u) does not match arena (%u,%u)",
                    vertOffset,
                    idxOffset,
                    meshVertCount,
                    meshIdxCount);
        utils::threadUnlock(&uploadLock);
        return;
    }
    const u32 needVerts = vertOffset + vertCount;
    const u32 needIdx   = idxOffset + idxCount;
    VulkanCommand* cmd  = vulkanTransientBegin();
    if (needVerts > meshVertCapacity || needIdx > meshIdxCapacity) {
        u32 newVertCap = meshVertCapacity ? meshVertCapacity : 64u;
        while (newVertCap < needVerts) newVertCap *= 2u;
        u32 newIdxCap = meshIdxCapacity ? meshIdxCapacity : 64u;
        while (newIdxCap < needIdx) newIdxCap *= 2u;
        VulkanBuffer newVbo = vulkanCreateGpuBuffer(
            utils::strtmp("azgaar_props_mesh_vbo"),
            static_cast<u64>(newVertCap) * sizeof(PropsVertex),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        VulkanBuffer newIbo = vulkanCreateGpuBuffer(
            utils::strtmp("azgaar_props_mesh_ibos"),
            static_cast<u64>(newIdxCap) * sizeof(u32),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        if (meshVertCount > 0) {
            vulkanCopy(.cmd = cmd, .source.buf = &meshVbo, .target.buf = &newVbo,
                       .size = static_cast<u32>(meshVertCount * sizeof(PropsVertex)));
        }
        if (meshIdxCount > 0) {
            vulkanCopy(.cmd = cmd, .source.buf = &meshIbo, .target.buf = &newIbo,
                       .size = static_cast<u32>(meshIdxCount * sizeof(u32)));
        }
        vulkanCopy(.cmd = cmd, .source.data = (void*)verts, .target.buf = &newVbo,
                   .target.bufferOffset = static_cast<u32>(vertOffset * sizeof(PropsVertex)),
                   .size = static_cast<u32>(vertCount * sizeof(PropsVertex)));
        vulkanCopy(.cmd = cmd, .source.data = (void*)idx, .target.buf = &newIbo,
                   .target.bufferOffset = static_cast<u32>(idxOffset * sizeof(u32)),
                   .size = static_cast<u32>(idxCount * sizeof(u32)));
        retiredMeshes.push_back({meshVbo, meshRetireFrame});
        retiredMeshes.push_back({meshIbo, meshRetireFrame});
        meshVbo          = newVbo;
        meshIbo          = newIbo;
        meshVertCapacity = newVertCap;
        meshIdxCapacity  = newIdxCap;
    } else {
        vulkanCopy(.cmd = cmd, .source.data = (void*)verts, .target.buf = &meshVbo,
                   .target.bufferOffset = static_cast<u32>(vertOffset * sizeof(PropsVertex)),
                   .size = static_cast<u32>(vertCount * sizeof(PropsVertex)));
        vulkanCopy(.cmd = cmd, .source.data = (void*)idx, .target.buf = &meshIbo,
                   .target.bufferOffset = static_cast<u32>(idxOffset * sizeof(u32)),
                   .size = static_cast<u32>(idxCount * sizeof(u32)));
    }
    vulkanTransientEndAsync(cmd);
    pendingMeshUploads.push_back(cmd);
    meshVertCount = needVerts;
    meshIdxCount  = needIdx;
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarPropsSetVariants(const PropVariantRange* table, u32 count) {
    utils::threadLock(&uploadLock);
    variants.clear();
    if (table && count > 0) {
        variants.assign(table, table + count);
    }
    rebuildVariantLookup();
    utils::threadUnlock(&uploadLock);
}

// ── Per-tile instance buffers (built on the caller thread, adopted on the
// ── render thread) ────────────────────────────────────────────────────────
// The VMA alloc + staging copy run HERE on the calling thread (a props pool
// worker in steady state, the main thread at world load).  The copy is
// submitted NON-BLOCKING: the worker returns immediately and the render
// thread adopts the buffer in preUpdate once its fence signals, so neither
// workers nor the main thread ever stall behind the graphics queue.

void vulkanAzgaarPropsSetTile(i32 tileX, i32 tileZ, u64 readyStamp,
                              const PropInstance* instances, u32 instanceCount,
                              const PropTileRange* ranges, u32 rangeCount) {
    PendingTileUpload p = {};
    p.tileX       = tileX;
    p.tileZ       = tileZ;
    p.readyStamp  = readyStamp;
    p.clear       = false;
    p.instanceCount = instanceCount;
    p.rangeCount  = rangeCount;
    if (instances && instanceCount > 0) {
        static int hitchOn = -1;
        if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != NULL;
        double t0 = utils::nanos();
        u64 need = (u64)instanceCount * sizeof(PropInstance);
        p.ibo = vulkanCreateGpuBuffer("azgaar_props_inst",
                                      need,
                                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                          VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                          VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        VulkanCommand* cmd = vulkanTransientBegin();
        vulkanCopy(.cmd = cmd, .source.data = (void*)instances, .target.buf = &p.ibo,
                   .size = static_cast<u32>(need));
        vulkanTransientEndAsync(cmd);
        p.cmd = cmd;
        if (hitchOn) utils::info("HITCH: props tile(%d,%d) IBO build %u insts %.1f MB in %.1f ms (worker, async)",
                           tileX, tileZ, instanceCount, (double)need / 1048576.0, (utils::nanos() - t0) / 1e6);
    }
    if (ranges && rangeCount > 0) {
        p.ranges.assign(ranges, ranges + rangeCount);
    }
    utils::threadLock(&uploadLock);
    pendingTiles.push_back(p);
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarPropsClearTile(i32 tileX, i32 tileZ) {
    PendingTileUpload p = {.tileX = tileX, .tileZ = tileZ, .clear = true};
    utils::threadLock(&uploadLock);
    pendingTiles.push_back(p);
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarPropsClearAll(void) {
    // Flag drained by the render thread (avoids touching gpuTiles off-thread).
    utils::threadLock(&uploadLock);
    clearAllFlag = true;
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarPropsSetTileYBounds(float yMin, float yMax) {
    if (yMin >= yMax) return;
    utils::threadLock(&uploadLock);
    tileAabbYMin = yMin;
    tileAabbYMax = yMax;
    utils::threadUnlock(&uploadLock);
}

// ── Whole-map global instance buffers (workstream D + E) ──────────────────

// Shared enqueue for the two whole-map slots (settlements, landmarks): builds
// the instance buffer on the calling thread (see vulkanAzgaarPropsSetTile) and
// copies only the ranges to the heap under the upload lock.
static void enqueueGlobal(std::vector<PendingGlobalUpload>* queue,
                          const PropInstance* instances, u32 instanceCount,
                          const PropTileRange* ranges, u32 rangeCount,
                          const float aabbMin[3], const float aabbMax[3],
                          bool asynchronous = false) {
    static int hitchOn = -1;
    if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != NULL;
    const double uploadT0 = utils::nanos();
    PendingGlobalUpload p = {};
    p.instanceCount = instanceCount;
    p.rangeCount    = rangeCount;
    memcpy(p.aabbMin, aabbMin, sizeof(p.aabbMin));
    memcpy(p.aabbMax, aabbMax, sizeof(p.aabbMax));
    if (instances && instanceCount > 0) {
        u64 need = (u64)instanceCount * sizeof(PropInstance);
        p.ibo = vulkanCreateGpuBuffer("azgaar_props_inst",
                                      need,
                                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                          VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                          VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        VulkanCommand* cmd = vulkanTransientBegin();
        vulkanCopy(.cmd = cmd, .source.data = (void*)instances, .target.buf = &p.ibo,
                   .size = static_cast<u32>(need));
        if (asynchronous) {
            p.cmd = cmd;
            vulkanTransientEndAsync(cmd);
        } else {
            vulkanTransientEnd(cmd, 1);
        }

        // [TEMP DEBUG] read back the instance buffer.
        if (getenv("ENGINE_PROPS_READBACK") && !asynchronous) {
            const char* slot = queue == &pendingAgents ? "agents"
                                  : queue == &pendingLandmarks ? "landmark" : "settle";
            VulkanBuffer rb = vulkanCreateCpuBuffer(utils::strtmp("azgaar_props_rb_inst"), need,
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            VulkanCommand* rc = vulkanTransientBegin();
            vulkanCopy(.cmd = rc, .source.buf = &p.ibo, .target.buf = &rb, .size = static_cast<u32>(need));
            vulkanTransientEnd(rc, 1);
            char path[128];
            snprintf(path, sizeof(path), "/tmp/gpu_readback_%s_inst.bin", slot);
            FILE* f = fopen(path, "wb");
            if (f) {
                fwrite(rb.vmaInfo.pMappedData, 1, need, f);
                fclose(f);
            }
            utils::info("azgaarProps: READBACK wrote %s (%u instances)", path, instanceCount);
            vulkanDestroyBuffer(&rb, NULL);
        }
    }
    if (ranges && rangeCount > 0) {
        p.ranges.assign(ranges, ranges + rangeCount);
    }
    bool dropUpload = false;
    utils::threadLock(&uploadLock);
    if (queue == &pendingAgents && !queue->empty()) {
        // Keep only the newest unsent agent state. If a copy is already in
        // flight, skip this update; the next update will publish the latest
        // state after the fence is drained. This bounds the queue to one
        // in-flight copy plus at most one pending replacement.
        for (auto it = queue->begin(); it != queue->end();) {
            if (!it->cmd) {
                if (it->ibo.buf) vulkanDestroyBuffer(&it->ibo, VK_NULL_HANDLE);
                it = queue->erase(it);
            } else {
                ++it;
            }
        }
        dropUpload = !queue->empty();
    }
    if (!dropUpload) queue->push_back(p);
    utils::threadUnlock(&uploadLock);
    if (dropUpload) {
        if (p.cmd) {
            retiredGlobalUploads.push_back({p.cmd, p.ibo});
            p.cmd = nullptr;
            p.ibo = VulkanBuffer{};
        } else if (p.ibo.buf) {
            vulkanDestroyBuffer(&p.ibo, VK_NULL_HANDLE);
        }
        return;
    }
    if (hitchOn) {
        utils::info("HITCH: global upload %s %u insts %.3f ms",
                    queue == &pendingAgents ? "agents"
                    : queue == &pendingLandmarks ? "landmarks" : "global",
                    instanceCount, (utils::nanos() - uploadT0) / 1e6);
    }
}

void vulkanAzgaarPropsSetGlobal(const PropInstance* instances, u32 instanceCount,
                                const PropTileRange* ranges, u32 rangeCount,
                                const float aabbMin[3], const float aabbMax[3]) {
    enqueueGlobal(&pendingGlobals, instances, instanceCount, ranges, rangeCount, aabbMin, aabbMax);
}

void vulkanAzgaarPropsClearGlobal(void) {
    utils::threadLock(&uploadLock);
    pendingGlobals.push_back(PendingGlobalUpload{.clear = true});
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarPropsSetLandmarks(const PropInstance* instances, u32 instanceCount,
                                   const PropTileRange* ranges, u32 rangeCount,
                                   const float aabbMin[3], const float aabbMax[3]) {
    enqueueGlobal(&pendingLandmarks, instances, instanceCount, ranges, rangeCount, aabbMin, aabbMax);
}

void vulkanAzgaarPropsClearLandmarks(void) {
    utils::threadLock(&uploadLock);
    pendingLandmarks.push_back(PendingGlobalUpload{.clear = true});
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarPropsSetAgents(const PropInstance* instances, u32 instanceCount,
                                const PropTileRange* ranges, u32 rangeCount,
                                const float aabbMin[3], const float aabbMax[3]) {
    enqueueGlobal(&pendingAgents, instances, instanceCount, ranges, rangeCount,
                  aabbMin, aabbMax, true);
}

void vulkanAzgaarPropsClearAgents(void) {
    utils::threadLock(&uploadLock);
    pendingAgents.push_back(PendingGlobalUpload{.clear = true});
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarPropsSetEnabled(bool e) {
    enabled = e;
}

// ── Render-thread upload consumption ──────────────────────────────────────

static PropGpuTile* gpuTileFind(i32 tileX, i32 tileZ) {
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        if (gpuTiles[i].inUse && gpuTiles[i].tileX == tileX && gpuTiles[i].tileZ == tileZ) {
            return &gpuTiles[i];
        }
    }
    return NULL;
}

static void gpuTileDestroy(PropGpuTile* e) {
    retireIbo(&e->ibo);
    e->ranges.clear();
    *e = PropGpuTile{};
}

static void applyPendingTiles(void) {
    // Drain the pending queue (buffers already built on the game/pool threads)
    // and adopt them into the per-tile GPU table.  Runs on the render thread.
    utils::threadLock(&uploadLock);
    bool     doClearAll = clearAllFlag;
    clearAllFlag        = false;
    std::vector<PendingTileUpload> batch = {};
    while (!pendingTiles.empty()) {
        batch.push_back(pendingTiles[0]);
        pendingTiles.erase(pendingTiles.begin() + 0);
    }
    utils::threadUnlock(&uploadLock);

    if (doClearAll) {
        for (u32 i = 0; i < gpuTiles.size(); i++) {
            if (gpuTiles[i].inUse) gpuTileDestroy(&gpuTiles[i]);
        }
    }

    for (u32 i = 0; i < batch.size(); i++) {
        PendingTileUpload* p = &batch[i];
        if (p->cmd) {
            if (vkGetFenceStatus(vulkan.device, p->cmd->fence) != VK_SUCCESS) {
                // GPU copy still in flight: keep this entry AND every later
                // entry queued in original FIFO order.  Re-queueing only this
                // entry would let later uploads overtake it: the compacted
                // per-instance cull upload of a tile follows its full scatter
                // upload, and adopting the cull first lets the older full set
                // overwrite it once its fence signals (visible as a huge
                // instance/triangle spike after a tile re-scatter).
                utils::threadLock(&uploadLock);
                for (u32 j = i; j < batch.size(); j++) {
                    PendingTileUpload moved = std::move(batch[j]);
                    batch[j].cmd   = NULL;
                    batch[j].ibo   = VulkanBuffer{};
                    batch[j].ranges.clear();
                    pendingTiles.push_back(std::move(moved));
                }
                utils::threadUnlock(&uploadLock);
                break;
            }
            vulkanTransientFinish(p->cmd);
            p->cmd = NULL;
        }
        PropGpuTile*       e = gpuTileFind(p->tileX, p->tileZ);
        if (!e) {
            if (!p->clear && p->instanceCount > 0) {
                gpuTiles.push_back(PropGpuTile{});
                e = &gpuTiles[static_cast<i32>(gpuTiles.size()) - 1u];
                e->tileX = p->tileX;
                e->tileZ = p->tileZ;
            } else {
                continue; // clear of an absent tile: nothing to do
            }
        }

        if (p->clear) {
            gpuTileDestroy(e);
            u32 idx = static_cast<u32>(std::distance(gpuTiles.data(), e));
            gpuTiles[idx] = gpuTiles.back();
            gpuTiles.pop_back();
            p->ranges.clear();
            continue;
        }

        // Adopt the pre-built buffer; retire the previous one (the GPU may
        // still be drawing it — see retiredIbos).
        if (e->ibo.buf) retireIbo(&e->ibo);
        e->ranges.clear();
        e->rangeCount     = 0;
        e->instanceCount  = 0;
        e->readyStamp     = p->readyStamp;
        e->inUse          = true;

        if (p->instanceCount > 0) {
            e->ibo           = p->ibo;
            p->ibo           = VulkanBuffer{};
            e->instanceCount = p->instanceCount;
            e->ranges        = std::move(p->ranges); // takes ownership
            e->rangeCount    = p->rangeCount;
            p->ranges.clear();            // consumed (a later clear in this batch frees it via gpuTileDestroy)
        }
    }

    // Free batch entries whose payload was NOT handed to a tile (count-0
    // uploads, clears of absent tiles).
    for (u32 i = 0; i < batch.size(); i++) {
        if (batch[i].cmd) vulkanTransientFinish(batch[i].cmd); // defensive: normally NULL here
        if (batch[i].ibo.buf) vulkanDestroyBuffer(&batch[i].ibo, VK_NULL_HANDLE);
    }
}

static void gpuSetDestroy(PropGpuGlobal* g) {
    retireIbo(&g->ibo);
    g->ranges.clear();
    *g = PropGpuGlobal{};
}

// Drain a pending global-upload queue (game/pool thread -> render thread),
// adopting the slot's pre-built whole-map instance buffer.  Called in preUpdate.
static void drainGlobalQueue(std::vector<PendingGlobalUpload>* queue, PropGpuGlobal* target,
                             const char* bufferName) {
    (void)bufferName;
    utils::threadLock(&uploadLock);
    std::vector<PendingGlobalUpload> gbatch = {};
    while (!queue->empty()) {
        gbatch.push_back((*queue)[0]);
        queue->erase(queue->begin());
    }
    utils::threadUnlock(&uploadLock);

    for (u32 i = 0; i < gbatch.size(); i++) {
        PendingGlobalUpload* p = &gbatch[i];
        if (p->cmd) {
            if (vkGetFenceStatus(vulkan.device, p->cmd->fence) != VK_SUCCESS) {
                // Preserve FIFO order while an asynchronous copy is in flight.
                utils::threadLock(&uploadLock);
                for (u32 j = i; j < gbatch.size(); j++) {
                    PendingGlobalUpload moved = std::move(gbatch[j]);
                    gbatch[j].cmd = nullptr;
                    gbatch[j].ibo = VulkanBuffer{};
                    gbatch[j].ranges.clear();
                    queue->push_back(std::move(moved));
                }
                utils::threadUnlock(&uploadLock);
                break;
            }
            vulkanTransientFinish(p->cmd);
            p->cmd = nullptr;
        }
        if (p->clear) {
            gpuSetDestroy(target);
            p->ranges.clear();
            continue;
        }
        if (p->instanceCount > 0) {
            if (target->ibo.buf) retireIbo(&target->ibo);
            target->ibo          = p->ibo;
            p->ibo               = VulkanBuffer{};
            target->ranges.clear();
            target->inUse         = true;
            target->instanceCount = p->instanceCount;
            target->ranges        = std::move(p->ranges); // takes ownership
            target->rangeCount    = p->rangeCount;
            p->ranges.clear();
            memcpy(target->aabbMin, p->aabbMin, sizeof(target->aabbMin));
            memcpy(target->aabbMax, p->aabbMax, sizeof(target->aabbMax));
        } else {
            gpuSetDestroy(target);
            p->ranges.clear();
        }
        if (p->ibo.buf) vulkanDestroyBuffer(&p->ibo, VK_NULL_HANDLE); // zero unless adopted above
    }
}

// ── Frustum culling ───────────────────────────────────────────────────────

static bool aabbOutsideFrustum(const vec3 min, const vec3 max, vec4* planes) {
    if (!planes) return false;  // stale camera: keep the full set visible
    for (i32 i = 0; i < 6; i++) {
        vec4 p = {planes[i][0], planes[i][1], planes[i][2], planes[i][3]};
        vec3 positive = {
            p[0] >= 0.0f ? max[0] : min[0],
            p[1] >= 0.0f ? max[1] : min[1],
            p[2] >= 0.0f ? max[2] : min[2],
        };
        if ((p[0] * positive[0]) + (p[1] * positive[1]) + (p[2] * positive[2]) + p[3] < 0.0f) {
            return true;
        }
    }
    return false;
}

// Per-range AABB test.  All-zero AABB means "unavailable" (initial uploads
// before the first cull) -> treat as visible.
static bool rangeOutsideFrustum(const PropTileRange* range, const vec4* planes) {
    if (!planes) return false;
    float a0 = range->aabb[0], a1 = range->aabb[1], a2 = range->aabb[2];
    float a3 = range->aabb[3], a4 = range->aabb[4], a5 = range->aabb[5];
    if (a0 == 0.0f && a1 == 0.0f && a2 == 0.0f && a3 == 0.0f && a4 == 0.0f && a5 == 0.0f)
        return false;
    vec3 rmin = {a0, a1, a2};
    vec3 rmax = {a3, a4, a5};
    return aabbOutsideFrustum(rmin, rmax, (vec4*)planes);
}

// Nearest / farthest squared XZ distance from the camera to a range AABB,
// matching the shader's per-instance `length(inPos.xz - camera.position.xz)`
// LOD test.  Returns false when the range AABB is unavailable (all zero), in
// which case the caller must not gate the draw on distance.
static bool rangeXzDistSq(const PropTileRange* range,
                          const float camPos[3],
                          float* outNearSq,
                          float* outFarSq) {
    const float a0 = range->aabb[0], a1 = range->aabb[1], a2 = range->aabb[2];
    const float a3 = range->aabb[3], a4 = range->aabb[4], a5 = range->aabb[5];
    if (a0 == 0.0f && a1 == 0.0f && a2 == 0.0f && a3 == 0.0f && a4 == 0.0f && a5 == 0.0f)
        return false;
    const float dnx = camPos[0] < a0 ? a0 - camPos[0] : (camPos[0] > a3 ? camPos[0] - a3 : 0.0f);
    const float dnz = camPos[2] < a2 ? a2 - camPos[2] : (camPos[2] > a5 ? camPos[2] - a5 : 0.0f);
    *outNearSq = dnx * dnx + dnz * dnz;
    const float fx0 = fabsf(camPos[0] - a0), fx1 = fabsf(camPos[0] - a3);
    const float fz0 = fabsf(camPos[2] - a2), fz1 = fabsf(camPos[2] - a5);
    const float fdx = fx0 > fx1 ? fx0 : fx1;
    const float fdz = fz0 > fz1 ? fz0 : fz1;
    *outFarSq = fdx * fdx + fdz * fdz;
    return true;
}

// Impostor switch distance band helpers: the far2 mesh tier is only visible
// inside [0, s3 + fade) and the card tier only outside [s3 - fade, inf), so a
// range that lies wholly on the other side can be skipped on the CPU instead
// of dispatching its vertices to collapse in the vertex shader.
struct ImpostorBand {
    bool  active   = false;
    // Card switch inside the far2 tier (ENGINE_AZGAAR_IMPOSTOR_NEAR_ONLY_M):
    // near mesh + cards only, the far / far2 mesh tiers never draw.
    bool  nearOnly = false;
    float nearSq   = 0.0f;  // (s3 - fade)^2
    float farSq    = 0.0f;  // (s3 + fade)^2
};
static ImpostorBand impostorBandFromPropsData(const VulkanAzgaarPropsData& data) {
    ImpostorBand band = {};
    const float s3    = data.lod[3];
    if (s3 <= 0.0f) return band;
    const float fade = fmaxf(data.lod[2], 0.0f);
    band.active      = true;
    band.nearOnly    = s3 < data.lod[1];
    const float nearD = fmaxf(s3 - fade, 0.0f);
    band.nearSq       = nearD * nearD;
    band.farSq        = (s3 + fade) * (s3 + fade);
    return band;
}

// ── System callbacks ──────────────────────────────────────────────────────

void VulkanAzgaarPropsPass::added() {
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipelines();
}

void VulkanAzgaarPropsPass::preUpdate() {
    // Retire IBOs that are past their FRAMES_IN_FLIGHT lifetime (runs even on
    // skipped frames so the list stays bounded).
    meshRetireFrame++;
    retireFlush();
    retireMeshFlush();
    finishPendingMeshUploads();
    finishReadyGlobalUploads();
    if (vulkan.skipFrame) return;
    applyPendingTiles();
    drainGlobalQueue(&pendingGlobals, &gpuGlobal, "azgaar_props_inst_global");
    drainGlobalQueue(&pendingLandmarks, &gpuLandmarks, "azgaar_props_inst_landmarks");
    drainGlobalQueue(&pendingAgents, &gpuAgents, "azgaar_props_inst_agents");
    // Resolve which variant rows have a ready impostor atlas (render thread,
    // atlas records are owned by VulkanAzgaarImpostorPass).
    refreshRowAtlases();
}

// Index of a variant row inside the `variants` table (for the parallel
// per-row atlas arrays), or 0xFFFFFFFF when the pointer is not a table row.
static u32 variantRowIndex(const PropVariantRange* v) {
    if (!v || variants.empty()) return 0xFFFFFFFFu;
    const PropVariantRange* base = variants.data();
    if (v < base || v >= base + variants.size()) return 0xFFFFFFFFu;
    return static_cast<u32>(v - base);
}

// Find the PropVariantRange row for a (species, variant) pair.  The table is
// small (a few dozen rows), so a linear scan per range is cheap.  The table is
// stable once set (only replaced at world teardown), so it is read directly on
// the render thread.
static const PropVariantRange* findVariant(u32 species, u32 variant) {
    if (species < kPropLookupSpecies && variant < kPropLookupVariants &&
        variantLookup.size() == kPropLookupSpecies * kPropLookupVariants) {
        const i32 row = variantLookup[species * kPropLookupVariants + variant];
        return row >= 0 ? &variants[(u32)row] : nullptr;
    }
    for (u32 i = 0; i < variants.size(); i++) {
        if (variants[i].species == species && variants[i].variant == variant) {
            return &variants[i];
        }
    }
    return nullptr;
}

// Impostor bake source (Phase 0): resolves one variant row to the live mesh
// arena.  Render-thread only, callers must not hold the returned buffers past
// a mesh append (the arena retires the old buffers).
bool vulkanAzgaarPropsGetVariantMesh(u32 species, u32 variant, PropsVariantMesh* out) {
    if (!out) return false;
    utils::threadLock(&uploadLock);
    if (!meshVbo.buf || !meshIbo.buf) {
        utils::threadUnlock(&uploadLock);
        return false;
    }
    const PropVariantRange* v = findVariant(species, variant);
    if (!v || v->indexCount == 0) {
        utils::threadUnlock(&uploadLock);
        return false;
    }
    out->vbo         = &meshVbo;
    out->ibo         = &meshIbo;
    out->indexOffset = v->indexOffset;
    out->indexCount  = v->indexCount;
    for (u32 c = 0; c < 3; c++) {
        out->boundsMin[c] = v->boundsMin[c];
        out->boundsMax[c] = v->boundsMax[c];
    }
    out->roughness = (v->flags & PROPS_VARIANT_FLAG_MINERAL) ? v->mineralRough : 0.9f;
    out->flags = v->flags;
    utils::threadUnlock(&uploadLock);
    return true;
}

// Shadow casters that cannot contribute a visible shadow: ground-level cards
// (grass, reed, flowers) and knee-high understory shrubs.  Their shadow is
// sub-texel in the cascade maps and they are drawn in large numbers.
static bool shadowCasterSkipped(u32 species) {
    switch (species) {
        case 0:  // AZGAAR_PROP_GRASS_TUFT
        case 9:  // AZGAAR_PROP_REED
        case 10: // AZGAAR_PROP_SHRUB
        case 12: // AZGAAR_PROP_FLOWER
        case 29: // AZGAAR_PROP_SHRUB_FAR (skipped anyway)
        case 31: // AZGAAR_PROP_DUNE
            return true;
        default:
            return false;
    }
}

// Cheapest mesh used to cast a shadow for a variant.  The near/far/far2 rows
// of a tree are the same tree at different mesh-detail factors (same seed and
// silhouette, coverage-compensated leaf cards), so shadow casting can use the
// far2 mesh: at 4k cascade texels the individual leaf cards are sub-texel
// anyway, while the triangle count drops from ~30k (near) to ~3k.
static u32 shadowGeometrySpecies(u32 species) {
    switch (species) {
        case 1:  // AZGAAR_PROP_CONIFER
        case 2:  // AZGAAR_PROP_CONIFER_FAR
            return 27; // AZGAAR_PROP_CONIFER_FAR2
        case 3:  // AZGAAR_PROP_DECIDUOUS
        case 4:  // AZGAAR_PROP_DECIDUOUS_FAR
            return 28; // AZGAAR_PROP_DECIDUOUS_FAR2
        case 10: // AZGAAR_PROP_SHRUB (skipped anyway)
        case 29: // AZGAAR_PROP_SHRUB_FAR (skipped anyway)
            return 29;
        default:
            return species;
    }
}

// Resolves the mesh row used for a shadow draw; falls back to the visible row
// when the cheaper tier is unavailable.
static const PropVariantRange* shadowGeometryVariant(const PropVariantRange* v) {
    const u32 shadowSpecies = shadowGeometrySpecies(v->species);
    if (shadowSpecies == v->species) return v;
    const PropVariantRange* cheap = findVariant(shadowSpecies, v->variant);
    if (cheap && cheap->indexCount > 0) return cheap;
    return v;
}

// Draw one whole-map instance set (settlement buildings, landmarks).  For the
// colour / pre-pass draws the set is culled as a whole by the map AABB the
// game supplied (the game's cull stage already compacted the buffer to the
// camera frustum).  For shadow draws each range is culled individually
// against the cascade's light-frustum planes (`cullPlanes`): instances
// visible to the camera but outside this cascade's coverage would otherwise
// be VS-transformed into both cascades' maps.
static void drawGlobalSet(VulkanCommand* cmd, PropGpuGlobal* g, const vec4* cullPlanes,
                          bool* loggedOnce, const char* label,
                          VulkanPipe* pipe, bool forShadow, u32 cascadeIndex,
                          PropsDrawStats* stats) {
    utils::threadLock(&uploadLock);
    bool draw = g->inUse && g->instanceCount > 0;
    vec3 gmin = {g->aabbMin[0], g->aabbMin[1], g->aabbMin[2]};
    vec3 gmax = {g->aabbMax[0], g->aabbMax[1], g->aabbMax[2]};
    utils::threadUnlock(&uploadLock);
    if (!draw) return;

    bool culled = aabbOutsideFrustum(gmin, gmax, (vec4*)cullPlanes);
    if (culled) return;

    if (!*loggedOnce) {
        *loggedOnce = true;
        utils::info("azgaar_props: %s: %u instances in %u ranges (AABB %.0f..%.0f x, %.0f..%.0f y, %.0f..%.0f z)",
             label, g->instanceCount, g->rangeCount,
             (double)gmin[0], (double)gmax[0],
             (double)gmin[1], (double)gmax[1],
             (double)gmin[2], (double)gmax[2]);
    }
    vulkanBindVertex(cmd, &meshVbo, 0, &g->ibo, 0, NULL, 0);
    vulkanBindIndex(cmd, &meshIbo, 0, VK_INDEX_TYPE_UINT32);
    const PropVariantRange* lastVariant = nullptr;
    for (u32 r = 0u; r < g->rangeCount; r++) {
        PropTileRange* range = &g->ranges[r];
        if (range->count == 0) continue;
        if (forShadow) {
            // Per-range cull against the cascade's light frustum.  An all-zero
            // AABB marks "unavailable" (never compacted) → treat as visible.
            float a0 = range->aabb[0], a1 = range->aabb[1], a2 = range->aabb[2];
            float a3 = range->aabb[3], a4 = range->aabb[4], a5 = range->aabb[5];
            if (a0 != 0.0f || a1 != 0.0f || a2 != 0.0f || a3 != 0.0f || a4 != 0.0f || a5 != 0.0f) {
                vec3 rmin = {a0, a1, a2};
                vec3 rmax = {a3, a4, a5};
                if (aabbOutsideFrustum(rmin, rmax, (vec4*)cullPlanes)) continue;
            }
        }
        const PropVariantRange* v = findVariant(range->species, range->variant);
        if (!v || v->indexCount == 0) continue;
        if (stats) stats->ranges++;

        if (v != lastVariant) {
            if (!forShadow) {
                PropPushConstants pc = propsPushFromVariant(v);
                vulkanPush(cmd, pipe, sizeof(pc), &pc);
            } else {
                PropShadowPushConstants spc = {
                    .boundsMin    = {v->boundsMin[0], v->boundsMin[1], v->boundsMin[2], 0.0f},
                    .boundsMax    = {v->boundsMax[0], v->boundsMax[1], v->boundsMax[2], 0.0f},
                    .swayFactor   = v->swayFactor,
                    .lodRole      = (float)v->lodRole,
                    .cascadeIndex = cascadeIndex,
                    .playerPush   = v->playerPush,
                    .cullDistance = v->cullDistance,
                };
                vulkanPush(cmd, pipe, sizeof(spc), &spc);
            }
            lastVariant = v;
        }

        vkCmdDrawIndexed(cmd->cmd, v->indexCount, (u32)range->count, v->indexOffset, 0,
                         range->start);
        renderer.drawCalls++;
        renderer.instanceCount += range->count;
        renderer.triangleCount += (v->indexCount / 3u) * range->count;
        if (stats) {
            stats->drawn++;
            stats->instances += range->count;
            stats->triangles += (u64)(v->indexCount / 3u) * range->count;
            if (range->species < kPropLookupSpecies) {
                stats->spInst[range->species] += range->count;
                stats->spTri[range->species] += (u64)(v->indexCount / 3u) * range->count;
            }
        }
    }
}

void VulkanAzgaarPropsPass::update() {
    if (vulkan.skipFrame) return;
    if (!enabled) return;

    utils::threadLock(&uploadLock);
    bool hasMesh = meshVbo.buf && meshIbo.buf && meshVertCount > 0 && meshIdxCount > 0;
    bool hasVariants = !variants.empty();
    u32  tileCount  = static_cast<i32>(gpuTiles.size());
    bool hasGlobal  = gpuGlobal.inUse && gpuGlobal.instanceCount > 0;
    bool hasLandmarks = gpuLandmarks.inUse && gpuLandmarks.instanceCount > 0;
    bool hasAgents = gpuAgents.inUse && gpuAgents.instanceCount > 0;
    float tileYMin   = tileAabbYMin, tileYMax = tileAabbYMax;  // per-tile cull AABB Y range
    utils::threadUnlock(&uploadLock);

    if (!hasMesh || !hasVariants ||
        (tileCount == 0 && !hasGlobal && !hasLandmarks && !hasAgents)) return;

    Entity* camEntity = cameraGetEntity();
    Camera* cam       = camEntity ? getComponent(camEntity->scene, Camera, camEntity->id) : NULL;
    if (!cam) return;

    VulkanImage* sceneColor     = vulkanFrameResourcesGetSceneColor();
    VulkanImage* normals        = vulkanFrameResourcesGetNormals();
    VulkanImage* material       = vulkanFrameResourcesGetMaterial();
    VulkanImage* albedo         = vulkanFrameResourcesGetAlbedo();
    VulkanImage* depthImage     = vulkanFrameResourcesGetDepth();
    if (!sceneColor || !normals || !material || !albedo || !depthImage) return;

    const vec4* planes = cameraIsCurrent() ? (const vec4*)cam->cameraUbo.frustumPlanes : nullptr;

    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd) return;

    const ImpostorBand impostorBand =
        impostorBandFromPropsData(vulkanResourceGetAzgaarPropsData());
    const float camPos[3] = {cam->cameraUbo.renderLocation[0],
                             cam->cameraUbo.renderLocation[1],
                             cam->cameraUbo.renderLocation[2]};

    vulkanBeginRender(.cmd     = cmd,
                      .pipe    = &pipe,
                      .color1  = sceneColor,
                      .color2  = normals,
                      .color3  = material,
                      .color4  = albedo,
                      .depth   = depthImage);

    vulkanViewport(cmd, 0, sceneColor->extent.height, sceneColor->extent.width,
                   -((i32)sceneColor->extent.height));
    vulkanScissor(cmd, 0, 0, sceneColor->extent.width, sceneColor->extent.height);

    vulkanBindPipe(cmd, &pipe);
    vulkanBindVertex(cmd, &meshVbo, 0, NULL, 0, NULL, 0);
    vulkanBindIndex(cmd, &meshIbo, 0, VK_INDEX_TYPE_UINT32);

    // Ranges are drawn with firstIndex = variant index offset and
    // firstInstance = range start, so the merged mesh/index buffers are bound
    // once and only the per-tile instance buffer needs rebinding.  Push
    // constants depend only on the variant, so consecutive ranges of the same
    // variant skip the re-push.
    const PropVariantRange* lastVariant = nullptr;
    PropsDrawStats frameStats = {};
    frameStats.tileTotal = tileCount;

    // Snapshot the tile table (the render thread owns it here; applyPending ran
    // in preUpdate, so no concurrent mutation).  We read it directly.
    for (u32 t = 0u; t < tileCount; t++) {
        PropGpuTile* e = &gpuTiles[t];
        if (!e->inUse || e->instanceCount == 0) continue;

        // Tile world AABB (y range is loose; props are small).
        float half = 64.0f; // prop reach beyond the tile origin (trees/rocks)
        vec3 bmin = {e->tileX * 2048.0f - half, tileYMin, e->tileZ * 2048.0f - half};
        vec3 bmax = {bmin[0] + 2048.0f + 2.0f * half, tileYMax, bmin[2] + 2048.0f + 2.0f * half};
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)planes)) continue;
        frameStats.tiles++;

        vulkanBindVertex(cmd, &meshVbo, 0, &e->ibo, 0, NULL, 0);

        for (u32 r = 0u; r < e->rangeCount; r++) {
            PropTileRange* range = &e->ranges[r];
            frameStats.ranges++;
            if (range->count == 0) continue;
            if (rangeOutsideFrustum(range, planes)) continue;
            const PropVariantRange* v = findVariant(range->species, range->variant);
            if (!v || v->indexCount == 0) continue;
            u32 row = variantRowIndex(v);
            bool hasAtlas = row < rowHasAtlas.size() && rowHasAtlas[row] != 0;
            const float role = meshLodRoleForRow(v, hasAtlas, impostorBand.nearOnly);
            // Range-level impostor gate: a far2 / single-tier mesh wholly past
            // the impostor switch would only collapse in the vertex shader.
            if (impostorBand.active &&
                (role == PROPS_LOD_ROLE_FAR2 || role == PROPS_LOD_ROLE_MESH_TO_IMPOSTOR)) {
                float nearSq = 0.0f, farSq = 0.0f;
                if (rangeXzDistSq(range, camPos, &nearSq, &farSq) &&
                    nearSq > impostorBand.farSq) {
                    continue;
                }
            }

            if (v != lastVariant) {
                PropPushConstants pc = propsPushFromVariant(v, role);
                vulkanPush(cmd, &pipe, sizeof(pc), &pc);
                lastVariant = v;
            }

            vkCmdDrawIndexed(cmd->cmd, v->indexCount, (u32)range->count, v->indexOffset, 0,
                             range->start);
            renderer.drawCalls++;
            renderer.instanceCount += range->count;
            renderer.triangleCount += (v->indexCount / 3u) * range->count;
            frameStats.drawn++;
            frameStats.instances += range->count;
            frameStats.triangles += (u64)(v->indexCount / 3u) * range->count;
            if (range->species < kPropLookupSpecies) {
                frameStats.spInst[range->species] += range->count;
                frameStats.spTri[range->species] += (u64)(v->indexCount / 3u) * range->count;
            }
        }
    }

    // Whole-map sets (workstream D + E): one instance buffer each, culled by
    // the map AABB the game supplied.
    static bool globalLogged = false;
    static bool landmarksLogged = false;
    drawGlobalSet(cmd, &gpuGlobal, planes, &globalLogged, "global settlement buildings",
                  &pipe, false, 0, &frameStats);
    drawGlobalSet(cmd, &gpuLandmarks, planes, &landmarksLogged, "landmarks",
                  &pipe, false, 0, &frameStats);
    static bool agentsLogged = false;
    drawGlobalSet(cmd, &gpuAgents, planes, &agentsLogged, "gameplay agents",
                  &pipe, false, 0, &frameStats);

    // ── Impostor card tier (plans/proctree-impostors.md Phase 2) ─────────────
    // Drawn over the same per-tile instance buffers as the far2 mesh tier: a
    // single instanced quad per impostor range, oriented to the nearest baked
    // view tile.  The card's dithered LOD interval is complementary to the mesh
    // tier's ([0,t3) vs [t3,t2)), so exactly one tier covers each pixel.
    bool cardBound       = false;
    const PropVariantRange* lastCardVariant = nullptr;
    for (u32 t = 0u; t < tileCount; t++) {
        PropGpuTile* e = &gpuTiles[t];
        if (!e->inUse || e->instanceCount == 0) continue;

        float half = 64.0f;
        vec3 bmin = {e->tileX * 2048.0f - half, tileYMin, e->tileZ * 2048.0f - half};
        vec3 bmax = {bmin[0] + 2048.0f + 2.0f * half, tileYMax, bmin[2] + 2048.0f + 2.0f * half};
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)planes)) continue;

        bool tileBound = false;
        for (u32 r = 0u; r < e->rangeCount; r++) {
            PropTileRange* range = &e->ranges[r];
            if (range->count == 0) continue;
            if (rangeOutsideFrustum(range, planes)) continue;
            const PropVariantRange* v = findVariant(range->species, range->variant);
            if (!v || v->indexCount == 0) continue;
            u32 row = variantRowIndex(v);
            if (row >= rowHasAtlas.size() || rowHasAtlas[row] == 0) continue;
            // Range-level impostor gate: the card interval is empty inside
            // the fade band's inner edge.
            if (impostorBand.active) {
                float nearSq = 0.0f, farSq = 0.0f;
                if (rangeXzDistSq(range, camPos, &nearSq, &farSq) &&
                    farSq < impostorBand.nearSq) {
                    continue;
                }
            }

            if (!cardBound) {
                vulkanBindPipe(cmd, &impostorPipe);
                cardBound = true;
            }
            if (!tileBound) {
                vulkanBindVertex(cmd, &meshVbo, 0, &e->ibo, 0, NULL, 0);
                tileBound = true;
            }
            if (v != lastCardVariant) {
                PropPushConstants pc = propsCardPushFromVariant(v, rowAtlas[row]);
                vulkanPush(cmd, &impostorPipe, sizeof(pc), &pc);
                // LRU recency: a drawn card keeps its atlas warm.
                vulkanAzgaarImpostorTouchAtlas(rowAtlas[row].species,
                                               rowAtlas[row].variant);
                lastCardVariant = v;
            }

            vkCmdDraw(cmd->cmd, 6, (u32)range->count, 0, range->start);
            renderer.drawCalls++;
            renderer.instanceCount += range->count;
            renderer.triangleCount += 2u * range->count;
            frameStats.cardInstances += range->count;
            frameStats.cardTriangles += 2u * range->count;
            frameStats.drawn++;
            frameStats.instances += range->count;
            frameStats.triangles += 2u * range->count;
            if (range->species < kPropLookupSpecies) {
                frameStats.spInst[range->species] += range->count;
                frameStats.spTri[range->species] += 2u * range->count;
            }
        }
    }

    propsStatsLogSlot(0, "colour", frameStats);
    vulkanEndRender(cmd);
}

// ── Shadow (CSM) hook (called by VulkanShadowPass once per cascade) ───────
// Draws every frustum-visible instance range into the sun shadow map with the
// same transform logic as the colour pass (dithered LOD fade + wind sway),
// projected by the cascade's light view-projection.  Runs INSIDE the shadow
// pass' render pass, so this must not begin/end a render or change viewports.
void vulkanAzgaarPropsDrawShadow(VulkanCommand* cmd, u32 cascadeIndex, const vec4* cascadePlanes) {
    if (!enabled || !cmd) return;

    utils::threadLock(&uploadLock);
    bool hasMesh = meshVbo.buf && meshIbo.buf && meshVertCount > 0 && meshIdxCount > 0;
    bool hasVariants = !variants.empty();
    u32  tileCount  = static_cast<i32>(gpuTiles.size());
    bool hasGlobal  = gpuGlobal.inUse && gpuGlobal.instanceCount > 0;
    bool hasLandmarks = gpuLandmarks.inUse && gpuLandmarks.instanceCount > 0;
    bool hasAgents = gpuAgents.inUse && gpuAgents.instanceCount > 0;
    float tileYMin   = tileAabbYMin, tileYMax = tileAabbYMax;  // per-tile cull AABB Y range
    utils::threadUnlock(&uploadLock);

    if (!hasMesh || !hasVariants ||
        (tileCount == 0 && !hasGlobal && !hasLandmarks && !hasAgents)) return;

    Entity* camEntity = cameraGetEntity();
    Camera* cam       = camEntity ? getComponent(camEntity->scene, Camera, camEntity->id) : NULL;
    if (!cam) return;

    const vec4* planes = cameraIsCurrent() ? (const vec4*)cam->cameraUbo.frustumPlanes : nullptr;

    vulkanBindPipe(cmd, &shadowPipe);
    vulkanBindVertex(cmd, &meshVbo, 0, NULL, 0, NULL, 0);
    vulkanBindIndex(cmd, &meshIbo, 0, VK_INDEX_TYPE_UINT32);
    const ImpostorBand impostorBand =
        impostorBandFromPropsData(vulkanResourceGetAzgaarPropsData());
    const float camPos[3] = {cam->cameraUbo.renderLocation[0],
                             cam->cameraUbo.renderLocation[1],
                             cam->cameraUbo.renderLocation[2]};
    const PropVariantRange* lastVariant = nullptr;
    PropsDrawStats frameStats = {};
    frameStats.tileTotal = tileCount;

    for (u32 t = 0u; t < tileCount; t++) {
        PropGpuTile* e = &gpuTiles[t];
        if (!e->inUse || e->instanceCount == 0) continue;

        float half = 64.0f;
        vec3 bmin = {e->tileX * 2048.0f - half, tileYMin, e->tileZ * 2048.0f - half};
        vec3 bmax = {bmin[0] + 2048.0f + 2.0f * half, tileYMax, bmin[2] + 2048.0f + 2.0f * half};
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)planes)) continue;
        // Per-cascade cull: nothing in the tile projects into this
        // cascade's map when the tile AABB is outside the cascade's light
        // frustum (same reasoning as the global sets below).
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)cascadePlanes)) continue;
        frameStats.tiles++;

        vulkanBindVertex(cmd, &meshVbo, 0, &e->ibo, 0, NULL, 0);

        for (u32 r = 0u; r < e->rangeCount; r++) {
            PropTileRange* range = &e->ranges[r];
            frameStats.ranges++;
            if (range->count == 0) continue;
            // Per-range cull against the cascade's light frustum.  An
            // all-zero AABB marks "unavailable" (initial uploads before the
            // first cull) → treat as visible, like drawGlobalSet.
            float a0 = range->aabb[0], a1 = range->aabb[1], a2 = range->aabb[2];
            float a3 = range->aabb[3], a4 = range->aabb[4], a5 = range->aabb[5];
            if (a0 != 0.0f || a1 != 0.0f || a2 != 0.0f || a3 != 0.0f || a4 != 0.0f || a5 != 0.0f) {
                vec3 rmin = {a0, a1, a2};
                vec3 rmax = {a3, a4, a5};
                if (aabbOutsideFrustum(rmin, rmax, (vec4*)cascadePlanes)) continue;
            }
            const PropVariantRange* v = findVariant(range->species, range->variant);
            if (!v || v->indexCount == 0) continue;
            if (shadowCasterSkipped(v->species)) continue;
            const PropVariantRange* gv = shadowGeometryVariant(v);

            // Visibility (lodRole) comes from the visible tier, mesh bounds
            // and sway come from the geometry actually drawn.  Rows with an
            // impostor atlas hand their far ring ([0,t3)) to the card shadow
            // tier below and keep only the mesh interval; rows without an
            // atlas keep the old interval ([0,t2) for far2, always for
            // single-tier) so a variant never stops casting.
            u32 row = variantRowIndex(v);
            bool hasAtlas = row < rowHasAtlas.size() && rowHasAtlas[row] != 0;
            float shadowRole;
            if (hasAtlas || impostorBand.nearOnly) {
                shadowRole = meshLodRoleForRow(v, hasAtlas, impostorBand.nearOnly);
            } else {
                shadowRole = (v->lodRole == 3u) ? PROPS_LOD_ROLE_FAR2_FALLBACK
                                                : (float)v->lodRole;
            }
            if (impostorBand.active &&
                (shadowRole == PROPS_LOD_ROLE_FAR2 ||
                 shadowRole == PROPS_LOD_ROLE_MESH_TO_IMPOSTOR)) {
                float nearSq = 0.0f, farSq = 0.0f;
                if (rangeXzDistSq(range, camPos, &nearSq, &farSq) &&
                    nearSq > impostorBand.farSq) {
                    continue;
                }
            }

            if (v != lastVariant) {
                PropShadowPushConstants pc = {
                    .boundsMin    = {gv->boundsMin[0], gv->boundsMin[1], gv->boundsMin[2], 0.0f},
                    .boundsMax    = {gv->boundsMax[0], gv->boundsMax[1], gv->boundsMax[2], 0.0f},
                    .swayFactor   = gv->swayFactor,
                    .lodRole      = shadowRole,
                    .cascadeIndex = cascadeIndex,
                    .playerPush   = gv->playerPush,
                    .cullDistance = gv->cullDistance,
                };
                vulkanPush(cmd, &shadowPipe, sizeof(pc), &pc);
                lastVariant = v;
            }

            vkCmdDrawIndexed(cmd->cmd, gv->indexCount, (u32)range->count, gv->indexOffset, 0,
                             range->start);
            renderer.drawCalls++;
            renderer.instanceCount += range->count;
            renderer.triangleCount += (gv->indexCount / 3u) * range->count;
            frameStats.drawn++;
            frameStats.instances += range->count;
            frameStats.triangles += (u64)(gv->indexCount / 3u) * range->count;
        }
    }

    static bool shadowGlobalLogged = false;
    static bool shadowLandmarksLogged = false;
    drawGlobalSet(cmd, &gpuGlobal, cascadePlanes, &shadowGlobalLogged,
                  "shadow: global settlement buildings", &shadowPipe, true, cascadeIndex, &frameStats);
    drawGlobalSet(cmd, &gpuLandmarks, cascadePlanes, &shadowLandmarksLogged, "shadow: landmarks",
                  &shadowPipe, true, cascadeIndex, &frameStats);
    static bool shadowAgentsLogged = false;
    drawGlobalSet(cmd, &gpuAgents, cascadePlanes, &shadowAgentsLogged, "shadow: gameplay agents",
                  &shadowPipe, true, cascadeIndex, &frameStats);

    // ── Impostor card casters (plans/proctree-impostors.md Phase 3) ──────────
    // Drawn after the mesh tiers so the shadow pipe stays bound for the global
    // sets above; the card's dithered interval [0,t3) is complementary to the
    // mesh's [t3,t2) / [t3,1), so exactly one caster survives each shadow
    // texel across the switch band.
    bool cardBound                      = false;
    const PropVariantRange* lastCardVar = nullptr;
    for (u32 t = 0u; t < tileCount; t++) {
        PropGpuTile* e = &gpuTiles[t];
        if (!e->inUse || e->instanceCount == 0) continue;

        float half = 64.0f;
        vec3 bmin = {e->tileX * 2048.0f - half, tileYMin, e->tileZ * 2048.0f - half};
        vec3 bmax = {bmin[0] + 2048.0f + 2.0f * half, tileYMax, bmin[2] + 2048.0f + 2.0f * half};
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)planes)) continue;
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)cascadePlanes)) continue;

        bool tileBound = false;
        for (u32 r = 0u; r < e->rangeCount; r++) {
            PropTileRange* range = &e->ranges[r];
            if (range->count == 0) continue;
            float a0 = range->aabb[0], a1 = range->aabb[1], a2 = range->aabb[2];
            float a3 = range->aabb[3], a4 = range->aabb[4], a5 = range->aabb[5];
            if (a0 != 0.0f || a1 != 0.0f || a2 != 0.0f || a3 != 0.0f || a4 != 0.0f || a5 != 0.0f) {
                vec3 rmin = {a0, a1, a2};
                vec3 rmax = {a3, a4, a5};
                if (aabbOutsideFrustum(rmin, rmax, (vec4*)cascadePlanes)) continue;
            }
            const PropVariantRange* v = findVariant(range->species, range->variant);
            if (!v || v->indexCount == 0) continue;
            if (shadowCasterSkipped(v->species)) continue;
            u32 row = variantRowIndex(v);
            if (row >= rowHasAtlas.size() || rowHasAtlas[row] == 0) continue;
            if (impostorBand.active) {
                float nearSq = 0.0f, farSq = 0.0f;
                if (rangeXzDistSq(range, camPos, &nearSq, &farSq) &&
                    farSq < impostorBand.nearSq) {
                    continue;
                }
            }
            if (!cardBound) {
                vulkanBindPipe(cmd, &impostorShadowPipe);
                cardBound = true;
            }
            if (!tileBound) {
                vulkanBindVertex(cmd, &meshVbo, 0, &e->ibo, 0, NULL, 0);
                tileBound = true;
            }
            if (v != lastCardVar) {
                PropPushConstants pc = propsCardPushFromVariant(v, rowAtlas[row]);
                pc.cascadeIndex = cascadeIndex;
                vulkanPush(cmd, &impostorShadowPipe, sizeof(pc), &pc);
                lastCardVar = v;
            }
            vkCmdDraw(cmd->cmd, 6, (u32)range->count, 0, range->start);
            renderer.drawCalls++;
            renderer.instanceCount += range->count;
            renderer.triangleCount += 2u * range->count;
            frameStats.cardInstances += range->count;
            frameStats.cardTriangles += 2u * range->count;
            frameStats.drawn++;
            frameStats.instances += range->count;
            frameStats.triangles += 2u * range->count;
        }
    }
    propsStatsLogSlot(1, "shadow", frameStats);
}

// ── Depth/velocity pre-pass hook (called by VulkanDepthPass) ─────────────

// Drawn INSIDE the depth pass' own render pass (same velocity / view-normal /
// depth attachments), so it binds its pipe and draws — it must never begin a
// render of its own: a nested vkCmdBeginRendering leaves the caller's
// vkCmdEndRendering orphaned, which faults the NVIDIA driver (SIGSEGV in
// libnvidia-glcore.so on vkCmdEndRendering). Same idiom as the heightmap
// terrain prepass, the water prepass and the shadow pass above.
void vulkanAzgaarPropsDrawPrepass(void) {
    utils::threadLock(&uploadLock);
    bool hasMesh = meshVbo.buf && meshIbo.buf && meshVertCount > 0 && meshIdxCount > 0;
    bool hasVariants = !variants.empty();
    u32  tileCount  = static_cast<i32>(gpuTiles.size());
    bool hasGlobal  = gpuGlobal.inUse && gpuGlobal.instanceCount > 0;
    bool hasLandmarks = gpuLandmarks.inUse && gpuLandmarks.instanceCount > 0;
    bool hasAgents = gpuAgents.inUse && gpuAgents.instanceCount > 0;
    float tileYMin   = tileAabbYMin, tileYMax = tileAabbYMax;  // per-tile cull AABB Y range
    utils::threadUnlock(&uploadLock);

    if (!hasMesh || !hasVariants ||
        (tileCount == 0 && !hasGlobal && !hasLandmarks && !hasAgents)) return;

    Entity* camEntity = cameraGetEntity();
    Camera* cam       = camEntity ? getComponent(camEntity->scene, Camera, camEntity->id) : NULL;
    if (!cam) return;

    VulkanImage* velocityImage   = vulkanFrameResourcesGetVelocity();
    VulkanImage* viewNormalImage = vulkanFrameResourcesGetViewNormal();
    VulkanImage* depthImage      = vulkanFrameResourcesGetDepth();
    if (!velocityImage || !viewNormalImage || !depthImage) return;

    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd) return;

    // Attachments are already owned by the depth pass' active render pass;
    // just (re)state the viewport for the draws below.
    vulkanViewport(cmd, 0, velocityImage->extent.height, velocityImage->extent.width,
                   -((i32)velocityImage->extent.height));
    vulkanScissor(cmd, 0, 0, velocityImage->extent.width, velocityImage->extent.height);

    const vec4* planes = cameraIsCurrent() ? (const vec4*)cam->cameraUbo.frustumPlanes : nullptr;

    const ImpostorBand impostorBand =
        impostorBandFromPropsData(vulkanResourceGetAzgaarPropsData());
    const float camPos[3] = {cam->cameraUbo.renderLocation[0],
                             cam->cameraUbo.renderLocation[1],
                             cam->cameraUbo.renderLocation[2]};

    vulkanBindPipe(cmd, &prepassPipe);
    vulkanBindVertex(cmd, &meshVbo, 0, NULL, 0, NULL, 0);
    vulkanBindIndex(cmd, &meshIbo, 0, VK_INDEX_TYPE_UINT32);
    const PropVariantRange* lastVariant = nullptr;
    PropsDrawStats frameStats = {};
    frameStats.tileTotal = tileCount;

    for (u32 t = 0u; t < tileCount; t++) {
        PropGpuTile* e = &gpuTiles[t];
        if (!e->inUse || e->instanceCount == 0) continue;

        float half = 64.0f;
        vec3 bmin = {e->tileX * 2048.0f - half, tileYMin, e->tileZ * 2048.0f - half};
        vec3 bmax = {bmin[0] + 2048.0f + 2.0f * half, tileYMax, bmin[2] + 2048.0f + 2.0f * half};
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)planes)) continue;
        frameStats.tiles++;

        vulkanBindVertex(cmd, &meshVbo, 0, &e->ibo, 0, NULL, 0);

        for (u32 r = 0u; r < e->rangeCount; r++) {
            PropTileRange* range = &e->ranges[r];
            frameStats.ranges++;
            if (range->count == 0) continue;
            if (rangeOutsideFrustum(range, planes)) continue;
            const PropVariantRange* v = findVariant(range->species, range->variant);
            if (!v || v->indexCount == 0) continue;
            // Far2 tiers only exist beyond PROPS_LOD_FAR2_SWITCH (250 m).  At
            // that distance a tree is a handful of pixels: its motion vector is
            // dominated by camera parallax (the background terrain already
            // writes that), wind sway is sub-pixel, and screen-space AO /
            // contact-shadow / SSR see it as sub-pixel geometry.  Skipping them
            // here removes half of the pre-pass triangles (the far2 tier is the
            // most numerous instance set) with no visible difference.  The
            // impostor card tier is skipped the same way: it lives past the
            // far2 switch and shares the far2 rows' instances.
            if (v->species == 27u || v->species == 28u) continue;

            u32 row = variantRowIndex(v);
            bool hasAtlas = row < rowHasAtlas.size() && rowHasAtlas[row] != 0;
            const float role = meshLodRoleForRow(v, hasAtlas, impostorBand.nearOnly);
            // Single-tier rows that hand over to the card tier are skipped past
            // the impostor switch, like the far2 tiers above.
            if (impostorBand.active && role == PROPS_LOD_ROLE_MESH_TO_IMPOSTOR) {
                float nearSq = 0.0f, farSq = 0.0f;
                if (rangeXzDistSq(range, camPos, &nearSq, &farSq) &&
                    nearSq > impostorBand.farSq) {
                    continue;
                }
            }

            if (v != lastVariant) {
                PropPushConstants pc = propsPushFromVariant(v, role);
                vulkanPush(cmd, &prepassPipe, sizeof(pc), &pc);
                lastVariant = v;
            }

            vkCmdDrawIndexed(cmd->cmd, v->indexCount, (u32)range->count, v->indexOffset, 0,
                             range->start);
            renderer.drawCalls++;
            renderer.instanceCount += range->count;
            renderer.triangleCount += (v->indexCount / 3u) * range->count;
            frameStats.drawn++;
            frameStats.instances += range->count;
            frameStats.triangles += (u64)(v->indexCount / 3u) * range->count;
        }
    }

    static bool prepassGlobalLogged = false;
    static bool prepassLandmarksLogged = false;
    drawGlobalSet(cmd, &gpuGlobal, planes, &prepassGlobalLogged, "prepass global",
                  &prepassPipe, false, 0, &frameStats);
    drawGlobalSet(cmd, &gpuLandmarks, planes, &prepassLandmarksLogged, "prepass landmarks",
                  &prepassPipe, false, 0, &frameStats);
    static bool prepassAgentsLogged = false;
    drawGlobalSet(cmd, &gpuAgents, planes, &prepassAgentsLogged, "prepass gameplay agents",
                  &prepassPipe, false, 0, &frameStats);

    // Impostor card motion vectors (TAA / FSR / DittoSR).  The mesh loop above
    // skips the card rows (far2 / single-tier rows with an atlas), so draw the
    // card quads here with the same geometry and coverage cutout as the colour
    // card pass.  The pipeline masks view-normal writes off and depth-tests
    // without writing depth, so the background depth / view-normal stay as
    // before while card pixels carry their own velocity instead of the
    // terrain / sky velocity behind them.
    if (impostorBand.active && impostorPrepassPipe.pipe) {
        vulkanBindPipe(cmd, &impostorPrepassPipe);
        const PropVariantRange* lastCardVariant = nullptr;
        for (u32 t = 0u; t < tileCount; t++) {
            PropGpuTile* e = &gpuTiles[t];
            if (!e->inUse || e->instanceCount == 0) continue;

            float half = 64.0f;
            vec3 bmin = {e->tileX * 2048.0f - half, tileYMin, e->tileZ * 2048.0f - half};
            vec3 bmax = {bmin[0] + 2048.0f + 2.0f * half, tileYMax,
                         bmin[2] + 2048.0f + 2.0f * half};
            if (aabbOutsideFrustum(bmin, bmax, (vec4*)planes)) continue;

            bool cardTileBound = false;
            for (u32 r = 0u; r < e->rangeCount; r++) {
                PropTileRange* range = &e->ranges[r];
                if (range->count == 0) continue;
                if (rangeOutsideFrustum(range, planes)) continue;
                const PropVariantRange* v = findVariant(range->species, range->variant);
                if (!v || v->indexCount == 0) continue;
                u32 row = variantRowIndex(v);
                if (row >= rowHasAtlas.size() || rowHasAtlas[row] == 0) continue;
                if (impostorBand.active) {
                    float nearSq = 0.0f, farSq = 0.0f;
                    if (rangeXzDistSq(range, camPos, &nearSq, &farSq) &&
                        farSq < impostorBand.nearSq) {
                        continue;
                    }
                }
                if (!cardTileBound) {
                    vulkanBindVertex(cmd, &meshVbo, 0, &e->ibo, 0, NULL, 0);
                    cardTileBound = true;
                }
                if (v != lastCardVariant) {
                    PropPushConstants pc = propsCardPushFromVariant(v, rowAtlas[row]);
                    vulkanPush(cmd, &impostorPrepassPipe, sizeof(pc), &pc);
                    lastCardVariant = v;
                }

                vkCmdDraw(cmd->cmd, 6, (u32)range->count, 0, range->start);
                renderer.drawCalls++;
                renderer.instanceCount += range->count;
                renderer.triangleCount += 2u * range->count;
                frameStats.drawn++;
                frameStats.instances += range->count;
                frameStats.triangles += 2u * range->count;
                frameStats.cardInstances += range->count;
                frameStats.cardTriangles += 2u * range->count;
                if (range->species < kPropLookupSpecies) {
                    frameStats.spInst[range->species] += range->count;
                    frameStats.spTri[range->species] += 2u * range->count;
                }
            }
        }
    }
    propsStatsLogSlot(2, "prepass", frameStats);
}

void VulkanAzgaarPropsPass::removed() {
    vulkanAzgaarPropsClearAll();
    utils::threadLock(&uploadLock);
    finishPendingMeshUploads();
    pendingMeshUploads.clear();
    while (!retiredMeshes.empty()) {
        vulkanDestroyBuffer(&retiredMeshes[0].buf, VK_NULL_HANDLE);
        retiredMeshes.erase(retiredMeshes.begin() + 0);
    }
    if (meshVbo.buf) vulkanDestroyBuffer(&meshVbo, VK_NULL_HANDLE);
    if (meshIbo.buf) vulkanDestroyBuffer(&meshIbo, VK_NULL_HANDLE);
    meshVbo = VulkanBuffer{};
    meshIbo = VulkanBuffer{};
    meshVertCount    = 0;
    meshIdxCount     = 0;
    meshVertCapacity = 0;
    meshIdxCapacity  = 0;
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        if (gpuTiles[i].inUse) gpuTileDestroy(&gpuTiles[i]);
    }
    // Pending entries carry pre-built instance buffers (never drained after
    // removal) — destroy them here.  Async uploads hand their transient
    // command to the garbage collector; the final cleanup pass below reaps
    // those (and their staging buffers) before the device is destroyed.
    while (!pendingTiles.empty()) {
        if (pendingTiles[0].cmd) vulkanTransientFinish(pendingTiles[0].cmd);
        if (pendingTiles[0].ibo.buf) vulkanDestroyBuffer(&pendingTiles[0].ibo, VK_NULL_HANDLE);
        pendingTiles.erase(pendingTiles.begin() + 0);
    }
    gpuSetDestroy(&gpuGlobal);
    while (!pendingGlobals.empty()) {
        if (pendingGlobals[0].ibo.buf) vulkanDestroyBuffer(&pendingGlobals[0].ibo, VK_NULL_HANDLE);
        pendingGlobals.erase(pendingGlobals.begin() + 0);
    }
    gpuSetDestroy(&gpuLandmarks);
    while (!pendingLandmarks.empty()) {
        if (pendingLandmarks[0].ibo.buf)
            vulkanDestroyBuffer(&pendingLandmarks[0].ibo, VK_NULL_HANDLE);
        pendingLandmarks.erase(pendingLandmarks.begin() + 0);
    }
    gpuSetDestroy(&gpuAgents);
    while (!pendingAgents.empty()) {
        if (pendingAgents[0].cmd) vulkanTransientFinish(pendingAgents[0].cmd);
        if (pendingAgents[0].ibo.buf)
            vulkanDestroyBuffer(&pendingAgents[0].ibo, VK_NULL_HANDLE);
        pendingAgents.erase(pendingAgents.begin() + 0);
    }
    while (!retiredGlobalUploads.empty()) {
        RetiredGlobalUpload& retired = retiredGlobalUploads[0];
        vulkanTransientFinish(retired.cmd);
        if (retired.ibo.buf) vulkanDestroyBuffer(&retired.ibo, VK_NULL_HANDLE);
        retiredGlobalUploads.erase(retiredGlobalUploads.begin() + 0);
    }
    while (!retiredIbos.empty()) {
        vulkanDestroyBuffer(&retiredIbos[0], VK_NULL_HANDLE);
        retiredIbos.erase(retiredIbos.begin() + 0);
    }
    variants.clear();
    rebuildVariantLookup();
    rowAtlas.clear();
    rowHasAtlas.clear();
    utils::threadUnlock(&uploadLock);
    // Reap the garbage registered above (finished transient commands, their
    // staging buffers, retired IBOs): the engine's teardown cleanup may not
    // run again before vkDestroyDevice.
    vulkanCleanupGarbage();
    vulkanDestroyPipe(&pipe);
    vulkanDestroyPipe(&prepassPipe);
    vulkanDestroyPipe(&shadowPipe);
    vulkanDestroyPipe(&impostorPipe);
    vulkanDestroyPipe(&impostorShadowPipe);
    vulkanDestroyPipe(&impostorPrepassPipe);
}}  // namespace engine

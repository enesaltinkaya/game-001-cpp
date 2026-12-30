#include "renderer/vulkan/pass/heightmap_terrain/VulkanHeightmapTerrainPass.h"
#include "events/Events.h"
#include "renderer/Renderer.h"
#include "renderer/texture/TextureManager.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"
#include "renderer/vulkan/resources/VulkanDesc.h"
#include "renderer/vulkan/resources/VulkanFrameResources.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "renderer/vulkan/utils/VulkanUtils.h"
#include "ecs/system/camera/CameraComponent.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include "ecs/system/transform/TransformComponent.h"
#include "thread/Thread.h"

namespace engine {

VulkanHeightmapTerrainPass vulkanHeightmapTerrainPass;

VulkanHeightmapTerrainPass::VulkanHeightmapTerrainPass() : System("heightmap_terrain") {}

// ── Push constants ────────────────────────────────────────────────────────
// Layout must match the GLSL `HeightmapPC` (tile vec4, flags vec4).
// The depth prepass pipe declares a smaller (2-vec4) block in its own
// pipeline — that is fine: each pipeline validates push constants against
// its own stage declarations only.
typedef struct HeightmapTerrainPushConstants {
    float tileOriginX;
    float tileOriginZ;
    float tileSizeMeters;
    float gridSegments;
    float heightScale; // 1.0 (heights are already final metres)
    float texDim;      // HEIGHTMAP_TEX (512)
    float wireFrame;   // 0/1 (scene pipe only)
    float debugHeightRamp; // 0/1 (scene pipe only)
} HeightmapTerrainPushConstants;

// ── State ─────────────────────────────────────────────────────────────────

static VulkanPipe scenePipe;
static VulkanPipe sceneWireFramePipe;
static VulkanPipe prepassPipe;
static VulkanPipe riverScenePipe;
static VulkanPipe riverPrepassPipe;

// Descriptor-set layout used by the pipeline layouts (set1 = height).
// The height texture is the only per-tile descriptor; per-tile descriptor
// sets are created separately with an identical structure and bound at draw
// time.
static VulkanDesc layoutHeightDesc;

static bool wireFrameEnabled       = false;
static bool debugHeightRampEnabled = false;
static bool terrainDefaultsSet     = false;

#define HEIGHTMAP_PASS_UPLOADS_PER_FRAME 3 // GPU uploads budgeted per frame

// Heights stay f32 end to end (CPU grid -> R32F texture): R32F linear
// filtering is guaranteed by core Vulkan, so there is no driver format
// probing and no f16 conversion.  Costs 1 MB/tile vs 512 KB for R16F —
// accepted (the 5x5 window's VRAM budget covers it).
static const VkFormat heightFormat = VK_FORMAT_R32_SFLOAT;

// Lattice tessellation of the corner VBO/IBO (uniform for every ring, see
// heightmapRingSegments). A per-ring segment ladder would need per-ring
// corner data instead of one shared VBO/IBO pair.
static const i32 LATTICE_SEG = 255;

typedef struct HeightmapCornerVertex {
    float pos[3];
    float normal[3];
    float wetness; // 0 on the terrain lattice; river-bed vertices carry the corridor blend
    float waterY;  // river water surface height; unused on the terrain lattice
} HeightmapCornerVertex;

// Both vertex layouts are bound by the same pipeline binding (stride below).
static_assert(sizeof(HeightmapCornerVertex) == sizeof(HeightmapRiverVertex),
              "terrain lattice and river corridor must share the vertex layout");

static VulkanBuffer latticeIbo;
static u32 latticeIdxCount = 0;

// River-only high-resolution corridor mesh and its pending upload.
static VulkanBuffer riverVbo;
static VulkanBuffer riverIbo;
static u32 riverIndexCount = 0;
static bool riverUploaded = false;
static utils::Thread riverUploadLock = {.mutex = PTHREAD_MUTEX_INITIALIZER};
static std::vector<HeightmapRiverVertex> pendingRiverVertices;
static std::vector<u32> pendingRiverIndices;
static bool pendingRiverClear = false;

// Bilinear fetch of the CPU height grid in TEXEL SPACE (s in [0, dim-1],
// texel centres at integers), replicating the linear sampler's spec formula
// (1-t)*S(u) + t*S(u+1) per axis. Within 1 ulp of the R32F texture the GPU
// samples, so the lifted surface matches the old implicit-lattice surface
// to float noise.
static float latticeBilinear(const float* grid, u32 dim, float sx, float sy) {
    float lim = (float)dim - 1.0f;
    if (sx < 0.0f) sx = 0.0f;
    if (sy < 0.0f) sy = 0.0f;
    if (sx > lim) sx = lim;
    if (sy > lim) sy = lim;
    i32 ix = (i32)sx;
    i32 iz = (i32)sy;
    if (ix > (i32)dim - 2) ix = (i32)dim - 2;
    if (iz > (i32)dim - 2) iz = (i32)dim - 2;
    float fx   = sx - (float)ix;
    float fy   = sy - (float)iz;
    const float* r0 = grid + (size_t)iz * dim;
    const float* r1 = r0 + dim;
    float h00 = r0[(u32)ix], h10 = r0[(u32)ix + 1];
    float h01 = r1[(u32)ix], h11 = r1[(u32)ix + 1];
    float x0  = (1.0f - fx) * h00 + fx * h10;
    float x1  = (1.0f - fx) * h01 + fx * h11;
    return (1.0f - fy) * x0 + fy * x1;
}

// Precompute the tile's render lattice: 256^2 world-space corners
// (pos + normal) that replicate, bit-for-bit in f32, what the old implicit
// vertex shader computed per corner (same cell math, same texel-centre
// addressing, same border-aware one-sided stencil normals). The render
// surface is thus geometry-identical; the VS becomes a thin transform.
static bool latticeIboEnsure(void) {
    if (latticeIbo.buf) return true;

    latticeIdxCount = 6u * (u32)LATTICE_SEG * (u32)LATTICE_SEG;
    std::vector<u32> idx(latticeIdxCount);
    u32* p = idx.data();
    const u32 cols = (u32)LATTICE_SEG + 1u;
    for (u32 pz = 0; pz < (u32)LATTICE_SEG; pz++) {
        for (u32 px = 0; px < (u32)LATTICE_SEG; px++) {
            u32 a = pz * cols + px; // (x, z)
            u32 b = a + 1;          // (x+1, z)
            u32 c = a + cols;        // (x, z+1)
            u32 d = c + 1;           // (x+1, z+1)
            *p++ = a; *p++ = c; *p++ = d;
            *p++ = a; *p++ = d; *p++ = b;
        }
    }

    latticeIbo = vulkanCreateGpuBuffer(
        "heightmap_lattice_ibo",
        (u64)latticeIdxCount * sizeof(u32),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    if (!latticeIbo.buf) {
        utils::warn("heightmapTerrain: lattice IBO creation failed");
        latticeIdxCount = 0;
        return false;
    }
    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanCopy(.cmd = cmd,
               .source.data = idx.data(),
               .target.buf  = &latticeIbo,
               .size        = (u32)(latticeIdxCount * sizeof(u32)));
    vulkanTransientEnd(cmd, 1);
    return true;
}

// Fill `corners` (256^2 HeightmapCornerVertex) from the tile's CPU height
// grid. Replicates the old VS float arithmetic corner-for-corner.
static void latticeBuildCorners(const HeightmapTileView* v, HeightmapCornerVertex* corners) {
    const u32   tex    = HEIGHTMAP_TEX;
    const float size   = v->sizeMeters;
    const float seg    = (float)LATTICE_SEG;
    const float cell   = size / seg;
    const float invTex = 1.0f / (float)tex;
    const float k      = 1.0f - invTex; // (TEX-1)/TEX
    const float cellTexel = size / ((float)tex - 1.0f);
    const float* g = v->heights;

    for (u32 pz = 0; pz <= (u32)LATTICE_SEG; pz++) {
        for (u32 px = 0; px <= (u32)LATTICE_SEG; px++) {
            HeightmapCornerVertex* o = corners + pz * ((u32)LATTICE_SEG + 1u) + px;

            float localX = (float)px * cell;
            float localZ = (float)pz * cell;

            // Texel-centre addressing, same formula as the old VS.
            float uvsX = (localX / size) * k + 0.5f * invTex;
            float uvsY = (localZ / size) * k + 0.5f * invTex;
            float sx = uvsX * (float)tex - 0.5f; // texel space
            float sy = uvsY * (float)tex - 0.5f;

            float h = latticeBilinear(g, tex, sx, sy);

            // Border-aware one-sided stencil (outward fetch would REPEAT-wrap
            // to the opposite tile edge): same logic as the old VS.
            float spanX = 2.0f * cellTexel;
            float spanZ = 2.0f * cellTexel;
            float hL, hR, hD, hU;
            if (uvsX < invTex) {
                hL = h;
                hR = latticeBilinear(g, tex, sx + 1.0f, sy);
                spanX = cellTexel;
            } else if (uvsX > 1.0f - invTex) {
                hR = h;
                hL = latticeBilinear(g, tex, sx - 1.0f, sy);
                spanX = cellTexel;
            } else {
                hL = latticeBilinear(g, tex, sx - 1.0f, sy);
                hR = latticeBilinear(g, tex, sx + 1.0f, sy);
            }
            if (uvsY < invTex) {
                hD = h;
                hU = latticeBilinear(g, tex, sx, sy + 1.0f);
                spanZ = cellTexel;
            } else if (uvsY > 1.0f - invTex) {
                hU = h;
                hD = latticeBilinear(g, tex, sx, sy - 1.0f);
                spanZ = cellTexel;
            } else {
                hD = latticeBilinear(g, tex, sx, sy - 1.0f);
                hU = latticeBilinear(g, tex, sx, sy + 1.0f);
            }

            float nx = (hL - hR) / spanX;
            float nz = (hD - hU) / spanZ;
            float inv = 1.0f / sqrtf(nx * nx + 1.0f + nz * nz);

            o->pos[0]    = v->originX + localX;
            o->pos[1]    = h;
            o->pos[2]    = v->originZ + localZ;
            o->normal[0] = nx * inv;
            o->normal[1] = inv;
            o->normal[2] = nz * inv;
            o->wetness   = 0.0f;
            o->waterY    = 0.0f;
        }
    }
}

// Per-tile GPU data (height texture + descriptor set).
// Managed on the main renderer thread; the CPU side (grids) lives in
// HeightmapTerrain.
typedef struct HeightmapGpuTile {
    bool         inUse;
    i32          tileX, tileZ;
    u64          readyStamp;
    VulkanImage  heightTex;
    VulkanDesc   heightDesc;
    VulkanBuffer cornerVbo; // (worldPos, normal) per lattice corner, 256^2
} HeightmapGpuTile;

static std::vector<HeightmapGpuTile> gpuTiles;
static HeightmapTerrain*       cachedHt = NULL;

// Descriptor pools of evicted tiles may still be referenced by in-flight
// command buffers, so destruction is deferred a few frames.
typedef struct DeferredDescDestroy {
    VulkanDesc desc;
    u32        framesLeft;
} DeferredDescDestroy;

static std::vector<DeferredDescDestroy> deferredDescs;

// ── Public API ────────────────────────────────────────────────────────────

bool vulkanHeightmapTerrainIsWireFrameEnabled(void) {
    return wireFrameEnabled;
}

void vulkanHeightmapTerrainSetWireFrameEnabled(bool enabled) {
    wireFrameEnabled = enabled;
}

bool vulkanHeightmapTerrainIsDebugHeightRampEnabled(void) {
    return debugHeightRampEnabled;
}

void vulkanHeightmapTerrainSetDebugHeightRampEnabled(bool enabled) {
    debugHeightRampEnabled = enabled;
}

// ── Helpers ───────────────────────────────────────────────────────────────

static bool aabbOutsideFrustum(const vec3 min, const vec3 max, vec4* planes) {
    for (i32 i = 0; i < 6; i++) {
        vec4 p = {planes[i][0], planes[i][1], planes[i][2], planes[i][3]};
        vec3 positive = {
            p[0] >= 0.0f ? max[0] : min[0],
            p[1] >= 0.0f ? max[1] : min[1],
            p[2] >= 0.0f ? max[2] : min[2],
        };
        if ((p[0] * positive[0]) + (p[1] * positive[1]) + (p[2] * positive[2]) + p[3] < 0.0f) return true;
    }
    return false;
}

static void setTerrainDefaults(void) {
    if (terrainDefaultsSet) return;

    Texture* grassAlbedo = getTextureByName("images/terrain/grass_default/albedo.ktx2");
    Texture* grassNormal = getTextureByName("images/terrain/grass_default/normal.ktx2");
    Texture* cliffAlbedo = getTextureByName("images/terrain/cliff_side_default/albedo.ktx2");
    Texture* cliffNormal = getTextureByName("images/terrain/cliff_side_default/normal.ktx2");

    vulkanResourceSetTerrainDefaults(grassAlbedo ? grassAlbedo->id : 0,
                                     grassNormal ? grassNormal->id : 0,
                                     cliffAlbedo ? cliffAlbedo->id : 0,
                                     cliffNormal ? cliffNormal->id : 0);

    // Climate blend textures (workstream A).  The per-world biome colour /
    // climate textures are registered by the game at world load; the shared
    // snow / sand default albedos live in the engine pak and never change.
    Texture* snowAlbedo = getTextureByName("images/terrain/snow_default/albedo.ktx2");
    Texture* sandAlbedo = getTextureByName("images/terrain/sand_default/albedo.ktx2");
    vulkanResourceSetTerrainSnowSand(snowAlbedo ? snowAlbedo->id : 0,
                                     sandAlbedo ? sandAlbedo->id : 0);

    terrainDefaultsSet = true;
}

// ── Pipeline management ───────────────────────────────────────────────────

// Terrain scene and depth-prepass vertices carry (pos, normal, wetness,
// waterY); the river-bed corridor uses the same 32-byte vertex layout, so one
// binding description serves both.  The prepass needs wetness too so it
// discards the exact same zero-blend fragments as the scene shader.
static VkVertexInputAttributeDescription terrainSceneAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
    {.location = 2, .binding = 0, .format = VK_FORMAT_R32_SFLOAT,       .offset = 24},
    {.location = 3, .binding = 0, .format = VK_FORMAT_R32_SFLOAT,       .offset = 28},
};
static VkVertexInputAttributeDescription terrainPrepassAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
    {.location = 2, .binding = 0, .format = VK_FORMAT_R32_SFLOAT,       .offset = 24},
    {.location = 3, .binding = 0, .format = VK_FORMAT_R32_SFLOAT,       .offset = 28},
};
static VkVertexInputBindingDescription terrainVertexBinding = {
    .binding   = 0,
    .stride    = sizeof(HeightmapCornerVertex),
    .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
};

static void recreatePipelines(void) {
    if (scenePipe.pipe) vulkanDestroyPipe(&scenePipe);
    if (sceneWireFramePipe.pipe) vulkanDestroyPipe(&sceneWireFramePipe);
    if (prepassPipe.pipe) vulkanDestroyPipe(&prepassPipe);
    if (riverScenePipe.pipe) vulkanDestroyPipe(&riverScenePipe);
    if (riverPrepassPipe.pipe) vulkanDestroyPipe(&riverPrepassPipe);

    if (layoutHeightDesc.set) vulkanDestroyDesc(&layoutHeightDesc);
    layoutHeightDesc = vulkanCreateDesc(.name = "heightmap_layout_height", .combinedImageSamplers = 1);

    scenePipe = vulkanCreatePipe(
        .name                 = "heightmap_terrain",
        .vs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain.vert.spv",
        .fs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain.frag.spv",
        .set1                 = &layoutHeightDesc,
        .vertexAttributes     = terrainSceneAttrs,
        .vertexAttributeCount = 4,
        .vertexBindings       = &terrainVertexBinding,
        .vertexBindingCount   = 1,
        .colorFormat1         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat3         = VK_FORMAT_R8G8B8A8_UNORM,
        .colorFormat4         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .depthTestOnly        = 1,
        .clearColor1          = {0, 0, 0, 0}, .clearColor1Enabled = 1,
        .clearColor2          = {0, 0, 0, 0}, .clearColor2Enabled = 1,
        .clearColor3          = {0, 0, 0, 0}, .clearColor3Enabled = 1,
        .clearColor4          = {0, 0, 0, 0}, .clearColor4Enabled = 1,
        .noCull               = 1);

    sceneWireFramePipe = vulkanCreatePipe(
        .name                 = "heightmap_terrain_wireframe",
        .vs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain.vert.spv",
        .fs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain.frag.spv",
        .set1                 = &layoutHeightDesc,
        .vertexAttributes     = terrainSceneAttrs,
        .vertexAttributeCount = 4,
        .vertexBindings       = &terrainVertexBinding,
        .vertexBindingCount   = 1,
        .colorFormat1         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat3         = VK_FORMAT_R8G8B8A8_UNORM,
        .colorFormat4         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .wireFrame            = 1,
        .clearColor1          = {0, 0, 0, 0}, .clearColor1Enabled = 0,
        .clearColor2          = {0, 0, 0, 0}, .clearColor2Enabled = 0,
        .clearColor3          = {0, 0, 0, 0}, .clearColor3Enabled = 0,
        .clearColor4          = {0, 0, 0, 0}, .clearColor4Enabled = 0);

    // Depth/velocity pre-pass pipe: same lattice, writes depth + velocity +
    // view-normal XY (called inside VulkanDepthPass' render pass).
    prepassPipe = vulkanCreatePipe(
        .name                 = "heightmap_terrain_depth_prepass",
        .vs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain_depth.vert.spv",
        .fs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain_depth.frag.spv",
        .set1                 = &layoutHeightDesc,
        .vertexAttributes     = terrainPrepassAttrs,
        .vertexAttributeCount = 4,
        .vertexBindings       = &terrainVertexBinding,
        .vertexBindingCount   = 1,
        .colorFormat1         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SNORM,
        .depthFormat          = VK_FORMAT_D32_SFLOAT);

    // River corridor pipes share the terrain shaders and vertex layout.
    // LESS_OR_EQUAL lets the deeper fine bed replace the coarse lattice
    // inside the river footprint while still depth-resolving overlapping
    // corridor triangles: plain ALWAYS let later triangles overwrite nearer
    // ones arbitrarily at grazing angles, producing sawtooth bank teeth.
    // The prepass owns the depth write; the scene pipe only compares (no
    // write) so the prepass depth stays intact for later scene passes and
    // the azgaar_river manual depth test.
    riverScenePipe = vulkanCreatePipe(
        .name                 = "heightmap_river_bed_scene",
        .vs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain.vert.spv",
        .fs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain.frag.spv",
        .set1                 = &layoutHeightDesc,
        .vertexAttributes     = terrainSceneAttrs,
        .vertexAttributeCount = 4,
        .vertexBindings       = &terrainVertexBinding,
        .vertexBindingCount   = 1,
        .colorFormat1         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat3         = VK_FORMAT_R8G8B8A8_UNORM,
        .colorFormat4         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .depthCompareOp       = VK_COMPARE_OP_LESS_OR_EQUAL,
        .depthTestOnly        = 1,
        .noCull               = 1);
    riverPrepassPipe = vulkanCreatePipe(
        .name                 = "heightmap_river_bed_depth_prepass",
        .vs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain_depth.vert.spv",
        .fs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain_depth.frag.spv",
        .set1                 = &layoutHeightDesc,
        .vertexAttributes     = terrainPrepassAttrs,
        .vertexAttributeCount = 4,
        .vertexBindings       = &terrainVertexBinding,
        .vertexBindingCount   = 1,
        .colorFormat1         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SNORM,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .depthCompareOp       = VK_COMPARE_OP_LESS_OR_EQUAL,
        .noCull               = 1);
}

static void swapchainCreated(void*) {
    recreatePipelines();
}

void vulkanHeightmapTerrainSetRiverMesh(const void* vertices, u32 vertexCount,
                                        const void* indices, u32 indexCount) {
    utils::threadLock(&riverUploadLock);
    pendingRiverClear = false;
    pendingRiverVertices.assign(static_cast<const HeightmapRiverVertex*>(vertices),
                                static_cast<const HeightmapRiverVertex*>(vertices) + vertexCount);
    pendingRiverIndices.assign(static_cast<const u32*>(indices),
                               static_cast<const u32*>(indices) + indexCount);
    utils::threadUnlock(&riverUploadLock);
}

void vulkanHeightmapTerrainClearRiverMesh(void) {
    utils::threadLock(&riverUploadLock);
    pendingRiverClear = true;
    pendingRiverVertices.clear();
    pendingRiverIndices.clear();
    utils::threadUnlock(&riverUploadLock);
}

// ── GPU tile cache ────────────────────────────────────────────────────────

static void heightmapGpuTileDestroy(HeightmapGpuTile* e) {
    if (e->heightTex.img) vulkanDestroyImage(&e->heightTex, VK_NULL_HANDLE);
    if (e->cornerVbo.buf) vulkanDestroyBuffer(&e->cornerVbo, VK_NULL_HANDLE);
    if (e->heightDesc.set) {
        deferredDescs.push_back((DeferredDescDestroy{.desc = e->heightDesc, .framesLeft = 3}));
        e->heightDesc = VulkanDesc{};
    }
    *e = HeightmapGpuTile{};
}

static void heightmapPassReset(void) {
    if (riverVbo.buf) vulkanDestroyBuffer(&riverVbo, VK_NULL_HANDLE);
    if (riverIbo.buf) vulkanDestroyBuffer(&riverIbo, VK_NULL_HANDLE);
    riverIndexCount = 0u;
    riverUploaded = false;
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        if (gpuTiles[i].inUse) heightmapGpuTileDestroy(&gpuTiles[i]);
    }
    gpuTiles.clear();
}

static void uploadRiverPending(void) {
    utils::threadLock(&riverUploadLock);
    bool hasClear = pendingRiverClear;
    bool hasData = !pendingRiverVertices.empty() && !pendingRiverIndices.empty();
    if (!hasClear && !hasData) {
        utils::threadUnlock(&riverUploadLock);
        return;
    }

    const HeightmapRiverVertex* vertices = hasData ? pendingRiverVertices.data() : nullptr;
    const u32* indices = hasData ? pendingRiverIndices.data() : nullptr;
    u32 vertexCount = hasData ? static_cast<u32>(pendingRiverVertices.size()) : 0u;
    u32 indexCount = hasData ? static_cast<u32>(pendingRiverIndices.size()) : 0u;
    if (hasData) {
        pendingRiverVertices.clear();
        pendingRiverIndices.clear();
    }
    pendingRiverClear = false;
    utils::threadUnlock(&riverUploadLock);

    if (hasClear) {
        utils::threadLock(&riverUploadLock);
        if (riverVbo.buf) vulkanDestroyBuffer(&riverVbo, VK_NULL_HANDLE);
        if (riverIbo.buf) vulkanDestroyBuffer(&riverIbo, VK_NULL_HANDLE);
        riverIndexCount = 0u;
        riverUploaded = false;
        utils::threadUnlock(&riverUploadLock);
        return;
    }
    if (!vertices || !indices) return;

    VulkanBuffer vbo = vulkanCreateGpuBuffer(
        "heightmap_river_bed_vbo", (u64)vertexCount * sizeof(HeightmapRiverVertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    VulkanBuffer ibo = vulkanCreateGpuBuffer(
        "heightmap_river_bed_ibo", (u64)indexCount * sizeof(u32),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    if (!vbo.buf || !ibo.buf) {
        if (vbo.buf) vulkanDestroyBuffer(&vbo, VK_NULL_HANDLE);
        if (ibo.buf) vulkanDestroyBuffer(&ibo, VK_NULL_HANDLE);
        return;
    }

    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanCopy(.cmd = cmd, .source.data = (void*)vertices, .target.buf = &vbo,
               .size = static_cast<u32>(vertexCount * sizeof(HeightmapRiverVertex)));
    vulkanCopy(.cmd = cmd, .source.data = (void*)indices, .target.buf = &ibo,
               .size = static_cast<u32>(indexCount * sizeof(u32)));
    vulkanTransientEnd(cmd, 1);

    utils::threadLock(&riverUploadLock);
    if (riverVbo.buf) vulkanDestroyBuffer(&riverVbo, VK_NULL_HANDLE);
    if (riverIbo.buf) vulkanDestroyBuffer(&riverIbo, VK_NULL_HANDLE);
    riverVbo = vbo;
    riverIbo = ibo;
    riverIndexCount = indexCount;
    riverUploaded = true;
    static bool riverUploadLogged = false;
    if (!riverUploadLogged) {
        riverUploadLogged = true;
        utils::info("heightmap river bed uploaded: %u vertices, %u indices", vertexCount, indexCount);
    }
    utils::threadUnlock(&riverUploadLock);
}

// Upload one tile's CPU height grid to the GPU (R32F) and (re)bind the
// entry's descriptor set. The CPU height grid is f32 and the texture is R32F,
// so the grid pointer is copied straight to the image (no staging buffer of
// our own, no conversion).  The copy is recorded into the FRAME command buffer
// (preUpdate runs after vulkanSwapchainBegin), not into a transient command
// whose fence the main thread would wait on: the copy executes in queue order
// before the terrain / depth prepass draws that sample the image, and the CPU
// never stalls behind a GPU that is busy rendering the trees.
static bool heightmapPassUploadTile(HeightmapGpuTile* e, const HeightmapTileView* v) {
    static int hitchOn = -1;
    if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != NULL;
    double hitchT0 = utils::nanos();

    // preUpdate runs after vulkanSwapchainBegin(), so vulkan.currentCmd is the
    // frame's command buffer.  Everything below is recorded into it (see the
    // comment above the function): no transient command, no fence wait.
    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd) return false;  // no frame command buffer yet: retry next frame

    const u32   tex = HEIGHTMAP_TEX;
    const size_t n  = (size_t)tex * tex;

    VulkanImage heightImg = vulkanCreateImage(
        .name   = utils::strtmp("heightmap_height_%d_%d", v->tileX, v->tileZ),
        .format = heightFormat,
        .usage  = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        .width  = (int)tex,
        .height = (int)tex);
    // NOTE: deliberately pooled (no .noPool). The per-tile descriptor set is all
    // the terrain pass itself needs, but the grass pass samples these heights
    // bindlessly (it generates tufts camera-centred, so it must be able to pick
    // the tile covering an arbitrary point) and reads the pool index through
    // heightmapTerrainSnapshotGpuTiles().
    if (!heightImg.img) {
        utils::warn("heightmapTerrain: height image creation failed tile(%d,%d)", v->tileX, v->tileZ);
        return false;
    }

    // Corner VBO (pos+normal per lattice corner) — same heights as the
    // texture, precomputed on the CPU so the VS no longer enumerates the
    // implicit lattice or re-fetches up to 5 texels per vertex.
    if (!latticeIboEnsure()) {
        vulkanDestroyImage(&heightImg, VK_NULL_HANDLE);
        return false;
    }
    const u32 cornerCount = ((u32)LATTICE_SEG + 1u) * ((u32)LATTICE_SEG + 1u);
    static std::vector<HeightmapCornerVertex> cornerScratch;
    cornerScratch.resize(cornerCount);
    latticeBuildCorners(v, cornerScratch.data());

    VulkanBuffer vbo = vulkanCreateGpuBuffer(
        utils::strtmp("heightmap_cornervbo_%d_%d", v->tileX, v->tileZ),
        (u64)cornerCount * sizeof(HeightmapCornerVertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    if (!vbo.buf) {
        utils::warn("heightmapTerrain: corner VBO creation failed tile(%d,%d)", v->tileX, v->tileZ);
        vulkanDestroyImage(&heightImg, VK_NULL_HANDLE);
        return false;
    }

    if (!e->heightDesc.set) {
        e->heightDesc = vulkanCreateDesc(.name = "heightmap_height_set", .combinedImageSamplers = 1);
    }

    // Record both copies into the frame command buffer.  They execute in queue
    // order before the terrain / depth prepass draws that bind them.
    vulkanTransition(cmd, &heightImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd,
               .source.data = (void*)v->heights,
               .target.img  = &heightImg,
               .size        = (u32)(n * sizeof(float)));
    vulkanTransition(cmd, &heightImg, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd,
               .source.data = cornerScratch.data(),
               .target.buf  = &vbo,
               .size        = (u32)(cornerCount * sizeof(HeightmapCornerVertex)));
    vulkanUpdateDesc(&e->heightDesc, VULKAN_BINDING_COMBINED_IMAGE_SAMPLER, &heightImg, 0, 0);

    if (hitchOn)
        utils::info("HITCH: heightmap upload tile(%d,%d) record %.1f ms (frame cmd, no fence wait)",
                    v->tileX,
                    v->tileZ,
                    (utils::nanos() - hitchT0) / 1e6);

    e->cornerVbo    = vbo;
    e->heightTex    = heightImg;
    e->tileX        = v->tileX;
    e->tileZ        = v->tileZ;
    e->readyStamp   = v->readyStamp;
    e->inUse        = true;
    return true;
}

static bool gpuTileHasView(const HeightmapGpuTile* e, const HeightmapTileView* v) {
    return e->inUse && e->tileX == v->tileX && e->tileZ == v->tileZ && e->readyStamp == v->readyStamp;
}

static bool gpuTileMatchesAnyView(const HeightmapGpuTile* e, const HeightmapTileView* views, u32 count) {
    for (u32 j = 0; j < count; j++) {
        if (e->inUse && e->tileX == views[j].tileX && e->tileZ == views[j].tileZ &&
            e->readyStamp == views[j].readyStamp) {
            return true;
        }
    }
    return false;
}

static HeightmapGpuTile* gpuTileAcquireFree(void) {
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        if (!gpuTiles[i].inUse) return &gpuTiles[i];
    }
    return NULL;
}

// ── Frame entry: cache maintenance + budgeted uploads ────────────────────

void VulkanHeightmapTerrainPass::preUpdate() {
    if (vulkan.skipFrame) return;
    uploadRiverPending();

    // Tick deferred descriptor destruction (pools must survive in-flight
    // command buffers; 3 frames is well past the GPU queue depth).
    for (i32 i = (i32)static_cast<i32>(deferredDescs.size()) - 1; i >= 0; i--) {
        if (deferredDescs[i].framesLeft > 1) {
            deferredDescs[i].framesLeft--;
        } else {
            vulkanDestroyDesc(&deferredDescs[i].desc);
            deferredDescs[(u32)i] = deferredDescs.back();
            deferredDescs.pop_back();
        }
    }

    HeightmapTerrain* ht = heightmapTerrainGetActive();

    if (cachedHt && ht != cachedHt) {
        heightmapPassReset();
        cachedHt = NULL;
    }
    if (!ht || !ht->initialized) {
        if (cachedHt) {
            heightmapPassReset();
            cachedHt = NULL;
        }
        return;
    }

    if (cachedHt != ht) {
        cachedHt  = ht;
        u32 cap   = ht->windowSize * ht->windowSize;
        if (gpuTiles.size() < cap) {
            while (gpuTiles.size() < cap) gpuTiles.push_back(HeightmapGpuTile{});
        }
    }

    if (!scenePipe.pipe) recreatePipelines();
    setTerrainDefaults();

    u32 snapCap = static_cast<i32>(gpuTiles.size());
    if (snapCap == 0) return;
    std::vector<HeightmapTileView> views(snapCap);
    u32 viewCount           = heightmapTerrainSnapshotTiles(ht, views.data(), snapCap);
    if (viewCount == 0) {
        return;
    }

    // 1) Drop cache entries whose tile left the window or was regenerated.
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        if (gpuTiles[i].inUse && !gpuTileMatchesAnyView(&gpuTiles[i], views.data(), viewCount)) {
            heightmapGpuTileDestroy(&gpuTiles[i]);
        }
    }

    // 2) Upload tiles the cache is missing, nearest to the camera first so
    // the visible ring fills before the distant window edge.
    Entity* cameraEntity = cameraGetEntity();
    float anchorX = 0.0f, anchorZ = 0.0f;
    if (cameraEntity) {
        Transform* t = getComponent(cameraEntity->scene, Transform, cameraEntity->id);
        if (t) {
            anchorX = t->pos[0];
            anchorZ = t->pos[2];
        }
    }
    i32 anchorTileX = (i32)floorf(anchorX / ht->tileSizeMeters);
    i32 anchorTileZ = (i32)floorf(anchorZ / ht->tileSizeMeters);

    // Stable insertion sort by (Manhattan ring, view order); n <= 25.
    for (u32 i = 1; i < viewCount; i++) {
        HeightmapTileView key = views[i];
        i32 kdx = key.tileX - anchorTileX;
        if (kdx < 0) kdx = -kdx;
        i32 kdz = key.tileZ - anchorTileZ;
        if (kdz < 0) kdz = -kdz;
        i32 kx = kdx + kdz;
        i32 j  = (i32)i - 1;
        for (; j >= 0; j--) {
            i32 dx = views[j].tileX - anchorTileX;
            if (dx < 0) dx = -dx;
            i32 dz = views[j].tileZ - anchorTileZ;
            if (dz < 0) dz = -dz;
            if (dx + dz <= kx) break;
            views[j + 1] = views[j];
        }
        views[j + 1] = key;
    }

    u32 budget = HEIGHTMAP_PASS_UPLOADS_PER_FRAME;
    for (u32 j = 0; j < viewCount && budget > 0; j++) {
        bool        have    = false;
        for (u32 i = 0; i < gpuTiles.size(); i++) {
            if (gpuTileHasView(&gpuTiles[i], &views[j])) {
                have = true;
                break;
            }
        }
        if (have) continue;

        HeightmapGpuTile* e = gpuTileAcquireFree();
        if (!e) break; // pool exhausted (shouldn't happen: cap = window^2)
        if (heightmapPassUploadTile(e, &views[j])) {
            budget--;
            utils::info("heightmapTerrain: uploaded GPU textures for tile(%d,%d) stamp=%llu",
                 views[j].tileX,
                 views[j].tileZ,
                 (unsigned long long)views[j].readyStamp);
        } else {
            // Keep retrying next frame; do not consume budget.
        }
    }
}

// ── GPU tile cache access for direct height-field consumers ────────────

u32 heightmapTerrainSnapshotGpuTiles(HeightmapGpuTileInfo* out, u32 cap) {
    if (!out || cap == 0) return 0;

    HeightmapTerrain* ht = heightmapTerrainGetActive();
    if (!ht || !ht->initialized) return 0;

    u32 n = 0;
    for (u32 i = 0; i < gpuTiles.size() && n < cap; i++) {
        const HeightmapGpuTile* e = &gpuTiles[i];
        if (!e->inUse || !e->heightTex.img) continue;

        out[n].heightIndex = (u32)e->heightTex.sampledPoolIndex;
        out[n].originX     = (float)e->tileX * ht->tileSizeMeters;
        out[n].originZ     = (float)e->tileZ * ht->tileSizeMeters;
        out[n].sizeMeters  = ht->tileSizeMeters;
        n++;
    }
    return n;
}

static void heightmapPassDrawRiver(VulkanCommand* cmd, VulkanPipe* pipe) {
    if (getenv("ENGINE_RIVER_BED_OFF")) return;
    if (!riverUploaded || !riverVbo.buf || !riverIbo.buf || riverIndexCount == 0u) return;
    if (!pipe || !pipe->pipe) return;

    // The shared fragment shader declares set1/binding0 for the coarse-lattice
    // height discard.  The corridor pipe matches that layout, so bind any
    // resident tile's height descriptor (the corridor's pc.flags.x == 0 means
    // the fragment shader never samples it).
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        if (gpuTiles[i].inUse && gpuTiles[i].heightDesc.set) {
            vulkanBindDesc(cmd, pipe, &gpuTiles[i].heightDesc, 1);
            break;
        }
    }

    vulkanBindPipe(cmd, pipe);
    vulkanBindVertex(cmd, &riverVbo, 0, NULL, 0, NULL, 0);
    vulkanBindIndex(cmd, &riverIbo, 0, VK_INDEX_TYPE_UINT32);
    HeightmapTerrainPushConstants pc = {
        .tileOriginX = 0.0f, .tileOriginZ = 0.0f,
        .tileSizeMeters = 2048.0f, .gridSegments = 255.0f,
        .heightScale = 0.0f, .texDim = 512.0f,
        .wireFrame = getenv("ENGINE_RIVER_BED_DEBUG_COLOR") ? 1.0f : 0.0f, .debugHeightRamp = 0.0f,
    };
    vulkanPush(cmd, pipe, sizeof(pc), &pc);
    vkCmdDrawIndexed(cmd->cmd, riverIndexCount, 1, 0, 0, 0);
    renderer.drawCalls++;
    renderer.instanceCount++;
    renderer.triangleCount += riverIndexCount / 3u;
}

// ── Scene pass ────────────────────────────────────────────────────────────

// Uniform tessellation: every visible tile is drawn with the same
// 255-segment lattice — exactly the physics heightfield's sample spacing
// (256 samples over 255 intervals = 8.03 m cells on a 2048 m tile) — so the
// rendered surface is the SAME bilinear surface the character controller
// walks on at every distance, and adjacent tiles emit bit-identical border
// vertices (same lattice rate + shared border texels): watertight, no
// cracks, no LOD pinning, no transition meshes.
//
// NOTE: a per-ring segment ladder (255/64/32) cracks at every ring
// boundary. Both tiles sample the same continuous height surface, but
// their border POLYLINES — chords over 8 m vs 32/64 m spans — are different
// curves, and the wedge between them shows up as a gap (T-junction crack).
// Making that watertight needs per-edge graded tessellation matched to each
// neighbour's ring; until then the uniform lattice trades vertex throughput
// (25 x ~130 k tris) for a seam-free surface.
static i32 heightmapRingSegments(i32 ring) {
    (void)ring;
    return LATTICE_SEG;
}

static void heightmapPassDrawTiles(VulkanCommand* cmd,
                                   VulkanPipe*      pipe,
                                   const HeightmapTerrain* ht,
                                   const Camera* camera,
                                   i32 camTileX,
                                   i32 camTileZ,
                                   char wireFrame,
                                   char debugRamp) {
    const vec4* planes = (const vec4*)camera->cameraUbo.frustumPlanes;

    vulkanBindPipe(cmd, pipe);
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        HeightmapGpuTile* e = &gpuTiles[i];
        if (!e->inUse) continue;

        i32 dx = e->tileX - camTileX;
        if (dx < 0) dx = -dx;
        i32 dz = e->tileZ - camTileZ;
        if (dz < 0) dz = -dz;
        i32 ring = dx > dz ? dx : dz;
        if (ring > 2) continue;

        i32 seg = heightmapRingSegments(ring);

        vec3 bmin = {e->tileX * ht->tileSizeMeters, -80.0f, e->tileZ * ht->tileSizeMeters};
        vec3 bmax = {bmin[0] + ht->tileSizeMeters, 2560.0f, bmin[2] + ht->tileSizeMeters};
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)planes)) continue;

        HeightmapTerrainPushConstants pc = {
            .tileOriginX     = (float)e->tileX * ht->tileSizeMeters,
            .tileOriginZ     = (float)e->tileZ * ht->tileSizeMeters,
            .tileSizeMeters  = ht->tileSizeMeters,
            .gridSegments    = (float)seg,
            .heightScale     = 1.0f,
            .texDim          = (float)HEIGHTMAP_TEX,
            .wireFrame       = (float)wireFrame,
            .debugHeightRamp = (float)debugRamp,
        };

        vulkanBindDesc(cmd, pipe, &e->heightDesc, 1);
        vulkanPush(cmd, pipe, sizeof(pc), &pc);
        vulkanBindVertex(cmd, &e->cornerVbo, 0, NULL, 0, NULL, 0);
        vulkanBindIndex(cmd, &latticeIbo, 0, VK_INDEX_TYPE_UINT32);
        vulkanDrawIndexed(cmd, 3 * 2 * seg * seg, 1);

        renderer.drawCalls++;
        renderer.instanceCount++;
        renderer.triangleCount += 2u * (u32)seg * (u32)seg;
    }
}

void VulkanHeightmapTerrainPass::update() {
    if (vulkan.skipFrame) {
        utils::warn("heightmapTerrain: skipFrame");
        return;
    }

    HeightmapTerrain* ht = heightmapTerrainGetActive();
    if (!ht || !ht->initialized) return;
    if (!scenePipe.pipe) recreatePipelines();
    if (static_cast<i32>(gpuTiles.size()) == 0) return;

    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd) {
        utils::warn("heightmapTerrain: no currentCmd");
        return;
    }

    Entity* cameraEntity = cameraGetEntity();
    Camera* camera       = cameraEntity ? getComponent(cameraEntity->scene, Camera, cameraEntity->id) : NULL;
    if (!camera) {
        utils::warn("heightmapTerrain: no camera entity");
        return;
    }

    VulkanImage* sceneColor     = vulkanFrameResourcesGetSceneColor();
    VulkanImage* normals        = vulkanFrameResourcesGetNormals();
    VulkanImage* material       = vulkanFrameResourcesGetMaterial();
    VulkanImage* albedo         = vulkanFrameResourcesGetAlbedo();
    VulkanImage* depthImage     = vulkanFrameResourcesGetDepth();
    if (!sceneColor || !normals || !material || !albedo || !depthImage) return;

    Transform* cameraTransform = getComponent(cameraEntity->scene, Transform, cameraEntity->id);
    if (!cameraTransform) return;
    i32 camTileX = (i32)floorf(cameraTransform->pos[0] / ht->tileSizeMeters);
    i32 camTileZ = (i32)floorf(cameraTransform->pos[2] / ht->tileSizeMeters);

    vulkanBeginRender(.cmd     = cmd,
                      .pipe    = &scenePipe,
                      .color1  = sceneColor,
                      .color2  = normals,
                      .color3  = material,
                      .color4  = albedo,
                      .depth   = depthImage);

    vulkanViewport(cmd, 0, sceneColor->extent.height, sceneColor->extent.width,
                   -((i32)sceneColor->extent.height));
    vulkanScissor(cmd, 0, 0, sceneColor->extent.width, sceneColor->extent.height);

    heightmapPassDrawTiles(cmd,
                           &scenePipe,
                           ht,
                           camera,
                           camTileX,
                           camTileZ,
                           0,
                           debugHeightRampEnabled ? 1 : 0);
    // Replace the coarse lattice with the high-resolution river corridor
    // inside the river footprint.  ALWAYS depth compare lets the deeper fine
    // bed win over the coarse 8 m lattice (GREATER_OR_EQUAL rejected it);
    // props/player are drawn after this so they still occlude the corridor.
    heightmapPassDrawRiver(cmd, &riverScenePipe);

    if (wireFrameEnabled && sceneWireFramePipe.pipe) {
        heightmapPassDrawTiles(cmd,
                               &sceneWireFramePipe,
                               ht,
                               camera,
                               camTileX,
                               camTileZ,
                               1,
                               debugHeightRampEnabled ? 1 : 0);
    }

    vulkanEndRender(cmd);
}

// ── Depth/velocity pre-pass hook (called by VulkanDepthPass) ─────────────

void vulkanHeightmapTerrainDrawPrepass(void) {
    HeightmapTerrain* ht = heightmapTerrainGetActive();
    if (!ht || !ht->initialized || !prepassPipe.pipe) return;
    if (static_cast<i32>(gpuTiles.size()) == 0) return;

    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd) return;

    Entity* cameraEntity = cameraGetEntity();
    Camera* camera       = cameraEntity ? getComponent(cameraEntity->scene, Camera, cameraEntity->id) : NULL;
    if (!camera) return;

    Transform* cameraTransform = getComponent(cameraEntity->scene, Transform, cameraEntity->id);
    if (!cameraTransform) return;
    i32 camTileX = (i32)floorf(cameraTransform->pos[0] / ht->tileSizeMeters);
    i32 camTileZ = (i32)floorf(cameraTransform->pos[2] / ht->tileSizeMeters);

    const vec4* planes = (const vec4*)camera->cameraUbo.frustumPlanes;

    vulkanBindPipe(cmd, &prepassPipe);
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        HeightmapGpuTile* e = &gpuTiles[i];
        if (!e->inUse) continue;

        i32 dx = e->tileX - camTileX;
        if (dx < 0) dx = -dx;
        i32 dz = e->tileZ - camTileZ;
        if (dz < 0) dz = -dz;
        i32 ring = dx > dz ? dx : dz;
        if (ring > 2) continue;

        i32 seg = heightmapRingSegments(ring);

        vec3 bmin = {e->tileX * ht->tileSizeMeters, -80.0f, e->tileZ * ht->tileSizeMeters};
        vec3 bmax = {bmin[0] + ht->tileSizeMeters, 2560.0f, bmin[2] + ht->tileSizeMeters};
        if (aabbOutsideFrustum(bmin, bmax, (vec4*)planes)) continue;

        HeightmapTerrainPushConstants pc = {
            .tileOriginX     = (float)e->tileX * ht->tileSizeMeters,
            .tileOriginZ     = (float)e->tileZ * ht->tileSizeMeters,
            .tileSizeMeters  = ht->tileSizeMeters,
            .gridSegments    = (float)seg,
            .heightScale     = 1.0f,
            .texDim          = (float)HEIGHTMAP_TEX,
            .wireFrame       = 0.0f,
            .debugHeightRamp = 0.0f,
        };

        vulkanBindDesc(cmd, &prepassPipe, &e->heightDesc, 1);
        vulkanPush(cmd, &prepassPipe, sizeof(pc), &pc);
        vulkanBindVertex(cmd, &e->cornerVbo, 0, NULL, 0, NULL, 0);
        vulkanBindIndex(cmd, &latticeIbo, 0, VK_INDEX_TYPE_UINT32);
        vulkanDrawIndexed(cmd, 3 * 2 * seg * seg, 1);

        renderer.drawCalls++;
        renderer.instanceCount++;
        renderer.triangleCount += 2u * (u32)seg * (u32)seg;
    }
    // Write the high-resolution river bed into the depth/velocity attachments
    // so downstream passes (contact shadows, HiZ, water depth sampling) see
    // the same fine bed the scene pass draws.
    heightmapPassDrawRiver(cmd, &riverPrepassPipe);
}

// ── Lifecycle ─────────────────────────────────────────────────────────────

void VulkanHeightmapTerrainPass::added() {
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipelines();
}

void VulkanHeightmapTerrainPass::removed() {
    heightmapPassReset();
    gpuTiles.clear();
    for (u32 i = 0; i < deferredDescs.size(); i++) vulkanDestroyDesc(&deferredDescs[i].desc);
    deferredDescs.clear();

    vulkanDestroyPipe(&scenePipe);
    vulkanDestroyPipe(&sceneWireFramePipe);
    vulkanDestroyPipe(&prepassPipe);
    vulkanDestroyPipe(&riverScenePipe);
    vulkanDestroyPipe(&riverPrepassPipe);
    if (layoutHeightDesc.set) vulkanDestroyDesc(&layoutHeightDesc);
    if (latticeIbo.buf) vulkanDestroyBuffer(&latticeIbo, VK_NULL_HANDLE);
    cachedHt = NULL;
}}  // namespace engine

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

#include <atomic>
#include <cassert>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>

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

// Descriptor-set layout used by the pipeline layouts (set1 = height).
// The height texture is the only per-tile descriptor; per-tile descriptor
// sets are created separately with an identical structure and bound at draw
// time.
static VulkanDesc layoutHeightDesc;

static bool wireFrameEnabled       = false;
static bool debugHeightRampEnabled = false;
static bool terrainDefaultsSet     = false;

// Loading-screen prewarm source (upload-only: never drives streaming or draws).
static HeightmapTerrain* prewarmHt = nullptr;
static float prewarmAnchorX        = 0.0f;
static float prewarmAnchorZ        = 0.0f;

void vulkanHeightmapTerrainPrewarm(HeightmapTerrain* ht, float anchorX, float anchorZ) {
    prewarmHt      = ht;
    prewarmAnchorX = anchorX;
    prewarmAnchorZ = anchorZ;
}

#define HEIGHTMAP_PASS_UPLOADS_PER_FRAME 3 // tile jobs queued per frame

// Heights stay f32 end to end (CPU grid -> R32F texture): R32F linear
// filtering is guaranteed by core Vulkan, so there is no driver format
// probing and no f16 conversion.  Costs 1 MB/tile vs 512 KB for R16F —
// accepted (the 5x5 window's VRAM budget covers it).
static const VkFormat heightFormat = VK_FORMAT_R32_SFLOAT;

// Lattice tessellation of the corner VBO/IBO (uniform for every ring, see
// heightmapRingSegments). A per-ring segment ladder would need per-ring
// corner data instead of one shared VBO/IBO pair.
static const i32 LATTICE_SEG = 511;

typedef struct HeightmapCornerVertex {
    float pos[3];
    float normal[3];
} HeightmapCornerVertex;

static VulkanBuffer latticeIbo;
static u32 latticeIdxCount = 0;
static std::mutex latticeIboMutex;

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

// Precompute the tile's render lattice: 512^2 world-space corners
// (pos + normal) that replicate, bit-for-bit in f32, what the old implicit
// vertex shader computed per corner (same cell math, same texel-centre
// addressing, same border-aware one-sided stencil normals). The render
// surface is thus geometry-identical; the VS becomes a thin transform.
static bool latticeIboEnsure(void) {
    std::lock_guard lock(latticeIboMutex);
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

// Fill `corners` (512^2 HeightmapCornerVertex) from the tile's CPU height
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
        }
    }
}

// Per-tile GPU data (height texture + descriptor set).
// Managed on the main renderer thread; the CPU side (grids) lives in
// HeightmapTerrain.
typedef struct HeightmapGpuTile {
    bool          inUse;
    i32           tileX, tileZ;
    u64           readyStamp;
    VulkanImage*  heightTex = nullptr;
    VulkanDesc*   heightDesc = nullptr;
    VulkanBuffer* cornerVbo = nullptr; // (worldPos, normal) per lattice corner, 512^2
} HeightmapGpuTile;

static std::vector<HeightmapGpuTile> gpuTiles;
static HeightmapTerrain*       cachedHt = NULL;

// Descriptor pools of evicted tiles may still be referenced by in-flight
// command buffers, so destruction is deferred a few frames.
typedef struct DeferredDescDestroy {
    VulkanDesc* desc;
    u32         framesLeft;
} DeferredDescDestroy;

static std::vector<DeferredDescDestroy> deferredDescs;

struct HeightmapUploadJob {
    u64 generation = 0;
    i32 tileX = 0, tileZ = 0;
    u64 readyStamp = 0;
    float originX = 0.0f, originZ = 0.0f, sizeMeters = 0.0f;
    std::vector<float> heights;

    // These pointers are transferred to gpuTiles only after the copy fence.
    VulkanImage*  heightTex = nullptr;
    VulkanDesc*   heightDesc = nullptr;
    VulkanBuffer* cornerVbo = nullptr;
    VulkanCommand* cmd = nullptr;
    bool commandFinished = false;
    bool failed = false;
    std::atomic<bool> done{false};
};
using HeightmapUploadJobPtr = std::shared_ptr<HeightmapUploadJob>;

static constexpr size_t HEIGHTMAP_UPLOAD_MAX_PENDING = 8;
static std::mutex heightmapUploadMutex;
static std::condition_variable heightmapUploadCond;
static std::deque<HeightmapUploadJobPtr> heightmapUploadQueue;
static std::vector<HeightmapUploadJobPtr> heightmapUploadJobs; // render thread only
static utils::Thread* heightmapUploadWorker = nullptr;
static bool heightmapUploadWorkerRunning = false;
static std::atomic<bool> heightmapUploadStopRequested{false};
static std::atomic<u64> heightmapUploadGeneration{1};

static void heightmapUploadInvalidate(void);
static void* heightmapUploadThreadMain(void* _);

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

// Terrain scene and depth-prepass vertices carry (pos, normal).
static VkVertexInputAttributeDescription terrainSceneAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
};
static VkVertexInputAttributeDescription terrainPrepassAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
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

    if (layoutHeightDesc.set) vulkanDestroyDesc(&layoutHeightDesc);
    layoutHeightDesc = vulkanCreateDesc(.name = "heightmap_layout_height", .combinedImageSamplers = 1);

    scenePipe = vulkanCreatePipe(
        .name                 = "heightmap_terrain",
        .vs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain.vert.spv",
        .fs                   = "shaders/pass/heightmap_terrain/spv/heightmap_terrain.frag.spv",
        .set1                 = &layoutHeightDesc,
        .vertexAttributes     = terrainSceneAttrs,
        .vertexAttributeCount = 2,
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
        .vertexAttributeCount = 2,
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
        .vertexAttributeCount = 2,
        .vertexBindings       = &terrainVertexBinding,
        .vertexBindingCount   = 1,
        .colorFormat1         = VK_FORMAT_R16G16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R16G16_SNORM,
        .depthFormat          = VK_FORMAT_D32_SFLOAT);
}

static void swapchainCreated(void*) {
    recreatePipelines();
}

// ── GPU tile cache ────────────────────────────────────────────────────────

static void heightmapPassDestroyImage(VulkanImage* image) {
    if (!image) return;
    const bool onHeap = image->onHeap;
    if (image->img) {
        vulkanDestroyImage(image, VK_NULL_HANDLE);
    } else {
        utils::stringDestroy(&image->name);
        if (onHeap) delete image;
    }
    if (!onHeap) delete image;
}

static void heightmapPassDestroyBuffer(VulkanBuffer* buffer) {
    if (!buffer) return;
    if (buffer->buf || buffer->virtualBlock) vulkanDestroyBuffer(buffer, VK_NULL_HANDLE);
    delete buffer;
}

static void heightmapPassDestroyDesc(VulkanDesc* desc) {
    if (!desc) return;
    if (desc->set || desc->pool || desc->layout) vulkanDestroyDesc(desc);
    delete desc;
}

static void heightmapGpuTileDestroy(HeightmapGpuTile* e) {
    heightmapPassDestroyImage(e->heightTex);
    heightmapPassDestroyBuffer(e->cornerVbo);
    if (e->heightDesc) {
        deferredDescs.push_back((DeferredDescDestroy{.desc = e->heightDesc, .framesLeft = 3}));
    }
    *e = HeightmapGpuTile{};
}

static void heightmapPassReset(void) {
    heightmapUploadInvalidate();
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        if (gpuTiles[i].inUse) heightmapGpuTileDestroy(&gpuTiles[i]);
    }
    gpuTiles.clear();
}

// Upload jobs own their CPU snapshot and Vulkan resources. The worker records
// copies into a transient command buffer; the render thread adopts them only
// after the upload fence signals.
static void heightmapUploadJobDestroyResources(HeightmapUploadJob* job) {
    // Call only after the upload fence has completed or the device is idle.
    assert(!job->cmd);
    heightmapPassDestroyImage(job->heightTex);
    heightmapPassDestroyBuffer(job->cornerVbo);
    heightmapPassDestroyDesc(job->heightDesc);
    job->heightTex = nullptr;
    job->heightDesc = nullptr;
    job->cornerVbo = nullptr;
}

// Runs on the terrain upload worker. All heavy CPU generation and Vulkan
// resource/command recording stays off the render thread.
static void heightmapUploadProcessJob(const HeightmapUploadJobPtr& job) {
    static int hitchOn = -1;
    if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != NULL;
    double hitchT0 = utils::nanos();

    const u32 tex = HEIGHTMAP_TEX;
    const size_t n = (size_t)tex * tex;
    const u32 cornerCount = ((u32)LATTICE_SEG + 1u) * ((u32)LATTICE_SEG + 1u);
    std::vector<HeightmapCornerVertex> corners(cornerCount);
    HeightmapTileView view = {
        .tileX      = job->tileX,
        .tileZ      = job->tileZ,
        .readyStamp = job->readyStamp,
        .originX    = job->originX,
        .originZ    = job->originZ,
        .sizeMeters = job->sizeMeters,
        .heights    = job->heights.data(),
    };
    latticeBuildCorners(&view, corners.data());

    auto fail = [&](const char* message) {
        utils::warn("heightmapTerrain: %s tile(%d,%d)", message, job->tileX, job->tileZ);
        heightmapUploadJobDestroyResources(job.get());
        job->failed = true;
    };

    if (!latticeIboEnsure()) {
        fail("lattice IBO creation failed");
        return;
    }

    job->heightTex = new VulkanImage(vulkanCreateImage(
        .name   = utils::strtmp("heightmap_height_%d_%d", job->tileX, job->tileZ),
        .format = heightFormat,
        .usage  = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        .width  = (int)tex,
        .height = (int)tex));
    // Deliberately pooled: grass samples these heights bindlessly.
    if (!job->heightTex->img) {
        fail("height image creation failed");
        return;
    }

    job->cornerVbo = new VulkanBuffer(vulkanCreateGpuBuffer(
        utils::strtmp("heightmap_cornervbo_%d_%d", job->tileX, job->tileZ),
        (u64)cornerCount * sizeof(HeightmapCornerVertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT));
    if (!job->cornerVbo->buf) {
        fail("corner VBO creation failed");
        return;
    }

    job->heightDesc = new VulkanDesc(vulkanCreateDesc(.name = "heightmap_height_set", .combinedImageSamplers = 1));
    if (!job->heightDesc->set) {
        fail("height descriptor creation failed");
        return;
    }

    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanTransition(cmd, job->heightTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd,
               .source.data = (void*)job->heights.data(),
               .target.img  = job->heightTex,
               .size        = (u32)(n * sizeof(float)));
    vulkanTransition(cmd, job->heightTex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd,
               .source.data = corners.data(),
               .target.buf  = job->cornerVbo,
               .size        = (u32)(cornerCount * sizeof(HeightmapCornerVertex)));
    vulkanUpdateDesc(job->heightDesc, VULKAN_BINDING_COMBINED_IMAGE_SAMPLER, job->heightTex, 0, 0);

    job->cmd = cmd;
    vulkanTransientEndAsync(cmd);

    if (hitchOn)
        utils::info("HITCH: heightmap upload tile(%d,%d) prepare+record %.1f ms (worker, async)",
                    job->tileX,
                    job->tileZ,
                    (utils::nanos() - hitchT0) / 1e6);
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

static bool heightmapUploadHasJob(const HeightmapTileView* v) {
    const u64 generation = heightmapUploadGeneration.load(std::memory_order_acquire);
    for (const HeightmapUploadJobPtr& job : heightmapUploadJobs) {
        if (job->generation == generation && job->tileX == v->tileX &&
            job->tileZ == v->tileZ && job->readyStamp == v->readyStamp) {
            return true;
        }
    }
    return false;
}

static bool heightmapUploadEnqueue(const HeightmapTerrain* ht, const HeightmapTileView* v) {
    if (heightmapUploadStopRequested.load(std::memory_order_acquire) ||
        heightmapUploadJobs.size() >= HEIGHTMAP_UPLOAD_MAX_PENDING) {
        return false;
    }

    auto job = std::make_shared<HeightmapUploadJob>();
    job->generation = heightmapUploadGeneration.load(std::memory_order_acquire);
    job->tileX = v->tileX;
    job->tileZ = v->tileZ;
    job->readyStamp = v->readyStamp;
    job->originX = v->originX;
    job->originZ = v->originZ;
    job->sizeMeters = v->sizeMeters;
    // Own a stamp-checked snapshot: tile views are invalidated on eviction.
    job->heights.resize((size_t)HEIGHTMAP_TEX * HEIGHTMAP_TEX);
    if (!heightmapTerrainCopyTileView(ht, v, job->heights.data())) return false;

    {
        std::lock_guard lock(heightmapUploadMutex);
        if (heightmapUploadStopRequested.load(std::memory_order_acquire) ||
            heightmapUploadGeneration.load(std::memory_order_acquire) != job->generation ||
            heightmapUploadJobs.size() >= HEIGHTMAP_UPLOAD_MAX_PENDING) {
            return false;
        }
        heightmapUploadJobs.push_back(job);
        heightmapUploadQueue.push_back(job);
        if (!heightmapUploadWorkerRunning) {
            heightmapUploadWorkerRunning = true;
            heightmapUploadWorker = utils::threadNew(heightmapUploadThreadMain, nullptr);
        }
    }
    heightmapUploadCond.notify_one();
    return true;
}

static void heightmapUploadInvalidate(void) {
    heightmapUploadGeneration.fetch_add(1, std::memory_order_acq_rel);
    heightmapUploadCond.notify_all();
}

static void* heightmapUploadThreadMain(void* _) {
    (void)_;
    utils::threadSetName("heightmapUpload");

    for (;;) {
        HeightmapUploadJobPtr job;
        {
            std::unique_lock lock(heightmapUploadMutex);
            heightmapUploadCond.wait(lock, [] {
                return heightmapUploadStopRequested.load(std::memory_order_acquire) ||
                       !heightmapUploadQueue.empty();
            });
            if (heightmapUploadQueue.empty()) {
                if (heightmapUploadStopRequested.load(std::memory_order_acquire)) break;
                continue;
            }
            job = heightmapUploadQueue.front();
            heightmapUploadQueue.pop_front();
            if (heightmapUploadStopRequested.load(std::memory_order_acquire) ||
                job->generation != heightmapUploadGeneration.load(std::memory_order_acquire)) {
                job->done.store(true, std::memory_order_release);
                continue;
            }
        }

        heightmapUploadProcessJob(job);
        job->done.store(true, std::memory_order_release);
    }
    return nullptr;
}

static bool heightmapUploadViewMatches(const HeightmapUploadJob* job,
                                       const HeightmapTileView* views,
                                       u32 viewCount) {
    for (u32 i = 0; i < viewCount; i++) {
        if (views[i].tileX == job->tileX && views[i].tileZ == job->tileZ &&
            views[i].readyStamp == job->readyStamp) {
            return true;
        }
    }
    return false;
}

// Render-thread completion and adoption. No fence wait is performed here.
static void heightmapUploadCollect(const HeightmapTileView* views, u32 viewCount) {
    const u64 generation = heightmapUploadGeneration.load(std::memory_order_acquire);
    for (size_t i = 0; i < heightmapUploadJobs.size();) {
        HeightmapUploadJobPtr job = heightmapUploadJobs[i];
        if (!job->done.load(std::memory_order_acquire)) {
            i++;
            continue;
        }
        if (job->cmd && !job->commandFinished) {
            if (vkGetFenceStatus(vulkan.device, job->cmd->fence) != VK_SUCCESS) {
                i++;
                continue;
            }
            vulkanTransientFinish(job->cmd);
            job->cmd = nullptr;
            job->commandFinished = true;
        }

        const bool wanted = job->generation == generation && !job->failed &&
                            heightmapUploadViewMatches(job.get(), views, viewCount);
        if (!wanted) {
            heightmapUploadJobDestroyResources(job.get());
            heightmapUploadJobs.erase(heightmapUploadJobs.begin() + i);
            continue;
        }

        HeightmapGpuTile* e = gpuTileAcquireFree();
        if (!e) {
            // Keep the completed job for the next frame rather than losing it.
            i++;
            continue;
        }
        e->heightTex = job->heightTex;
        job->heightTex = nullptr;
        e->heightDesc = job->heightDesc;
        job->heightDesc = nullptr;
        e->cornerVbo = job->cornerVbo;
        job->cornerVbo = nullptr;
        e->tileX = job->tileX;
        e->tileZ = job->tileZ;
        e->readyStamp = job->readyStamp;
        e->inUse = true;
        utils::info("heightmapTerrain: uploaded GPU textures for tile(%d,%d) stamp=%llu",
                    job->tileX,
                    job->tileZ,
                    (unsigned long long)job->readyStamp);
        heightmapUploadJobs.erase(heightmapUploadJobs.begin() + i);
    }
}

static void heightmapUploadShutdown(void) {
    utils::Thread* worker = nullptr;
    bool hadWork = false;
    {
        std::lock_guard lock(heightmapUploadMutex);
        heightmapUploadStopRequested.store(true, std::memory_order_release);
        worker = heightmapUploadWorker;
        hadWork = !heightmapUploadJobs.empty() || !heightmapUploadQueue.empty();
    }
    heightmapUploadCond.notify_all();

    if (worker) {
        utils::threadJoin(worker);
        utils::threadDestroy(worker);
    }
    {
        std::lock_guard lock(heightmapUploadMutex);
        heightmapUploadWorker = nullptr;
        heightmapUploadWorkerRunning = false;
    }

    // The worker is joined, so no new submissions can race this drain.
    if (worker || hadWork) vulkanWaitIdle("heightmap upload shutdown");
    for (HeightmapUploadJobPtr& job : heightmapUploadJobs) {
        if (job->cmd) {
            vulkanTransientFinish(job->cmd);
            job->cmd = nullptr;
            job->commandFinished = true;
        }
        heightmapUploadJobDestroyResources(job.get());
    }
    heightmapUploadJobs.clear();
    {
        std::lock_guard lock(heightmapUploadMutex);
        heightmapUploadQueue.clear();
    }
}

// ── Frame entry: cache maintenance + budgeted uploads ────────────────────

void VulkanHeightmapTerrainPass::preUpdate() {
    if (vulkan.skipFrame) return;

    // Tick deferred descriptor destruction (pools must survive in-flight
    // command buffers; 3 frames is well past the GPU queue depth).
    for (i32 i = (i32)static_cast<i32>(deferredDescs.size()) - 1; i >= 0; i--) {
        if (deferredDescs[i].framesLeft > 1) {
            deferredDescs[i].framesLeft--;
        } else {
            heightmapPassDestroyDesc(deferredDescs[i].desc);
            deferredDescs[(u32)i] = deferredDescs.back();
            deferredDescs.pop_back();
        }
    }

    HeightmapTerrain* activeHt = heightmapTerrainGetActive();
    HeightmapTerrain* ht       = activeHt ? activeHt : prewarmHt;

    if (cachedHt && ht != cachedHt) {
        heightmapPassReset();
        cachedHt = NULL;
    }
    if (!ht || !ht->initialized) {
        if (cachedHt) {
            heightmapPassReset();
            cachedHt = NULL;
        }
        heightmapUploadCollect(nullptr, 0);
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
    if (snapCap == 0) {
        heightmapUploadCollect(nullptr, 0);
        return;
    }
    std::vector<HeightmapTileView> views(snapCap);
    u32 viewCount           = heightmapTerrainSnapshotTiles(ht, views.data(), snapCap);
    if (viewCount == 0) {
        heightmapUploadCollect(nullptr, 0);
        return;
    }

    // 1) Drop cache entries whose tile left the window or was regenerated.
    for (u32 i = 0; i < gpuTiles.size(); i++) {
        if (gpuTiles[i].inUse && !gpuTileMatchesAnyView(&gpuTiles[i], views.data(), viewCount)) {
            heightmapGpuTileDestroy(&gpuTiles[i]);
        }
    }

    heightmapUploadCollect(views.data(), viewCount);
    if (viewCount == 0) return;

    // 2) Queue tiles the cache is missing, nearest to the camera first so
    // the visible ring fills before the distant window edge. During loading
    // prewarm there is no gameplay camera yet; use the spawn anchor instead.
    float anchorX = 0.0f, anchorZ = 0.0f;
    if (activeHt) {
        Entity* cameraEntity = cameraGetEntity();
        if (cameraEntity) {
            Transform* t = getComponent(cameraEntity->scene, Transform, cameraEntity->id);
            if (t) {
                anchorX = t->pos[0];
                anchorZ = t->pos[2];
            }
        }
    } else {
        anchorX = prewarmAnchorX;
        anchorZ = prewarmAnchorZ;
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
        bool have = false;
        for (u32 i = 0; i < gpuTiles.size(); i++) {
            if (gpuTileHasView(&gpuTiles[i], &views[j])) {
                have = true;
                break;
            }
        }
        if (have || heightmapUploadHasJob(&views[j])) continue;
        if (!heightmapUploadEnqueue(ht, &views[j])) break;
        budget--;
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
        if (!e->inUse || !e->heightTex || !e->heightTex->img) continue;

        out[n].heightIndex = (u32)e->heightTex->sampledPoolIndex;
        out[n].originX     = (float)e->tileX * ht->tileSizeMeters;
        out[n].originZ     = (float)e->tileZ * ht->tileSizeMeters;
        out[n].sizeMeters  = ht->tileSizeMeters;
        n++;
    }
    return n;
}

// ── Scene pass ────────────────────────────────────────────────────────────

// Uniform tessellation: every visible tile is drawn with the same
// 511-segment lattice — exactly the physics heightfield's sample spacing
// (512 samples over 511 intervals = 4.01 m cells on a 2048 m tile) — so the
// rendered surface is the SAME bilinear surface the character controller
// walks on at every distance, and adjacent tiles emit bit-identical border
// vertices (same lattice rate + shared border texels): watertight, no
// cracks, no LOD pinning, no transition meshes.
//
// NOTE: a per-ring segment ladder (511/128/64) cracks at every ring
// boundary. Both tiles sample the same continuous height surface, but
// their border POLYLINES — chords over 4 m vs 16/32 m spans — are different
// curves, and the wedge between them shows up as a gap (T-junction crack).
// Making that watertight needs per-edge graded tessellation matched to each
// neighbour's ring; until then the uniform lattice trades vertex throughput
// (25 x ~522 k tris) for a seam-free surface.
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

        vulkanBindDesc(cmd, pipe, e->heightDesc, 1);
        vulkanPush(cmd, pipe, sizeof(pc), &pc);
        vulkanBindVertex(cmd, e->cornerVbo, 0, NULL, 0, NULL, 0);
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

        vulkanBindDesc(cmd, &prepassPipe, e->heightDesc, 1);
        vulkanPush(cmd, &prepassPipe, sizeof(pc), &pc);
        vulkanBindVertex(cmd, e->cornerVbo, 0, NULL, 0, NULL, 0);
        vulkanBindIndex(cmd, &latticeIbo, 0, VK_INDEX_TYPE_UINT32);
        vulkanDrawIndexed(cmd, 3 * 2 * seg * seg, 1);

        renderer.drawCalls++;
        renderer.instanceCount++;
        renderer.triangleCount += 2u * (u32)seg * (u32)seg;
    }
}

// ── Lifecycle ─────────────────────────────────────────────────────────────

void VulkanHeightmapTerrainPass::shutdown() {
    heightmapUploadShutdown();
}

void VulkanHeightmapTerrainPass::added() {
    heightmapUploadStopRequested.store(false, std::memory_order_release);
    heightmapUploadGeneration.fetch_add(1, std::memory_order_acq_rel);
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipelines();
}

void VulkanHeightmapTerrainPass::removed() {
    prewarmHt = nullptr;
    shutdown();
    heightmapPassReset();
    gpuTiles.clear();
    for (u32 i = 0; i < deferredDescs.size(); i++) heightmapPassDestroyDesc(deferredDescs[i].desc);
    deferredDescs.clear();

    vulkanDestroyPipe(&scenePipe);
    vulkanDestroyPipe(&sceneWireFramePipe);
    vulkanDestroyPipe(&prepassPipe);
    if (layoutHeightDesc.set) vulkanDestroyDesc(&layoutHeightDesc);
    if (latticeIbo.buf) vulkanDestroyBuffer(&latticeIbo, VK_NULL_HANDLE);
    cachedHt = NULL;
}}  // namespace engine

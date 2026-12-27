#include "renderer/vulkan/pass/azgaar_impostor/VulkanAzgaarImpostorPass.h"
#include "renderer/vulkan/pass/azgaar_impostor/ImpostorAtlas.h"

#include "events/Events.h"
#include "logger/Logger.h"
#include "renderer/Renderer.h"
#include "renderer/texture/TextureManager.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/barrier/VulkanBarrier.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "renderer/vulkan/utils/VulkanUtils.h"
#include "thread/Thread.h"
#include "Utils.h"

#include <atomic>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace engine {

VulkanAzgaarImpostorPass vulkanAzgaarImpostorPass;

VulkanAzgaarImpostorPass::VulkanAzgaarImpostorPass()
    : System("azgaar_impostor") {}

// Must match BakePush in azgaar_impostor_bake.{vert,frag} (std430).
typedef struct ImpostorBakePush {
    mat4  viewProjection;   // variant-local -> clip
    float center[4];        // xyz = variant AABB centre (local space)
    float viewFwdRadius[4]; // xyz = view forward (camera -> pivot), w = radius
    float roughness;
    float pad[3];
} ImpostorBakePush;
static_assert(sizeof(ImpostorBakePush) == 112, "ImpostorBakePush must match the shader layout");

// Must match DebugPush in azgaar_impostor_debug.frag (std430).
struct ImpostorDebugPush {
    u32 textureIndex;
    u32 channel;
    u32 pad0;
    u32 pad1;
};
static_assert(sizeof(ImpostorDebugPush) == 16, "ImpostorDebugPush must match the shader layout");

// ── State ─────────────────────────────────────────────────────────────────

static VulkanPipe bakePipe        = {};
static VulkanPipe debugPipeSrgb   = {};
static VulkanPipe debugPipeUnorm  = {};
static VulkanImage albedoAtlas    = {};
static VulkanImage normalAtlas    = {};
static VulkanImage depthRoughAtlas = {};
static VulkanImage bakeDepth      = {};
static VulkanImage debugOutSrgb   = {};
static VulkanImage debugOutUnorm  = {};
static u32 atlasGrid              = 0;
static u32 atlasTile              = 0;
static u32 debugImageSize         = 0;

struct ImpostorRequest {
    u32  species          = 0;
    u32  variant          = 0;
    u32  grid             = 3;
    u32  tile             = 96;
    u32  seed             = 0;
    u32  generatorVersion = 0;
    u32  budgetMb         = 64;
    bool debugUncompressed = false;
    char dumpPrefix[128]  = {};
};

static std::vector<ImpostorRequest> bakeRequests = {};
static utils::Thread bakeRequestLock = {.mutex = PTHREAD_MUTEX_INITIALIZER};

struct AtlasChannelUpload {
    const u8* bytes    = nullptr;
    u64 size           = 0;
    u64 dataBytes      = 0;
};

// Resolved atlases + memory accounting (render thread only).
static std::vector<ImpostorAtlasInfo> atlasRecords = {};
static u64 atlasTotalBytes  = 0;
static u64 atlasBudgetBytes = 64ull * 1024ull * 1024ull;
static bool bcFallbackLogged = false;

enum class ImpostorJobStage : u8 {
    GpuBake = 0,
    Encode  = 1,
};

struct ImpostorJob {
    ImpostorRequest req         = {};
    u32  levels                 = 0;
    u32  atlasSize              = 0;
    u32  pad                    = 0;
    u32  content                = 0;
    bool compress               = true;
    char meta[128]              = {};
    ImpostorCachePaths paths    = {};
    double jobStartMs           = 0.0;
    ImpostorJobStage stage      = ImpostorJobStage::GpuBake;

    // GPU bake phase
    VulkanCommand* gpuCmd       = nullptr;
    VulkanBuffer rbAlbedo       = {};
    VulkanBuffer rbNormal       = {};
    VulkanBuffer rbDepthRough   = {};
    u64  meshIndexCount         = 0;
    double submitMs             = 0.0;

    // CPU encode phase
    ImpostorAtlasCpu cpu        = {};
    ImpostorChannelEncode channels[3] = {};
    utils::Thread* worker       = nullptr;
    std::atomic<bool> workerDone = {false};
    bool ok                     = false;
    double encodeMs             = 0.0;
    double channelMs[3]         = {};
    u64 encodedBytes            = 0;
    bool cacheWriteFailed       = false;
};

static ImpostorJob* activeJob = nullptr;

// ── Request queue (game thread -> render thread) ──────────────────────────

void vulkanAzgaarImpostorRequestBake(ImpostorBakeParams params) {
    ImpostorRequest req = {};
    req.species = params.species;
    req.variant = params.variant;
    req.grid    = params.grid < 1u ? 1u : (params.grid > 16u ? 16u : params.grid);
    u32 tile    = params.tile < 4u ? 4u : (params.tile > 1024u ? 1024u : params.tile);
    tile        = (tile + 3u) & ~3u;  // BC block alignment: multiples of 4
    if (tile > 1024u) tile = 1024u;
    req.tile = tile;
    req.seed = params.seed;
    req.generatorVersion = params.generatorVersion;
    req.budgetMb = params.budgetMb == 0u ? 64u : params.budgetMb;
    req.debugUncompressed = params.debugUncompressed;
    if (params.dumpPrefix && *params.dumpPrefix) {
        snprintf(req.dumpPrefix, sizeof(req.dumpPrefix), "%s", params.dumpPrefix);
    }
    utils::threadLock(&bakeRequestLock);
    bakeRequests.push_back(req);
    utils::threadUnlock(&bakeRequestLock);
}

// ── Pipeline / atlas images ───────────────────────────────────────────────

static VkVertexInputBindingDescription bakeVertexBinding = {
    .binding   = 0,
    .stride    = sizeof(PropsVertex),
    .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
};
static VkVertexInputAttributeDescription bakeVertexAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
    {.location = 8, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = 24},
    {.location = 9, .binding = 0, .format = VK_FORMAT_R32_UINT, .offset = 32},
    {.location = 10, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 36},
};

static void recreateBakePipe(void) {
    if (bakePipe.pipe) vulkanDestroyPipe(&bakePipe);
    bakePipe = vulkanCreatePipe(
        .name                 = "azgaar_impostor_bake",
        .vs                   = "shaders/pass/azgaar_impostor/spv/azgaar_impostor_bake.vert.spv",
        .fs                   = "shaders/pass/azgaar_impostor/spv/azgaar_impostor_bake.frag.spv",
        .colorFormat1         = VK_FORMAT_R8G8B8A8_SRGB,
        .colorFormat2         = VK_FORMAT_R8G8B8A8_UNORM,
        .colorFormat3         = VK_FORMAT_R8G8B8A8_UNORM,
        .depthFormat          = VK_FORMAT_D32_SFLOAT,
        .clearColor1          = {0, 0, 0, 0},
        .clearColor2          = {0.5f, 0.5f, 0.5f, 0.0f},
        .clearColor3          = {1.0f, 0.0f, 0.0f, 0.0f},
        .clearDepth           = {1.0f, 0},
        .noCull               = 1, // two-sided foliage, like azgaar_props
        .clearColor1Enabled   = 1,
        .clearColor2Enabled   = 1,
        .clearColor3Enabled   = 1,
        .clearDepthEnabled    = 1,
        .depthCompareOp       = VK_COMPARE_OP_LESS,
        .vertexAttributes     = bakeVertexAttrs,
        .vertexAttributeCount = 5,
        .vertexBindings       = &bakeVertexBinding,
        .vertexBindingCount   = 1);
}

static void recreateDebugPipes(void) {
    if (debugPipeSrgb.pipe) vulkanDestroyPipe(&debugPipeSrgb);
    debugPipeSrgb = vulkanCreatePipe(
        .name               = "azgaar_impostor_debug_srgb",
        .vs                 = "shaders/pass/azgaar_impostor/spv/azgaar_impostor_debug.vert.spv",
        .fs                 = "shaders/pass/azgaar_impostor/spv/azgaar_impostor_debug.frag.spv",
        .colorFormat1       = VK_FORMAT_R8G8B8A8_SRGB,
        .clearColor1        = {0.0f, 0.0f, 0.0f, 1.0f},
        .noCull             = 1,
        .clearColor1Enabled = 1);
    if (debugPipeUnorm.pipe) vulkanDestroyPipe(&debugPipeUnorm);
    debugPipeUnorm = vulkanCreatePipe(
        .name               = "azgaar_impostor_debug_unorm",
        .vs                 = "shaders/pass/azgaar_impostor/spv/azgaar_impostor_debug.vert.spv",
        .fs                 = "shaders/pass/azgaar_impostor/spv/azgaar_impostor_debug.frag.spv",
        .colorFormat1       = VK_FORMAT_R8G8B8A8_UNORM,
        .clearColor1        = {0.0f, 0.0f, 0.0f, 1.0f},
        .noCull             = 1,
        .clearColor1Enabled = 1);
}

static void recreatePipes(void) {
    recreateBakePipe();
    recreateDebugPipes();
}

static void swapchainCreated(void*) {
    recreatePipes();
}

static void destroyDebugImages(void) {
    if (debugOutSrgb.img) {
        vulkanDestroyImage(&debugOutSrgb, nullptr);
        debugOutSrgb = VulkanImage{};
    }
    if (debugOutUnorm.img) {
        vulkanDestroyImage(&debugOutUnorm, nullptr);
        debugOutUnorm = VulkanImage{};
    }
    debugImageSize = 0;
}

static void destroyAtlasImages(void) {
    if (albedoAtlas.img) {
        vulkanDestroyImage(&albedoAtlas, nullptr);
        albedoAtlas = VulkanImage{};
    }
    if (normalAtlas.img) {
        vulkanDestroyImage(&normalAtlas, nullptr);
        normalAtlas = VulkanImage{};
    }
    if (depthRoughAtlas.img) {
        vulkanDestroyImage(&depthRoughAtlas, nullptr);
        depthRoughAtlas = VulkanImage{};
    }
    if (bakeDepth.img) {
        vulkanDestroyImage(&bakeDepth, nullptr);
        bakeDepth = VulkanImage{};
    }
    destroyDebugImages();
    atlasGrid = 0;
    atlasTile = 0;
}

static bool ensureAtlasImages(u32 grid, u32 tile) {
    if (albedoAtlas.img && atlasGrid == grid && atlasTile == tile) return true;

    destroyAtlasImages();
    const int size = static_cast<int>(grid * tile);
    albedoAtlas = vulkanCreateImage(.name   = "impostor_albedo_atlas",
                                    .format = VK_FORMAT_R8G8B8A8_SRGB,
                                    .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                    .width   = size,
                                    .height  = size,
                                    .noPool  = true);
    normalAtlas = vulkanCreateImage(.name   = "impostor_normal_atlas",
                                    .format = VK_FORMAT_R8G8B8A8_UNORM,
                                    .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                    .width   = size,
                                    .height  = size,
                                    .noPool  = true);
    depthRoughAtlas = vulkanCreateImage(.name   = "impostor_depth_rough_atlas",
                                        .format = VK_FORMAT_R8G8B8A8_UNORM,
                                        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                                  VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                        .width   = size,
                                        .height  = size,
                                        .noPool  = true);
    bakeDepth = vulkanCreateImage(.name   = "impostor_bake_depth",
                                  .format = VK_FORMAT_D32_SFLOAT,
                                  .usage  = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                  .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                                  .width  = size,
                                  .height = size,
                                  .noPool = true);
    if (!albedoAtlas.img || !normalAtlas.img || !depthRoughAtlas.img || !bakeDepth.img) {
        utils::warn("impostor bake: failed to create %ux%u atlas images (grid=%u tile=%u)",
                    grid * tile, grid * tile, grid, tile);
        destroyAtlasImages();
        return false;
    }
    atlasGrid = grid;
    atlasTile = tile;
    return true;
}

static bool ensureDebugImages(u32 size) {
    if (debugOutSrgb.img && debugImageSize == size) return true;
    destroyDebugImages();
    debugOutSrgb = vulkanCreateImage(.name   = "impostor_debug_out_srgb",
                                     .format = VK_FORMAT_R8G8B8A8_SRGB,
                                     .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                               VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                     .width  = static_cast<int>(size),
                                     .height = static_cast<int>(size),
                                     .noPool = true);
    debugOutUnorm = vulkanCreateImage(.name   = "impostor_debug_out_unorm",
                                      .format = VK_FORMAT_R8G8B8A8_UNORM,
                                      .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                                VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                      .width  = static_cast<int>(size),
                                      .height = static_cast<int>(size),
                                      .noPool = true);
    if (!debugOutSrgb.img || !debugOutUnorm.img) {
        utils::warn("impostor debug: failed to create %ux%u debug images", size, size);
        destroyDebugImages();
        return false;
    }
    debugImageSize = size;
    return true;
}

// ── Capture views ─────────────────────────────────────────────────────────

// Builds one orthographic view around the variant pivot.  `azimuthDeg` turns
// around the world Y axis, `elevationDeg` lifts the camera above the horizon.
// The camera sits 2*radius from the pivot looking along -toCam, and the ortho
// near/far planes are [radius, 3*radius] so the depth range covers the capture
// sphere exactly (0 at the near plane, 1 at the far plane).
static void bakeViewProjection(vec3 center,
                               float radius,
                               float azimuthDeg,
                               float elevationDeg,
                               mat4 outViewProj,
                               vec3 outFwd) {
    const float az = azimuthDeg * static_cast<float>(M_PI) / 180.0f;
    const float el = elevationDeg * static_cast<float>(M_PI) / 180.0f;
    const float ce = cosf(el);

    // Direction from the pivot toward the camera.
    vec3 toCam = {ce * sinf(az), sinf(el), ce * cosf(az)};
    vec3 fwd   = {};
    glm_vec3_negate_to(toCam, fwd);

    vec3 eye = {};
    glm_vec3_copy(center, eye);
    glm_vec3_muladds(toCam, 2.0f * radius, eye);

    vec3 up = {0.0f, 1.0f, 0.0f};
    mat4 view = {};
    mat4 proj = {};
    mat4 vp   = {};
    glm_look(eye, fwd, up, view);
    glm_ortho_rh_zo(-radius, radius, -radius, radius, radius, 3.0f * radius, proj);
    glm_mat4_mul(proj, view, vp);
    glm_mat4_copy(vp, outViewProj);
    glm_vec3_copy(fwd, outFwd);
}

// ── Atlas registry + memory accounting ────────────────────────────────────

static bool registerAtlas(const ImpostorRequest& req,
                          bool compressed,
                          u32 levels,
                          const AtlasChannelUpload channels[3],
                          ImpostorAtlasInfo* outInfo) {
    if (!outInfo) return false;
    *outInfo = ImpostorAtlasInfo{};

    const u64 bytes = channels[0].dataBytes + channels[1].dataBytes +
                      channels[2].dataBytes;

    i32 existing = -1;
    for (u32 i = 0; i < atlasRecords.size(); i++) {
        if (atlasRecords[i].species == req.species &&
            atlasRecords[i].variant == req.variant &&
            atlasRecords[i].grid == req.grid &&
            atlasRecords[i].tile == req.tile) {
            existing = static_cast<i32>(i);
            break;
        }
    }
    const u64 oldBytes = existing >= 0 ? atlasRecords[static_cast<u32>(existing)].bytes : 0;
    if (atlasTotalBytes - oldBytes + bytes > atlasBudgetBytes) {
        utils::warn("impostor atlas: budget exceeded for s%u v%u %ux%u@%u "
                    "(need %llu B, used %llu / %llu B) - skipping GPU upload",
                    req.species, req.variant, req.grid, req.grid, req.tile,
                    static_cast<unsigned long long>(bytes),
                    static_cast<unsigned long long>(atlasTotalBytes - oldBytes),
                    static_cast<unsigned long long>(atlasBudgetBytes));
        return false;
    }

    char preset[32];
    snprintf(preset, sizeof(preset), "%ux%u@%u", req.grid, req.grid, req.tile);
    const char* mode = compressed ? "bc" : "rgba";
    const char* channelNames[3] = {"albedo", "normal", "depth"};
    Texture* textures[3] = {};
    for (u32 c = 0; c < 3; c++) {
        if (!channels[c].bytes || channels[c].size == 0 || channels[c].dataBytes == 0) {
            utils::warn("impostor atlas: empty %s channel for s%u v%u %s",
                        channelNames[c], req.species, req.variant, preset);
            return false;
        }
        char name[256];
        snprintf(name, sizeof(name), "impostor/%u/%u/%s/%s/%s",
                 req.species, req.variant, preset, mode, channelNames[c]);
        textures[c] = createTextureFromData(name, channels[c].bytes,
                                            channels[c].size, "ktx2", false, false);
        if (!textures[c] || textures[c]->id < 0) {
            utils::warn("impostor atlas: texture upload failed for %s", name);
            return false;
        }
    }

    ImpostorAtlasInfo info = {};
    info.species = req.species;
    info.variant = req.variant;
    info.grid    = req.grid;
    info.tile    = req.tile;
    info.levels  = levels;
    info.albedoTextureId = static_cast<u32>(textures[0]->id);
    info.normalTextureId = static_cast<u32>(textures[1]->id);
    info.depthRoughTextureId = static_cast<u32>(textures[2]->id);
    info.bytes      = bytes;
    info.compressed = compressed;

    if (existing >= 0) {
        atlasTotalBytes -= oldBytes;
        atlasRecords[static_cast<u32>(existing)] = info;
    } else {
        atlasRecords.push_back(info);
    }
    atlasTotalBytes += bytes;
    *outInfo = info;

    utils::info("impostor atlas: s%u v%u %s %s %u mips, albedo=%llu B normal=%llu B depth=%llu B "
                "atlas=%llu B, total %llu / %llu B",
                req.species, req.variant, preset, compressed ? "BC7/BC5" : "RGBA8",
                levels,
                static_cast<unsigned long long>(channels[0].dataBytes),
                static_cast<unsigned long long>(channels[1].dataBytes),
                static_cast<unsigned long long>(channels[2].dataBytes),
                static_cast<unsigned long long>(bytes),
                static_cast<unsigned long long>(atlasTotalBytes),
                static_cast<unsigned long long>(atlasBudgetBytes));
    return true;
}

u64 vulkanAzgaarImpostorAtlasBytes(void) {
    return atlasTotalBytes;
}

u64 vulkanAzgaarImpostorBudgetBytes(void) {
    return atlasBudgetBytes;
}

bool vulkanAzgaarImpostorGetAtlas(u32 species, u32 variant, ImpostorAtlasInfo* out) {
    if (!out) return false;
    for (const ImpostorAtlasInfo& info : atlasRecords) {
        if (info.species == species && info.variant == variant) {
            *out = info;
            return true;
        }
    }
    return false;
}

// ── Debug dumps (ENGINE_AZGAAR_IMPOSTOR_DEBUG) ────────────────────────────

static void impostorWriteRgJpg(const char* path, const ImpostorMipChain& chain) {
    const u32 w = chain.width;
    const u32 h = chain.height;
    const std::vector<u8>& px = chain.base();
    std::vector<u8> rgb(static_cast<u64>(w) * h * 3u);
    const u64 pixels = static_cast<u64>(w) * h;
    for (u64 i = 0; i < pixels; i++) {
        rgb[i * 3u + 0u] = px[i * 2u + 0u];
        rgb[i * 3u + 1u] = px[i * 2u + 1u];
        rgb[i * 3u + 2u] = 0;
    }
    if (!stbi_write_jpg(path, static_cast<int>(w), static_cast<int>(h), 3, rgb.data(), 80)) {
        utils::warn("impostor debug: failed to write %s", path);
    }
}

static void impostorDumpRawAtlases(const ImpostorJob* job) {
    const ImpostorAtlasCpu& cpu = job->cpu;
    char path[512];
    snprintf(path, sizeof(path), "%s_s%u_v%u_albedo.jpg",
             job->req.dumpPrefix, job->req.species, job->req.variant);
    if (!stbi_write_jpg(path, static_cast<int>(cpu.albedo.width),
                        static_cast<int>(cpu.albedo.height), 4,
                        cpu.albedo.base().data(), 80)) {
        utils::warn("impostor debug: failed to write %s", path);
    }
    snprintf(path, sizeof(path), "%s_s%u_v%u_normal.jpg",
             job->req.dumpPrefix, job->req.species, job->req.variant);
    impostorWriteRgJpg(path, cpu.normal);
    snprintf(path, sizeof(path), "%s_s%u_v%u_depth.jpg",
             job->req.dumpPrefix, job->req.species, job->req.variant);
    impostorWriteRgJpg(path, cpu.depthRough);
}

// Samples one uploaded atlas texture through a fullscreen debug view, saves it
// as JPG and (when the CPU reference chain is available) logs the pixel error
// against the uncompressed source (compression noise measurement).
static void impostorDumpTexture(const ImpostorRequest& req,
                                const char* suffix,
                                u32 channel,
                                const Texture* texture,
                                u32 pipeChannel,
                                const ImpostorMipChain* ref,
                                u32 refComponents) {
    if (!texture || texture->id < 0) return;
    const u32 size = req.grid * req.tile;
    if (!ensureDebugImages(size)) return;
    VulkanImage* out = (pipeChannel == 0u) ? &debugOutSrgb : &debugOutUnorm;
    VulkanPipe* pipe = (pipeChannel == 0u) ? &debugPipeSrgb : &debugPipeUnorm;
    if (!pipe->pipe) return;

    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanTransition(cmd, out, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
    vulkanBeginRender(.cmd = cmd, .pipe = pipe, .color1 = out);
    vulkanViewport(cmd, 0, 0, static_cast<i32>(size), static_cast<i32>(size));
    vulkanScissor(cmd, 0, 0, static_cast<i32>(size), static_cast<i32>(size));
    vulkanBindPipe(cmd, pipe);
    ImpostorDebugPush pc = {static_cast<u32>(texture->id), channel, 0, 0};
    vulkanPush(cmd, pipe, sizeof(pc), &pc);
    vulkanDraw(cmd, 3, 1);
    vulkanEndRender(cmd);
    vulkanTransientEnd(cmd, true);

    char path[512];
    snprintf(path, sizeof(path), "%s_s%u_v%u_%s_tex.jpg",
             req.dumpPrefix, req.species, req.variant, suffix);
    vulkanSaveImage(out, path);

    if (!ref || ref->base().empty()) return;

    const u64 bytes = static_cast<u64>(size) * size * 4u;
    VulkanBuffer rb = vulkanCreateReadbackBuffer("impostor_debug_rb", bytes, 0);
    if (!rb.buf) return;
    VulkanCommand* rbCmd = vulkanTransientBegin();
    vulkanTransition(rbCmd, out, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = rbCmd, .source.img = out, .target.buf = &rb);
    vulkanBarrier(rbCmd, DEVICE_WRITE_TO_HOST_READ);
    vulkanTransition(rbCmd, out, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
    vulkanTransientEnd(rbCmd, true);

    const u8* decoded = static_cast<const u8*>(rb.vmaInfo.pMappedData);
    const u8* source  = ref->base().data();
    const u32 pixelCount = size * size;
    u64 absSum[4] = {0, 0, 0, 0};
    u64 sqSum     = 0;
    u32 maxAbs[4] = {0, 0, 0, 0};
    for (u32 i = 0; i < pixelCount; i++) {
        for (u32 c = 0; c < refComponents; c++) {
            const u32 d    = decoded[i * 4u + c];
            const u32 r    = source[i * refComponents + c];
            const u32 diff = d > r ? d - r : r - d;
            absSum[c] += diff;
            sqSum += static_cast<u64>(diff) * diff;
            if (diff > maxAbs[c]) maxAbs[c] = diff;
        }
    }
    const double denom = static_cast<double>(pixelCount);
    const double mse   = static_cast<double>(sqSum) /
                         (denom * static_cast<double>(refComponents));
    const double psnr  = mse > 0.0 ? 10.0 * log10(255.0 * 255.0 / mse) : 99.0;
    if (refComponents == 4u) {
        utils::info("impostor debug: %s tex-vs-source MAE r=%.2f g=%.2f b=%.2f a=%.2f /255 "
                    "max=%u/%u/%u/%u PSNR=%.2f dB",
                    suffix,
                    static_cast<double>(absSum[0]) / denom,
                    static_cast<double>(absSum[1]) / denom,
                    static_cast<double>(absSum[2]) / denom,
                    static_cast<double>(absSum[3]) / denom,
                    maxAbs[0], maxAbs[1], maxAbs[2], maxAbs[3], psnr);
    } else {
        utils::info("impostor debug: %s tex-vs-source MAE r=%.2f g=%.2f /255 max=%u/%u "
                    "PSNR=%.2f dB",
                    suffix,
                    static_cast<double>(absSum[0]) / denom,
                    static_cast<double>(absSum[1]) / denom,
                    maxAbs[0], maxAbs[1], psnr);
    }
    vulkanDestroyBuffer(&rb, nullptr);
}

static void impostorDumpUploaded(const ImpostorRequest& req,
                                 const ImpostorAtlasInfo& info,
                                 const ImpostorAtlasCpu* cpu) {
    if (!req.dumpPrefix[0]) return;
    Texture* albedo     = getTextureById(info.albedoTextureId);
    Texture* normal     = getTextureById(info.normalTextureId);
    Texture* depthRough = getTextureById(info.depthRoughTextureId);
    const ImpostorMipChain* refAlbedo = cpu ? &cpu->albedo : nullptr;
    const ImpostorMipChain* refNormal = cpu ? &cpu->normal : nullptr;
    const ImpostorMipChain* refDepth  = cpu ? &cpu->depthRough : nullptr;
    impostorDumpTexture(req, "albedo", 0, albedo, 0, refAlbedo, 4);
    impostorDumpTexture(req, "normal", 1, normal, 1, refNormal, 2);
    impostorDumpTexture(req, "depth", 2, depthRough, 2, refDepth, 2);
}

// ── GPU bake ──────────────────────────────────────────────────────────────

static void impostorDestroyJob(ImpostorJob* job) {
    if (!job) return;
    if (job->gpuCmd) {
        vulkanTransientFinish(job->gpuCmd);
        job->gpuCmd = nullptr;
    }
    if (job->rbAlbedo.buf) vulkanDestroyBuffer(&job->rbAlbedo, nullptr);
    if (job->rbNormal.buf) vulkanDestroyBuffer(&job->rbNormal, nullptr);
    if (job->rbDepthRough.buf) vulkanDestroyBuffer(&job->rbDepthRough, nullptr);
    if (job->worker) {
        utils::threadJoin(job->worker);
        utils::threadDestroy(job->worker);
        job->worker = nullptr;
    }
    delete job;
}

static bool impostorBeginGpuBake(ImpostorJob* job) {
    PropsVariantMesh mesh = {};
    if (!vulkanAzgaarPropsGetVariantMesh(job->req.species, job->req.variant, &mesh)) {
        utils::warn("impostor bake: variant species=%u variant=%u not found in the props mesh arena",
                    job->req.species, job->req.variant);
        return false;
    }
    if (!mesh.vbo || !mesh.ibo || mesh.indexCount == 0) {
        utils::warn("impostor bake: variant species=%u variant=%u has an empty mesh row",
                    job->req.species, job->req.variant);
        return false;
    }
    if (!ensureAtlasImages(job->req.grid, job->req.tile)) return false;

    const u32 grid   = job->req.grid;
    const u32 tile   = job->req.tile;
    const u32 atlasW = job->atlasSize;
    const u64 rbSize = static_cast<u64>(atlasW) * atlasW * 4u;
    job->rbAlbedo     = vulkanCreateReadbackBuffer("impostor_rb_albedo", rbSize, 0);
    job->rbNormal     = vulkanCreateReadbackBuffer("impostor_rb_normal", rbSize, 0);
    job->rbDepthRough = vulkanCreateReadbackBuffer("impostor_rb_depth", rbSize, 0);
    if (!job->rbAlbedo.buf || !job->rbNormal.buf || !job->rbDepthRough.buf) {
        utils::warn("impostor bake: failed to create readback buffers (%llu B each)",
                    static_cast<unsigned long long>(rbSize));
        if (job->rbAlbedo.buf) vulkanDestroyBuffer(&job->rbAlbedo, nullptr);
        if (job->rbNormal.buf) vulkanDestroyBuffer(&job->rbNormal, nullptr);
        if (job->rbDepthRough.buf) vulkanDestroyBuffer(&job->rbDepthRough, nullptr);
        job->rbAlbedo     = VulkanBuffer{};
        job->rbNormal     = VulkanBuffer{};
        job->rbDepthRough = VulkanBuffer{};
        return false;
    }

    vec3 center = {(mesh.boundsMin[0] + mesh.boundsMax[0]) * 0.5f,
                   (mesh.boundsMin[1] + mesh.boundsMax[1]) * 0.5f,
                   (mesh.boundsMin[2] + mesh.boundsMax[2]) * 0.5f};
    const float hx = (mesh.boundsMax[0] - mesh.boundsMin[0]) * 0.5f;
    const float hy = (mesh.boundsMax[1] - mesh.boundsMin[1]) * 0.5f;
    const float hz = (mesh.boundsMax[2] - mesh.boundsMin[2]) * 0.5f;
    float radius = sqrtf(hx * hx + hy * hy + hz * hz);
    if (radius < 1e-4f) radius = 1e-4f;
    radius *= 1.04f;  // keep the silhouettes off the tile border

    const double t0 = utils::nanos();
    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanTransition(cmd, &albedoAtlas, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
    vulkanTransition(cmd, &normalAtlas, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
    vulkanTransition(cmd, &depthRoughAtlas, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
    vulkanTransition(cmd, &bakeDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, 1);

    vulkanBeginRender(.cmd    = cmd,
                      .pipe   = &bakePipe,
                      .color1 = &albedoAtlas,
                      .color2 = &normalAtlas,
                      .color3 = &depthRoughAtlas,
                      .depth  = &bakeDepth);
    vulkanBindPipe(cmd, &bakePipe);
    vulkanBindVertex(cmd, mesh.vbo, 0, nullptr, 0, nullptr, 0);
    vulkanBindIndex(cmd, mesh.ibo, 0, VK_INDEX_TYPE_UINT32);

    for (u32 row = 0; row < grid; row++) {
        const float elevation =
            (grid > 1) ? (-10.0f + 80.0f * static_cast<float>(row) /
                                        static_cast<float>(grid - 1))
                       : 30.0f;
        for (u32 col = 0; col < grid; col++) {
            const float azimuth = 360.0f * static_cast<float>(col) / static_cast<float>(grid);

            ImpostorBakePush pc = {};
            vec3 fwd            = {};
            bakeViewProjection(center, radius, azimuth, elevation, pc.viewProjection, fwd);
            pc.center[0]        = center[0];
            pc.center[1]        = center[1];
            pc.center[2]        = center[2];
            pc.center[3]        = 0.0f;
            pc.viewFwdRadius[0] = fwd[0];
            pc.viewFwdRadius[1] = fwd[1];
            pc.viewFwdRadius[2] = fwd[2];
            pc.viewFwdRadius[3] = radius;
            pc.roughness        = mesh.roughness;
            vulkanPush(cmd, &bakePipe, sizeof(pc), &pc);

            // Render into the content region inset by the tile padding.
            const i32 x     = static_cast<i32>(col * tile + job->pad);
            const i32 yTop  = static_cast<i32>(row * tile + job->pad);
            const i32 side  = static_cast<i32>(job->content);
            // Negative-height viewport matches the engine's Y-up clip convention
            // (same trick as the props pass' flipped viewport), so the tile is
            // stored upright in the atlas.
            vulkanViewport(cmd, x, yTop + side, side, -side);
            vulkanScissor(cmd, x, yTop, side, side);
            vkCmdDrawIndexed(cmd->cmd, mesh.indexCount, 1, mesh.indexOffset, 0, 0);
        }
    }
    vulkanEndRender(cmd);

    vulkanTransition(cmd, &albedoAtlas, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1);
    vulkanTransition(cmd, &normalAtlas, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1);
    vulkanTransition(cmd, &depthRoughAtlas, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd, .source.img = &albedoAtlas, .target.buf = &job->rbAlbedo);
    vulkanCopy(.cmd = cmd, .source.img = &normalAtlas, .target.buf = &job->rbNormal);
    vulkanCopy(.cmd = cmd, .source.img = &depthRoughAtlas, .target.buf = &job->rbDepthRough);
    vulkanBarrier(cmd, DEVICE_WRITE_TO_HOST_READ);
    vulkanTransientEndAsync(cmd);

    job->gpuCmd         = cmd;
    job->meshIndexCount = mesh.indexCount;
    job->submitMs       = (utils::nanos() - t0) / MILLION;
    job->stage          = ImpostorJobStage::GpuBake;
    return true;
}

static void* impostorEncodeThread(void* arg) {
    ImpostorJob* job = static_cast<ImpostorJob*>(arg);
    const double t0  = utils::nanos();
    const ImpostorMipChain* chains[3] = {&job->cpu.albedo, &job->cpu.normal,
                                         &job->cpu.depthRough};
    const bool albedoFlags[3] = {true, false, false};
    const char* paths[3] = {job->paths.albedo, job->paths.normal, job->paths.depthRough};

    bool ok = true;
    for (u32 c = 0; c < 3 && ok; c++) {
        double ms = 0.0;
        ok = impostorEncodeChannelKtx2(*chains[c], albedoFlags[c], job->compress,
                                       job->meta, &job->channels[c], &ms);
        job->channelMs[c] = ms;
        if (!ok) break;
        job->encodedBytes += job->channels[c].dataBytes;
        if (!impostorCacheWriteChannel(paths[c], job->channels[c])) {
            job->cacheWriteFailed = true;
        }
    }
    job->encodeMs = (utils::nanos() - t0) / MILLION;
    job->ok       = ok;
    job->workerDone.store(true, std::memory_order_release);
    return nullptr;
}

static bool impostorFinishGpuBake(ImpostorJob* job) {
    const double fenceMs = (utils::nanos() / MILLION) - job->jobStartMs;

    const u8* albedoPx = static_cast<const u8*>(job->rbAlbedo.vmaInfo.pMappedData);
    const u8* normalPx = static_cast<const u8*>(job->rbNormal.vmaInfo.pMappedData);
    const u8* depthPx  = static_cast<const u8*>(job->rbDepthRough.vmaInfo.pMappedData);
    impostorBuildAtlasCpu(albedoPx, normalPx, depthPx,
                          job->req.grid, job->req.tile, &job->cpu);

    vulkanDestroyBuffer(&job->rbAlbedo, nullptr);
    vulkanDestroyBuffer(&job->rbNormal, nullptr);
    vulkanDestroyBuffer(&job->rbDepthRough, nullptr);
    job->rbAlbedo     = VulkanBuffer{};
    job->rbNormal     = VulkanBuffer{};
    job->rbDepthRough = VulkanBuffer{};

    if (job->cpu.levels != job->levels || job->cpu.albedo.levels.empty()) {
        utils::warn("impostor bake: CPU atlas build failed for s%u v%u",
                    job->req.species, job->req.variant);
        return false;
    }

    utils::info("impostor bake: s%u v%u %ux%u @ %upx (%llu tris/view) submitted in %.2f ms, "
                "fence + readback in %.2f ms, base %ux%u, %u mips",
                job->req.species, job->req.variant,
                job->req.grid, job->req.grid, job->req.tile,
                static_cast<unsigned long long>(job->meshIndexCount / 3u),
                job->submitMs, fenceMs,
                job->atlasSize, job->atlasSize, job->levels);

    if (job->req.dumpPrefix[0]) impostorDumpRawAtlases(job);

    // Encode + cache write run on a worker thread so no frame stalls on CPU
    // compression (UASTC encode of the three channel atlases).
    job->workerDone.store(false, std::memory_order_release);
    job->worker = utils::threadNew(impostorEncodeThread, job);
    if (!job->worker) {
        utils::warn("impostor encode: failed to start worker thread for s%u v%u",
                    job->req.species, job->req.variant);
        return false;
    }
    job->stage = ImpostorJobStage::Encode;
    return true;
}

static void impostorFinishEncode(ImpostorJob* job) {
    utils::threadJoin(job->worker);
    utils::threadDestroy(job->worker);
    job->worker = nullptr;

    if (!job->ok) {
        utils::warn("impostor encode: failed for s%u v%u", job->req.species, job->req.variant);
        return;
    }

    if (job->cacheWriteFailed) {
        utils::warn("impostor cache: one or more channel files could not be written under %s",
                    job->paths.dir);
    } else {
        utils::info("impostor cache: wrote s%u v%u %ux%u@%u (%s, %llu B image data) under %s",
                    job->req.species, job->req.variant,
                    job->req.grid, job->req.grid, job->req.tile,
                    job->compress ? "BC" : "RGBA8",
                    static_cast<unsigned long long>(job->encodedBytes), job->paths.dir);
    }

    AtlasChannelUpload uploads[3] = {
        {job->channels[0].ktx2.data(), job->channels[0].ktx2.size(), job->channels[0].dataBytes},
        {job->channels[1].ktx2.data(), job->channels[1].ktx2.size(), job->channels[1].dataBytes},
        {job->channels[2].ktx2.data(), job->channels[2].ktx2.size(), job->channels[2].dataBytes},
    };
    ImpostorAtlasInfo info = {};
    if (!registerAtlas(job->req, job->compress, job->levels, uploads, &info)) return;

    const double totalMs = (utils::nanos() / MILLION) - job->jobStartMs;
    utils::info("impostor encode: s%u v%u %ux%u@%u %s albedo=%.2f ms normal=%.2f ms depth=%.2f ms, "
                "worker %.2f ms, atlas %llu B",
                job->req.species, job->req.variant,
                job->req.grid, job->req.grid, job->req.tile,
                job->compress ? "BC7+BC5" : "RGBA8",
                job->channelMs[0], job->channelMs[1], job->channelMs[2],
                job->encodeMs,
                static_cast<unsigned long long>(info.bytes));
    utils::info("impostor cold boot: s%u v%u atlas ready in %.2f ms (bake %.2f ms, encode %.2f ms)",
                job->req.species, job->req.variant, totalMs,
                job->submitMs, job->encodeMs);

    impostorDumpUploaded(job->req, info, &job->cpu);
}

static void impostorStartJob(ImpostorRequest req) {
    ImpostorJob* job = new ImpostorJob{};
    job->req         = req;
    job->jobStartMs  = utils::nanos() / MILLION;
    job->levels      = impostorLevelCount(req.tile);
    job->atlasSize   = req.grid * req.tile;
    job->pad         = impostorTilePad(req.tile);
    job->content     = req.tile - 2u * job->pad;

    atlasBudgetBytes = static_cast<u64>(req.budgetMb) * 1024ull * 1024ull;

    const bool bcSupported = vulkan.deviceFeatures2.features.textureCompressionBC != 0;
    job->compress = !req.debugUncompressed && bcSupported;
    if (!req.debugUncompressed && !bcSupported && !bcFallbackLogged) {
        bcFallbackLogged = true;
        utils::warn("impostor atlas: textureCompressionBC unavailable, using RGBA8 atlases");
    }

    impostorMetaString(req.generatorVersion, req.seed, req.grid, req.tile,
                       !job->compress, job->meta, sizeof(job->meta));
    impostorCachePaths(req.species, req.variant, req.grid, req.tile,
                       !job->compress, &job->paths);
    utils::createDirectory(job->paths.dir);

    ImpostorCacheExpect expect = {};
    expect.meta    = job->meta;
    expect.width   = job->atlasSize;
    expect.height  = job->atlasSize;
    expect.levels  = job->levels;
    const u32 bc7  = static_cast<u32>(VK_FORMAT_BC7_SRGB_BLOCK);
    const u32 bc5  = static_cast<u32>(VK_FORMAT_BC5_UNORM_BLOCK);
    const u32 rgba8 = static_cast<u32>(VK_FORMAT_R8G8B8A8_SRGB);
    const u32 rg8  = static_cast<u32>(VK_FORMAT_R8G8_UNORM);
    expect.albedoFormat     = job->compress ? bc7 : rgba8;
    expect.normalFormat     = job->compress ? bc5 : rg8;
    expect.depthRoughFormat = job->compress ? bc5 : rg8;

    // Warm boot: valid cached KTX2 files skip both the bake and the encode.
    ImpostorCacheLoaded loaded = {};
    const double loadStart = utils::nanos();
    if (impostorCacheLoad(job->paths, expect, &loaded)) {
        AtlasChannelUpload uploads[3] = {
            {loaded.albedo.bytes.data(), loaded.albedo.bytes.size(), loaded.albedo.dataBytes},
            {loaded.normal.bytes.data(), loaded.normal.bytes.size(), loaded.normal.dataBytes},
            {loaded.depthRough.bytes.data(), loaded.depthRough.bytes.size(),
             loaded.depthRough.dataBytes},
        };
        ImpostorAtlasInfo info = {};
        if (registerAtlas(req, job->compress, job->levels, uploads, &info)) {
            utils::info("impostor cache: hit s%u v%u %ux%u@%u (%s), %llu bytes loaded in %.2f ms "
                        "(warm boot: no bake, no encode)",
                        req.species, req.variant, req.grid, req.grid, req.tile,
                        job->compress ? "BC" : "RGBA8",
                        static_cast<unsigned long long>(loaded.totalBytes),
                        (utils::nanos() - loadStart) / MILLION);
            impostorDumpUploaded(req, info, nullptr);
        }
        delete job;
        return;
    }

    utils::info("impostor atlas: cache miss s%u v%u %ux%u@%u (%s) - baking mesh",
                req.species, req.variant, req.grid, req.grid, req.tile,
                job->compress ? "BC" : "RGBA8");

    if (!impostorBeginGpuBake(job)) {
        impostorDestroyJob(job);
        return;
    }
    activeJob = job;
}

// ── System callbacks ──────────────────────────────────────────────────────

void VulkanAzgaarImpostorPass::added() {
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipes();
}

void VulkanAzgaarImpostorPass::update() {
    if (vulkan.skipFrame) return;

    // 1. Advance the active job (fence poll / worker poll).
    if (activeJob) {
        if (activeJob->gpuCmd) {
            if (vkGetFenceStatus(vulkan.device, activeJob->gpuCmd->fence) != VK_SUCCESS) {
                return;
            }
            vulkanTransientFinish(activeJob->gpuCmd);
            activeJob->gpuCmd = nullptr;
            if (!impostorFinishGpuBake(activeJob)) {
                impostorDestroyJob(activeJob);
                activeJob = nullptr;
            }
            return;
        }
        if (activeJob->worker &&
            activeJob->workerDone.load(std::memory_order_acquire)) {
            impostorFinishEncode(activeJob);
            impostorDestroyJob(activeJob);
            activeJob = nullptr;
        }
        return;
    }

    // 2. Pop the next queued request.
    ImpostorRequest req = {};
    bool haveRequest    = false;
    utils::threadLock(&bakeRequestLock);
    if (!bakeRequests.empty()) {
        req = bakeRequests.front();
        bakeRequests.erase(bakeRequests.begin());
        haveRequest = true;
    }
    utils::threadUnlock(&bakeRequestLock);
    if (!haveRequest) return;

    impostorStartJob(req);
}

void VulkanAzgaarImpostorPass::removed() {
    utils::threadLock(&bakeRequestLock);
    bakeRequests.clear();
    utils::threadUnlock(&bakeRequestLock);

    if (activeJob) {
        impostorDestroyJob(activeJob);
        activeJob = nullptr;
    }
    destroyAtlasImages();
    if (bakePipe.pipe) {
        vulkanDestroyPipe(&bakePipe);
        bakePipe = VulkanPipe{};
    }
    if (debugPipeSrgb.pipe) {
        vulkanDestroyPipe(&debugPipeSrgb);
        debugPipeSrgb = VulkanPipe{};
    }
    if (debugPipeUnorm.pipe) {
        vulkanDestroyPipe(&debugPipeUnorm);
        debugPipeUnorm = VulkanPipe{};
    }
    atlasRecords.clear();
    atlasTotalBytes = 0;
}

}  // namespace engine

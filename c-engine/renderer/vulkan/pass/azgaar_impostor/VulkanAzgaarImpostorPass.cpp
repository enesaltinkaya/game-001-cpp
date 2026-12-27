#include "renderer/vulkan/pass/azgaar_impostor/VulkanAzgaarImpostorPass.h"

#include "events/Events.h"
#include "logger/Logger.h"
#include "renderer/Renderer.h"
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

// ── State ─────────────────────────────────────────────────────────────────

static VulkanPipe bakePipe        = {};
static VulkanImage albedoAtlas    = {};
static VulkanImage normalAtlas    = {};
static VulkanImage depthRoughAtlas = {};
static VulkanImage bakeDepth      = {};
static u32 atlasGrid              = 0;
static u32 atlasTile              = 0;

struct ImpostorBakeRequest {
    u32  species    = 0;
    u32  variant    = 0;
    u32  grid       = 3;
    u32  tile       = 96;
    bool dump       = false;
    char dumpPrefix[128] = {};
};

static std::vector<ImpostorBakeRequest> bakeRequests = {};
static utils::Thread bakeRequestLock = {.mutex = PTHREAD_MUTEX_INITIALIZER};

// ── Request queue (game thread -> render thread) ──────────────────────────

void vulkanAzgaarImpostorRequestBake(u32 species, u32 variant, u32 grid, u32 tile,
                                     const char* dumpPrefix) {
    if (grid < 1) grid = 1;
    if (grid > 16) grid = 16;
    if (tile < 4) tile = 4;
    if (tile > 1024) tile = 1024;

    ImpostorBakeRequest req = {};
    req.species = species;
    req.variant = variant;
    req.grid    = grid;
    req.tile    = tile;
    if (dumpPrefix && *dumpPrefix) {
        req.dump = true;
        snprintf(req.dumpPrefix, sizeof(req.dumpPrefix), "%s", dumpPrefix);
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

static void recreatePipe(void) {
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

static void swapchainCreated(void*) {
    recreatePipe();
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
                                  .width   = size,
                                  .height  = size,
                                  .noPool  = true);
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

// ── Bake ──────────────────────────────────────────────────────────────────

static void bakeOneRequest(const ImpostorBakeRequest& req) {
    PropsVariantMesh mesh = {};
    if (!vulkanAzgaarPropsGetVariantMesh(req.species, req.variant, &mesh)) {
        utils::warn("impostor bake: variant species=%u variant=%u not found in the props mesh arena",
                    req.species, req.variant);
        return;
    }
    if (!mesh.vbo || !mesh.ibo || mesh.indexCount == 0) {
        utils::warn("impostor bake: variant species=%u variant=%u has an empty mesh row",
                    req.species, req.variant);
        return;
    }
    if (!ensureAtlasImages(req.grid, req.tile)) return;

    vec3 center = {(mesh.boundsMin[0] + mesh.boundsMax[0]) * 0.5f,
                   (mesh.boundsMin[1] + mesh.boundsMax[1]) * 0.5f,
                   (mesh.boundsMin[2] + mesh.boundsMax[2]) * 0.5f};
    const float hx = (mesh.boundsMax[0] - mesh.boundsMin[0]) * 0.5f;
    const float hy = (mesh.boundsMax[1] - mesh.boundsMin[1]) * 0.5f;
    const float hz = (mesh.boundsMax[2] - mesh.boundsMin[2]) * 0.5f;
    float radius = sqrtf(hx * hx + hy * hy + hz * hz);
    if (radius < 1e-4f) radius = 1e-4f;
    radius *= 1.04f;  // keep the silhouettes off the tile border

    const u32 grid = req.grid;
    const u32 tile = req.tile;

    // Phase 0 prototype: the bake runs on its own transient command buffer and
    // waits, so the atlas can be dumped in the same frame (one-shot debug).
    // The real bake (Phase 1+) must be scheduled asynchronously instead.
    const double t0            = utils::nanos();
    VulkanCommand* cmd         = vulkanTransientBegin();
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

            const u32 x    = col * tile;
            const u32 yTop = row * tile;
            // Negative-height viewport matches the engine's Y-up clip convention
            // (same trick as the props pass' flipped viewport), so the tile is
            // stored upright in the atlas.
            vulkanViewport(cmd, static_cast<int>(x), static_cast<int>(yTop + tile),
                           static_cast<int>(tile), -static_cast<int>(tile));
            vulkanScissor(cmd, static_cast<int>(x), static_cast<int>(yTop),
                          static_cast<int>(tile), static_cast<int>(tile));
            vkCmdDrawIndexed(cmd->cmd, mesh.indexCount, 1, mesh.indexOffset, 0, 0);
        }
    }
    vulkanEndRender(cmd);
    vulkanTransientEnd(cmd, true);
    const double bakeMs = (utils::nanos() - t0) / MILLION;

    utils::info(
        "impostor bake: species=%u variant=%u %ux%u views @ %upx (%llu tris/view) in %.2f ms",
        req.species,
        req.variant,
        grid,
        grid,
        tile,
        static_cast<unsigned long long>(mesh.indexCount / 3u),
        bakeMs);

    if (!req.dump) return;

    char path[512];
    snprintf(path, sizeof(path), "%s_s%u_v%u_albedo.jpg", req.dumpPrefix, req.species, req.variant);
    vulkanSaveImage(&albedoAtlas, path);
    snprintf(path, sizeof(path), "%s_s%u_v%u_normal.jpg", req.dumpPrefix, req.species, req.variant);
    vulkanSaveImage(&normalAtlas, path);
    snprintf(path, sizeof(path), "%s_s%u_v%u_depth.jpg", req.dumpPrefix, req.species, req.variant);
    vulkanSaveImage(&depthRoughAtlas, path);

    // Read the albedo atlas back to prove every tile received geometry.
    const u64 readbackSize = static_cast<u64>(albedoAtlas.extent.width) *
                             albedoAtlas.extent.height * 4u;
    VulkanBuffer readback = vulkanCreateReadbackBuffer("impostor_atlas_readback", readbackSize, 0);
    const VkImageLayout prevLayout = albedoAtlas.layout;
    VulkanCommand* rbCmd           = vulkanTransientBegin();
    vulkanTransition(rbCmd, &albedoAtlas, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = rbCmd, .source.img = &albedoAtlas, .target.buf = &readback);
    vulkanBarrier(rbCmd, DEVICE_WRITE_TO_HOST_READ);
    vulkanTransition(rbCmd, &albedoAtlas, prevLayout, 0, 1);
    vulkanTransientEnd(rbCmd, true);

    const u8* pixels = static_cast<const u8*>(readback.vmaInfo.pMappedData);
    u32 filled    = 0;
    float minPct  = 100.0f;
    float sumPct  = 0.0f;
    for (u32 row = 0; row < grid; row++) {
        for (u32 col = 0; col < grid; col++) {
            u64 covered = 0;
            for (u32 y = row * tile; y < (row + 1) * tile; y++) {
                const u64 rowOff = static_cast<u64>(y) * albedoAtlas.extent.width;
                for (u32 x = col * tile; x < (col + 1) * tile; x++) {
                    if (pixels[(rowOff + x) * 4u + 3u] != 0) covered++;
                }
            }
            const float pct = 100.0f * static_cast<float>(covered) /
                              static_cast<float>(tile * tile);
            if (covered > 0) filled++;
            if (pct < minPct) minPct = pct;
            sumPct += pct;
        }
    }
    utils::info(
        "impostor bake: species=%u variant=%u atlas %ux%u, %u/%u tiles filled "
        "(min %.1f%%, mean %.1f%% coverage)",
        req.species,
        req.variant,
        albedoAtlas.extent.width,
        albedoAtlas.extent.height,
        filled,
        grid * grid,
        minPct,
        sumPct / static_cast<float>(grid * grid));
    vulkanDestroyBuffer(&readback, nullptr);
}

// ── System callbacks ──────────────────────────────────────────────────────

void VulkanAzgaarImpostorPass::added() {
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipe();
}

void VulkanAzgaarImpostorPass::update() {
    if (vulkan.skipFrame) return;

    ImpostorBakeRequest req = {};
    bool haveRequest        = false;
    utils::threadLock(&bakeRequestLock);
    if (!bakeRequests.empty()) {
        req = bakeRequests.front();
        bakeRequests.erase(bakeRequests.begin());
        haveRequest = true;
    }
    utils::threadUnlock(&bakeRequestLock);
    if (!haveRequest) return;

    bakeOneRequest(req);
}

void VulkanAzgaarImpostorPass::removed() {
    utils::threadLock(&bakeRequestLock);
    bakeRequests.clear();
    utils::threadUnlock(&bakeRequestLock);

    destroyAtlasImages();
    if (bakePipe.pipe) {
        vulkanDestroyPipe(&bakePipe);
        bakePipe = VulkanPipe{};
    }
}

}  // namespace engine

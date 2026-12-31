#include "VulkanSilhouettePass.h"
#include "ecs/system/scene/Scene.h"
#include "events/Events.h"
#include "renderer/Renderer.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"
#include "renderer/vulkan/resources/VulkanFrameResources.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/scene/VulkanScene.h"
#include "renderer/vulkan/scene/VulkanVisibleScenes.h"

namespace engine {
static VulkanPipe  silhouettePipe;
static VulkanPipe  silhouetteDepthPipe;
static VulkanPipe  silhouetteStatsPipe;
static VulkanImage silhouetteDepth;
static VulkanBuffer silhouetteStatsBuffer[FRAMES_IN_FLIGHT];
static u32         silhouetteDepthWidth;
static u32         silhouetteDepthHeight;
static double      elapsedCPU;
static double      elapsedGPU;

VulkanSilhouettePass vulkanSilhouettePass;

VulkanSilhouettePass::VulkanSilhouettePass() : System("silhouette") {}

typedef struct SilhouettePushConstants {
    u64 transformBufferAddress;
    u64 drawInstanceBufferAddress;
    u64 culledBufferAddress;
    u64 jointMatrixBufferAddress;
    u64 entitySkinMapBufferAddress;
    u64 prevJointMatrixBufferAddress;
    u32 silhouetteCount;
    u32 silhouetteEntities[MAX_SILHOUETTE_ENTITIES];
    u32 sceneDepthIndex;
    u64 silhouetteStatsBufferAddress;
} SilhouettePushConstants;

typedef struct SilhouetteStats {
    u32 totalPixels;
    u32 occludedPixels;
} SilhouetteStats;

typedef struct SilhouetteOcclusionPushConstants {
    u64 statsBufferAddress;
    u32 entityDepthIndex;
    u32 sceneDepthIndex;
    u32 width;
    u32 height;
} SilhouetteOcclusionPushConstants;

static VkVertexInputBindingDescription silhouetteVertexBinding = {
    .binding   = 0,
    .stride    = sizeof(SceneVertex),
    .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
};

static VkVertexInputAttributeDescription silhouetteVertexAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
    {.location = 2, .binding = 0, .format = VK_FORMAT_R32G32B32A32_SFLOAT, .offset = 24},
    {.location = 3, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = 40},
    {.location = 4, .binding = 0, .format = VK_FORMAT_R32_UINT, .offset = 48},  // joints
    {.location = 5, .binding = 0, .format = VK_FORMAT_R32_UINT, .offset = 52},  // weights
};

static void recreatePipelines(void) {
    if (silhouettePipe.pipe) {
        vulkanDestroyPipe(&silhouettePipe);
        vulkanDestroyPipe(&silhouetteDepthPipe);
    }
    if (silhouetteStatsPipe.pipe) {
        vulkanDestroyPipe(&silhouetteStatsPipe);
    }

    // Entity-only depth pre-pass.  Reversed depth test (reverse-Z: closer =
    // larger depth): GREATER keeps the front-most silhouette-entity fragment
    // per pixel, which is the only one that decides visibility.
    silhouetteDepthPipe = vulkanCreatePipe(.name                 = "scene_silhouette_depth",
                                           .vs                   = "shaders/pass/scene/spv/scene.vert.spv",
                                           .fs                   = "shaders/pass/scene/spv/scene_silhouette_depth.frag.spv",
                                           .depthFormat          = VK_FORMAT_D32_SFLOAT,
                                           .clearDepth           = {0, 0},
                                           .clearDepthEnabled    = 1,
                                           .depthCompareOp       = VK_COMPARE_OP_GREATER,
                                           .noCull               = 1,
                                           .vertexAttributes     = silhouetteVertexAttrs,
                                           .vertexAttributeCount = 6,
                                           .vertexBindings       = &silhouetteVertexBinding,
                                           .vertexBindingCount   = 1);

    // Color pass.  EQUAL against the entity depth image selects exactly the
    // front-most entity fragment per pixel, so self-occluded geometry behind
    // the entity's own surface never reaches the shader.  The shader samples
    // the scene depth and only writes black where another surface is in front.
    silhouettePipe = vulkanCreatePipe(.name                 = "scene_silhouette",
                                      .vs                   = "shaders/pass/scene/spv/scene.vert.spv",
                                      .fs                   = "shaders/pass/scene/spv/scene_silhouette.frag.spv",
                                      .colorFormat1         = VK_FORMAT_R16G16B16A16_SFLOAT,
                                      .depthFormat          = VK_FORMAT_D32_SFLOAT,
                                      .depthTestOnly        = 1,
                                      .depthCompareOp       = VK_COMPARE_OP_EQUAL,
                                      .noCull               = 1,
                                      .vertexAttributes     = silhouetteVertexAttrs,
                                      .vertexAttributeCount = 6,
                                      .vertexBindings       = &silhouetteVertexBinding,
                                      .vertexBindingCount   = 1);

    silhouetteStatsPipe = vulkanCreatePipe(
        .name = "scene_silhouette_occlusion",
        .comp = "shaders/pass/scene/spv/scene_silhouette_occlusion.comp.spv");
}

static void destroyDepthImage(void) {
    if (silhouetteDepth.img) {
        vulkanDestroyImage(&silhouetteDepth, VK_NULL_HANDLE);
        silhouetteDepth = VulkanImage{};
    }
    silhouetteDepthWidth  = 0;
    silhouetteDepthHeight = 0;
}

static void recreateDepthImage(u32 width, u32 height) {
    if (silhouetteDepth.img && silhouetteDepthWidth == width && silhouetteDepthHeight == height) {
        return;
    }
    destroyDepthImage();
    if (width == 0 || height == 0) {
        return;
    }
    silhouetteDepth =
        vulkanCreateImage(.name   = "SilhouetteDepth",
                          .format = VK_FORMAT_D32_SFLOAT,
                          .usage  = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                    VK_IMAGE_USAGE_SAMPLED_BIT,
                          .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                          .width  = static_cast<int>(width),
                          .height = static_cast<int>(height));
    silhouetteDepthWidth  = width;
    silhouetteDepthHeight = height;
}

static void swapchainCreated(void*) {
    recreatePipelines();
    destroyDepthImage();
}

void VulkanSilhouettePass::added() {
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipelines();
    for (i32 f = 0; f < FRAMES_IN_FLIGHT; f++) {
        silhouetteStatsBuffer[f] = vulkanCreateGpuBuffer(
            "silhouette occlusion stats",
            sizeof(SilhouetteStats),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    }
}

void VulkanSilhouettePass::preUpdate() {
    vulkanResetProfile(vulkan.currentCmd, &silhouettePipe.profile, 0);
}

static void pushSilhouetteConstants(VulkanCommand* cmd,
                                    VulkanPipe* pipe,
                                    VulkanScene* vs,
                                    u32 fi,
                                    u64 culledBufferAddress,
                                    u32 sceneDepthIndex) {
    SilhouettePushConstants pc = {};
    pc.transformBufferAddress     = vs->transformBuffer[fi].address;
    pc.drawInstanceBufferAddress  = vs->drawInstanceBuffer.address;
    pc.culledBufferAddress        = culledBufferAddress;
    pc.jointMatrixBufferAddress   = vs->jointMatrixBuffer[fi].address;
    pc.entitySkinMapBufferAddress = vs->entitySkinMapBuffer[fi].address;
    pc.prevJointMatrixBufferAddress = vs->prevJointMatrixBuffer[fi].address;
    pc.silhouetteCount = vs->silhouetteEntityCount < MAX_SILHOUETTE_ENTITIES
                             ? vs->silhouetteEntityCount
                             : MAX_SILHOUETTE_ENTITIES;
    for (u32 i = 0; i < pc.silhouetteCount; i++) {
        pc.silhouetteEntities[i] = vs->silhouetteEntities[i];
    }
    pc.sceneDepthIndex              = sceneDepthIndex;
    pc.silhouetteStatsBufferAddress = silhouetteStatsBuffer[fi].address;
    vulkanPush(cmd, pipe, sizeof(pc), &pc);
}

// Draws the scene's opaque buckets (same ones the scene pass drew from) for
// the active silhouette pipe.  Both buckets need their own culled-instance
// buffer because scene.vert indexes it by gl_DrawID.
static void drawSceneSilhouetteBuckets(VulkanCommand* cmd,
                                       VulkanPipe* pipe,
                                       VulkanScene* vs,
                                       u32 fi,
                                       u32 sceneDepthIndex) {
    vulkanBindVertex(cmd, &vs->vertexBuffer, 0, NULL, 0, NULL, 0);
    vulkanBindIndex(cmd, &vs->indexBuffer, 0, VK_INDEX_TYPE_UINT32);

    pushSilhouetteConstants(cmd, pipe, vs, fi, vs->culledBuffer[fi].address, sceneDepthIndex);
    vkCmdDrawIndexedIndirectCount(cmd->cmd,
                                  vs->indirectBuffer[fi].buf,
                                  0,
                                  vs->drawCountBuffer[fi].buf,
                                  0,
                                  vs->totalDraws,
                                  sizeof(SceneDrawIndexedCommand));

    pushSilhouetteConstants(cmd, pipe, vs, fi, vs->dsCulledBuffer[fi].address, sceneDepthIndex);
    vkCmdDrawIndexedIndirectCount(cmd->cmd,
                                  vs->dsIndirectBuffer[fi].buf,
                                  0,
                                  vs->dsDrawCountBuffer[fi].buf,
                                  0,
                                  vs->totalDraws,
                                  sizeof(SceneDrawIndexedCommand));
}

void VulkanSilhouettePass::update() {
    elapsedCPU = utils::nanos();
    elapsedGPU = 0.0;
    if (vulkan.skipFrame) {
        elapsedCPU = utils::nanos() - elapsedCPU;
        return;
    }

    VulkanCommand* cmd            = vulkan.currentCmd;
    VulkanImage*   compositeColor = vulkanFrameResourcesGetCompositeColor();
    VulkanImage*   sceneDepth     = vulkanFrameResourcesGetDepth();
    if (!cmd || !compositeColor || !sceneDepth) {
        elapsedCPU = utils::nanos() - elapsedCPU;
        return;
    }

    recreateDepthImage(compositeColor->extent.width, compositeColor->extent.height);
    if (!silhouetteDepth.img) {
        elapsedCPU = utils::nanos() - elapsedCPU;
        return;
    }

    u32 visibleSceneCount       = 0;
    const Scene** visibleScenes = vulkanGetVisibleScenes(&visibleSceneCount);
    bool anySilhouette          = false;
    for (u32 si = 0; si < visibleSceneCount; si++) {
        const Scene* scene = visibleScenes[si];
        if (!scene->backendScene) continue;
        VulkanScene* vs = static_cast<VulkanScene*>(scene->backendScene);
        if (vs->totalDraws && vs->silhouetteEntityCount) {
            anySilhouette = true;
            break;
        }
    }
    if (!anySilhouette) {
        elapsedCPU = utils::nanos() - elapsedCPU;
        return;
    }

    u32 fi           = renderer.flightIndex;
    u32 sceneDepthIx = (u32)sceneDepth->sampledPoolIndex;
    if (!silhouetteStatsBuffer[fi].buf) {
        elapsedCPU = utils::nanos() - elapsedCPU;
        return;
    }

    vulkanTransition(cmd, &silhouetteDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, 1);
    vulkanTransition(cmd, sceneDepth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);

    vulkanBeginProfile(cmd, &silhouettePipe.profile, 0);

    // ── 1. Entity-only depth pre-pass ─────────────────────────────────────
    vulkanBeginRender(.cmd   = cmd,
                      .pipe  = &silhouetteDepthPipe,
                      .depth = &silhouetteDepth);
    vulkanViewport(cmd,
                   0,
                   silhouetteDepth.extent.height,
                   silhouetteDepth.extent.width,
                   -((i32)silhouetteDepth.extent.height));
    vulkanScissor(cmd, 0, 0, silhouetteDepth.extent.width, silhouetteDepth.extent.height);
    vulkanBindPipe(cmd, &silhouetteDepthPipe);
    for (u32 si = 0; si < visibleSceneCount; si++) {
        const Scene* scene = visibleScenes[si];
        if (!scene->backendScene) continue;
        VulkanScene* vs = static_cast<VulkanScene*>(scene->backendScene);
        if (!vs->totalDraws || !vs->silhouetteEntityCount) continue;
        drawSceneSilhouetteBuckets(cmd, &silhouetteDepthPipe, vs, fi, sceneDepthIx);
    }
    vulkanEndRender(cmd);

    // ── 2. Occlusion coverage reduction ───────────────────────────────────
    vkCmdFillBuffer(cmd->cmd,
                    silhouetteStatsBuffer[fi].buf,
                    0,
                    sizeof(SilhouetteStats),
                    0);
    VkMemoryBarrier2 statsClearBarrier = {
        .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
        .pNext         = nullptr,
        .srcStageMask  = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
        .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
        .dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        .dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT,
    };
    VkDependencyInfo statsClearDependency = {};
    statsClearDependency.sType              = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    statsClearDependency.memoryBarrierCount = 1;
    statsClearDependency.pMemoryBarriers    = &statsClearBarrier;
    vkCmdPipelineBarrier2(cmd->cmd, &statsClearDependency);

    // The entity depth and scene depth are both sampled by the reduction.
    vulkanTransition(cmd, &silhouetteDepth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);

    SilhouetteOcclusionPushConstants occlusionPc = {
        .statsBufferAddress = silhouetteStatsBuffer[fi].address,
        .entityDepthIndex   = (u32)silhouetteDepth.sampledPoolIndex,
        .sceneDepthIndex    = sceneDepthIx,
        .width              = silhouetteDepth.extent.width,
        .height             = silhouetteDepth.extent.height,
    };
    vulkanBindPipe(cmd, &silhouetteStatsPipe);
    vulkanPush(cmd, &silhouetteStatsPipe, sizeof(occlusionPc), &occlusionPc);
    vulkanDispatch(cmd,
                   &silhouetteStatsPipe,
                   (silhouetteDepth.extent.width + 7) / 8,
                   (silhouetteDepth.extent.height + 7) / 8,
                   1);

    VkMemoryBarrier2 statsReadBarrier = {
        .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
        .pNext         = nullptr,
        .srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        .srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT,
        .dstStageMask  = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT,
    };
    VkDependencyInfo statsReadDependency = {};
    statsReadDependency.sType              = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    statsReadDependency.memoryBarrierCount = 1;
    statsReadDependency.pMemoryBarriers    = &statsReadBarrier;
    vkCmdPipelineBarrier2(cmd->cmd, &statsReadDependency);
    vulkanTransition(cmd, &silhouetteDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, 1);

    // ── 3. Silhouette color pass ──────────────────────────────────────────
    vulkanTransition(cmd, compositeColor, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, 0, 1);
    vulkanBeginRender(.cmd    = cmd,
                      .pipe   = &silhouettePipe,
                      .color1 = compositeColor,
                      .depth  = &silhouetteDepth);
    vulkanViewport(cmd,
                   0,
                   compositeColor->extent.height,
                   compositeColor->extent.width,
                   -((i32)compositeColor->extent.height));
    vulkanScissor(cmd, 0, 0, compositeColor->extent.width, compositeColor->extent.height);
    vulkanBindPipe(cmd, &silhouettePipe);
    for (u32 si = 0; si < visibleSceneCount; si++) {
        const Scene* scene = visibleScenes[si];
        if (!scene->backendScene) continue;
        VulkanScene* vs = static_cast<VulkanScene*>(scene->backendScene);
        if (!vs->totalDraws || !vs->silhouetteEntityCount) continue;
        drawSceneSilhouetteBuckets(cmd, &silhouettePipe, vs, fi, sceneDepthIx);
    }
    vulkanEndRender(cmd);

    vulkanEndProfile(cmd, &silhouettePipe.profile, 0);

    vulkanTransition(cmd, compositeColor, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);

    elapsedGPU = silhouettePipe.profile.elapsed;
    elapsedCPU = utils::nanos() - elapsedCPU;
}

void VulkanSilhouettePass::postUpdate() {
    vulkanSilhouettePass.cpuElapsed = elapsedCPU;
    vulkanSilhouettePass.gpuElapsed = elapsedGPU;
}

void VulkanSilhouettePass::removed() {
    destroyDepthImage();
    vulkanDestroyPipe(&silhouetteDepthPipe);
    vulkanDestroyPipe(&silhouettePipe);
    vulkanDestroyPipe(&silhouetteStatsPipe);
    for (i32 f = 0; f < FRAMES_IN_FLIGHT; f++) {
        if (silhouetteStatsBuffer[f].buf) {
            vulkanDestroyBuffer(&silhouetteStatsBuffer[f], VK_NULL_HANDLE);
        }
    }
}
}  // namespace engine

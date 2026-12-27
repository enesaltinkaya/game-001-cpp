#include "VulkanSilhouettePass.h"
#include "ecs/system/scene/Scene.h"
#include "events/Events.h"
#include "renderer/Renderer.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanFrameResources.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/scene/VulkanScene.h"
#include "renderer/vulkan/scene/VulkanVisibleScenes.h"

namespace engine {
static VulkanPipe  silhouettePipe;
static VulkanPipe  silhouetteDepthPipe;
static VulkanImage silhouetteDepth;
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
} SilhouettePushConstants;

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
                          .usage  = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                          .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                          .width  = static_cast<int>(width),
                          .height = static_cast<int>(height),
                          .noPool = 1);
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
    pc.sceneDepthIndex = sceneDepthIndex;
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

    // ── 2. Silhouette color pass ──────────────────────────────────────────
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
}
}  // namespace engine

#include "VulkanSilhouettePass.h"
#include "ecs/system/scene/Scene.h"
#include "events/Events.h"
#include "renderer/Renderer.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanFrameResources.h"
#include "renderer/vulkan/scene/VulkanScene.h"
#include "renderer/vulkan/scene/VulkanVisibleScenes.h"

namespace engine {
static VulkanPipe silhouettePipe;
static double     elapsedCPU;
static double     elapsedGPU;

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

static void recreatePipeline(void) {
    if (silhouettePipe.pipe) {
        vulkanDestroyPipe(&silhouettePipe);
    }

    // Reversed depth test (reverse-Z: closer = larger depth): LESS passes only
    // where the fragment is farther than what the depth buffer holds, i.e. the
    // silhouette entity is hidden behind an occluder.  Visible fragments equal
    // the stored depth and are rejected, so the shaded pixel stays untouched.
    silhouettePipe = vulkanCreatePipe(.name                 = "scene_silhouette",
                                      .vs                   = "shaders/pass/scene/spv/scene.vert.spv",
                                      .fs                   = "shaders/pass/scene/spv/scene_silhouette.frag.spv",
                                      .colorFormat1         = VK_FORMAT_R16G16B16A16_SFLOAT,
                                      .depthFormat          = VK_FORMAT_D32_SFLOAT,
                                      .depthTestOnly        = 1,
                                      .depthCompareOp       = VK_COMPARE_OP_LESS,
                                      .vertexAttributes     = silhouetteVertexAttrs,
                                      .vertexAttributeCount = 6,
                                      .vertexBindings       = &silhouetteVertexBinding,
                                      .vertexBindingCount   = 1);
}

static void swapchainCreated(void*) {
    recreatePipeline();
}

void VulkanSilhouettePass::added() {
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipeline();
}

void VulkanSilhouettePass::preUpdate() {
    vulkanResetProfile(vulkan.currentCmd, &silhouettePipe.profile, 0);
}

void VulkanSilhouettePass::update() {
    elapsedCPU = utils::nanos();
    elapsedGPU = 0.0;
    if (vulkan.skipFrame) {
        elapsedCPU = utils::nanos() - elapsedCPU;
        return;
    }

    VulkanCommand* cmd           = vulkan.currentCmd;
    VulkanImage*   compositeColor = vulkanFrameResourcesGetCompositeColor();
    VulkanImage*   depthImage     = vulkanFrameResourcesGetDepth();
    if (!cmd || !compositeColor || !depthImage) {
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

    vulkanTransition(cmd, compositeColor, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, 0, 1);

    vulkanBeginProfile(cmd, &silhouettePipe.profile, 0);
    vulkanBeginRender(.cmd    = cmd,
                      .pipe   = &silhouettePipe,
                      .color1 = compositeColor,
                      .depth  = depthImage);

    vulkanViewport(cmd,
                   0,
                   compositeColor->extent.height,
                   compositeColor->extent.width,
                   -((i32)compositeColor->extent.height));
    vulkanScissor(cmd, 0, 0, compositeColor->extent.width, compositeColor->extent.height);

    vulkanBindPipe(cmd, &silhouettePipe);
    u32 fi = renderer.flightIndex;
    for (u32 si = 0; si < visibleSceneCount; si++) {
        const Scene* scene = visibleScenes[si];
        if (!scene->backendScene) continue;
        VulkanScene* vs = static_cast<VulkanScene*>(scene->backendScene);
        if (!vs->totalDraws || !vs->silhouetteEntityCount) continue;

        vulkanBindVertex(cmd, &vs->vertexBuffer, 0, NULL, 0, NULL, 0);
        vulkanBindIndex(cmd, &vs->indexBuffer, 0, VK_INDEX_TYPE_UINT32);

        SilhouettePushConstants pc = {};
        pc.transformBufferAddress      = vs->transformBuffer[fi].address;
        pc.drawInstanceBufferAddress   = vs->drawInstanceBuffer.address;
        pc.culledBufferAddress         = vs->culledBuffer[fi].address;
        pc.jointMatrixBufferAddress    = vs->jointMatrixBuffer[fi].address;
        pc.entitySkinMapBufferAddress  = vs->entitySkinMapBuffer[fi].address;
        pc.prevJointMatrixBufferAddress = vs->prevJointMatrixBuffer[fi].address;
        pc.silhouetteCount = vs->silhouetteEntityCount < MAX_SILHOUETTE_ENTITIES
                                 ? vs->silhouetteEntityCount
                                 : MAX_SILHOUETTE_ENTITIES;
        for (u32 i = 0; i < pc.silhouetteCount; i++) {
            pc.silhouetteEntities[i] = vs->silhouetteEntities[i];
        }
        vulkanPush(cmd, &silhouettePipe, sizeof(pc), &pc);

        // Same opaque buckets the scene pass drew from.
        vkCmdDrawIndexedIndirectCount(cmd->cmd,
                                      vs->indirectBuffer[fi].buf,
                                      0,
                                      vs->drawCountBuffer[fi].buf,
                                      0,
                                      vs->totalDraws,
                                      sizeof(SceneDrawIndexedCommand));
        vkCmdDrawIndexedIndirectCount(cmd->cmd,
                                      vs->dsIndirectBuffer[fi].buf,
                                      0,
                                      vs->dsDrawCountBuffer[fi].buf,
                                      0,
                                      vs->totalDraws,
                                      sizeof(SceneDrawIndexedCommand));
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
    vulkanDestroyPipe(&silhouettePipe);
}
}  // namespace engine

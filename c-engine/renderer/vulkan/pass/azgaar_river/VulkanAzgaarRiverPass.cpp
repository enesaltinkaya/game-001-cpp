#include "renderer/vulkan/pass/azgaar_river/VulkanAzgaarRiverPass.h"
#include "renderer/Renderer.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/command/VulkanCommand.h"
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

VulkanAzgaarRiverPass vulkanAzgaarRiverPass;

VulkanAzgaarRiverPass::VulkanAzgaarRiverPass() : System("azgaar_river") {}

// Must match the GLSL push-constant block in azgaar_river.frag.
typedef struct RiverPushConstants {
    u32 depthIndex;
    u32 width;
    u32 height;
    float nearZ;
    float farZ;
    float projM00;
    float projM11;
    float projM20;
    float projM21;
    u32 materialIndex;
    u32 sceneColorIndex;
} RiverPushConstants;

typedef struct RiverCompositePushConstants {
    u32 riverLayerIndex;
    u32 sceneColorIndex;
    u32 width;
    u32 height;
} RiverCompositePushConstants;

static VulkanPipe pipe;
static VulkanPipe compositePipe;
static VulkanBuffer vertexBuffer;
static VulkanBuffer indexBuffer;
static u32 vertexCount = 0;
static u32 indexCount = 0;
static bool uploaded = false;

// Pending upload (set on game thread, consumed on render thread)
static utils::Thread uploadLock = {.mutex = PTHREAD_MUTEX_INITIALIZER};
static std::vector<SceneVertex> pendingVertexData;
static std::vector<u32> pendingIndexData;
static u32 pendingVertexCount = 0;
static u32 pendingIndexCount = 0;
static bool pendingClear = false;

static VkVertexInputBindingDescription vertexBinding = {
    .binding   = 0,
    .stride    = sizeof(SceneVertex),
    .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
};

static VkVertexInputAttributeDescription vertexAttrs[] = {
    {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
    {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 12},
    {.location = 2, .binding = 0, .format = VK_FORMAT_R32G32B32A32_SFLOAT, .offset = 24},
    {.location = 3, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = 40},
    // Water and ice surfaces do not use skinning joints; reuse the field for
    // the regular/frozen-river/polygon-ice material flag.
    {.location = 4, .binding = 0, .format = VK_FORMAT_R32_UINT, .offset = 48},
};

static void recreatePipelines(void) {
    if (pipe.pipe) vulkanDestroyPipe(&pipe);
    if (compositePipe.pipe) vulkanDestroyPipe(&compositePipe);

    // Ribbons accumulate into an offscreen layer instead of overwriting one
    // another in the scene. The compute pass composites their union once.
    pipe = vulkanCreatePipe(
        .name                 = "azgaar_river",
        .vs                   = "shaders/pass/azgaar_river/spv/azgaar_river.vert.spv",
        .fs                   = "shaders/pass/azgaar_river/spv/azgaar_river.frag.spv",
        .colorFormat1         = VK_FORMAT_R16G16B16A16_SFLOAT,
        .colorFormat2         = VK_FORMAT_R8_UNORM,
        .noCull               = 1,
        .blendRiver           = 1,
        .clearColor1          = {0, 0, 0, 0}, .clearColor1Enabled = 1,
        .clearDepth           = {0, 0}, .clearDepthEnabled = 0,
        .vertexAttributes     = vertexAttrs,
        .vertexAttributeCount = 5,
        .vertexBindings       = &vertexBinding,
        .vertexBindingCount   = 1);
    compositePipe = vulkanCreatePipe(
        .name = "azgaar_river_composite",
        .comp = "shaders/pass/azgaar_river/spv/river_composite.comp.spv");
}

static void swapchainCreated(void*) {
    recreatePipelines();
}

void vulkanAzgaarRiverSetMesh(const void* vertices, u32 vCount,
                               const void* indices, u32 iCount) {
    utils::threadLock(&uploadLock);
    pendingVertexData.clear();
    pendingIndexData.clear();
    pendingVertexCount = pendingIndexCount = 0;
    pendingClear = false;

    pendingVertexCount = vCount;
    pendingIndexCount = iCount;
    pendingVertexData.assign(static_cast<const SceneVertex*>(vertices), static_cast<const SceneVertex*>(vertices) + vCount);
    pendingIndexData.assign(static_cast<const u32*>(indices), static_cast<const u32*>(indices) + iCount);
    utils::threadUnlock(&uploadLock);
}

void vulkanAzgaarRiverClear(void) {
    utils::threadLock(&uploadLock);
    pendingClear = true;
    pendingVertexData.clear();
    pendingIndexData.clear();
    pendingVertexCount = pendingIndexCount = 0;
    utils::threadUnlock(&uploadLock);
}

bool vulkanAzgaarRiverGetGpuMesh(VulkanBuffer** outVertexBuffer,
                                  VulkanBuffer** outIndexBuffer,
                                  u32* outVertexCount,
                                  u32* outIndexCount) {
    utils::threadLock(&uploadLock);
    bool ok = uploaded && vertexBuffer.buf && indexBuffer.buf;
    if (ok) {
        if (outVertexBuffer) *outVertexBuffer = &vertexBuffer;
        if (outIndexBuffer)  *outIndexBuffer  = &indexBuffer;
        if (outVertexCount)  *outVertexCount  = vertexCount;
        if (outIndexCount)   *outIndexCount   = indexCount;
    }
    utils::threadUnlock(&uploadLock);
    return ok;
}

static void uploadPending(void) {
    utils::threadLock(&uploadLock);
    bool hasClear = pendingClear;
    bool hasData = !pendingVertexData.empty() && !pendingIndexData.empty() && pendingVertexCount > 0 && pendingIndexCount > 0;
    if (!hasClear && !hasData) { utils::threadUnlock(&uploadLock); return; }

    const SceneVertex* verts = nullptr;
    const u32* idxs = nullptr;
    u32 vCount = 0, iCount = 0;
    if (hasData) {
        verts = pendingVertexData.data();
        idxs = pendingIndexData.data();
        vCount = pendingVertexCount;
        iCount = pendingIndexCount;
        pendingVertexData.clear();
        pendingIndexData.clear();
        pendingVertexCount = pendingIndexCount = 0;
    }
    pendingClear = false;
    utils::threadUnlock(&uploadLock);

    if (hasClear) {
        utils::threadLock(&uploadLock);
        if (vertexBuffer.buf) vulkanDestroyBuffer(&vertexBuffer, VK_NULL_HANDLE);
        if (indexBuffer.buf) vulkanDestroyBuffer(&indexBuffer, VK_NULL_HANDLE);
        vertexCount = indexCount = 0;
        uploaded = false;
        utils::threadUnlock(&uploadLock);
        return;
    }

    if (!verts || !idxs) {
        return;
    }

    VulkanBuffer vbuf = vulkanCreateGpuBuffer(utils::strtmp("AzgaarRiverVBO"),
                                               vCount * sizeof(SceneVertex),
                                               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    VulkanBuffer ibuf = vulkanCreateGpuBuffer(utils::strtmp("AzgaarRiverIBO"),
                                               iCount * sizeof(u32),
                                               VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);

    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanCopy(.cmd = cmd, .source.data = (void*)verts, .target.buf = &vbuf,
               .size = static_cast<u32>(vCount * sizeof(SceneVertex)));
    vulkanCopy(.cmd = cmd, .source.data = (void*)idxs, .target.buf = &ibuf,
               .size = static_cast<u32>(iCount * sizeof(u32)));
    vulkanTransientEnd(cmd, 1);

    utils::threadLock(&uploadLock);
    if (vertexBuffer.buf) vulkanDestroyBuffer(&vertexBuffer, VK_NULL_HANDLE);
    if (indexBuffer.buf) vulkanDestroyBuffer(&indexBuffer, VK_NULL_HANDLE);
    vertexBuffer = vbuf;
    indexBuffer = ibuf;
    vertexCount = vCount;
    indexCount = iCount;
    uploaded = true;
    utils::threadUnlock(&uploadLock);
}

void VulkanAzgaarRiverPass::added() {
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipelines();
}

void VulkanAzgaarRiverPass::preUpdate() {
    uploadPending();
}

void VulkanAzgaarRiverPass::update() {
    if (vulkan.skipFrame) { return; }

    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd) return;

    VulkanImage* riverCoverage = vulkanFrameResourcesGetRiverCoverage();
    VulkanImage* riverLayer = vulkanFrameResourcesGetRiverLayer();
    if (riverCoverage) {
        VkClearColorValue zero = {};
        vulkanClearColorImage(cmd, riverCoverage, zero);
    }

    utils::threadLock(&uploadLock);
    bool isUploaded = uploaded;
    VulkanBuffer vbufCopy = vertexBuffer;
    VulkanBuffer ibufCopy = indexBuffer;
    u32 idxCount = indexCount;
    utils::threadUnlock(&uploadLock);
    if (!isUploaded || !vbufCopy.buf || !ibufCopy.buf || idxCount == 0) return;

    VulkanImage* sceneColor  = vulkanFrameResourcesGetSceneColor();
    VulkanImage* depthImage  = vulkanFrameResourcesGetDepth();
    VulkanImage* materialImage = vulkanFrameResourcesGetMaterial();
    VulkanImage* sceneCopy = vulkanFrameResourcesGetCompositeColor();
    if (!sceneColor || !depthImage || !materialImage || !sceneCopy ||
        !riverCoverage || !riverLayer) return;

    Entity* camEntity = cameraGetEntity();
    Camera* cam       = camEntity ? getComponent(camEntity->scene, Camera, camEntity->id) : NULL;
    if (!cam) return;

    // The pass is a pure color pass: no depth attachment.  The scene depth
    // buffer is sampled as a texture in the fragment shader for the manual
    // depth test and to recover the carved channel bed below the water
    // surface (same pattern as azgaar_water).  The material G-buffer supplies
    // the terrain ground flag used by the river shader's occlusion test.
    vulkanTransition(cmd, depthImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, materialImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, riverCoverage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
    vulkanTransition(cmd, riverLayer, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);

    // Preserve the opaque scene for refraction.  The composite target is not
    // used again until the later composite pass, so it is a convenient
    // full-resolution scratch image for this pass.
    vulkanCopyColorImage(cmd, sceneColor, sceneCopy,
                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vulkanBeginRender(.cmd      = cmd,
                      .pipe      = &pipe,
                      .color1    = riverLayer,
                      .color2    = riverCoverage);

    vulkanViewport(cmd, 0, riverLayer->extent.height, riverLayer->extent.width,
                   -((i32)riverLayer->extent.height));
    vulkanScissor(cmd, 0, 0, riverLayer->extent.width, riverLayer->extent.height);

    vulkanBindPipe(cmd, &pipe);
    vulkanBindVertex(cmd, &vbufCopy, 0, NULL, 0, NULL, 0);
    vulkanBindIndex(cmd, &ibufCopy, 0, VK_INDEX_TYPE_UINT32);

    RiverPushConstants pc = {
        .depthIndex = (u32)depthImage->sampledPoolIndex,
        .width      = depthImage->extent.width,
        .height     = depthImage->extent.height,
        .nearZ      = cam->znear,
        .farZ       = cam->zfar,
        .projM00    = cam->cameraUbo.projection[0][0],
        .projM11    = cam->cameraUbo.projection[1][1],
        .projM20    = cam->cameraUbo.projection[2][0],
        .projM21    = cam->cameraUbo.projection[2][1],
        .materialIndex = (u32)materialImage->sampledPoolIndex,
        .sceneColorIndex = (u32)sceneCopy->sampledPoolIndex,
    };
    vulkanPush(cmd, &pipe, sizeof(pc), &pc);

    vkCmdDrawIndexed(cmd->cmd, idxCount, 1, 0, 0, 0);
    renderer.drawCalls++;
    renderer.instanceCount++;
    renderer.triangleCount += idxCount / 3;

    vulkanEndRender(cmd);
    vulkanTransition(cmd, riverCoverage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, riverLayer, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);

    // The layer contains sum(waterColor * coverage) and sum(coverage). Fold it
    // over the scene once so overlapping ribbons do not shade or blend twice.
    vulkanTransition(cmd, sceneColor, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
    vulkanBindPipe(cmd, &compositePipe);
    RiverCompositePushConstants rpc = {
        .riverLayerIndex = (u32)riverLayer->sampledPoolIndex,
        .sceneColorIndex = (u32)sceneColor->storagePoolIndex,
        .width = sceneColor->extent.width,
        .height = sceneColor->extent.height,
    };
    vulkanPush(cmd, &compositePipe, sizeof(rpc), &rpc);
    u32 groupsX = (sceneColor->extent.width + 7) / 8;
    u32 groupsY = (sceneColor->extent.height + 7) / 8;
    vulkanDispatch(cmd, &compositePipe, groupsX, groupsY, 1);
    vulkanTransition(cmd, sceneColor, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
}

void VulkanAzgaarRiverPass::removed() {
    vulkanAzgaarRiverClear();
    utils::threadLock(&uploadLock);
    if (vertexBuffer.buf) vulkanDestroyBuffer(&vertexBuffer, VK_NULL_HANDLE);
    if (indexBuffer.buf) vulkanDestroyBuffer(&indexBuffer, VK_NULL_HANDLE);
    vertexCount = indexCount = 0;
    uploaded = false;
    utils::threadUnlock(&uploadLock);
    vulkanDestroyPipe(&pipe);
    vulkanDestroyPipe(&compositePipe);
}
}  // namespace engine

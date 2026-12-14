#include "VulkanRmluiPass.h"
#include "ecs/system/System.h"
#include "ecs/system/window/WindowSystem.h"
#include "image/Image.h"
#include "renderer/Renderer.h"
#include "renderer/gui/rmlui/GuiManagerRmlUi.h"

#include "renderer/texture/TextureManager.h"
#include "renderer/vulkan/resources/VulkanDesc.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "renderer/vulkan/swapchain/VulkanSwapchain.h"
#include "rmlui/wrapper/src/crmlui.h"
#include <unordered_map>

#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"

namespace engine {

static double elapsedCPU;
static double elapsedGPU;

VulkanRmluiPass vulkanRmluiPass;

VulkanRmluiPass::VulkanRmluiPass() : System("rmlui") {}

////////////////////////////////////////////////////////////////////
#define RML_BUFFER_SIZE (1024L * 1024 * 5)
#define MAX_CACHED_RML_GEOMETRY 1000
#define MAX_RML_DRAW_COMMANDS 2048
std::unordered_map<uintptr_t, void*> rmlManagedTextures;

typedef struct RmlInstanceData {
    mat4 transform;
    vec2 translation;
    int textureId;
    int padding;
} RmlInstanceData;

typedef struct RmlGeometry {
    VulkanVirtualBuf vertexVirtualBuf;
    VulkanVirtualBuf indexVirtualBuf;
    RmlInstanceData instanceData;
    u32 numVertices;
    u32 numIndices;
    int entityId;
    uintptr_t texture;
    char inUse;
} RmlGeometry;

static struct {
    uintptr_t vertexBuffer;
    uintptr_t instanceBuffer;
} pushConstant;

static void createBuffers(void);
static void createPipeline(void);
static void freeRemovedGeometries(void);

// A run of consecutive draw commands that share one scissor state. RmlUi
// submits geometry in document/stacking order; each time the scissor state
// changes a new batch starts, so the batches replay in submission order.
typedef struct RmlDrawBatch {
    int scissorEnabled;
    int x, y, w, h;
    u32 first, count;
} RmlDrawBatch;

static std::vector<uintptr_t> geometriesToRemove;
static VulkanPipe pipeline;

static VulkanBuffer vertexBuffer;
static VulkanBuffer indexBuffer;
static VulkanBuffer instanceBuffer;
static VulkanBuffer indirectDraw[FRAMES_IN_FLIGHT];

static std::vector<VkDrawIndexedIndirectCommand> drawCommands;
static std::vector<RmlDrawBatch> drawBatches;

static int viewportW, viewportH;
static int scissorEnabled, scissorX, scissorY, scissorW, scissorH;
static u32 drawCalls, instanceCount, triangleCount;
static mat4 projection, model;

void VulkanRmluiPass::added() {
    glm_mat4_identity(model);
    glm_ortho(0, window.width, 0, window.height, -10000, 10000, projection);

    createBuffers();
    createPipeline();

    guiManagerRmlUi.added();
}

void createBuffers(void) {
    vertexBuffer =
        vulkanCreateCpuBuffer("rmlVertex", RML_BUFFER_SIZE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    indexBuffer =
        vulkanCreateCpuBuffer("rmlIndex", RML_BUFFER_SIZE, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    instanceBuffer = vulkanCreateCpuBuffer("rmlInstance",
                                           sizeof(RmlInstanceData) * MAX_CACHED_RML_GEOMETRY,
                                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    pushConstant.vertexBuffer   = vertexBuffer.address;
    pushConstant.instanceBuffer = instanceBuffer.address;

    for (i32 i = 0, si = FRAMES_IN_FLIGHT; i < si; i++) {
        indirectDraw[i] = vulkanCreateCpuBuffer("rmlIndirect",
                                                sizeof(VkDrawIndexedIndirectCommand) * MAX_RML_DRAW_COMMANDS,
                                                VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
    }
}

void createPipeline(void) {
    pipeline = vulkanCreatePipe(.name         = "rml",
                                .vs           = "shaders/pass/rmlui/spv/vertex.vert.spv",
                                .fs           = "shaders/pass/rmlui/spv/fragment.frag.spv",
                                .colorFormat1 = VK_FORMAT_B8G8R8A8_SRGB,
                                // .clearColor1  = {0, 0, 0, 1},
                                .blend = 1);
}

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////
/////////// RMLUI RELATED STUFF
/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////
void rmlBeginFrame(void) {}

void rmlEndFrame(void) {
    if (vulkan.skipFrame) {
        return;
    }

    VulkanCommand* cmd = vulkan.currentCmd;
    vulkanBeginProfile(cmd, &pipeline.profile, 0);
    vulkanBindPipe(cmd, &pipeline);
    vulkanViewport(cmd, 0, viewportH, viewportW, -viewportH);
    vulkanBindIndex(cmd, &indexBuffer, 0, VK_INDEX_TYPE_UINT32);
    vulkanPush(cmd, &pipeline, sizeof(pushConstant), &pushConstant);

    vulkanBeginRender(.cmd    = cmd,  //
                      .pipe   = &pipeline,
                      .color1 = vulkanSwapchain.currentSwapchainImage);

    if (static_cast<i32>(drawCommands.size()) > 0) {
        vulkanCopy(.target.buf  = &indirectDraw[renderer.flightIndex],
                   .source.data = drawCommands.data(),
                   .size = static_cast<u32>(sizeof(VkDrawIndexedIndirectCommand) * static_cast<i32>(drawCommands.size())));

        for (const RmlDrawBatch& batch : drawBatches) {
            if (batch.scissorEnabled) {
                vulkanScissor(cmd, batch.x, batch.y, batch.w, batch.h);
            } else {
                vulkanScissor(cmd, 0, 0, window.width, window.height);
            }
            vulkanDrawIndexedIndirect(cmd,
                                      &indirectDraw[renderer.flightIndex],
                                      batch.count,
                                      sizeof(VkDrawIndexedIndirectCommand),
                                      static_cast<u64>(batch.first) * sizeof(VkDrawIndexedIndirectCommand));
        }
        drawCalls     += static_cast<i32>(drawCommands.size());
        instanceCount += static_cast<i32>(drawCommands.size());
    }
    vulkanEndRender(cmd);

    vulkanEndProfile(vulkan.currentCmd, &pipeline.profile, 0);
    elapsedGPU = pipeline.profile.elapsed;

    drawCommands.clear();
    drawBatches.clear();
}

uintptr_t rmlLoadTexture(int* outX, int* outY, const char* path) {
    if (utils::strStartsWith(path, "fb-")) {
        Texture* texture = getTextureByName(path);
        if (!texture) {
            return 0;
        }
        if (outX) {
            *outX = texture->image.width;
        }
        if (outY) {
            *outY = texture->image.height;
        }
        if (!texture) {
            utils::warn("could not find %s returning dummy image", path);
            return (uintptr_t)&vulkanResources.dummyImage;
        }
        return (uintptr_t)texture->backendImg;
    }

    utils::Image image = utils::imageLoad(path);

    VulkanImage* img = new VulkanImage{vulkanCreateImage(.name   = path,  //
                             .width  = image.width,
                             .height = image.height,
                             .format = static_cast<VkFormat>(image.vkFormat ? image.vkFormat : VK_FORMAT_R8G8B8A8_UNORM))};
    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd, .target.img = img, .source.data = (void*)image.data, .size = static_cast<u32>(image.size));
    vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransientEnd(cmd, 0);

    uintptr_t texKey = (uintptr_t)img->img;
    rmlManagedTextures[texKey] = 0;

    if (outX) {
        *outX = image.width;
    }
    if (outY) {
        *outY = image.height;
    }

    utils::imageDestory(&image);
    return (uintptr_t)img;
}

uintptr_t rmlGenerateTexture(const unsigned char* data, size_t size, int x, int y) {
    static int counter;
    const char* name   = utils::strtmp("rml generated: %d", counter++);
    VulkanImage* img = new VulkanImage{vulkanCreateImage(.name = name, .width = x, .height = y)};
    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd, .target.img = img, .source.data = (void*)data, .size = static_cast<u32>(size));
    vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransientEnd(cmd, 0);

    uintptr_t texKey = (uintptr_t)img->img;
    rmlManagedTextures[texKey] = 0;
    return (uintptr_t)img;
}

void rmlReleaseTexture(uintptr_t textureHandleOut) {
    VulkanImage* img = (VulkanImage*)textureHandleOut;
    uintptr_t texKey = (uintptr_t)img->img;
    if (rmlManagedTextures.contains(texKey)) {
        vulkanDestroyImage(img, NULL);
        rmlManagedTextures.erase(texKey);
        delete img;
    }
}

static RmlGeometry geometryPool[MAX_CACHED_RML_GEOMETRY];
static int geometryPoolCursor;

static RmlGeometry* getGeometryFromPool(void) {
    RmlGeometry* item;
    while (1) {
        item           = &geometryPool[geometryPoolCursor];
        item->entityId = geometryPoolCursor;
        geometryPoolCursor++;
        if (geometryPoolCursor > MAX_CACHED_RML_GEOMETRY - 1) {
            geometryPoolCursor = 0;
        }
        if (!item->inUse) {
            break;
        }
    }
    item->inUse = 1;
    return item;
}

uintptr_t rmlCompileGeometry(RmlVertex* vertices,
                             int vertexCount,
                             const int* indices,
                             int indexCount) {
    RmlGeometry* rmlGeometry = getGeometryFromPool();

    rmlGeometry->numIndices  = indexCount;
    rmlGeometry->numVertices = vertexCount;

    rmlGeometry->vertexVirtualBuf =
        vulkanBufferAllocateVirtual(&vertexBuffer, sizeof(RmlVertex) * vertexCount, 4);
    vulkanCopy(.target.buf          = &vertexBuffer,
               .target.bufferOffset = static_cast<u32>(rmlGeometry->vertexVirtualBuf.offset),
               .source.data         = vertices,
               .size                = static_cast<u32>(sizeof(RmlVertex) * vertexCount));

    rmlGeometry->indexVirtualBuf =
        vulkanBufferAllocateVirtual(&indexBuffer, sizeof(int) * indexCount, 4);
    vulkanCopy(.target.buf          = &indexBuffer,  //
               .target.bufferOffset = static_cast<u32>(rmlGeometry->indexVirtualBuf.offset),
               .source.data         = (void*)indices,
               .size                = static_cast<u32>(sizeof(u32) * indexCount));

    return (uintptr_t)rmlGeometry;
}

void rmlReleaseGeometry(uintptr_t geometryHandle) {
    geometriesToRemove.push_back(geometryHandle);
}

void rmlRenderGeometry(uintptr_t rmlGeometryHandle,
                       float translationX,
                       float translationY,
                       uintptr_t texture) {
    if (vulkan.skipFrame) {
        return;
    }

    RmlGeometry* rmlGeometry = (RmlGeometry*)rmlGeometryHandle;
    rmlGeometry->texture     = texture;
    glm_mat4_mul(projection, model, rmlGeometry->instanceData.transform);
    rmlGeometry->instanceData.translation[0] = translationX;
    rmlGeometry->instanceData.translation[1] = translationY;

    if (rmlGeometry->texture) {
        VulkanImage* img                    = (VulkanImage*)rmlGeometry->texture;
        rmlGeometry->instanceData.textureId = img->sampledPoolIndex;
    } else {
        rmlGeometry->instanceData.textureId = 0;
    }

    vulkanCopy(.target.buf          = &instanceBuffer,
               .target.bufferOffset = static_cast<u32>(sizeof(RmlInstanceData) * rmlGeometry->entityId),
               .source.data         = &rmlGeometry->instanceData,
               .size                = sizeof(RmlInstanceData));

    VkDrawIndexedIndirectCommand command = {
        .indexCount    = rmlGeometry->numIndices,
        .instanceCount = 1,
        .firstIndex    = static_cast<uint32_t>(rmlGeometry->indexVirtualBuf.offset / sizeof(int)),
        .vertexOffset  = static_cast<int32_t>(rmlGeometry->vertexVirtualBuf.offset / sizeof(RmlVertex)),
        .firstInstance = static_cast<uint32_t>(rmlGeometry->entityId),
    };
    triangleCount += rmlGeometry->numIndices / 3;

    if (static_cast<i32>(drawCommands.size()) >= MAX_RML_DRAW_COMMANDS) {
        static char warned;
        if (!warned) {
            warned = 1;
            utils::warn("rmlui: draw command buffer overflow (%d), dropping geometry", MAX_RML_DRAW_COMMANDS);
        }
        return;
    }

    // Start a new batch whenever the scissor state changed, so replay keeps
    // RmlUi's submission order (documents and clipped children in order).
    bool newBatch = drawBatches.empty();
    if (!newBatch) {
        const RmlDrawBatch& last = drawBatches.back();
        newBatch                 = !(last.scissorEnabled == scissorEnabled &&
                                     (!scissorEnabled || (last.x == scissorX && last.y == scissorY &&
                                                          last.w == scissorW && last.h == scissorH)));
    }
    if (newBatch) {
        drawBatches.push_back(
            RmlDrawBatch{scissorEnabled, scissorX, scissorY, scissorW, scissorH,
                         static_cast<u32>(drawCommands.size()), 1});
    } else {
        drawBatches.back().count++;
    }

    drawCommands.push_back(command);
}

void rmlEnableScissorRegion(char enable) {
    scissorEnabled = (int)enable;
}

void rmlSetScissorRegion(int x, int y, int width, int height) {
    scissorX = x;
    scissorY = y;
    scissorW = width;
    scissorH = height;
}

void rmlSetTransform(void* transform) {
    if (transform) {
        memcpy(model, transform, sizeof(mat4));
    } else {
        glm_mat4_identity(model);
    }
}

void rmlSetViewport(int width, int height) {
    viewportW = width;
    viewportH = height;
}

void VulkanRmluiPass::preUpdate() {
    vulkanResetProfile(vulkan.currentCmd, &pipeline.profile, 0);
}

void VulkanRmluiPass::postUpdate() {
    freeRemovedGeometries();
    glm_ortho(0, window.width, window.height, 0, -10000, 10000, projection);

    vulkanRmluiPass.cpuElapsed = elapsedCPU;
    vulkanRmluiPass.gpuElapsed = elapsedGPU;
    elapsedCPU                 = utils::nanos();
    guiManagerRmlUi.postUpdate();

    renderer.drawCalls     += drawCalls;
    renderer.instanceCount += instanceCount;
    renderer.triangleCount += triangleCount;

    drawCalls     = 0;
    instanceCount = 0;
    triangleCount = 0;

    elapsedCPU = utils::nanos() - elapsedCPU;
}

void VulkanRmluiPass::removed() {
    guiManagerRmlUi.removed();

    freeRemovedGeometries();

    vulkanDestroyBuffer(&vertexBuffer, NULL);
    vulkanDestroyBuffer(&indexBuffer, NULL);
    vulkanDestroyBuffer(&instanceBuffer, NULL);
    for (i32 i = 0, si = FRAMES_IN_FLIGHT; i < si; i++) {
        vulkanDestroyBuffer(&indirectDraw[i], NULL);
    }

    vulkanDestroyPipe(&pipeline);

}

void freeRemovedGeometries(void) {
    for (int i = 0, si = static_cast<i32>(geometriesToRemove.size()); i < si; i++) {
        RmlGeometry* rmlGeometry = (RmlGeometry*)geometriesToRemove[i];
        vulkanBufferDestroyVirtual(&rmlGeometry->indexVirtualBuf);
        vulkanBufferDestroyVirtual(&rmlGeometry->vertexVirtualBuf);
        *rmlGeometry = RmlGeometry{};
    }
    geometriesToRemove.clear();
}
}  // namespace engine

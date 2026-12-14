#include "UpscalerPrep.h"

#include "ecs/system/window/WindowSystem.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pass/dof/VulkanDofPass.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"

namespace engine {
namespace {

/* The push-constant blocks mirror the shaders' `layout(push_constant)`
 * declarations in shaders/pass/fsr/. */
struct ReactivePushConstants {
    u32 opaqueColorIndex;
    u32 compositeColorIndex;
    u32 reactiveMaskIndex;
    u32 width;
    u32 height;
    u32 materialIndex;
    u32 depthIndex;
    u32 normalsIndex;
    u32 tcMaskIndex;
};

struct SkyVelocityPushConstants {
    u32 depthIndex;
    u32 velocityIndex;
    u32 width;
    u32 height;
};

struct ReflVelocityPushConstants {
    u32 depthIndex;
    u32 normalsIndex;
    u32 velocityIndex;
    u32 materialIndex;
    u32 width;
    u32 height;
};

VulkanImage reactiveMaskImage;
VulkanImage tcMaskImage;
u32 maskWidth  = 0;
u32 maskHeight = 0;
char maskEnabled = 1;

VulkanPipe reactivePipe;
VulkanPipe skyVelocityPipe;
VulkanPipe reflVelocityPipe;
char pipesReady = 0;

void destroyPipes(void) {
    for (VulkanPipe* pipe : {&reactivePipe, &skyVelocityPipe, &reflVelocityPipe}) {
        if (pipe->pipe) {
            vulkanDestroyPipe(pipe);
            *pipe = VulkanPipe{};
        }
    }
    pipesReady = 0;
}

void destroyMasks(void) {
    for (VulkanImage* img : {&reactiveMaskImage, &tcMaskImage}) {
        if (img->img) {
            vulkanDestroyImage(img, nullptr);
            *img = VulkanImage{};
        }
    }
    maskWidth = maskHeight = 0;
}

void fillSkyVelocity(VulkanCommand* cmd, VulkanImage* depth, VulkanImage* velocity) {
    if (!skyVelocityPipe.pipe || !velocity || !depth) {
        return;
    }
    vulkanBindPipe(cmd, &skyVelocityPipe);
    SkyVelocityPushConstants pc = {
        .depthIndex    = (u32)depth->sampledPoolIndex,
        .velocityIndex = (u32)velocity->storagePoolIndex,
        .width         = velocity->extent.width,
        .height        = velocity->extent.height,
    };
    vulkanPush(cmd, &skyVelocityPipe, sizeof(pc), &pc);
    vulkanDispatch(cmd, &skyVelocityPipe, (velocity->extent.width + 7) / 8,
                   (velocity->extent.height + 7) / 8, 1);
}

void fillReflectionVelocity(VulkanCommand* cmd, VulkanImage* depth, VulkanImage* normals,
                            VulkanImage* velocity, VulkanImage* material) {
    if (!reflVelocityPipe.pipe || !depth || !normals || !velocity || !material) {
        return;
    }
    vulkanBindPipe(cmd, &reflVelocityPipe);
    ReflVelocityPushConstants pc = {
        .depthIndex    = (u32)depth->sampledPoolIndex,
        .normalsIndex  = (u32)normals->sampledPoolIndex,
        .velocityIndex = (u32)velocity->storagePoolIndex,
        .materialIndex = (u32)material->sampledPoolIndex,
        .width         = velocity->extent.width,
        .height        = velocity->extent.height,
    };
    vulkanPush(cmd, &reflVelocityPipe, sizeof(pc), &pc);
    vulkanDispatch(cmd, &reflVelocityPipe, (velocity->extent.width + 7) / 8,
                   (velocity->extent.height + 7) / 8, 1);
}

/* The reactive mask from the material / normal / depth buffer plus the
 * composite-minus-opaque difference. The alpha-cutout edge detection must
 * always run (it is independent of compositing); only the composite-difference
 * part is skipped when scene and composite are identical (no SSR / AO active). */
void generateReactiveMask(VulkanCommand* cmd, VulkanImage* sceneColor, VulkanImage* compositeColor,
                          VulkanImage* material, VulkanImage* depth, VulkanImage* normals) {
    if (!reactivePipe.pipe || !reactiveMaskImage.img || !material || !depth || !normals) {
        return;
    }
    vulkanBindPipe(cmd, &reactivePipe);
    ReactivePushConstants pc = {
        .opaqueColorIndex    = sceneColor ? (u32)sceneColor->sampledPoolIndex
                                          : (u32)compositeColor->sampledPoolIndex,
        .compositeColorIndex = (u32)compositeColor->sampledPoolIndex,
        .reactiveMaskIndex   = (u32)reactiveMaskImage.storagePoolIndex,
        .width               = reactiveMaskImage.extent.width,
        .height              = reactiveMaskImage.extent.height,
        .materialIndex       = (u32)material->sampledPoolIndex,
        .depthIndex          = (u32)depth->sampledPoolIndex,
        .normalsIndex        = (u32)normals->sampledPoolIndex,
        .tcMaskIndex         = (u32)tcMaskImage.storagePoolIndex,
    };
    vulkanPush(cmd, &reactivePipe, sizeof(pc), &pc);
    vulkanDispatch(cmd, &reactivePipe, (reactiveMaskImage.extent.width + 7) / 8,
                   (reactiveMaskImage.extent.height + 7) / 8, 1);
}

}  // namespace

char upscalerPrepInit(void) {
    if (pipesReady) {
        return 1;
    }
    reactivePipe     = vulkanCreatePipe(.name = "upscaler_reactive",
                                        .comp = "shaders/pass/fsr/spv/reactive.comp.spv");
    skyVelocityPipe  = vulkanCreatePipe(.name = "upscaler_sky_velocity",
                                        .comp = "shaders/pass/fsr/spv/sky_velocity.comp.spv");
    reflVelocityPipe = vulkanCreatePipe(.name = "upscaler_refl_velocity",
                                        .comp = "shaders/pass/fsr/spv/reflection_velocity.comp.spv");
    if (!reactivePipe.pipe || !skyVelocityPipe.pipe || !reflVelocityPipe.pipe) {
        destroyPipes();
        return 0;
    }
    pipesReady = 1;
    return 1;
}

void upscalerPrepShutdown(void) {
    destroyMasks();
    destroyPipes();
}

char upscalerPrepEnsure(u32 renderWidth, u32 renderHeight) {
    if (!pipesReady && !upscalerPrepInit()) {
        return 0;
    }
    if (renderWidth == 0 || renderHeight == 0) {
        return 0;
    }
    if (reactiveMaskImage.img && tcMaskImage.img && maskWidth == renderWidth &&
        maskHeight == renderHeight) {
        return 1;
    }

    destroyMasks();
    reactiveMaskImage =
        vulkanCreateImage(.name   = "UpscalerReactiveMask",
                          .format = VK_FORMAT_R32_SFLOAT,
                          /* TRANSFER_SRC: the debug frame-image dump
                           * (ENGINE_DEBUG_DUMP_IMAGES=reactive) blits it
                           * through a TRANSFER_SRC transition. */
                          .usage  = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                    VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                          .width  = (int)renderWidth,
                          .height = (int)renderHeight);
    tcMaskImage =
        vulkanCreateImage(.name   = "UpscalerTCMask",
                          .format = VK_FORMAT_R32_SFLOAT,
                          .usage  = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                    VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                          .width  = (int)renderWidth,
                          .height = (int)renderHeight);
    if (!reactiveMaskImage.img || !tcMaskImage.img) {
        destroyMasks();
        utils::error("upscalerPrep: could not allocate the %ux%u mask images", renderWidth,
                     renderHeight);
        return 0;
    }
    maskWidth  = renderWidth;
    maskHeight = renderHeight;

    /* Leave UNDEFINED for good before the first write: an undefined layout is
     * not a legal barrier source, and the mask is only ever read after being
     * written. */
    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanTransition(cmd, &reactiveMaskImage, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
    vulkanTransition(cmd, &tcMaskImage, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
    vulkanTransientEnd(cmd, true);
    return 1;
}

void upscalerPrepRelease(void) {
    destroyMasks();
}

void upscalerPrepRun(VulkanCommand* cmd, VulkanImage* color, VulkanImage* sceneColor,
                     VulkanImage* depth, VulkanImage* velocity, VulkanImage* material,
                     VulkanImage* normals) {
    if (!velocity || !depth) {
        return;
    }

    /* Fill background motion vectors for sky pixels, then overwrite the floor
     * reflections' with their own. */
    vulkanTransition(cmd, velocity, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
    fillSkyVelocity(cmd, depth, velocity);
    fillReflectionVelocity(cmd, depth, normals, velocity, material);
    vulkanTransition(cmd, velocity, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);

    if (!maskEnabled || !reactiveMaskImage.img) {
        return;
    }
    vulkanTransition(cmd, &reactiveMaskImage, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
    vulkanTransition(cmd, &tcMaskImage, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
    generateReactiveMask(cmd, (color != sceneColor) ? sceneColor : nullptr, color, material, depth,
                         normals);
    /* DOF-blurred pixels are marked reactive so the upscaler does not
     * accumulate detail the blur will destroy (max-blend into the mask the
     * dispatch above just wrote). */
    vulkanDofPassApplyReactiveMask(cmd, depth);
    vulkanTransition(cmd, &reactiveMaskImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, &tcMaskImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
}

VulkanImage* upscalerPrepGetReactiveMask(void) {
    return reactiveMaskImage.img ? &reactiveMaskImage : nullptr;
}

VulkanImage* upscalerPrepGetTCMask(void) {
    return tcMaskImage.img ? &tcMaskImage : nullptr;
}

void upscalerPrepSetEnabled(char enabled) {
    maskEnabled = enabled;
}

char upscalerPrepGetEnabled(void) {
    return maskEnabled;
}
}  // namespace engine

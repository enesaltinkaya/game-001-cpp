#include "VulkanDittoSrChain.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "DittoSrAbi.h"
#include "Utils.h"
#include "VulkanDittoSrPass.h"
#include "ecs/Ecs.h"
#include "ecs/system/camera/CameraComponent.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/window/WindowSystem.h"
#include "renderer/Renderer.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/barrier/VulkanBarrier.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pass/dof/VulkanDofPass.h"
#include "renderer/vulkan/pass/upscaler/UpscalerPrep.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/pipeline/VulkanProfile.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"
#include "renderer/vulkan/resources/VulkanDesc.h"
#include "renderer/vulkan/resources/VulkanFrameResources.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "renderer/vulkan/utils/VulkanUtils.h"

namespace engine {
namespace {

/* upscale.comp runs 16 x 8 (upstream's kUpGX / kUpGY); the other three are 8 x 8. */
constexpr u32 kUpGX = 16, kUpGY = 8;
constexpr u32 kGroup = 8;

/* The engine's velocity buffer is read as `prevUv = uv - mv / renderSize`
 * (what taa.comp does), and DittoSR's mvToUv is the same "previous uv = uv +
 * mv x mvToUv" convention FSR 3.1 documents — so the scale is -1 over the
 * render size, and the vectors carry no jitter (sky_velocity.comp is explicit
 * that the motion-vector convention excludes it), hence jitCancel stays 0. */

/* --------------------------------------------------------- the shipping table --
 * Upstream's DittoSettings defaults, applied through its ditto_fill_constants()
 * formulas. The diff harness deliberately uses other numbers to light up
 * branches; these are the ones that are meant to look good. */
struct Settings {
    float alphaRest     = 0.1f;
    float conf          = 0.05f;
    float gammaRest     = 3.0f;
    float width         = 0.8f;
    float react         = 1.0f;
    float reactiveScale = 1.0f;
    float exposureScale = 1.0f;
    float motionGamma   = 1.5f;
    float motionShare   = 0.15f;
    float motionMinMax  = 0.0f;
    float changeScale   = 1.0f;
    float shareFar      = 0.2f;
    float shareNear     = 3.0f;
    float encodePower   = 0.5f;
    float motionNear    = 1.5f;
    float splitClip     = 1.0f;
    float autoReactive  = 0.5f;
    float stabStep      = 0.34f;
    float frameWeight   = 2.0f;
    float historySharpen= 1.0f;
    float fusedSharpen  = 1.0f;
    float alphaSlow     = 0.15f;
    float rampLo        = 0.25f;
    float rampHi        = 2.0f;
    float depthStabFrom = 30.0f;
};
Settings settings;

struct Chain {
    /* [0] / [1] are the ping-pong slots: `cur` is the one this frame writes,
     * `cur ^ 1` the one it reads (last frame's). One image read and written by
     * the same dispatch would be a hazard. */
    VulkanImage mda[2];       // RGBA16F, render size: the motion and the nearest depth
    VulkanImage motion[2];    // RGBA8, render size: the motion pass' own output
    VulkanImage hist[2];      // output size: the temporal history
    VulkanImage stab[2];      // R8G8, output size: the level and the anti-shimmer's sign
    VulkanImage mom[2];       // RG16F, output size: the clip box's luma moments
    VulkanImage change[2];    // R32F, 1x1: how much of the image changed
    VulkanImage exposure[2];  // R32F, 1x1: the measured auto exposure
    VulkanImage output;       // RGBA16F, output size: what the frame consumes

    u32 rw = 0, rh = 0, ow = 0, oh = 0;
    int cur   = 0;
    char reset = 1;
    /* Whether the chain took the previous frame. A provider switch hands the
     * ratio axis to DittoSR while this chain's history images still hold the
     * state of its last session (FSR does not touch them), so the first frame
     * back has to start over — the same reason `mode` is tracked. */
    char wasEnabled = 0;
    RendererUpscalerMode mode = RENDERER_UPSCALER_COUNT;
};
Chain chain;

VulkanBuffer constBuf[FRAMES_IN_FLIGHT];
VulkanDesc constDesc[FRAMES_IN_FLIGHT];
VulkanPipe pipes[4];
char pipesReady  = 0;
char haveHist10  = 0;
char resourcesReady = 0;
VulkanProfile profile;
char profileReady = 0;

constexpr VkImageUsageFlags kScratchUsage =
    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

VkFormat historyFormat(void) {
    /* DittoSR's own default is RGB10A2 (half the bandwidth of RGBA16F, and its
     * stores are dithered by half a step — see hstore()). A device without the
     * storage feature falls back, and the constant follows the image. */
    return haveHist10 ? VK_FORMAT_A2B10G10R10_UNORM_PACK32 : VK_FORMAT_R16G16B16A16_SFLOAT;
}

VulkanImage makeScratch(const char* name, VkFormat format, u32 w, u32 h) {
    return vulkanCreateImage(.name = name, .format = format, .usage = kScratchUsage, .width = (int)w,
                             .height = (int)h);
}

void destroyScratch(VulkanImage* img) {
    if (img->img) {
        vulkanDestroyImage(img, nullptr);
        *img = VulkanImage{};
    }
}

/* Every persistent image in one list, so allocation, teardown and the layout
 * bookkeeping can never drift apart. */
std::vector<VulkanImage*> chainImageList(void) {
    std::vector<VulkanImage*> list = {&chain.output};
    for (int i = 0; i < 2; i++) {
        list.push_back(&chain.mda[i]);
        list.push_back(&chain.motion[i]);
        list.push_back(&chain.hist[i]);
        list.push_back(&chain.stab[i]);
        list.push_back(&chain.mom[i]);
        list.push_back(&chain.change[i]);
        list.push_back(&chain.exposure[i]);
    }
    return list;
}

void destroyResources(void) {
    for (VulkanImage* img : chainImageList()) {
        destroyScratch(img);
    }
    chain.rw = chain.rh = chain.ow = chain.oh = 0;
    resourcesReady                            = 0;
}

void destroyConstants(void) {
    for (VulkanBuffer& buf : constBuf) {
        if (buf.buf) {
            vulkanDestroyBuffer(&buf, nullptr);
            buf = VulkanBuffer{};
        }
    }
    for (VulkanDesc& desc : constDesc) {
        if (desc.set) {
            vulkanDestroyDesc(&desc);
            desc = VulkanDesc{};
        }
    }
}

/* The four GLSL ports, in dispatch order. They all read the engine's bindless
 * set (index 0) plus the constants (index 1), so one descriptor layout serves
 * every pipe and any frame's constant set binds into any of them. */
char createPipes(void) {
    if (pipesReady) {
        return 1;
    }
    const char* comp[4] = {
        "shaders/pass/dittosr/spv/convert.comp.spv",
        "shaders/pass/dittosr/spv/motion.comp.spv",
        "shaders/pass/dittosr/spv/upscale.comp.spv",
        "shaders/pass/dittosr/spv/sharpen.comp.spv",
    };
    const char* names[4] = {"dittosr_convert", "dittosr_motion", "dittosr_upscale", "dittosr_sharpen"};
    for (int i = 0; i < 4; i++) {
        pipes[i] = vulkanCreatePipe(.name = names[i], .comp = comp[i], .set1 = &constDesc[0]);
        if (!pipes[i].pipe) {
            utils::error("dittosr: could not create the %s pipeline", names[i]);
            return 0;
        }
    }
    pipesReady = 1;
    return 1;
}

char createConstants(void) {
    if (constBuf[0].buf) {
        return 1;
    }
    for (int f = 0; f < FRAMES_IN_FLIGHT; f++) {
        char name[64];
        snprintf(name, sizeof(name), "dittoSrConst%d", f);
        constBuf[f] = vulkanCreateCpuBuffer(name, sizeof(DittoConstants), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        if (!constBuf[f].buf) {
            utils::error("dittosr: no constant buffer");
            return 0;
        }
        constDesc[f] = vulkanCreateDesc(.name = name, .ubos = 1);
        vulkanUpdateDesc(&constDesc[f], VULKAN_BINDING_UBO, &constBuf[f], 0, 0);
    }
    return 1;
}

char createResources(u32 rw, u32 rh, u32 ow, u32 oh) {
    chain.rw = rw;
    chain.rh = rh;
    chain.ow = ow;
    chain.oh = oh;

    chain.output = makeScratch("DittoSrOutput", VK_FORMAT_R16G16B16A16_SFLOAT, ow, oh);
    for (int i = 0; i < 2; i++) {
        char name[64];
        snprintf(name, sizeof(name), "DittoSrMda_%d", i);
        chain.mda[i] = makeScratch(name, VK_FORMAT_R16G16B16A16_SFLOAT, rw, rh);
        snprintf(name, sizeof(name), "DittoSrMotion_%d", i);
        chain.motion[i] = makeScratch(name, VK_FORMAT_R8G8B8A8_UNORM, rw, rh);
        snprintf(name, sizeof(name), "DittoSrHist_%d", i);
        chain.hist[i] = makeScratch(name, historyFormat(), ow, oh);
        /* R8G8, not R8: the anti-shimmer is always compiled into the Vulkan
         * upscale (common.hlsli), and its running sign lives in .y. */
        snprintf(name, sizeof(name), "DittoSrStab_%d", i);
        chain.stab[i] = makeScratch(name, VK_FORMAT_R8G8_UNORM, ow, oh);
        snprintf(name, sizeof(name), "DittoSrMom_%d", i);
        chain.mom[i] = makeScratch(name, VK_FORMAT_R16G16_SFLOAT, ow, oh);
        snprintf(name, sizeof(name), "DittoSrChange_%d", i);
        chain.change[i] = makeScratch(name, VK_FORMAT_R32_SFLOAT, 1, 1);
        snprintf(name, sizeof(name), "DittoSrExposure_%d", i);
        chain.exposure[i] = makeScratch(name, VK_FORMAT_R32_SFLOAT, 1, 1);
    }

    for (VulkanImage* img : chainImageList()) {
        if (!img->img) {
            utils::error("dittosr: could not allocate %s (format %d, %ux%u)",
                         img->name.data ? img->name.data : "?", (int)img->format, img->extent.width,
                         img->extent.height);
            destroyResources();
            return 0;
        }
    }

    /* Leave UNDEFINED for good before anything touches them: an undefined
     * layout is not a legal barrier source, and the reset clears below rely on
     * vulkanClearColorImage being able to save and restore a real one. */
    VulkanCommand* cmd = vulkanTransientBegin();
    for (VulkanImage* img : chainImageList()) {
        vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
    }
    vulkanTransientEnd(cmd, true);

    resourcesReady = 1;
    utils::info("dittosr: chain ready (%ux%u -> %ux%u, history %s)", rw, rh, ow, oh,
                haveHist10 ? "RGB10A2" : "RGBA16F");
    return 1;
}

char ensureResources(u32 rw, u32 rh, u32 ow, u32 oh) {
    if (resourcesReady && chain.rw == rw && chain.rh == rh && chain.ow == ow && chain.oh == oh) {
        return 1;
    }
    destroyResources();
    if (!createResources(rw, rh, ow, oh)) {
        return 0;
    }
    chain.reset = 1;
    return 1;
}

/* ---------------------------------------------------------------- constants -- */
void fillConstants(DittoConstants* k, const Camera* camera, float jitX, float jitY, char hasReactive,
                   char hasExposure, float sharpness) {
    const u32 rw = chain.rw, rh = chain.rh, ow = chain.ow, oh = chain.oh;
    *k = DittoConstants{};
    k->rs     = F2{(float)rw, (float)rh};
    k->os     = F2{(float)ow, (float)oh};
    k->rsRcp  = F2{1.0f / (float)rw, 1.0f / (float)rh};
    k->osRcp  = F2{1.0f / (float)ow, 1.0f / (float)oh};
    k->jit    = F2{jitX, jitY};
    k->ratio  = (float)ow / (float)rw;

    /* The narrow Gaussian is narrower at low ratios (upstream constants.h). */
    float lo   = k->ratio <= 1.5f ? 0.0f : k->ratio >= 2.0f ? 1.0f : (k->ratio - 1.5f) / 0.5f;
    k->width   = settings.width * (0.875f + 0.125f * lo);
    /* ... and the far share and the anti-shimmer step down by 3x. */
    float hr   = k->ratio <= 2.0f ? 0.0f : k->ratio >= 3.0f ? 1.0f : k->ratio - 2.0f;

    k->alphaRest     = settings.alphaRest;
    k->conf          = settings.conf;
    k->reset         = chain.reset ? 1.0f : 0.0f;
    k->gammaRest     = settings.gammaRest;
    k->react         = settings.react;
    k->reactiveScale = settings.reactiveScale;
    k->mvScale       = F2{-1.0f / (float)rw, -1.0f / (float)rh};
    k->mvSize        = F2{(float)rw, (float)rh};
    k->depthInverted = 1.0f;  // the engine stores reversed depth
    k->preExposure   = 1.0f;
    k->hdr           = 1.0f;  // the engine's colour input is linear HDR
    k->exposureScale = settings.exposureScale;
    /* hasExposure says "the 1x1 exposure index holds one", which the measured
     * auto-exposure does just as well as a game-supplied texture — upstream
     * passes `exposure != nullptr || autoExposure` for exactly that. */
    k->hasExposure  = hasExposure ? 1.0f : 0.0f;
    k->autoExposure = hasExposure ? 1.0f : 0.0f;
    k->hasReactive  = hasReactive ? 1.0f : 0.0f;
    /* The game's mask wins, so DittoSR's own derived one only runs without it. */
    k->autoReactive = hasReactive ? 0.0f : settings.autoReactive;

    k->motionGamma  = settings.motionGamma;
    k->motionShare  = settings.motionShare;
    k->motionMinMax = settings.motionMinMax;
    k->changeScale  = settings.changeScale;
    k->shareFar     = settings.shareFar * (1.0f - 0.5f * hr);
    k->shareNear    = settings.shareNear;
    k->encodePower  = settings.encodePower;
    k->motionNear   = settings.motionNear;
    k->splitClip    = settings.splitClip;
    k->history10    = haveHist10 ? 1.0f : 0.0f;

    k->frameWeight = settings.frameWeight < 0.25f ? 0.25f
                     : settings.frameWeight > 4.0f ? 4.0f
                                                   : settings.frameWeight;
    float r15      = k->ratio <= 1.0f ? 0.0f : k->ratio >= 1.5f ? 1.0f : (k->ratio - 1.0f) / 0.5f;
    k->frameWeight *= 0.5f + 0.5f * r15;

    k->stabStep       = settings.stabStep;
    k->historySharpen = settings.historySharpen > 0.0f ? (0.03f + 0.02f * hr) * settings.historySharpen : 0.0f;
    /* -1 in the ini means "by the ratio"; the port always compiles the
     * anti-shimmer in, so the texture is R8G8 either way. */
    float as          = 0.6f - 0.15f * hr;
    k->antiShimmer    = as > 0.9f ? 0.9f : as;

    k->rampLo    = settings.rampLo;
    k->rampHi    = settings.rampHi;
    k->alphaSlow = settings.alphaSlow;
    k->depthStab = 0.0f;  // upstream's experiment, off
    {
        float zn = camera->znear > 0.0f ? camera->znear : 0.1f;
        k->farNear = zn / (settings.depthStabFrom > 1e-4f ? settings.depthStabFrom : 1e-4f);
    }

    k->sharpness = sharpness;
    /* 0 CAS, 1 RCAS, 2 off. The engine's sharpening slider is CAS's range, so
     * CAS it is — and at CAS's own default strength upstream skips the pass
     * entirely ("its pass' cost for a change hardly seen"). */
    k->sharpenMode = 0.0f;
    if (std::fabsf(sharpness - 0.6f) < 0.005f) {
        k->sharpenMode = 2.0f;
    }
    /* The fused sharpening (the upscale sharpens and writes the output itself,
     * no sharpening pass). Not above 2.5x, where the separate pass' clamp to
     * the output's neighbours holds a pan's shimmer. */
    k->fusedSharpen =
        (k->sharpenMode == 0.0f && settings.fusedSharpen > 0.0f && k->ratio <= 2.55f)
            ? settings.fusedSharpen
            : 0.0f;
    /* upscale.hlsl's option bits: 1 the temporal clip box, 2 the linear blend,
     * 16 the blend alone, 128 the thin-feature lock — upstream's defaults
     * (tempBox, linBlend = 4, upThinLock). */
    k->upBits = 1.0f + 2.0f + 16.0f + 128.0f;
}

/* --------------------------------------------------------------- dispatching -- */
void dispatch(VulkanCommand* cmd, int pipe, VulkanDesc* desc, const DittoIndices& idx, u32 x, u32 y) {
    vulkanBindPipe(cmd, &pipes[pipe]);
    vulkanBindDesc(cmd, &pipes[pipe], desc, 1);
    vulkanPush(cmd, &pipes[pipe], sizeof(DittoIndices), (void*)&idx);
    vulkanDispatch(cmd, &pipes[pipe], (int)x, (int)y, 1);
}

}  // namespace

void dittoSrChainInit(void) {
    /* The pipes and the constants UBO are built whether or not DittoSR is the
     * active provider: the graphics settings switch providers at runtime, and
     * creating four compute pipelines mid-switch would hitch the frame. */
    VkFormatProperties props = {};
    vkGetPhysicalDeviceFormatProperties(vulkan.physicalDevice, VK_FORMAT_A2B10G10R10_UNORM_PACK32, &props);
    haveHist10 = (props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) != 0;
    if (!haveHist10) {
        utils::warn("dittosr: RGB10A2 has no storage support here — using an RGBA16F history");
    }
    if (!createConstants() || !createPipes()) {
        utils::warn("dittosr: the live chain failed to initialise — FSR stays the provider");
        return;
    }
    profile      = vulkanCreateProfile("dittosr");
    profileReady = 1;
    utils::info("dittosr: live chain ready (provider %s)",
                rendererGetUpscalerProvider() == RENDERER_UPSCALER_PROVIDER_DITTO ? "active"
                                                                                 : "idle");
}

void dittoSrChainDestroy(void) {
    destroyResources();
    for (VulkanPipe& pipe : pipes) {
        if (pipe.pipe) {
            vulkanDestroyPipe(&pipe);
            pipe = VulkanPipe{};
        }
    }
    pipesReady = 0;
    destroyConstants();
    if (profileReady) {
        vulkanDestroyProfile(&profile);
        profile      = VulkanProfile{};
        profileReady = 0;
    }
}

void dittoSrChainReleaseResources(void) {
    destroyResources();
}

char dittoSrChainIsEnabled(void) {
    return rendererGetUpscalerProvider() == RENDERER_UPSCALER_PROVIDER_DITTO && pipesReady &&
           rendererIsUpscalerEnabled();
}

VulkanImage* dittoSrChainGetOutput(void) {
    return chain.output.img ? &chain.output : nullptr;
}

void dittoSrChainUpdate(void) {
    if (!dittoSrChainIsEnabled()) {
        chain.wasEnabled = 0;
        return;
    }
    if (!chain.wasEnabled) {
        /* Taking the frame back (boot, or a switch back from FSR): the
         * recirculated state is from another session. */
        chain.wasEnabled = 1;
        chain.reset      = 1;
    }
    if (vulkan.skipFrame) {
        return;
    }

    VulkanImage* sceneColor     = vulkanFrameResourcesGetSceneColor();
    VulkanImage* compositeColor = vulkanFrameResourcesGetCompositeColor();
    /* DOF (when active) consumed the composite / TAA colour and produced the
     * blurred HDR image — feed that to the upscaler so the sharpening sharpens
     * in-focus detail, not bokeh. */
    VulkanImage* dofColor = vulkanDofPassGetOutput();
    VulkanImage* color    = dofColor ? dofColor : (compositeColor ? compositeColor : sceneColor);
    VulkanImage* depth    = vulkanFrameResourcesGetDepth();
    VulkanImage* velocity = vulkanFrameResourcesGetVelocity();
    VulkanImage* material = vulkanFrameResourcesGetMaterial();
    VulkanImage* normals  = vulkanFrameResourcesGetNormals();
    if (!color || !sceneColor || !depth || !velocity || !material || !normals ||
        window.renderWidth <= 0 || window.renderHeight <= 0 || window.width <= 0 || window.height <= 0) {
        return;
    }

    Entity* camEntity = cameraGetEntity();
    Camera* camera    = camEntity ? getComponent(camEntity->scene, Camera, camEntity->id) : nullptr;
    if (!camera) {
        return;
    }

    if (!upscalerPrepEnsure((u32)window.renderWidth, (u32)window.renderHeight)) {
        return;
    }
    if (!ensureResources((u32)color->extent.width, (u32)color->extent.height, (u32)window.width,
                         (u32)window.height)) {
        return;
    }

    /* A provider or ratio change, or a camera that has just started, starts the
     * history over (the same condition the FSR pass uses for dispatch.reset). */
    if (chain.mode != rendererGetUpscalerMode()) {
        chain.mode  = rendererGetUpscalerMode();
        chain.reset = 1;
    }
    if (camera->frameIndex <= 2) {
        chain.reset = 1;
    }

    /* The jitter the camera actually applied: CameraSystem takes it from the
     * same provider formulas at the same phase index, and FSR's convention
     * ("the sample at p + 0.5 stands for p + 0.5 - jitter", render pixels) is
     * what dc.jit wants. */
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    int32_t phaseCount =
        rendererGetJitterPhaseCount((u32)window.renderWidth, (u32)window.width);
    if (phaseCount > 0) {
        rendererGetJitterOffset(&jitterX, &jitterY,
                               (int32_t)((camera->frameIndex - 1) % (u32)phaseCount), phaseCount);
    }

    VulkanImage* reactiveMask = upscalerPrepGetReactiveMask();
    float casStrength         = rendererGetCasStrength();
    float sharpness           = casStrength > 1.0f ? 1.0f : (casStrength < 0.0f ? 0.0f : casStrength);

    DittoConstants constants;
    fillConstants(&constants, camera, jitterX, jitterY, reactiveMask != nullptr,
                  /* hasExposure */ 1, sharpness);
    /* The constants are per flight slot: the frame's command buffer may still
     * be running when this one is recorded, exactly like the scene's
     * transform buffers. */
    int flight      = renderer.flightIndex;
    memcpy(constBuf[flight].vmaInfo.pMappedData, &constants, sizeof(DittoConstants));
    VulkanDesc* desc = &constDesc[flight];

    VulkanCommand* cmd = vulkan.currentCmd;
    if (profileReady) {
        vulkanResetProfile(cmd, &profile, 0);
        vulkanBeginProfile(cmd, &profile, 0);
    }

    chain.cur ^= 1;
    const int wr = chain.cur, rd = chain.cur ^ 1;

    /* The shared preprocessing: sky and reflection motion vectors, then the
     * reactive mask. It leaves velocity and both masks sampled-readable. */
    vulkanTransition(cmd, color, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, sceneColor, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, material, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, normals, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    upscalerPrepRun(cmd, color, sceneColor, depth, velocity, material, normals);

    /* A reset zeroes the recirculated state before this frame writes it. The
     * clear runs at CLEAR_BIT, so the transitions below (whose stage masks now
     * name it — see docs/dittosr.md) are what order it against the upscale. */
    if (chain.reset) {
        VkClearColorValue zero = {};
        for (int slot = 0; slot < 2; slot++) {
            vulkanClearColorImage(cmd, &chain.hist[slot], zero);
            vulkanClearColorImage(cmd, &chain.stab[slot], zero);
            vulkanClearColorImage(cmd, &chain.mom[slot], zero);
            vulkanClearColorImage(cmd, &chain.mda[slot], zero);
            vulkanClearColorImage(cmd, &chain.motion[slot], zero);
            vulkanClearColorImage(cmd, &chain.exposure[slot], zero);
        }
    }

    /* Inputs in, outputs ready. The bindless sampled descriptor needs
     * SHADER_READ_ONLY and the storage one GENERAL, so every image is moved to
     * whatever the next reader or writer of it wants. */
    VulkanImage* readSlots[] = {&chain.hist[rd], &chain.stab[rd], &chain.mom[rd], &chain.mda[rd],
                                &chain.motion[rd], &chain.exposure[rd]};
    VulkanImage* writeSlots[] = {&chain.mda[wr], &chain.motion[wr], &chain.change[wr],
                                 &chain.exposure[wr], &chain.hist[wr], &chain.stab[wr],
                                 &chain.mom[wr], &chain.output};
    for (VulkanImage* img : readSlots) {
        vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    }
    for (VulkanImage* img : writeSlots) {
        vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
    }

    DittoIndices idx    = {};
    idx.iDepth          = (u32)depth->sampledPoolIndex;
    idx.iVelocity       = (u32)velocity->sampledPoolIndex;
    idx.iColor          = (u32)color->sampledPoolIndex;
    idx.iHist           = (u32)chain.hist[rd].sampledPoolIndex;
    idx.iMda            = (u32)chain.mda[wr].sampledPoolIndex;
    idx.iMotion         = (u32)chain.motion[wr].sampledPoolIndex;
    idx.iChangeIn       = (u32)chain.change[wr].sampledPoolIndex;
    idx.iReactive       = reactiveMask ? (u32)reactiveMask->sampledPoolIndex : (u32)chain.change[wr].sampledPoolIndex;
    idx.iStab           = (u32)chain.stab[rd].sampledPoolIndex;
    idx.iMom            = (u32)chain.mom[rd].sampledPoolIndex;
    idx.iPrevMda        = (u32)chain.mda[rd].sampledPoolIndex;
    idx.iPrevMotion     = (u32)chain.motion[rd].sampledPoolIndex;
    idx.iExposure       = (u32)chain.exposure[rd].sampledPoolIndex;
    idx.iMdaOut         = (u32)chain.mda[wr].storagePoolIndex;
    idx.iMotionOut      = (u32)chain.motion[wr].storagePoolIndex;
    idx.iChange         = (u32)chain.change[wr].storagePoolIndex;
    idx.iExposureOut    = (u32)chain.exposure[wr].storagePoolIndex;
    idx.iHistOut        = (u32)chain.hist[wr].storagePoolIndex;
    idx.iStabOut        = (u32)chain.stab[wr].storagePoolIndex;
    idx.iMomOut         = (u32)chain.mom[wr].storagePoolIndex;
    idx.iOutput         = (u32)chain.output.storagePoolIndex;

    const u32 gx        = (chain.rw + kGroup - 1) / kGroup;
    const u32 gy        = (chain.rh + kGroup - 1) / kGroup;
    const u32 upx       = (chain.ow + kUpGX - 1) / kUpGX;
    const u32 upy       = (chain.oh + kUpGY - 1) / kUpGY;
    const u32 ogx       = (chain.ow + kGroup - 1) / kGroup;
    const u32 ogy       = (chain.oh + kGroup - 1) / kGroup;

    /* convert: the MotionDepthClip, the 1x1 change and the measured exposure.
     * Its last group row (below the image) runs the two reductions. */
    dispatch(cmd, 0, desc, idx, gx, gy + 1);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);

    /* motion: reprojects the previous frame's clip to find the disocclusions. */
    idx.iMda = (u32)chain.mda[wr].sampledPoolIndex;
    vulkanTransition(cmd, &chain.mda[wr], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    dispatch(cmd, 1, desc, idx, gx, gy);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);

    /* upscale: the temporal blend, at output size. It writes the history, the
     * stability levels, the moments and — fused or not — the output. */
    idx.iMotion = (u32)chain.motion[wr].sampledPoolIndex;
    vulkanTransition(cmd, &chain.motion[wr], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransition(cmd, &chain.change[wr], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    dispatch(cmd, 2, desc, idx, upx, upy);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);

    /* sharpen: the history into the game's output. Skipped when the upscale
     * fused it in, or when the sharpening is off. */
    if (constants.fusedSharpen <= 0.0f && constants.sharpenMode <= 1.5f) {
        idx.iHist = (u32)chain.hist[wr].sampledPoolIndex;
        idx.iStab = (u32)chain.stab[wr].sampledPoolIndex;
        vulkanTransition(cmd, &chain.hist[wr], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
        vulkanTransition(cmd, &chain.stab[wr], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
        dispatch(cmd, 3, desc, idx, ogx, ogy);
        vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    }

    /* One transition for the output whether or not the sharpening pass ran: it
     * stayed in storage form through both writers. */
    vulkanTransition(cmd, &chain.output, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    if (profileReady) {
        vulkanEndProfile(cmd, &profile, 0);
        vulkanDittoSrPassSetGpuElapsed(profile.elapsed);
    }

    chain.reset = 0;
}
}  // namespace engine

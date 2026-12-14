#include "VulkanDittoSrPass.h"

#include <array>
#include <cmath>
#include <vector>

#include "DittoSrAbi.h"
#include "Utils.h"
#include "VulkanDittoSrChain.h"
#include "ecs/system/window/WindowSystem.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/barrier/VulkanBarrier.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"
#include "renderer/vulkan/resources/VulkanDesc.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "renderer/vulkan/utils/VulkanUtils.h"

namespace engine {
namespace {
/* One descriptor set layout shared by every upstream (HLSL) DittoSR pass. The
 * binding numbers come from dxc's -fvk-*-shift flags in scripts/shaders.sh:
 *
 *   binding  0     b0   C              the per-dispatch uniform buffer
 *   binding  10-18 t0-t8  sampled images (colour, depth, motion, exposure, ...)
 *   binding  20-23 u0-u3  storage images (history, output, stability, moments)
 *   binding  30    s0   linearClamp    the one sampler
 *
 * The GLSL port does not use this: it reads the engine's bindless set and takes
 * its images from push-constant indices. See docs/dittosr.md.
 */
constexpr u32 kBindingParams  = 0;
constexpr u32 kFirstSampled   = 10;
constexpr u32 kSampledCount   = 9;
constexpr u32 kFirstStorage   = 20;
constexpr u32 kStorageCount   = 4;
constexpr u32 kBindingSampler = 30;

/* ------------------------------------------------------------------ host ABI --
 * F2 / DittoConstants / DittoIndices live in DittoSrAbi.h, shared with the live
 * chain. The harness relies on them matching common.hlsli's `cbuffer C` and
 * dittosr_common.shader field for field.
 */

/* ------------------------------------------------------- upstream HLSL side -- */
struct HlslPipe {
    const char* name;
    const char* spv;
    VkPipeline  pipe = VK_NULL_HANDLE;
};

HlslPipe hlslPipes[] = {
    {"ditto_convert", "shaders/pass/dittosr/spv/convert.spv"},
    {"ditto_motion", "shaders/pass/dittosr/spv/motion.spv"},
    {"ditto_upscale_h10", "shaders/pass/dittosr/spv/upscale_h10_rgba16f.spv"},
    {"ditto_upscale_h16", "shaders/pass/dittosr/spv/upscale_h16_rgba16f.spv"},
    {"ditto_sharpen", "shaders/pass/dittosr/spv/sharpen_rgba16f.spv"},
};

VkDescriptorSetLayout hlslSetLayout = VK_NULL_HANDLE;
VkPipelineLayout      hlslPipeLayout = VK_NULL_HANDLE;
char                  hlslReady      = 0;

void destroyHlslPipelines(void) {
    for (HlslPipe& p : hlslPipes) {
        if (p.pipe) {
            vkDestroyPipeline(vulkan.device, p.pipe, nullptr);
            p.pipe = VK_NULL_HANDLE;
        }
    }
    if (hlslPipeLayout) {
        vkDestroyPipelineLayout(vulkan.device, hlslPipeLayout, nullptr);
        hlslPipeLayout = VK_NULL_HANDLE;
    }
    if (hlslSetLayout) {
        vkDestroyDescriptorSetLayout(vulkan.device, hlslSetLayout, nullptr);
        hlslSetLayout = VK_NULL_HANDLE;
    }
    hlslReady = 0;
}

bool createHlslSetLayout(void) {
    std::vector<VkDescriptorSetLayoutBinding> bindings = {};
    bindings.push_back({kBindingParams, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
    for (u32 i = 0; i < kSampledCount; i++) {
        bindings.push_back({kFirstSampled + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
    }
    for (u32 i = 0; i < kStorageCount; i++) {
        bindings.push_back({kFirstStorage + i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
    }
    bindings.push_back({kBindingSampler, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});

    VkDescriptorSetLayoutCreateInfo info = {};
    info.sType                           = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount                    = static_cast<i32>(bindings.size());
    info.pBindings                       = bindings.data();
    if (vkCreateDescriptorSetLayout(vulkan.device, &info, nullptr, &hlslSetLayout) != VK_SUCCESS) {
        utils::error("dittosr: descriptor set layout failed");
        return false;
    }
    return true;
}

bool createHlslPipelineLayout(void) {
    VkPipelineLayoutCreateInfo info = {};
    info.sType                      = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount             = 1;
    info.pSetLayouts                = &hlslSetLayout;
    if (vkCreatePipelineLayout(vulkan.device, &info, nullptr, &hlslPipeLayout) != VK_SUCCESS) {
        utils::error("dittosr: pipeline layout failed");
        return false;
    }
    return true;
}

bool createHlslPipe(HlslPipe& entry) {
    VkShaderModule module = vulkanCreateShader(entry.spv);
    if (!module) {
        utils::error("dittosr: no shader for %s (%s)", entry.name, entry.spv);
        return false;
    }
    VkComputePipelineCreateInfo info = {};
    info.sType                       = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    info.stage.sType                 = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage.stage                 = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module                = module;
    info.stage.pName                 = "main";
    info.layout                      = hlslPipeLayout;

    VkResult r = vkCreateComputePipelines(vulkan.device, VK_NULL_HANDLE, 1, &info, nullptr, &entry.pipe);
    vulkanDestroyShader(module);
    if (r != VK_SUCCESS) {
        utils::error("dittosr: pipeline %s failed (%d)", entry.name, r);
        return false;
    }
    if (utils::isDebug()) {
        vulkanUtilsSetName((u64)entry.pipe, VK_OBJECT_TYPE_PIPELINE, entry.name);
    }
    return true;
}

/* ------------------------------------------------------------- diff harness --
 * ENGINE_DITTO_SR_DIFF=<dir> runs the upstream HLSL passes and the GLSL port
 * over the same inputs, into separate images, and dumps both raw so
 * scripts/dittosr_diff.py can diff them. It is a translation check, not a
 * quality check: any behavioural difference between the two is a port bug.
 *
 * The inputs are synthetic rather than the live frame:
 *   * the frame's colour / depth / velocity images are render-pass attachments
 *     whose layout the frame graph owns — reading them from a transient command
 *     buffer means transitioning them out and back, and the harness has no
 *     business disturbing them (a velocity image that had never been
 *     transitioned yet has layout UNDEFINED, which is not a legal restore
 *     target);
 *   * synthetic inputs are the better translation check anyway: they are fixed,
 *     reproducible, and can put values the parked camera happens not to show
 *     (deep HDR, hard depth steps, large motion) in front of every branch.
 *
 * The chain per variant is convert -> motion -> upscale -> sharpen, run over
 * kDiffFramesDefault frames (ENGINE_DITTO_SR_DIFF_FRAMES), because the upscale
 * reads the history the *previous* frame wrote — a single-frame diff would prove
 * nothing about the temporal blend. Frame 0 runs with `reset` (no history), the
 * rest blend against their predecessor, and the last frame is the compared one.
 * History, stability and
 * moments are ping-ponged per frame (a pass reads last frame's and writes this
 * frame's: one image would be a read-write hazard inside a dispatch) and the
 * exposure is double-buffered the same way. The whole chain runs once per
 * history format — RGB10A2 (DittoSR's default) and RGBA16F — because the
 * history's rounding is part of what the upscale has to reproduce.
 */
constexpr int kDiffFrame = 90;
/* The chain's default length and its capacity. ENGINE_DITTO_SR_DIFF_FRAMES can
 * ask for up to the capacity: a long run is how you tell whether a temporal
 * filter's last-bit differences recirculate to a steady state or keep growing.
 */
constexpr int kDiffFramesDefault = 3;
constexpr int kDiffFramesMax = 12;
constexpr int kDiffJitCount = 3;
constexpr int kHistFmtCount = 2;
constexpr u32 kUpGX = 16, kUpGY = 8;  // (upscale.comp's group: upstream's kUpGX / kUpGY)

struct DiffImages {
    /* synthetic inputs, shared by both variants and by every scenario */
    VulkanImage color;       // RGBA16F, render size
    VulkanImage depth;       // R32F, render size
    VulkanImage velocity;    // RG32F, render size
    VulkanImage prevMda;     // RGBA16F, render size — last frame's MotionDepthClip
    VulkanImage prevMotion;  // RGBA8, render size — last frame's motion
    VulkanImage exposureIn;  // R32F, 1x1 — last frame's exposure
    VulkanImage reactive;    // R32F, render size — the game's reactive mask
    VulkanImage dummy;       // bound to every register a pass declares but never reads

    /* what the chain writes; [0] = upstream HLSL, [1] = the GLSL port */
    VulkanImage mda[2];      // RGBA16F, render size
    VulkanImage motion[2];   // RGBA8, render size
    VulkanImage change[2];   // R32F, 1x1
    VulkanImage output[2];   // RGBA16F, output size
    VulkanImage exposure[2][2];  // R32F, 1x1, ping-pong
    VulkanImage hist[2][2];      // output size, ping-pong; the format follows the scenario
    VulkanImage stab[2][2];      // R8G8, output size: x the level, y the anti-shimmer's sign
    VulkanImage mom[2][2];       // RG16F, output size: the luma moments

    u32 rw = 0, rh = 0, ow = 0, oh = 0;
};

DiffImages diff;
VulkanBuffer constBuf[kDiffFramesMax];
VulkanDesc constDesc[kDiffFramesMax];
VulkanPipe glslPipes[4];
char glslReady = 0;
char diffDone  = 0;

constexpr VkImageUsageFlags kScratchUsage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

VulkanImage makeScratch(const char* name, VkFormat format, u32 w, u32 h) {
    return vulkanCreateImage(.name   = name,
                             .format = format,
                             .usage  = kScratchUsage,
                             .width  = (int)w,
                             .height = (int)h);
}

void destroyScratch(VulkanImage* img) {
    if (img->img) {
        vulkanDestroyImage(img, nullptr);
        *img = VulkanImage{};
    }
}

/* The history format of each scenario: 0 is DittoSR's own default (its stores
 * are dithered by half a step — see hstore()), 1 the fallback for a device
 * without RGB10A2 storage support. Note the packed order: dxc's "rgb10a2"
 * image_format lowers to SPIR-V's Rgb10A2, which the validation layer spells out
 * as VK_FORMAT_A2B10G10R10_UNORM_PACK32 — a view with the A2R10G10B10 order is
 * "compatible" but the storage write is then undefined. */
VkFormat histFormat(int hf) {
    return hf == 0 ? VK_FORMAT_A2B10G10R10_UNORM_PACK32 : VK_FORMAT_R16G16B16A16_SFLOAT;
}
const char* histTag(int hf) { return hf == 0 ? "h10" : "h16"; }

bool histStorageSupported(VkFormat fmt) {
    VkFormatProperties props = {};
    vkGetPhysicalDeviceFormatProperties(vulkan.physicalDevice, fmt, &props);
    return (props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) != 0;
}

/* Every image the harness owns, in one place so allocation, teardown and the
 * layout bookkeeping can never drift apart. The history images are the one part
 * that follows the scenario's format, so they come and go — pass false to leave
 * them out (teardown must always see them, empty or not). */
std::vector<VulkanImage*> diffImageList(bool withHist) {
    std::vector<VulkanImage*> list = {
        &diff.color,   &diff.depth,     &diff.velocity, &diff.prevMda,  &diff.prevMotion,
        &diff.exposureIn, &diff.reactive, &diff.dummy,
    };
    for (int v = 0; v < 2; v++) {
        list.push_back(&diff.mda[v]);
        list.push_back(&diff.motion[v]);
        list.push_back(&diff.change[v]);
        list.push_back(&diff.output[v]);
        for (int p = 0; p < 2; p++) {
            list.push_back(&diff.exposure[v][p]);
            if (withHist) list.push_back(&diff.hist[v][p]);
            list.push_back(&diff.stab[v][p]);
            list.push_back(&diff.mom[v][p]);
        }
    }
    return list;
}

void destroyHist(void) {
    for (int v = 0; v < 2; v++) {
        for (int p = 0; p < 2; p++) destroyScratch(&diff.hist[v][p]);
    }
}

void destroyDiff(void) {
    for (VulkanImage* img : diffImageList(true)) {
        destroyScratch(img);
    }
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
    for (VulkanPipe& p : glslPipes) {
        if (p.pipe) {
            vulkanDestroyPipe(&p);
            p = VulkanPipe{};
        }
    }
    glslReady = 0;
    diff.rw = diff.rh = diff.ow = diff.oh = 0;
}

/* The history images follow the scenario's format, so they are the one part of
 * the inventory that is rebuilt rather than allocated once. */
bool allocHist(int hf) {
    VkFormat fmt = histFormat(hf);
    for (int v = 0; v < 2; v++) {
        for (int p = 0; p < 2; p++) {
            char name[64];
            snprintf(name, sizeof(name), "DittoHist_%s_%d", v ? "glsl" : "hlsl", p);
            diff.hist[v][p] = makeScratch(name, fmt, diff.ow, diff.oh);
            if (!diff.hist[v][p].img) {
                utils::error("dittosr: no %s history (format %d, %u x %u)", name, (int)fmt, diff.ow, diff.oh);
                return false;
            }
        }
    }
    return true;
}

/* The render size is the engine's own render resolution, so the harness sees
 * the same upscale ratio a player would. */
bool ensureDiffSetup(void) {
    u32 rw = (u32)window.renderWidth, rh = (u32)window.renderHeight;
    u32 ow = (u32)window.width, oh = (u32)window.height;
    if (diff.rw == rw && diff.rh == rh && diff.ow == ow && diff.oh == oh) {
        return glslReady;
    }
    destroyDiff();
    if (rw == 0 || rh == 0 || ow == 0 || oh == 0) {
        return false;
    }
    diff.rw = rw;
    diff.rh = rh;
    diff.ow = ow;
    diff.oh = oh;

    diff.color    = makeScratch("DittoColor", VK_FORMAT_R16G16B16A16_SFLOAT, rw, rh);
    diff.depth    = makeScratch("DittoDepth", VK_FORMAT_R32_SFLOAT, rw, rh);
    diff.velocity = makeScratch("DittoVelocity", VK_FORMAT_R32G32_SFLOAT, rw, rh);
    diff.prevMda  = makeScratch("DittoPrevMda", VK_FORMAT_R16G16B16A16_SFLOAT, rw, rh);
    diff.prevMotion = makeScratch("DittoPrevMotion", VK_FORMAT_R8G8B8A8_UNORM, rw, rh);
    diff.reactive = makeScratch("DittoReactive", VK_FORMAT_R32_SFLOAT, rw, rh);
    diff.exposureIn = makeScratch("DittoExposureIn", VK_FORMAT_R32_SFLOAT, 1, 1);
    diff.dummy    = makeScratch("DittoDummy", VK_FORMAT_R16G16B16A16_SFLOAT, rw, rh);

    for (int v = 0; v < 2; v++) {
        const char* sfx = v ? "glsl" : "hlsl";
        char name[64];
        snprintf(name, sizeof(name), "DittoMda_%s", sfx);
        diff.mda[v] = makeScratch(name, VK_FORMAT_R16G16B16A16_SFLOAT, rw, rh);
        snprintf(name, sizeof(name), "DittoMotion_%s", sfx);
        diff.motion[v] = makeScratch(name, VK_FORMAT_R8G8B8A8_UNORM, rw, rh);
        snprintf(name, sizeof(name), "DittoChange_%s", sfx);
        diff.change[v] = makeScratch(name, VK_FORMAT_R32_SFLOAT, 1, 1);
        snprintf(name, sizeof(name), "DittoOutput_%s", sfx);
        diff.output[v] = makeScratch(name, VK_FORMAT_R16G16B16A16_SFLOAT, ow, oh);
        for (int p = 0; p < 2; p++) {
            snprintf(name, sizeof(name), "DittoExposure_%s_%d", sfx, p);
            diff.exposure[v][p] = makeScratch(name, VK_FORMAT_R32_SFLOAT, 1, 1);
            snprintf(name, sizeof(name), "DittoStab_%s_%d", sfx, p);
            diff.stab[v][p] = makeScratch(name, VK_FORMAT_R8G8_UNORM, ow, oh);
            snprintf(name, sizeof(name), "DittoMom_%s_%d", sfx, p);
            diff.mom[v][p] = makeScratch(name, VK_FORMAT_R16G16_SFLOAT, ow, oh);
        }
    }

    for (VulkanImage* img : diffImageList(false)) {
        if (!img->img) {
            utils::error("dittosr: a diff image (format %d, %u x %u) failed to allocate", (int)img->format,
                         img->extent.width, img->extent.height);
            return false;
        }
    }

    /* One constant buffer per frame: all three are written before the scenario's
     * command buffer is submitted, so they must not share memory. */
    for (int f = 0; f < kDiffFramesMax; f++) {
        char name[64];
        snprintf(name, sizeof(name), "dittoConst%d", f);
        constBuf[f] = vulkanCreateCpuBuffer(name, sizeof(DittoConstants), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        if (!constBuf[f].buf) {
            utils::error("dittosr: no constant buffer");
            return false;
        }
        constDesc[f] = vulkanCreateDesc(.name = name, .ubos = 1);
        vulkanUpdateDesc(&constDesc[f], VULKAN_BINDING_UBO, &constBuf[f], 0, 0);
    }

    /* The GLSL passes read the engine's bindless set (index 0) plus the
     * constants (index 1). All the constant descriptors share one layout, so
     * any pipe can bind any frame's. */
    const char* comp[4] = {
        "shaders/pass/dittosr/spv/convert.comp.spv",
        "shaders/pass/dittosr/spv/motion.comp.spv",
        "shaders/pass/dittosr/spv/upscale.comp.spv",
        "shaders/pass/dittosr/spv/sharpen.comp.spv",
    };
    const char* names[4] = {"ditto_convert_glsl", "ditto_motion_glsl", "ditto_upscale_glsl", "ditto_sharpen_glsl"};
    for (int i = 0; i < 4; i++) {
        glslPipes[i] = vulkanCreatePipe(.name = names[i], .comp = comp[i], .set1 = &constDesc[0]);
        if (!glslPipes[i].pipe) {
            utils::error("dittosr: could not create the GLSL pipeline %s", names[i]);
            return false;
        }
    }
    glslReady = 1;
    utils::info("dittosr: diff setup ready (%ux%u -> %ux%u)", diff.rw, diff.rh, diff.ow, diff.oh);
    return true;
}

/* One upstream descriptor set: the constants, the images at their register
 * bindings, and the sampler. */
struct HlslBinding {
    u32         binding;
    VkDescriptorType type;
    VulkanImage* img;
};

VkDescriptorPool diffPool = VK_NULL_HANDLE;

bool ensureDiffPool(void) {
    if (diffPool) {
        return true;
    }
    /* One set per (scenario, frame, pass), none of them recycled. */
    VkDescriptorPoolSize sizes[] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 64},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 512},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 256},
        {VK_DESCRIPTOR_TYPE_SAMPLER, 64},
    };
    VkDescriptorPoolCreateInfo info = {};
    info.sType                      = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    info.maxSets                    = 64;
    info.poolSizeCount              = 4;
    info.pPoolSizes                 = sizes;
    return vkCreateDescriptorPool(vulkan.device, &info, nullptr, &diffPool) == VK_SUCCESS;
}

VkDescriptorSet buildHlslSet(VulkanBuffer* buffer, const HlslBinding* bindings, u32 count) {
    if (!ensureDiffPool()) {
        return VK_NULL_HANDLE;
    }
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkDescriptorSetAllocateInfo alloc = {};
    alloc.sType                       = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc.descriptorPool              = diffPool;
    alloc.descriptorSetCount          = 1;
    alloc.pSetLayouts                 = &hlslSetLayout;
    if (vkAllocateDescriptorSets(vulkan.device, &alloc, &set) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }

    VkDescriptorBufferInfo bufInfo = {};
    bufInfo.buffer                 = buffer->buf;
    bufInfo.range                  = VK_WHOLE_SIZE;

    VkDescriptorImageInfo imgInfos[32];
    std::vector<VkWriteDescriptorSet> writes = {};

    VkWriteDescriptorSet ubo = {};
    ubo.sType                = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    ubo.dstSet               = set;
    ubo.dstBinding           = kBindingParams;
    ubo.descriptorCount      = 1;
    ubo.descriptorType       = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    ubo.pBufferInfo          = &bufInfo;
    writes.push_back(ubo);

    /* Every register a pass declares must hold a valid view, including the ones
     * it never reads: the validation layer flags a declared descriptor that any
     * code path touches. The caller's list wins; the rest get the dummy. */
    u32 n = 0;
    auto bindImage = [&](u32 binding, VkDescriptorType type, VulkanImage* img) {
        imgInfos[n].imageView   = img->view;
        imgInfos[n].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        imgInfos[n].sampler     = VK_NULL_HANDLE;

        VkWriteDescriptorSet w = {};
        w.sType                = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet               = set;
        w.dstBinding           = binding;
        w.descriptorCount      = 1;
        w.descriptorType       = type;
        w.pImageInfo           = &imgInfos[n];
        writes.push_back(w);
        n++;
    };

    for (u32 i = 0; i < count; i++) {
        bindImage(bindings[i].binding, bindings[i].type, bindings[i].img);
    }
    for (u32 b = kFirstSampled; b < kFirstSampled + kSampledCount; b++) {
        bool given = false;
        for (u32 i = 0; i < count; i++) {
            given |= bindings[i].binding == b;
        }
        if (!given) bindImage(b, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.dummy);
    }
    for (u32 b = kFirstStorage; b < kFirstStorage + kStorageCount; b++) {
        bool given = false;
        for (u32 i = 0; i < count; i++) {
            given |= bindings[i].binding == b;
        }
        if (!given) bindImage(b, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.dummy);
    }

    VkDescriptorImageInfo samplerInfo = {};
    samplerInfo.sampler               = vulkanGetSampler(SAMPLER_CLAMP_LINEAR);
    VkWriteDescriptorSet samplerWrite = {};
    samplerWrite.sType                = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    samplerWrite.dstSet               = set;
    samplerWrite.dstBinding           = kBindingSampler;
    samplerWrite.descriptorCount      = 1;
    samplerWrite.descriptorType       = VK_DESCRIPTOR_TYPE_SAMPLER;
    samplerWrite.pImageInfo           = &samplerInfo;
    writes.push_back(samplerWrite);

    vkUpdateDescriptorSets(vulkan.device, static_cast<u32>(writes.size()), writes.data(), 0, nullptr);
    return set;
}

/* A fixed, cheap hash so the synthetic inputs are the same on every machine. */
float dittoHash(u32 x, u32 y, u32 k) {
    u32 h = x * 374761393u + y * 668265263u + k * 1442695041u;
    h ^= h >> 13;
    h *= 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xffffu) / 65535.0f;
}

/* The jitter a real sequence would take through the Halton-ish pattern FSR
 * uses; three fixed phases, cycled, are enough to move the samples around
 * between the frames and so to exercise the anti-shimmer's running sign. */
const F2 kDiffJit[kDiffJitCount] = {{0.123f, -0.456f}, {-0.371f, 0.284f}, {0.452f, 0.117f}};

bool diffFused(void) {
    return getenv("ENGINE_DITTO_SR_DIFF_FUSED") != nullptr;
}

/* ENGINE_DITTO_SR_DIFF_DEBUGVIEW=<n>: run upstream's debug views (2 = the new
 * frame's share, 3 = the stability level, 4 = r the clip t-1, g cut, b the
 * confidence). Both variants implement them, so they are a way to ask *which*
 * of the upscale's intermediates diverges when its inputs do not. */
float diffDebugView(void) {
    const char* e = getenv("ENGINE_DITTO_SR_DIFF_DEBUGVIEW");
    return e ? (float)atof(e) : 0.0f;
}

/* ENGINE_DITTO_SR_DIFF_FRAMES=<1..kDiffFramesMax>: run more or fewer frames. A
 * debugging knob for a divergence that only shows up once the chain has history
 * to work with — with 1 the upscale runs with `reset` and reads nothing of its
 * own — and the soak knob for how a small difference behaves over time. */
int diffFrameCount(void) {
    const char* e = getenv("ENGINE_DITTO_SR_DIFF_FRAMES");
    int n = e ? atoi(e) : kDiffFramesDefault;
    return n < 1 ? 1 : (n > kDiffFramesMax ? kDiffFramesMax : n);
}

void dispatchHlsl(VulkanCommand* cmd, VkPipeline pipe, VkDescriptorSet set, u32 x, u32 y) {
    vkCmdBindPipeline(cmd->cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(cmd->cmd, VK_PIPELINE_BIND_POINT_COMPUTE, hlslPipeLayout, 0, 1, &set, 0, nullptr);
    vkCmdDispatch(cmd->cmd, x, y, 1);
}

void dispatchGlsl(VulkanCommand* cmd, VulkanPipe* pipe, VulkanDesc* desc, const DittoIndices& idx, u32 x, u32 y) {
    vulkanBindPipe(cmd, pipe);
    vulkanBindDesc(cmd, pipe, desc, 1);
    vulkanPush(cmd, pipe, sizeof(DittoIndices), (void*)&idx);
    vulkanDispatch(cmd, pipe, (int)x, (int)y, 1);
}

/* The harness's constants deliberately use other values than upstream's
 * DittoConfig defaults (see docs/dittosr.md): they are chosen to light up
 * branches, not to look good. `conf` is not 0.05 because the upscale's
 * smoothstep(0.05, conf, cf) is degenerate when the two are equal, and the two
 * compilers need not agree on what a division by zero gives. */
void fillConstants(DittoConstants* c, int frame, int hf) {
    *c = DittoConstants{};
    c->rs = F2{(float)diff.rw, (float)diff.rh};
    c->os = F2{(float)diff.ow, (float)diff.oh};
    c->rsRcp = F2{1.0f / (float)diff.rw, 1.0f / (float)diff.rh};
    c->osRcp = F2{1.0f / (float)diff.ow, 1.0f / (float)diff.oh};
    c->jit = kDiffJit[frame % kDiffJitCount];
    c->ratio = (float)diff.ow / (float)diff.rw;
    c->width = 0.8f;
    c->alphaRest = 0.1f;
    c->conf = 0.3f;
    c->reset = frame == 0 ? 1.0f : 0.0f;  // (frame 0 has no history; the rest blend)
    c->gammaRest = 3.0f;
    c->react = 1.0f;
    c->reactiveScale = 1.0f;
    c->stabStep = 0.34f;
    c->depthInverted = 1.0f;  // the engine stores reversed depth
    c->mvScale = F2{1.0f, -1.0f};
    c->mvSize = F2{(float)diff.rw, (float)diff.rh};
    c->jitCancel = F2{0.0f, 0.0f};
    c->preExposure = 1.0f;
    c->hdr = 1.0f;
    c->exposureScale = 1.0f;
    c->hasExposure = 1.0f;
    c->hasReactive = 1.0f;    // exercises the game's mask and the derived one
    c->antiShimmer = 0.6f;
    c->sharpness = 0.6f;
    c->encodePower = 0.5f;
    c->shareFar = 0.2f;
    c->shareNear = 1.4f;
    c->motionGamma = 1.5f;
    c->motionShare = 0.15f;
    c->motionMinMax = 1.0f;   // exercises the box held within the samples' range
    c->changeScale = 1.0f;    // exercises the global-change reaction
    c->motionNear = 0.9f;     // exercises the moving "near" share
    c->rampLo = 1.0f;
    c->rampHi = 4.0f;
    c->alphaSlow = 0.05f;     // exercises the slow-motion base share
    c->splitClip = 1.0f;      // exercises the low-frequency clip and historySharpen
    c->historySharpen = 1.03f;
    c->depthStab = 0.5f;      // exercises the far-content branch
    c->farNear = 0.5f;
    c->autoReactive = 0.5f;   // exercises the luma 3x3 and the derived mask
    c->autoExposure = 1.0f;   // exercises the groupshared reductions
    c->history10 = hf == 0 ? 1.0f : 0.0f;
    c->frameWeight = 2.0f;
    c->debugView = diffDebugView();
    c->indicator = 1.0f;      // exercises the corner icon
    c->upBits = 131.0f;       // 1 the temporal box, 2 the linear blend, 128 the thin-feature lock
    /* ENGINE_DITTO_SR_DIFF_RCAS=1 runs the other sharpening; run both to cover
     * the two branches. ENGINE_DITTO_SR_DIFF_FUSED=1 skips the sharpening pass
     * entirely: the upscale sharpens and writes the output itself. */
    if (getenv("ENGINE_DITTO_SR_DIFF_FUSED")) {
        c->sharpenMode = 2.0f;
        c->fusedSharpen = 1.0f;
    } else {
        c->sharpenMode = getenv("ENGINE_DITTO_SR_DIFF_RCAS") ? 1.0f : 0.0f;
    }
}

/* The manifest names the formats rather than printing VkFormat numbers, so it
 * reads on its own and cannot drift with the enum. */
const char* vkFormatName(VkFormat f) {
    switch (f) {
        case VK_FORMAT_R8_UNORM: return "R8_UNORM";
        case VK_FORMAT_R8G8_UNORM: return "R8G8_UNORM";
        case VK_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
        case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return "A2B10G10R10_UNORM_PACK32";
        case VK_FORMAT_R16_SFLOAT: return "R16_SFLOAT";
        case VK_FORMAT_R16G16_SFLOAT: return "R16G16_SFLOAT";
        case VK_FORMAT_R16G16B16A16_SFLOAT: return "R16G16B16A16_SFLOAT";
        case VK_FORMAT_R32_SFLOAT: return "R32_SFLOAT";
        case VK_FORMAT_R32G32_SFLOAT: return "R32G32_SFLOAT";
        case VK_FORMAT_R32G32B32A32_SFLOAT: return "R32G32B32A32_SFLOAT";
        default: return "UNKNOWN";
    }
}

void dumpPair(FILE* manifest, const char* pass, const char* tag, VulkanImage* hlsl, VulkanImage* glsl) {
    char path[512];
    const char* variant[2] = {"hlsl", "glsl"};
    VulkanImage* pair[2]   = {hlsl, glsl};
    for (int v = 0; v < 2; v++) {
        snprintf(path, sizeof(path), "%s/dittosr_%s_%s_%s.raw", getenv("ENGINE_DITTO_SR_DIFF"), variant[v], pass,
                 tag);
        vulkanSaveImageRaw(pair[v], path);
        if (manifest) {
            fprintf(manifest, "dittosr_%s_%s_%s.raw %u %u %s\n", variant[v], pass, tag, pair[v]->extent.width,
                    pair[v]->extent.height, vkFormatName(pair[v]->format));
        }
    }
}

/* vulkanClearColorImage restores the image to whatever img->layout said
 * beforehand, which for a freshly created image is UNDEFINED — an illegal
 * barrier target. The harness owns these images and wants them in GENERAL
 * afterwards, so it does the clear itself. */
void clearToGeneral(VulkanCommand* cmd, VulkanImage* img) {
    vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    VkClearColorValue color = {};
    VkImageSubresourceRange range = {
        .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
        .baseMipLevel   = 0,
        .levelCount     = 1,
        .baseArrayLayer = 0,
        .layerCount     = 1,
    };
    vkCmdClearColorImage(cmd->cmd, img->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
    vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
}

void uploadInput(VulkanCommand* cmd, VulkanImage* img, const void* data, u64 bytes) {
    vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd, .source.data = (void*)data, .target.img = img, .size = (u32)bytes);
    vulkanTransition(cmd, img, VK_IMAGE_LAYOUT_GENERAL, 0, 1);
}

/* The inputs are float formats rather than production's half ones: the CPU
 * generation needs no half conversion, and both variants read the same image,
 * so the comparison is unaffected. The history, stability and moments are not
 * inputs at all: the chain produces them, frame by frame. */
void uploadSynthetic(VulkanCommand* cmd) {
    u32 rw = diff.rw, rh = diff.rh;
    size_t px = (size_t)rw * rh;
    std::vector<float> f4(px * 4), f2(px * 2), f1(px);
    std::vector<u8> b4(px * 4);

    /* Colour: a gradient, a hard vertical edge, per-pixel noise, and a band
     * that runs into the Reinhard path and the 65000 clamp. */
    for (u32 y = 0; y < rh; y++) {
        for (u32 x = 0; x < rw; x++) {
            size_t i = (size_t)y * rw + x;
            float u  = (float)x / (float)rw, v = (float)y / (float)rh;
            float n  = dittoHash(x, y, 1);
            float hdr = (x / 64) % 3 == 0 ? 8.0f * n : 1.0f;
            if (x == 0 && y == 0) hdr = 1e4f;
            f4[i * 4 + 0] = (u + 0.25f * n) * hdr;
            f4[i * 4 + 1] = (1.0f - v) * hdr * ((x % 128 < 64) ? 1.0f : 0.1f);
            f4[i * 4 + 2] = (0.2f + 0.6f * n) * hdr;
            f4[i * 4 + 3] = 1.0f;
        }
    }
    uploadInput(cmd, &diff.color, f4.data(), px * 4 * sizeof(float));

    /* Reversed depth: a ramp, a disc, and hard steps — the depth discontinuities
     * the MotionDepthClip pass exists to find. */
    for (u32 y = 0; y < rh; y++) {
        for (u32 x = 0; x < rw; x++) {
            size_t i = (size_t)y * rw + x;
            float  d = 1.0f - 0.6f * (float)y / (float)rh;
            float dx = (float)x - (float)rw * 0.5f, dy = (float)y - (float)rh * 0.5f;
            if (dx * dx + dy * dy < (float)rh * (float)rh * 0.04f) d = 0.95f;
            if ((x / 256) % 2) d = 0.4f + 0.2f * dittoHash(x, y, 3);
            f1[i] = d;
        }
    }
    uploadInput(cmd, &diff.depth, f1.data(), px * sizeof(float));

    /* Velocity in pixels a frame: a drift, a fast band, and a strip whose
     * reprojection leaves the screen (disocclusion). */
    for (u32 y = 0; y < rh; y++) {
        for (u32 x = 0; x < rw; x++) {
            size_t i = (size_t)y * rw + x;
            float  u = (float)x / (float)rw;
            float vx = 2.0f * (dittoHash(x, y, 4) - 0.5f) + 6.0f * sinf(u * 12.0f);
            float vy = 2.0f * (dittoHash(x, y, 5) - 0.5f);
            if ((y / 128) % 3 == 1) { vx = 18.0f; vy = -11.0f; }
            if (x < 32) vx = -60.0f;
            f2[i * 2 + 0] = vx;
            f2[i * 2 + 1] = vy;
        }
    }
    uploadInput(cmd, &diff.velocity, f2.data(), px * 2 * sizeof(float));

    /* The game's reactive mask: bands and speckles, so the reactive path sees
     * both a raised and a zero mask. */
    for (u32 y = 0; y < rh; y++) {
        for (u32 x = 0; x < rw; x++) {
            size_t i = (size_t)y * rw + x;
            float  n = dittoHash(x, y, 6);
            f1[i] = ((x / 192) % 3 == 1) ? n : (n > 0.9f ? 1.0f : 0.0f);
        }
    }
    uploadInput(cmd, &diff.reactive, f1.data(), px * sizeof(float));

    /* Last frame's MotionDepthClip. */
    for (u32 y = 0; y < rh; y++) {
        for (u32 x = 0; x < rw; x++) {
            size_t i = (size_t)y * rw + x;
            float  v = (float)y / (float)rh;
            float  n = dittoHash(x, y, 7);
            f4[i * 4 + 0] = n;
            f4[i * 4 + 1] = 1.0f - n;
            f4[i * 4 + 2] = (float)x / (float)rw * v;
            f4[i * 4 + 3] = 0.3f + 0.7f * v;
        }
    }
    uploadInput(cmd, &diff.prevMda, f4.data(), px * 4 * sizeof(float));

    /* Last frame's motion, encoded as RGBA8 (128 = no motion). */
    for (u32 y = 0; y < rh; y++) {
        for (u32 x = 0; x < rw; x++) {
            size_t i = (size_t)y * rw + x;
            float  u = (float)x / (float)rw, v = (float)y / (float)rh;
            b4[i * 4 + 0] = (u8)(128 + (i32)(40.0f * sinf(v * 9.0f)));
            b4[i * 4 + 1] = (u8)(128 - (i32)(40.0f * cosf(u * 7.0f)));
            b4[i * 4 + 2] = 0;
            b4[i * 4 + 3] = 255;
        }
    }
    uploadInput(cmd, &diff.prevMotion, b4.data(), px * 4);

    /* Last frame's exposure: neutral, so the auto-exposure's smoothing is the
     * only thing moving it. */
    float one = 1.0f;
    uploadInput(cmd, &diff.exposureIn, &one, sizeof(one));
}

/* One frame of the chain for both variants.
 *
 * The ping-pong slots: the upscale reads last frame's history / stability /
 * moments from `rd` and writes this frame's to `wr` (one image read and written
 * by the same dispatch would be a hazard). The exposure runs the other way —
 * convert writes `rd` and every pass of the frame reads `wr` — so that the
 * compared frame's exposure lands in the same slot its history came from.
 */
void runFrame(VulkanCommand* cmd, int frame, int hf) {
    const int rd = frame & 1, wr = 1 - rd;
    const bool fused = diffFused();
    VulkanImage* expRd = frame == 0 ? &diff.exposureIn : &diff.exposure[0][wr];
    VulkanImage* expRdGlsl = frame == 0 ? &diff.exposureIn : &diff.exposure[1][wr];

    /* Upstream's convert dispatch carries one extra group row (its first two
     * groups do the change and auto-exposure reductions). */
    u32 gx = (diff.rw + 7) / 8, gy = (diff.rh + 7) / 8, convertGy = gy + 1;
    u32 upx = (diff.ow + kUpGX - 1) / kUpGX, upy = (diff.oh + kUpGY - 1) / kUpGY;
    u32 ogx = (diff.ow + 7) / 8, ogy = (diff.oh + 7) / 8;

    /* --- variant 0: upstream HLSL. t5 (last frame's exposure) is declared by
     * common.hlsli, so every pass binds it. --- */
    const HlslBinding convertBindings[] = {
        {10, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.depth},
        {11, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.velocity},
        {12, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.color},
        {13, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.hist[0][rd]},
        {15, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, expRd},
        {20, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.mda[0]},
        {21, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.change[0]},
        {22, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.exposure[0][rd]},
    };
    const HlslBinding motionBindings[] = {
        {10, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.prevMotion},
        {11, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.mda[0]},
        {12, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.color},
        {13, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.prevMda},
        {15, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, expRd},
        {20, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.motion[0]},
    };
    const HlslBinding upscaleBindings[] = {
        {10, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.hist[0][rd]},
        {11, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.mda[0]},
        {12, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.color},
        {13, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.motion[0]},
        {14, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.change[0]},
        {15, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, expRd},
        {16, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.reactive},
        {17, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.stab[0][rd]},
        {18, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.mom[0][rd]},
        {20, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.hist[0][wr]},
        {21, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.output[0]},
        {22, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.stab[0][wr]},
        {23, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.mom[0][wr]},
    };
    const HlslBinding sharpenBindings[] = {
        {10, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.hist[0][wr]},
        {11, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.mda[0]},
        {15, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, expRd},
        {17, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &diff.stab[0][wr]},
        {21, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &diff.output[0]},
    };
    VkDescriptorSet convertSet = buildHlslSet(&constBuf[frame], convertBindings, std::size(convertBindings));
    VkDescriptorSet motionSet  = buildHlslSet(&constBuf[frame], motionBindings, std::size(motionBindings));
    VkDescriptorSet upscaleSet = buildHlslSet(&constBuf[frame], upscaleBindings, std::size(upscaleBindings));
    VkDescriptorSet sharpenSet = fused ? VK_NULL_HANDLE
                                       : buildHlslSet(&constBuf[frame], sharpenBindings, std::size(sharpenBindings));
    if (!convertSet || !motionSet || !upscaleSet || (!fused && !sharpenSet)) {
        utils::error("dittosr: could not build the diff descriptors");
        return;
    }

    dispatchHlsl(cmd, hlslPipes[0].pipe, convertSet, gx, convertGy);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    dispatchHlsl(cmd, hlslPipes[1].pipe, motionSet, gx, gy);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    dispatchHlsl(cmd, hf == 0 ? hlslPipes[2].pipe : hlslPipes[3].pipe, upscaleSet, upx, upy);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    if (!fused) {
        dispatchHlsl(cmd, hlslPipes[4].pipe, sharpenSet, ogx, ogy);
        vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    }

    /* --- variant 1: the GLSL port. It writes the [1] images so it can never
     * clobber the variant the HLSL pass is still producing. --- */
    DittoIndices idx = {};
    idx.iDepth       = (u32)diff.depth.sampledPoolIndex;
    idx.iVelocity    = (u32)diff.velocity.sampledPoolIndex;
    idx.iColor       = (u32)diff.color.sampledPoolIndex;
    idx.iHist        = (u32)diff.hist[1][rd].sampledPoolIndex;
    idx.iMda         = (u32)diff.mda[1].sampledPoolIndex;
    idx.iMotion      = (u32)diff.motion[1].sampledPoolIndex;
    idx.iChangeIn    = (u32)diff.change[1].sampledPoolIndex;
    idx.iReactive    = (u32)diff.reactive.sampledPoolIndex;
    idx.iStab        = (u32)diff.stab[1][rd].sampledPoolIndex;
    idx.iMom         = (u32)diff.mom[1][rd].sampledPoolIndex;
    idx.iPrevMda     = (u32)diff.prevMda.sampledPoolIndex;
    idx.iPrevMotion  = (u32)diff.prevMotion.sampledPoolIndex;
    idx.iExposure    = (u32)expRdGlsl->sampledPoolIndex;
    idx.iMdaOut      = (u32)diff.mda[1].storagePoolIndex;
    idx.iMotionOut   = (u32)diff.motion[1].storagePoolIndex;
    idx.iChange      = (u32)diff.change[1].storagePoolIndex;
    idx.iExposureOut = (u32)diff.exposure[1][rd].storagePoolIndex;
    idx.iHistOut     = (u32)diff.hist[1][wr].storagePoolIndex;
    idx.iStabOut     = (u32)diff.stab[1][wr].storagePoolIndex;
    idx.iMomOut      = (u32)diff.mom[1][wr].storagePoolIndex;
    idx.iOutput      = (u32)diff.output[1].storagePoolIndex;

    dispatchGlsl(cmd, &glslPipes[0], &constDesc[frame], idx, gx, convertGy);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    dispatchGlsl(cmd, &glslPipes[1], &constDesc[frame], idx, gx, gy);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    dispatchGlsl(cmd, &glslPipes[2], &constDesc[frame], idx, upx, upy);
    vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    if (!fused) {
        // (the sharpening reads the history and the stability the upscale just wrote)
        idx.iHist = (u32)diff.hist[1][wr].sampledPoolIndex;
        idx.iStab = (u32)diff.stab[1][wr].sampledPoolIndex;
        dispatchGlsl(cmd, &glslPipes[3], &constDesc[frame], idx, ogx, ogy);
        vulkanBarrier(cmd, COMPUTE_TO_COMPUTE);
    }
}

/* One history format: the whole chain over the frames, then the dumps.
 * The compared frame's outputs are the ones in slot `a`. */
void runScenario(int hf, FILE* manifest) {
    const int frames = diffFrameCount();
    const int last = frames - 1;
    const int rd = last & 1;   // (the slot the compared frame's exposure sits in)
    const int wr = 1 - rd;     // (and the one its history / stability / moments sit in)
    const bool fused = diffFused();
    const char* tag = histTag(hf);

    DittoConstants c[kDiffFramesMax];
    for (int f = 0; f < frames; f++) {
        fillConstants(&c[f], f, hf);
        memcpy(constBuf[f].vmaInfo.pMappedData, &c[f], sizeof(DittoConstants));
    }

    VulkanCommand* cmd = vulkanTransientBegin();

    if (hf == 0) {
        uploadSynthetic(cmd);
    }
    /* Everything the chain writes starts from zero: an unwritten pixel must read
     * the same in both variants instead of comparing uninitialised memory, and
     * frame 0 reads the history / stability / moments it is about to replace. */
    std::vector<VulkanImage*> scratch = {
        &diff.dummy,  &diff.mda[0],   &diff.mda[1],   &diff.motion[0], &diff.motion[1],
        &diff.change[0], &diff.change[1], &diff.output[0], &diff.output[1],
    };
    for (int v = 0; v < 2; v++) {
        for (int p = 0; p < 2; p++) {
            scratch.push_back(&diff.exposure[v][p]);
            scratch.push_back(&diff.hist[v][p]);
            scratch.push_back(&diff.stab[v][p]);
            scratch.push_back(&diff.mom[v][p]);
        }
    }
    for (VulkanImage* img : scratch) {
        clearToGeneral(cmd, img);
    }
    vulkanBarrier(cmd, TRANSFER_TO_SHADER);

    for (int f = 0; f < frames; f++) {
        runFrame(cmd, f, hf);
    }

    vulkanTransientEnd(cmd, 1);

    dumpPair(manifest, "convert", tag, &diff.mda[0], &diff.mda[1]);
    dumpPair(manifest, "motion", tag, &diff.motion[0], &diff.motion[1]);
    dumpPair(manifest, "change", tag, &diff.change[0], &diff.change[1]);
    dumpPair(manifest, "exposure", tag, &diff.exposure[0][rd], &diff.exposure[1][rd]);
    dumpPair(manifest, "hist", tag, &diff.hist[0][wr], &diff.hist[1][wr]);
    dumpPair(manifest, "stab", tag, &diff.stab[0][wr], &diff.stab[1][wr]);
    dumpPair(manifest, "mom", tag, &diff.mom[0][wr], &diff.mom[1][wr]);
    /* The output image: the sharpening pass's when it ran, the upscale's fused
     * sharpening when it did not. */
    dumpPair(manifest, fused ? "fused" : "sharpen", tag, &diff.output[0], &diff.output[1]);

    if (manifest) {
        fprintf(manifest, "# history %s: ratio %.6f sharpenMode %.1f fused %.1f autoReactive %.2f frames %d\n", tag,
                c[last].ratio, c[last].sharpenMode, c[last].fusedSharpen, c[last].autoReactive, frames);
    }
}

void runDiff(void) {
    if (!ensureDiffPool()) {
        utils::error("dittosr: no descriptor pool for the diff");
        return;
    }

    char manifestPath[512];
    snprintf(manifestPath, sizeof(manifestPath), "%s/manifest.txt", getenv("ENGINE_DITTO_SR_DIFF"));
    FILE* manifest = fopen(manifestPath, "w");

    for (int hf = 0; hf < kHistFmtCount; hf++) {
        VkFormat fmt = histFormat(hf);
        if (!histStorageSupported(fmt)) {
            utils::warn("dittosr: history format %d has no storage support — skipping the %s scenario", (int)fmt,
                        histTag(hf));
            continue;
        }
        destroyHist();
        if (!allocHist(hf)) {
            break;
        }
        utils::info("dittosr: %s scenario (history %s)", histTag(hf), vkFormatName(fmt));
        runScenario(hf, manifest);
    }
    destroyHist();

    if (manifest) {
        fclose(manifest);
    }

    /* The harness's own inputs, for checking the harness. Not in the manifest,
     * so the differ never sees them. */
    if (getenv("ENGINE_DITTO_SR_DIFF_INPUTS")) {
        struct { const char* name; VulkanImage* img; } inputs[] = {
            {"color", &diff.color},        {"depth", &diff.depth},      {"velocity", &diff.velocity},
            {"reactive", &diff.reactive},  {"prevMda", &diff.prevMda},  {"prevMotion", &diff.prevMotion},
            {"exposureIn", &diff.exposureIn}, {"dummy", &diff.dummy},
        };
        for (auto& in : inputs) {
            char p[512];
            snprintf(p, sizeof(p), "%s/input_%s.raw", getenv("ENGINE_DITTO_SR_DIFF"), in.name);
            vulkanSaveImageRaw(in.img, p);
        }
    }

    utils::info("dittosr: diff dumped to %s (run scripts/dittosr_diff.py)", getenv("ENGINE_DITTO_SR_DIFF"));
}
}  // namespace

VulkanDittoSrPass vulkanDittoSrPass;

VulkanDittoSrPass::VulkanDittoSrPass() : System("dittosr") {}

static void swapchainCreated(void* _) {
    (void) _;
    /* The chain's images are sized by the swapchain; the next frame rebuilds
     * them and starts the history over. */
    dittoSrChainReleaseResources();
}

void VulkanDittoSrPass::added() {
    dittoSrChainInit();
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    if (!createHlslSetLayout() || !createHlslPipelineLayout()) {
        destroyHlslPipelines();
        return;
    }
    for (HlslPipe& entry : hlslPipes) {
        if (!createHlslPipe(entry)) {
            destroyHlslPipelines();
            return;
        }
        utils::info("dittosr: %s ready", entry.name);
    }
    if (utils::isDebug()) {
        vulkanUtilsSetName((u64)hlslPipeLayout, VK_OBJECT_TYPE_PIPELINE_LAYOUT, "dittosr layout");
        vulkanUtilsSetName((u64)hlslSetLayout, VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT, "dittosr set");
    }
    hlslReady = 1;
    utils::info("dittosr: %d upstream pipelines ready", (int)std::size(hlslPipes));
}

void VulkanDittoSrPass::removed() {
    utils::signalRemoveSubscription("swapchainCreated", swapchainCreated);
    dittoSrChainDestroy();
    destroyDiff();
    if (diffPool) {
        vkDestroyDescriptorPool(vulkan.device, diffPool, nullptr);
        diffPool = VK_NULL_HANDLE;
    }
    destroyHlslPipelines();
}

void VulkanDittoSrPass::update() {
    dittoSrChainUpdate();

    const char* diffDir = getenv("ENGINE_DITTO_SR_DIFF");
    if (!diffDir || !*diffDir || diffDone || !hlslReady) {
        return;
    }
    static int frames = 0;
    if (++frames < kDiffFrame) {
        return;
    }
    /* Wait for the render size to settle (the first frames can run at the
     * swapchain's size before the render scale applies). */
    if (window.renderWidth <= 0 || window.renderHeight <= 0) {
        return;
    }
    diffDone = 1;
    if (ensureDiffSetup()) {
        runDiff();
    } else {
        utils::warn("dittosr: diff setup failed");
    }
}

char vulkanDittoSrPassIsReady(void) {
    return hlslReady;
}

VulkanImage* vulkanDittoSrPassGetOutput(void) {
    return dittoSrChainGetOutput();
}

char vulkanDittoSrPassIsEnabled(void) {
    return dittoSrChainIsEnabled();
}

void vulkanDittoSrPassSetGpuElapsed(double seconds) {
    vulkanDittoSrPass.gpuElapsed = seconds;
}
}  // namespace engine

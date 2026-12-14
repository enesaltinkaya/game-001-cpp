#pragma once

#include "ecs/system/System.h"

namespace engine {
struct VulkanImage;

/* DittoSR: a temporal upscaler derived from Snapdragon GSR 2 (MIT / BSD-3).
 * The passes ship as HLSL under
 * data/pak_0_engine/shaders/pass/dittosr/ and are compiled to SPIR-V by the
 * vendored DXC — see scripts/shaders.sh's HLSL section.
 *
 * Two things live behind this one System:
 *   * the diff harness (ENGINE_DITTO_SR_DIFF) — it loads the upstream HLSL
 *     pipelines and runs them and the GLSL ports over identical synthetic
 *     inputs, so the port can be proven against the reference;
 *   * the live chain (the "dittosr" upscaler provider) — VulkanDittoSrChain.cpp,
 *     which dispatches the GLSL ports over the frame's real inputs. See plans /
 *     docs/dittosr.md for both.
 *
 * The live chain's pipelines go through vulkanCreatePipe (the engine's bindless
 * set plus a constants UBO and push-constant image indices). The harness's
 * upstream pipelines are built directly instead: the HLSL declares one
 * descriptor set with individual bindings, which VulkanDesc's pool-indexed sets
 * cannot describe.
 */
class VulkanDittoSrPass : public System {
public:
    VulkanDittoSrPass();
    void added() override;
    void removed() override;
    void update() override;
};

extern VulkanDittoSrPass vulkanDittoSrPass;

/* 1 once every upstream (harness) pipeline was created on the device. */
char vulkanDittoSrPassIsReady(void);

/* The upscaled colour DittoSR wrote (output size, sampled-ready), or null while
 * the live chain has none. Consumed by the bloom and final passes. */
struct VulkanImage* vulkanDittoSrPassGetOutput(void);

/* True while DittoSR takes the frame: the renderer's upscaler provider is
 * DittoSR and the engine's upscaler ratio axis is enabled. The FSR pass stands
 * down while this holds, so the two temporal upscalers never both run. */
char vulkanDittoSrPassIsEnabled(void);

void vulkanDittoSrPassSetGpuElapsed(double seconds);
}  // namespace engine

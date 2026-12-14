#pragma once

namespace engine {
struct VulkanImage;

/* DittoSR's live chain: the convert -> motion -> upscale -> sharpen dispatches
 * over the frame's real colour / depth / velocity, with the history, stability
 * and moment images ping-ponged between frames.
 *
 * This is the shipping path. The diff harness in VulkanDittoSrPass.cpp is a
 * separate, synthetic thing that checks the GLSL port against the upstream
 * HLSL; the two share only the shader ABI (DittoSrAbi.h).
 *
 * The pass object owns the lifecycle: it calls init / destroy from added() and
 * removed(), and update() from its own update(). */
void dittoSrChainInit(void);
void dittoSrChainDestroy(void);
/* Frees the frame-sized images (a swapchain recreate). The next update rebuilds
 * them and starts the history over. */
void dittoSrChainReleaseResources(void);

/* True when the chain should take the frame: the renderer's upscaler provider
 * is DittoSR, the engine's upscaler ratio axis is enabled (DittoSR mirrors
 * FSR 3.1's render resolutions and jitter, so that plumbing is reused as-is),
 * and its pipelines and images exist. While this is true the FSR pass stands
 * down. */
char dittoSrChainIsEnabled(void);

/* Records the chain into the frame's command buffer. */
void dittoSrChainUpdate(void);

/* The upscaled colour (output size, RGBA16F, SHADER_READ_ONLY once written),
 * or null on a frame the chain did not produce. */
VulkanImage* dittoSrChainGetOutput(void);
}  // namespace engine

#pragma once

namespace engine {
struct VulkanCommand;
struct VulkanImage;

/* Preprocessing shared by the temporal upscalers (FSR 3.1 and DittoSR).
 *
 * Both providers read the same G-buffer and want the same two things: motion
 * vectors filled in for the pixels the geometry passes left empty (sky, floor
 * reflections), and a reactive mask telling them where the image changes
 * without a motion vector of its own. Duplicating that per provider is how the
 * two would silently drift apart, so it lives here once.
 *
 * The images are render-sized and follow the render resolution; call
 * upscalerPrepEnsure() each frame before upscalerPrepRun(). */

/* Creates the three compute pipelines. Idempotent; upscalerPrepEnsure() calls
 * it too, so a caller only needs this if it wants the failure reported at
 * startup. upscalerPrepShutdown() is the matching teardown. */
char upscalerPrepInit(void);
void upscalerPrepShutdown(void);

char upscalerPrepEnsure(u32 renderWidth, u32 renderHeight);
/* Frees the mask images (a swapchain recreate, or shutdown). The next
 * upscalerPrepEnsure() rebuilds them, so the masks start over — which is what
 * a resolution change wants anyway. */
void upscalerPrepRelease(void);

/* Records the sky and reflection motion-vector fill, then the reactive mask
 * (with the DOF circle-of-confusion folded into it).
 *
 * `color` is what the upscaler will consume (DOF output, composite or scene
 * colour); `sceneColor` is the opaque-only colour, passed as the composite
 * difference's second input only when the two differ.
 *
 * The caller must have transitioned color, sceneColor, depth, material and
 * normals to SHADER_READ_ONLY_OPTIMAL. This takes care of velocity and of both
 * masks, and leaves them ready for the upscaler to sample. */
void upscalerPrepRun(VulkanCommand* cmd,
                     VulkanImage* color,
                     VulkanImage* sceneColor,
                     VulkanImage* depth,
                     VulkanImage* velocity,
                     VulkanImage* material,
                     VulkanImage* normals);

/* The reactive mask (render-res R32F), or null while it is not allocated. The
 * DOF pass max-blends its CoC into it between the mask's own dispatch and the
 * upscaler reading it. */
VulkanImage* upscalerPrepGetReactiveMask(void);
/* The transparency-and-composition mask the reactive-mask dispatch writes
 * alongside it (FSR 3.1's second input), or null while unallocated. */
VulkanImage* upscalerPrepGetTCMask(void);
void upscalerPrepSetEnabled(char enabled);
char upscalerPrepGetEnabled(void);
}  // namespace engine

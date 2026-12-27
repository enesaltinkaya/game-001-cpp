#pragma once

#include "ecs/system/System.h"

/*
 * VulkanAzgaarImpostorPass
 * ------------------------
 * Offscreen bake pass for the runtime tree impostors (plans/proctree-impostors.md).
 *
 * Phase 0 prototype: renders one prop variant's near-LOD mesh from a
 * `grid x grid` view lattice (azimuth x elevation, orthographic, framing the
 * variant AABB) into three channel atlases:
 *   attachment 0  albedo RGB + coverage A   (RGBA8_SRGB)
 *   attachment 1  object-space normal XY    (RGBA8_UNORM, xy*0.5+0.5)
 *   attachment 2  linear depth + roughness  (RGBA8_UNORM)
 *
 * The mesh comes from the live azgaar_props arena through
 * vulkanAzgaarPropsGetVariantMesh().  Bake requests are queued from the game
 * thread and consumed on the render thread.  A request with a dump prefix
 * writes the atlases with vulkanSaveImage (Phase 0 debug).
 */

namespace engine {
class VulkanAzgaarImpostorPass : public System {
public:
    VulkanAzgaarImpostorPass();
    void added() override;
    void removed() override;
    void update() override;
};

extern VulkanAzgaarImpostorPass vulkanAzgaarImpostorPass;

// Queue a bake of one (species, variant) row for the next render frame.
// `grid` views per axis (3 -> 3 x 3), each `tile` pixels.  When `dumpPrefix`
// is non-null the channel atlases are written to
//   <dumpPrefix>_s<species>_v<variant>_{albedo,normal,depth}.jpg
// with vulkanSaveImage and the per-tile coverage is logged.  Thread-safe.
void vulkanAzgaarImpostorRequestBake(u32 species, u32 variant, u32 grid, u32 tile,
                                     const char* dumpPrefix);
}  // namespace engine

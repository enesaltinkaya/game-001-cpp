#pragma once

#include "ecs/system/System.h"

/*
 * VulkanGrassPass
 * ---------------
 * Procedural per-blade grass for the streaming (Azgaar) heightmap world.
 * Port of game-002's grass pass; the ground it grows out of is this engine's
 * heightmap terrain instead of a mesh terrain with a splat material.
 *
 * Frame flow (this pass runs BEFORE the depth pre-pass, which draws the blades):
 *
 *   1. generate (compute, once per distance band): a jittered square grid of
 *      cells covering the band's annulus around the field centre.  Each cell
 *      samples the streaming height tiles for its ground height + normal, runs
 *      the shared terrain surface chain (terrain_surface.shader) for the ground
 *      colour and the turf density that goes with it (soil / dry straw / sand /
 *      rock / snow), and - if it survives coverage, density and frustum tests -
 *      writes one tuft record into a storage buffer.  The per-band instance
 *      count is accumulated atomically into an indirect draw command, so the
 *      CPU never reads anything back.
 *   2. draw: two indirect draws replay those commands - the depth/velocity
 *      pre-pass (hook in VulkanDepthPass) and the scene G-buffer pass (hook in
 *      VulkanScenePass).  Blades are generated in the vertex shader from the
 *      tuft record as bezier ribbons, drawn through a shared unit index buffer
 *      (no vertex buffer at all).
 *
 * Seven nested distance bands (0.1 m cells near the camera out to ~1024 m) fade
 * into each other; cell grids are nested so a tuft keeps its world position
 * across LOD changes instead of flickering.
 *
 * Everything is tunable through ENGINE_GRASS_* environment variables (see the
 * table in added()); ENGINE_GRASS=0 turns the pass off entirely.
 */

namespace engine {
class VulkanGrassPass : public System {
public:
    VulkanGrassPass();
    void added() override;
    void removed() override;
    void preUpdate() override;
    void update() override;
    void postUpdate() override;
};

extern VulkanGrassPass vulkanGrassPass;

// Kill switch (ENGINE_GRASS=0; the pass is on by default).  The game reads this
// too: with blades on it stops scattering the crossed grass cards.
void vulkanGrassSetDisabled(bool disabled);
bool vulkanGrassIsDisabled(void);
// True when the last generated frame produced tufts (i.e. the draws are valid).
bool vulkanGrassIsEnabled(void);
// Current ENGINE_GRASS_DEBUG render mode (0 = shaded, see grass.frag).
int vulkanGrassDebugMode(void);

// World-space R8 vegetation clear mask. Zero suppresses grass and 255 allows
// it; sampling is linear so mask edges feather over one texel. The game uploads
// road and settlement footprints whenever the Azgaar world changes.
void vulkanGrassSetClearMask(const u8* pixels, u32 width, u32 height,
                             float minX, float minZ, float maxX, float maxZ);

// World-space RGBA8 river mask covering the grass field. R = carved-channel
// coverage (grass), G = baked bank wetness (terrain), sampled linearly like the
// clear mask. Unlike the full-world vegetation mask this is rasterized at high
// resolution around the field, so blades do not grow through the river surface.
// Updates are submitted asynchronously and published after their copy completes.
// NULL clears it; teardown waits for any pending upload.
void vulkanGrassSetRiverMask(const u8* pixels, u32 width, u32 height,
                             float minX, float minZ, float maxX, float maxZ);
// Read-only access for passes that need to suppress effects inside the river.
// Returns 0xFFFFFFFFu when no mask is available.
u32 vulkanGrassGetRiverMask(float* minX, float* minZ, float* sizeX, float* sizeZ);

// Current grass field centre (world XZ). Returns false before the field has
// been generated so callers can fall back to the camera position.
bool vulkanGrassFieldCenter(float* outXZ);

// Outer radius (metres) of the active grass field, 0 before generation.
float vulkanGrassFieldRadius(void);

// Keep the field centred on a world position instead of on the camera (the game
// points this at the player, so grass follows the character while a debug camera
// flies away).  NULL restores camera-centred.
void vulkanGrassSetFieldCenter(const float* world);

// Depth/velocity pre-pass hook (called by VulkanDepthPass inside its render
// pass): writes blade depth + motion vectors so contact shadows, HiZ, TAA and
// FSR see the animated grass.
void vulkanGrassDrawPrepass(void);

// Scene pass hook (called by VulkanScenePass inside its render pass): shades
// the blades into the G-buffer (colour / normal / material / albedo).
void vulkanGrassDrawScene(void);
}  // namespace engine

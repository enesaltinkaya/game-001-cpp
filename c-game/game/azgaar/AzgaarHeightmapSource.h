#pragma once

#include "azgaar/AzgaarWorld.h"
#include "ecs/system/heightmap/HeightmapSource.h"

/*
 * AzgaarHeightmapSource
 * ---------------------
 * HeightmapSource adapter over a parsed AzgaarWorld (the .map file).
 *
 * Final terrain height = azgaarHeightToMeters(smooth FMG pixel height)
 *                        + seeded value-noise fBm "geometry band"
 *
 * The noise is world-anchored: a pure function of world (x, z) and a seed
 * derived from the map name. Tiles therefore regenerate bit-identically
 * after eviction and nothing is ever persisted to disk.
 *
 * The general geometry band is limited to wavelengths >= 64 m so it is
 * Nyquist-safe on every view of the surface (4 m CPU, physics and ring-0
 * render lattices, coarser far rings). Shorter general wavelengths only
 * perturb fragment normals (shader side). River-bed relief is the separate
 * exception: its 32/16/8 m detail is carved into the same 4 m surface so
 * rendering and physics retain the channel.
 */

namespace game {
struct AzgaarHeightmapSource {
    engine::HeightmapSource vtable;  // .userData == this struct
    const AzgaarWorld* world;
    u32 noiseSeed;           // FNV-1a of the map name
    bool detailEnabled;      // false = pure FMG heights (debug)
};

void azgaarHeightmapSourceInit(AzgaarHeightmapSource* src,
                               const AzgaarWorld* world,
                               const char* mapName);
}  // namespace game

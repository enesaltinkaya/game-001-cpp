#pragma once

#include "azgaar/AzgaarWorld.h"

// Azgaar rivers and ice (workstream C / Phase 6). Builds river ribbons and
// authored iceberg polygons into the azgaar_river Vulkan pass mesh, plus the
// river-point spatial hash and wet-strip ground decals. All additive and
// failure-tolerant: the kill switches or absence of both mesh families make
// the functions no-ops.

// A river-point hit from the spatial hash (10 m buckets).
namespace game {
struct AzgaarRiverNearHit {
    float wx, wz;   // world position of the river point
    float tx, tz;   // unit flow direction at the point
    u32   riverId;  // which river (section 32 id)
    float widthM;   // local metadata ribbon width in metres
    float carveWidthM; // local carved channel width in metres
    float waterY;      // local river water surface height
};

// Build the ribbon/iceberg mesh + hash + wet-strip decals and upload the mesh.
// No-op when the kill switch is set or there is no river or ice geometry.
// ENGINE_AZGAAR_ICE_DISABLED=1 disables only authored iceberg polygons.
// `groundAt` is the heightmap source' exact heightAt callback (same contract
// as azgaarSettlementsInit): it includes the settlement plateau, detail noise
// and river carve, so the ribbon water surface matches the rendered terrain.
void azgaarRiversInit(const AzgaarWorld* world,
                      float (*groundAt)(void* userData, float wx, float wz) = nullptr,
                      void* groundUserData = nullptr);

// CPU-only build for a worker thread. Clear the previous rivers on the main
// thread first, keep `world` alive until publication, and call
// azgaarRiversPublish() on the main thread after the worker finishes.
void azgaarRiversBuildCpu(const AzgaarWorld* world,
                          float (*groundAt)(void* userData, float wx, float wz) = nullptr,
                          void* groundUserData = nullptr);
void azgaarRiversPublish(void);

// Update the high-resolution river-channel mask sampled by the grass pass
// around the grass field centre (world XZ). Rasterization is incremental and
// asynchronous; calls are cheap until the centre moves AZGAAR_RIVER_GRASS_MASK_REBUILD_M.
void azgaarRiverGrassMaskUpdate(float centerX, float centerZ, float fieldRadius = 0.0f);

// Tear down the pass mesh, decals and hash.
void azgaarRiversClear(void);

// Query the river-point spatial hash: fills out[] with river points within
// `radius` metres of (wx,wz); returns the number written (capped at maxPts).
u32 azgaarRiversNear(float wx, float wz, float radius,
                       AzgaarRiverNearHit* out, u32 maxPts);

// Copy the river points inside an axis-aligned world-XZ rectangle.  Used by
// the deterministic per-tile riparian scatter, which needs all nearby points
// without issuing a spatial query for every terrain texel.
u32 azgaarRiversInRect(float minX, float minZ, float maxX, float maxZ,
                       AzgaarRiverNearHit* out, u32 maxPts);
}  // namespace game

#pragma once

#include "azgaar/AzgaarWorld.h"

/*
 * AzgaarLandmarks
 * ---------------
 * CPU side of the landmark system (workstream E).  Turns section-35 markers
 * into 3D props:
 *   - volcano: single large cone+crater instance (reads as a landmark from
 *     5 km; smoke quads are deliberately skipped in v1),
 *   - lighthouse: tower instance + near-white cap instance (v1 stand-in for
 *     the emissive lantern; per-instance tint cannot two-tone one mesh),
 *   - ruins: a small deterministic cluster of half-buried broken columns
 *     and arches,
 *   - mines: timber headframe + rock pile,
 *   - bridges: authored marker bridges plus automatic plank bridges at
 *     route/river centerline intersections (requires rivers to be enabled),
 *   - hot-springs / water-sources: small round pool decals (steam skipped),
 *   - sacred-forests: no mesh — a marker-size-scaled 300 m vegetation density
 *     x3 disc queried by the props scatter via azgaarLandmarksForestBoost.
 *
 * Everything is uploaded through the azgaar_props pass' landmark slot
 * (separate from the settlements' global slot).  Kill switch:
 * ENGINE_AZGAAR_LANDMARKS_DISABLED=1 (forest boost then reports 1.0).
 * ENGINE_AZGAAR_POI_DISABLED=1 skips only the Phase 3 static POIs for A/B checks.
 *
 * Deterministic: a marker's props are a pure function of (mapSeed, marker id)
 * so regeneration after streaming is bit-identical.
 */

// Generate authored landmark instances and automatic route/river bridges for
// the whole map, then upload them to the pass' landmark slot.  Must run AFTER
// azgaarRiversInit (bridges query the river hash).  `groundAt` is the
// heightmap source' exact heightAt callback (same contract as
// azgaarSettlementsInit).  `bridgeGroundAt` optionally overrides only bridge
// bank sampling (for example, with the rendered height lattice). `poiGroundAt`
// optionally supplies the source-height query for Phase 3 POI clearance; it
// defaults to `groundAt`. No-op when disabled or markerless.
namespace game {
void azgaarLandmarksInit(const AzgaarWorld* world,
                         float (*groundAt)(void* userData, float wx, float wz),
                         void* groundUserData,
                         float (*bridgeGroundAt)(void* userData, float wx, float wz) = nullptr,
                         void* bridgeGroundUserData = nullptr,
                         float (*poiGroundAt)(void* userData, float wx, float wz) = nullptr,
                         void* poiGroundUserData = nullptr);
void azgaarLandmarksClear(void);

// Returns true when an oriented building footprint (centre, yaw and local
// half-extents in metres) intersects any generated bridge deck/railing.
// Call after azgaarLandmarksInit so both authored and automatic bridges exist.
bool azgaarLandmarksBridgeFootprintOverlap(float wx, float wz, float yaw,
                                           float halfX, float halfZ);

// Returns true when an oriented footprint intersects a Phase 3 static POI.
// Settlement buildings use this to avoid overlapping the new marker clusters.
bool azgaarLandmarksPoiFootprintOverlap(float wx, float wz, float yaw,
                                        float halfX, float halfZ);

// Sacred-forest density boost at (wx, wz): 3.0f inside any marker-size-scaled
// disc, 1.0f outside.  Read-only and pool-thread safe (the disc count is published
// last, same discipline as the settlement plateau grid).
float azgaarLandmarksForestBoost(float wx, float wz);
}  // namespace game

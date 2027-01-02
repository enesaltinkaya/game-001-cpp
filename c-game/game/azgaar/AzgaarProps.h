#pragma once

#include "azgaar/AzgaarWorld.h"
#include "renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.h"

/*
 * AzgaarProps
 * -----------
 * CPU side of the Azgaar vegetation / landmark system (workstream B).  Owns:
 *   - the merged species-mesh buffer (procedural placeholders, hand-authored
 *     objects, and offline ProcThreeTree GLBs) + the per-(species, variant)
 *     metadata table,
 *   - the per-tile scatter (deterministic, on a small thread pool, D7) that
 *     produces per-tile instance buffers grouped by (species, variant),
 *   - a road-distance hash (from section-37 routes) for the "no trees on
 *     roads" gate.
 *
 * Everything it produces is pushed to the domain-agnostic engine pass
 * static_cast<VulkanAzgaarPropsPass>(.)  Lifecycle is driven by LoadingAzgaar:
 *   azgaarPropsInit(world)   — build meshes + species table + road hash
 *   azgaarPropsUpdate()      — per frame: poll READY tiles, scatter, finalize
 *   azgaarPropsDestroy()     — free everything, clear the pass
 *
 * Deterministic: a tile's instances are a pure function of (mapSeed, tileX,
 * tileZ) so eviction + regeneration is bit-identical and tiles never need to
 * be re-scattered when the camera moves.
 */

// Species ids (match the plan's table; the merged mesh carries one sub-range
// per species in this order).  Vegetation = 0..12 (Phase 1), buildings = 13..19
// (Phase 3, workstream D: settlement clusters placed by AzgaarSettlements).
namespace game {
enum AzgaarPropSpecies {
    AZGAAR_PROP_GRASS_TUFT     = 0,
    AZGAAR_PROP_CONIFER        = 1,
    AZGAAR_PROP_CONIFER_FAR    = 2,
    AZGAAR_PROP_DECIDUOUS      = 3,
    AZGAAR_PROP_DECIDUOUS_FAR  = 4,
    AZGAAR_PROP_ACACIA         = 5,
    AZGAAR_PROP_PALM           = 6,
    AZGAAR_PROP_CACTUS         = 7,
    AZGAAR_PROP_DEAD_TREE      = 8,
    AZGAAR_PROP_REED           = 9,
    AZGAAR_PROP_SHRUB          = 10,
    AZGAAR_PROP_ROCK           = 11,
    AZGAAR_PROP_FLOWER         = 12,
    AZGAAR_PROP_HUT           = 13,
    AZGAAR_PROP_HOUSE         = 14,
    AZGAAR_PROP_TOWER         = 15,
    AZGAAR_PROP_WALL          = 16,
    AZGAAR_PROP_TEMPLE        = 17,
    AZGAAR_PROP_DOCK          = 18,
    AZGAAR_PROP_GATE          = 19,
    // Landmarks (Phase 4, workstream E): placed by AzgaarLandmarks from
    // section-35 markers, never by the biome scatter.  The lighthouse is two
    // instances (grey tower + near-white cap mesh) since per-instance tint
    // cannot two-tone a single mesh.
    AZGAAR_PROP_VOLCANO       = 20,
    AZGAAR_PROP_LIGHTHOUSE    = 21,
    AZGAAR_PROP_LIGHTHOUSE_CAP = 22,
    AZGAAR_PROP_RUIN_COLUMN   = 23,
    AZGAAR_PROP_RUIN_ARCH     = 24,
    AZGAAR_PROP_MINE_FRAME    = 25,
    AZGAAR_PROP_BRIDGE        = 26,
    // Second far LOD tier for the generated trees (see PROPS_LOD_FAR2_SWITCH).
    AZGAAR_PROP_CONIFER_FAR2  = 27,
    AZGAAR_PROP_DECIDUOUS_FAR2 = 28,
    // Far LOD tier for shrubs (same bush silhouettes, coarser tessellation).
    AZGAAR_PROP_SHRUB_FAR     = 29,
    // Mineral specimens (catalog rocks/minerals): crystal / ore assets rendered
    // with the mineral material branch in azgaar_props.frag.
    AZGAAR_PROP_MINERAL       = 30,
    AZGAAR_PROP_DUNE          = 31,
    // Rural population clusters (Phase 2), placed by the streamed pack-cell pass.
    AZGAAR_PROP_FARM          = 32,
    AZGAAR_PROP_CAMP          = 33,
    AZGAAR_PROP_WORKSHOP      = 34,
    // Authored markets (Phase 4), placed by AzgaarSettlements at centerBurgId.
    AZGAAR_PROP_MARKET        = 35,
    // Gameplay agents (Phase 5): one shared procedural traveller mesh, instanced
    // by AzgaarAgents through the dynamic global slot.
    AZGAAR_PROP_NPC           = 36,
    // Snow conifers alias the ordinary conifer mesh rows but carry a distinct
    // material flag so canopies can render as snow without duplicating geometry.
    AZGAAR_PROP_CONIFER_SNOW     = 37,
    AZGAAR_PROP_CONIFER_SNOW_FAR = 38,
    AZGAAR_PROP_CONIFER_SNOW_FAR2 = 39,
    AZGAAR_PROP_COUNT         = 40,
};

// Local half-width of the procedural bridge deck, in deck-length units.
constexpr float AZGAAR_BRIDGE_HALF_WIDTH = 0.07f;

void azgaarPropsInit(const AzgaarWorld* world);
void azgaarPropsUpdate(void);
void azgaarPropsDestroy(void);

// Whole-map global instance sets (settlement buildings / landmarks).  The
// owning module (AzgaarSettlements / AzgaarLandmarks) registers its full set
// once at load; the props system keeps an owned copy, uploads it, and then
// culls it per-instance like the tiles (frustum + per-species distance caps)
// as the camera moves.
void azgaarPropsRegisterGlobal(const engine::PropInstance* instances, u32 instanceCount,
                               const engine::PropTileRange* ranges, u32 rangeCount,
                               const float aabbMin[3], const float aabbMax[3],
                               bool landmarks);
void azgaarPropsClearGlobal(bool landmarks);
}  // namespace game

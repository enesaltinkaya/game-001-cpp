#pragma once

#include "azgaar/AzgaarProps.h"
#include <vector>

namespace game {

// Imported ProcThreeTree meshes use the same unit-height layout as the
// procedural builders. A group is committed only when every LOD/variant loads,
// so a missing asset never leaves an empty variant row behind.
constexpr u32 PROP_GLB_MAX_VARIANTS = 8;

struct PropGlbMesh {
    std::vector<engine::PropsVertex> vertices;
    std::vector<u32> indices;
};

struct PropGlbSet {
    PropGlbMesh meshes[AZGAAR_PROP_COUNT][PROP_GLB_MAX_VARIANTS];
    u32 variantCount[AZGAAR_PROP_COUNT] = {};
};

void azgaarPropsGlbLoad(PropGlbSet& out);
void azgaarPropsGlbClear(PropGlbSet& set);
bool azgaarPropsGlbHas(const PropGlbSet& set, u32 species, u32 variant);
const PropGlbMesh* azgaarPropsGlbMesh(const PropGlbSet& set, u32 species, u32 variant);

}  // namespace game

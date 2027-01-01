#pragma once

#include "Utils.h"
#include "azgaar/AzgaarWorld.h"
#include "azgaar/AzgaarMapDocument.h"

struct json_t;

namespace game {

struct AzgaarPackPoint {
    double x;
    double y;
};

struct AzgaarPackBuildInput {
    const std::vector<AzgaarCell>*    cells;
    const std::vector<AzgaarPackPoint>* points;
    const std::vector<AzgaarPackPoint>* boundary;
    const std::vector<u8>*            lakeFeatures;
    float                             spacing;
    const char*                       sampling;
    double                            jitter;
};

// Rebuilds the pack graph using FMG 1.162's grid filtering and Voronoi
// construction. The generated cell IDs are implicit array indices, matching
// the authored pack arrays.
bool azgaarPackBuild(AzgaarWorld*             world,
                     const AzgaarPackBuildInput& input,
                     char*                    error,
                     u32                      errorSize);

// Parses and validates the pack arrays and the record collections consumed by
// later population phases. Optional collections fail soft independently.
bool azgaarPackParse(AzgaarWorld* world, const AzgaarMapDocument& document);

// Goods moved into the settings JSON in newer FMG versions. The legacy record
// is handled by azgaarPackParse when this vector is still empty.
bool azgaarPackParseSettingsGoods(AzgaarWorld* world, json_t* settings);

}  // namespace game

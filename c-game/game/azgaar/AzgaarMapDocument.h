#pragma once

#include "Defines.h"
#include <vector>

namespace game {

// Logical records in an FMG .map file. The numeric values of the first 47
// entries are the physical indices shared by the legacy and extended layouts;
// the tail entries are appended in this order by newer FMG versions.
enum AzgaarMapLogicalSection {
    AzgaarMapParams = 0,
    AzgaarMapSettings,
    AzgaarMapCoordinates,
    AzgaarMapBiomes,
    AzgaarMapNotes,
    AzgaarMapSvg,
    AzgaarMapGrid,
    AzgaarMapGridHeights,
    AzgaarMapGridPrecipitation,
    AzgaarMapGridFeatures,
    AzgaarMapGridCoast,
    AzgaarMapGridTemperature,
    AzgaarMapPackFeatures,
    AzgaarMapCultures,
    AzgaarMapStates,
    AzgaarMapBurgs,
    AzgaarMapPackBiome,
    AzgaarMapPackBurg,
    AzgaarMapPackConf,
    AzgaarMapPackCulture,
    AzgaarMapPackFl,
    AzgaarMapPackPopulation,
    AzgaarMapPackRiver,
    AzgaarMapPackRoadDeprecated,
    AzgaarMapPackS,
    AzgaarMapPackState,
    AzgaarMapPackReligion,
    AzgaarMapPackProvince,
    AzgaarMapPackCrossroadDeprecated,
    AzgaarMapReligions,
    AzgaarMapProvinces,
    AzgaarMapNameBases,
    AzgaarMapRivers,
    AzgaarMapRulersDeprecated,
    AzgaarMapFonts,
    AzgaarMapMarkers,
    AzgaarMapCellRoutes,
    AzgaarMapRoutes,
    AzgaarMapZones,
    AzgaarMapIce,
    AzgaarMapPackGoods,
    AzgaarMapGoods,
    AzgaarMapMarkets,
    AzgaarMapDeals,
    AzgaarMapPackMarket,
    AzgaarMapCustomGoodIcons,
    AzgaarMapMeasurers,
    AzgaarMapAddedLabels,
    AzgaarMapStyleData,
    AzgaarMapRelief,
    AzgaarMapLayers,
    AzgaarMapGraphOverride,
    AzgaarMapJourneys,
    AzgaarMapLegends,
    AzgaarMapPackProsperity,
    AzgaarMapPackDevelopment,
    AzgaarMapEvents,
    AzgaarMapLogicalSectionCount,
};

struct AzgaarMapRecord {
    const char* data;
    u32         size;
    u32         physicalIndex;
};

// Owns the physical CRLF records and one logical-to-physical map for a single
// load. No indices from different layout profiles are mixed.
class AzgaarMapDocument {
public:
    bool load(const char* data, u32 size, const char* path);

    const AzgaarMapRecord* get(AzgaarMapLogicalSection section) const;
    const char* profileName() const { return profileName_; }
    u32         recordCount() const { return static_cast<u32>(records_.size()); }

private:
    std::vector<AzgaarMapRecord> records_;
    std::vector<u32>             logicalToPhysical_;
    char                         profileName_[32];
};

const char* azgaarMapLogicalSectionName(AzgaarMapLogicalSection section);

}  // namespace game

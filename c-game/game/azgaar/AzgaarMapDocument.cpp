#include "azgaar/AzgaarMapDocument.h"

#include "Utils.h"
#include <jansson.h>
#include <cstdio>
#include <cstring>

namespace game {
namespace {

constexpr u32 AZGAAR_MAP_SECTION_NONE = 0xFFFFFFFFu;

struct AzgaarVersion {
    int major;
    int minor;
    int patch;
};

int compareVersion(const AzgaarVersion& a, const AzgaarVersion& b) {
    if (a.major != b.major) return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
    return 0;
}

bool parseVersion(const AzgaarMapRecord& record, AzgaarVersion* out) {
    if (!record.data || record.size == 0u) return false;
    u32 versionLength = 0u;
    while (versionLength < record.size && record.data[versionLength] != '|') ++versionLength;
    if (versionLength == 0u || versionLength >= 64u) return false;
    char text[64];
    memcpy(text, record.data, versionLength);
    text[versionLength] = '\0';

    int major = 0;
    int minor = 0;
    int patch = 0;
    char tail = '\0';
    int fields = sscanf(text, "%d.%d.%d%c", &major, &minor, &patch, &tail);
    if (fields < 2 || fields == 4 || major < 0 || minor < 0 || patch < 0) return false;
    if (fields == 2) patch = 0;
    out->major = major;
    out->minor = minor;
    out->patch = patch;
    return true;
}

bool selectProfile(u32 count, const AzgaarVersion& version) {
    const AzgaarVersion v140 = {1, 140, 0};
    const AzgaarVersion v159 = {1, 159, 0};
    const AzgaarVersion v165 = {1, 165, 0};

    // The first 47 records are shared by all supported layouts. Newer FMG
    // releases append records; count plus the broad version family rejects
    // files whose version and physical layout disagree.
    if (count == 47u && compareVersion(version, v140) < 0) return true;
    if (count >= 48u && count <= 56u && compareVersion(version, v140) >= 0 &&
        compareVersion(version, v159) < 0) {
        return true;
    }
    return count == 57u && compareVersion(version, v159) >= 0 && compareVersion(version, v165) < 0;
}

bool validateGrid(const AzgaarMapRecord& record) {
    if (!record.data || record.size == 0u) return false;
    json_error_t error = {};
    json_t* root = json_loadb(record.data, record.size, 0, &error);
    if (!root) {
        utils::warn("Azgaar grid payload is malformed: %s", error.text);
        return false;
    }
    bool valid = json_is_object(root) && json_is_array(json_object_get(root, "points")) &&
                 json_is_array(json_object_get(root, "boundary")) &&
                 json_array_size(json_object_get(root, "points")) > 0u;
    json_decref(root);
    if (!valid) utils::warn("Azgaar grid payload must contain non-empty points and boundary arrays");
    return valid;
}

}  // namespace

bool AzgaarMapDocument::load(const char* data, u32 size, const char* path) {
    records_.clear();
    logicalToPhysical_.clear();
    profileName_[0] = '\0';
    if (!data || size == 0u) {
        utils::warn("Azgaar map %s: empty input", path ? path : "(unknown)");
        return false;
    }

    u32 start = 0u;
    while (start <= size) {
        u32 end = start;
        while (end < size && !(data[end] == '\r' && end + 1u < size && data[end + 1u] == '\n')) end++;
        records_.push_back({data + start, end - start, static_cast<u32>(records_.size())});
        if (end >= size) break;
        start = end + 2u;
    }

    const u32 count = static_cast<u32>(records_.size());
    AzgaarVersion version = {};
    if (!parseVersion(records_[0], &version) || !selectProfile(count, version)) {
        char versionText[32] = "unknown";
        u32 versionLength = 0u;
        while (versionLength < records_[0].size && records_[0].data[versionLength] != '|' &&
               versionLength + 1u < sizeof(versionText)) {
            ++versionLength;
        }
        if (versionLength > 0u) {
            memcpy(versionText, records_[0].data, versionLength);
            versionText[versionLength] = '\0';
        }
        utils::warn("Azgaar map %s: unknown or ambiguous layout (version=%s, records=%u); "
                    "dependent parsing is disabled",
                    path ? path : "(unknown)",
                    versionText,
                    count);
        return false;
    }

    logicalToPhysical_.assign(AzgaarMapLogicalSectionCount, AZGAAR_MAP_SECTION_NONE);
    for (u32 i = 0u; i < 47u; ++i) logicalToPhysical_[i] = i;
    static const AzgaarMapLogicalSection tail[] = {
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
    };
    for (u32 i = 47u; i < count; ++i) logicalToPhysical_[tail[i - 47u]] = i;

    if (count == 47u) {
        snprintf(profileName_, sizeof(profileName_), "fmg-legacy-47");
    } else {
        snprintf(profileName_, sizeof(profileName_), "fmg-extended-%u", count);
    }

    const AzgaarMapRecord* params = get(AzgaarMapParams);
    const AzgaarMapRecord* settings = get(AzgaarMapSettings);
    const AzgaarMapRecord* grid = get(AzgaarMapGrid);
    const AzgaarMapRecord* heights = get(AzgaarMapGridHeights);
    if (!params || !settings || !settings->size || !grid || !heights || !heights->size) {
        utils::warn("Azgaar map %s: required params/settings/grid/heights record is missing", path ? path : "(unknown)");
        return false;
    }
    if (!validateGrid(*grid)) {
        utils::warn("Azgaar map %s: required grid record is invalid", path ? path : "(unknown)");
        return false;
    }

    utils::info("Azgaar map layout: %s (FMG %d.%d.%d, %u physical records)",
                profileName_,
                version.major,
                version.minor,
                version.patch,
                count);
    return true;
}

const AzgaarMapRecord* AzgaarMapDocument::get(AzgaarMapLogicalSection section) const {
    u32 index = static_cast<u32>(section);
    if (index >= logicalToPhysical_.size()) return nullptr;
    u32 physical = logicalToPhysical_[index];
    if (physical == AZGAAR_MAP_SECTION_NONE || physical >= records_.size()) return nullptr;
    return &records_[physical];
}

const char* azgaarMapLogicalSectionName(AzgaarMapLogicalSection section) {
    static const char* const names[AzgaarMapLogicalSectionCount] = {
        "params",          "settings",       "coordinates",     "biomes",
        "notes",           "svg",            "grid",            "grid.cells.h",
        "grid.cells.prec", "grid.cells.f",   "grid.cells.t",    "grid.cells.temp",
        "pack.features",   "cultures",       "states",          "burgs",
        "pack.cells.biome", "pack.cells.burg", "pack.cells.conf", "pack.cells.culture",
        "pack.cells.fl",   "pack.cells.pop", "pack.cells.r",    "pack.cells.road",
        "pack.cells.s",    "pack.cells.state", "pack.cells.religion", "pack.cells.province",
        "pack.cells.crossroad", "religions", "provinces",       "nameBases",
        "rivers",          "rulers",         "fonts",           "markers",
        "pack.cells.routes", "routes",       "zones",           "ice",
        "pack.cells.good", "goods",          "markets",         "deals",
        "pack.cells.market", "customGoodIcons", "measurers",     "addedLabels",
        "styleData",       "relief",         "layers",          "graphOverride",
        "journeys",        "legends",        "pack.cells.prosperity", "pack.cells.development",
        "events",
    };
    u32 index = static_cast<u32>(section);
    return index < AzgaarMapLogicalSectionCount ? names[index] : "unknown";
}

}  // namespace game

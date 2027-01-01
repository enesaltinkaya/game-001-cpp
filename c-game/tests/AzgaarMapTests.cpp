#include "Utils.h"
#include "azgaar/AzgaarMapDocument.h"
#include "azgaar/AzgaarPack.h"

#include <jansson.h>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace utils {
void info(const char*, ...) {}
void warn(const char* format, ...) {
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
    std::fputc('\n', stderr);
}
}  // namespace utils

namespace {

using game::AzgaarMapDocument;
using game::AzgaarPackBuildInput;
using game::AzgaarPackPoint;
using game::AzgaarWorld;

bool check(bool condition, const char* message) {
    if (!condition) std::fprintf(stderr, "FAIL: %s\n", message);
    return condition;
}

std::vector<std::string> splitRecords(const std::string& data) {
    std::vector<std::string> records;
    size_t start = 0;
    while (start < data.size()) {
        size_t end = data.find("\r\n", start);
        if (end == std::string::npos) end = data.size();
        records.push_back(data.substr(start, end - start));
        if (end == data.size()) break;
        start = end + 2;
    }
    return records;
}

std::string joinRecords(const std::vector<std::string>& records) {
    std::string result;
    for (size_t i = 0; i < records.size(); ++i) {
        if (i) result += "\r\n";
        result += records[i];
    }
    return result;
}

std::vector<std::string> syntheticRecords(u32 count, const char* version) {
    std::vector<std::string> records(count);
    records[0] = std::string(version) + "|license|2026-01-01|123|100|100|456";
    records[1] = "{}";
    records[6] = R"({"spacing":10,"points":[[5,5],[15,5],[5,15]],"boundary":[[-10,-10],[110,-10],[110,110],[-10,110]],"features":[0]})";
    records[7] = "20,20,20";
    return records;
}

bool testDocuments() {
    bool ok = true;
    std::string legacy = joinRecords(syntheticRecords(47, "1.139.11"));
    AzgaarMapDocument legacyDocument;
    ok &= check(legacyDocument.load(legacy.data(), static_cast<u32>(legacy.size()), "legacy"), "legacy layout loads");
    ok &= check(legacyDocument.get(game::AzgaarMapMeasurers) != nullptr, "legacy measurers resolve");
    ok &= check(legacyDocument.get(game::AzgaarMapJourneys) == nullptr, "legacy tail stays absent");

    std::string active = joinRecords(syntheticRecords(57, "1.162.0"));
    AzgaarMapDocument activeDocument;
    ok &= check(activeDocument.load(active.data(), static_cast<u32>(active.size()), "active"), "active layout loads");
    const game::AzgaarMapRecord* markers = activeDocument.get(game::AzgaarMapMarkers);
    const game::AzgaarMapRecord* journeys = activeDocument.get(game::AzgaarMapJourneys);
    const game::AzgaarMapRecord* events = activeDocument.get(game::AzgaarMapEvents);
    ok &= check(markers && markers->physicalIndex == 35u, "markers use logical index");
    ok &= check(journeys && journeys->physicalIndex == 52u, "journeys use logical index");
    ok &= check(events && events->physicalIndex == 56u, "events use logical index");

    std::string unknown = joinRecords(syntheticRecords(56, "1.162.0"));
    AzgaarMapDocument unknownDocument;
    ok &= check(!unknownDocument.load(unknown.data(), static_cast<u32>(unknown.size()), "unknown"), "unknown layout is rejected");

    std::vector<std::string> missingRequired = syntheticRecords(57, "1.162.0");
    missingRequired[7].clear();
    std::string missingRequiredData = joinRecords(missingRequired);
    AzgaarMapDocument requiredDocument;
    ok &= check(!requiredDocument.load(missingRequiredData.data(), static_cast<u32>(missingRequiredData.size()), "missing-required"),
                "missing required heights fail clearly");

    std::vector<std::string> missingOptional = syntheticRecords(57, "1.162.0");
    missingOptional[35].clear();
    std::string missingOptionalData = joinRecords(missingOptional);
    AzgaarMapDocument optionalDocument;
    ok &= check(optionalDocument.load(missingOptionalData.data(), static_cast<u32>(missingOptionalData.size()), "missing-optional"),
                "missing optional markers do not fail the document");
    return ok;
}

std::vector<i32> parseInts(const std::string& text) {
    std::vector<i32> values;
    const char* s = text.c_str();
    while (*s) {
        while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n' || *s == ',') ++s;
        if (!*s) break;
        char* end = nullptr;
        long value = std::strtol(s, &end, 10);
        if (end == s) break;
        values.push_back(static_cast<i32>(value));
        s = end;
    }
    return values;
}

double jsonNumber(json_t* object, const char* key, double fallback) {
    json_t* value = json_object_get(object, key);
    return json_is_number(value) ? json_number_value(value) : fallback;
}

bool buildReference(const std::string& path, u32 expectedCount, bool checkActivePositions) {
    std::ifstream input(path, std::ios::binary);
    if (!check(static_cast<bool>(input), path.c_str())) return false;
    std::string data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    std::vector<std::string> records = splitRecords(data);
    if (!check(records.size() >= 47u, "reference has enough records")) return false;

    AzgaarWorld world = {};
    size_t firstBar = records[0].find('|');
    size_t secondBar = records[0].find('|', firstBar + 1);
    size_t thirdBar = records[0].find('|', secondBar + 1);
    size_t fourthBar = records[0].find('|', thirdBar + 1);
    size_t fifthBar = records[0].find('|', fourthBar + 1);
    size_t sixthBar = records[0].find('|', fifthBar + 1);
    world.widthPx = std::strtod(records[0].substr(fourthBar + 1, fifthBar - fourthBar - 1).c_str(), nullptr);
    world.heightPx = std::strtod(records[0].substr(fifthBar + 1, sixthBar - fifthBar - 1).c_str(), nullptr);

    json_error_t error = {};
    json_t* grid = json_loads(records[6].c_str(), 0, &error);
    if (!check(json_is_object(grid), "reference grid JSON")) {
        if (grid) json_decref(grid);
        return false;
    }
    json_t* pointArray = json_object_get(grid, "points");
    json_t* boundaryArray = json_object_get(grid, "boundary");
    u32 count = static_cast<u32>(json_array_size(pointArray));
    std::vector<i32> heights = parseInts(records[7]);
    std::vector<i32> features = parseInts(records[9]);
    std::vector<i32> coast = parseInts(records[10]);
    if (!check(heights.size() == count && features.size() == count && coast.size() == count,
               "reference grid array lengths")) {
        json_decref(grid);
        return false;
    }

    world.cells.resize(count);
    std::vector<AzgaarPackPoint> points(count);
    for (u32 i = 0; i < count; ++i) {
        json_t* point = json_array_get(pointArray, i);
        points[i].x = json_number_value(json_array_get(point, 0));
        points[i].y = json_number_value(json_array_get(point, 1));
        world.cells[i].x = static_cast<float>(points[i].x);
        world.cells[i].y = static_cast<float>(points[i].y);
        world.cells[i].height = static_cast<float>(heights[i]);
        world.cells[i].coastType = coast[i];
        world.cells[i].feature = features[i] > 0 ? static_cast<u32>(features[i]) : 0u;
    }
    std::vector<AzgaarPackPoint> boundary(json_array_size(boundaryArray));
    for (u32 i = 0; i < boundary.size(); ++i) {
        json_t* point = json_array_get(boundaryArray, i);
        boundary[i].x = json_number_value(json_array_get(point, 0));
        boundary[i].y = json_number_value(json_array_get(point, 1));
    }
    std::vector<u8> lakes(json_array_size(json_object_get(grid, "features")), 0u);
    json_t* featureArray = json_object_get(grid, "features");
    for (u32 i = 0; i < lakes.size(); ++i) {
        json_t* feature = json_array_get(featureArray, i);
        const char* type = json_is_object(feature) ? json_string_value(json_object_get(feature, "type")) : nullptr;
        lakes[i] = type && std::string(type) == "lake" ? 1u : 0u;
    }
    double gridSpacing = jsonNumber(grid, "spacing", 1.0);
    json_decref(grid);

    AzgaarPackBuildInput build = {};
    build.cells = &world.cells;
    build.points = &points;
    build.boundary = &boundary;
    build.lakeFeatures = &lakes;
    build.spacing = static_cast<float>(gridSpacing);
    build.sampling = "square";
    build.jitter = 0.9;
    char buildError[256] = {};
    bool built = game::azgaarPackBuild(&world, build, buildError, sizeof(buildError));
    if (!check(built, buildError)) return false;
    if (!check(world.packCellCount == expectedCount, "reference pack cell count")) return false;

    AzgaarWorld second = {};
    built = game::azgaarPackBuild(&second, build, buildError, sizeof(buildError));
    if (!check(built && second.packCells.size() == world.packCells.size(), "deterministic pack rebuild")) return false;
    for (u32 i = 0; i < world.packCellCount; ++i) {
        if (!check(world.packCells[i].id == second.packCells[i].id &&
                       world.packCells[i].gridCell == second.packCells[i].gridCell &&
                       world.packCells[i].x == second.packCells[i].x && world.packCells[i].y == second.packCells[i].y,
                   "deterministic pack cell data")) {
            return false;
        }
    }

    if (checkActivePositions) {
        const u32 ids[] = {0u, 1u, 53u, 100u, 1000u, 38608u};
        const float expected[][2] = {
            {1230.62f, 71.99f}, {1237.37f, 69.00f}, {921.50f, 93.70f},
            {515.24f, 100.21f}, {484.82f, 135.74f}, {945.65f, 986.23f},
        };
        for (u32 k = 0; k < 6u; ++k) {
            u32 id = ids[k];
            if (!check(std::fabs(world.packCells[id].x - expected[k][0]) < 0.011f &&
                           std::fabs(world.packCells[id].y - expected[k][1]) < 0.011f,
                       "active pack position matches FMG")) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

int main() {
    bool ok = testDocuments();
#ifndef AZGAAR_TEST_MAP_DIR
#define AZGAAR_TEST_MAP_DIR ""
#endif
    const std::string mapDir = AZGAAR_TEST_MAP_DIR;
    ok &= buildReference(mapDir + "/azgaar1.map", 38609u, true);
    ok &= buildReference(mapDir + "/Chilerel 2026-08-11-15-35.map", 5633u, false);
    if (ok) std::puts("Azgaar map tests passed");
    return ok ? 0 : 1;
}

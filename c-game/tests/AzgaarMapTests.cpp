#include "Utils.h"
#include "azgaar/AzgaarMapDocument.h"
#include "azgaar/AzgaarPack.h"
#include "azgaar/AzgaarWorld.h"
#include "azgaar/AzgaarJourney.h"
#include "azgaar/AzgaarIce.h"
#include "azgaar/AzgaarRoadCorridor.h"

#include <jansson.h>
#include <cstdarg>
#include <chrono>
#include <cmath>
#include <cstring>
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

bool dataManagerFileExists(const char* path) {
    std::ifstream input(path, std::ios::binary);
    return input.good();
}

String dataManagerRead(const char* path) {
    std::ifstream input(path, std::ios::binary);
    std::string data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    String result = {};
    const u32 size = static_cast<u32>(data.size());
    result.data = static_cast<char*>(std::malloc(static_cast<size_t>(size) + 1u));
    if (!result.data) return result;
    std::memcpy(result.data, data.data(), data.size());
    result.data[size] = '\0';
    result.allocated = size + 1u;
    result.size = size;
    return result;
}

void stringDestroy(String* string) {
    if (!string) return;
    std::free(string->data);
    string->data = nullptr;
    string->allocated = 0u;
    string->size = 0u;
    if (string->onHeap) delete string;
}

double nanos() {
    return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

int numberOfCores() { return 1; }

void threadPoolAddWork(ThreadPool*, void (*fn)(void*), void* userData) { fn(userData); }
void threadPoolWait(ThreadPool*) {}
}  // namespace utils

namespace game {
float azgaarSettlementsPlateauY(const AzgaarWorld*, float, float, float naturalY) { return naturalY; }
}  // namespace game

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

void setPopulationParser(bool enabled) {
#ifdef _WIN32
    _putenv_s("ENGINE_AZGAAR_POPULATION_PARSER", enabled ? "1" : "0");
#else
    setenv("ENGINE_AZGAAR_POPULATION_PARSER", enabled ? "1" : "0", 1);
#endif
}

void setPlaceholders(bool enabled) {
#ifdef _WIN32
    _putenv_s("ENGINE_AZGAAR_PLACEHOLDERS", enabled ? "1" : "0");
#else
    setenv("ENGINE_AZGAAR_PLACEHOLDERS", enabled ? "1" : "0", 1);
#endif
}

std::string writeFixture(const char* name, const std::vector<std::string>& records) {
    std::string path = std::string("/tmp2/azgaar-map-tests-") + name + ".map";
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << joinRecords(records);
    return path;
}

std::vector<std::string> completeSyntheticRecords() {
    std::vector<std::string> records = syntheticRecords(57, "1.162.0");
    records[1] = R"({"units":{"distance":{"scale":1,"unit":"px"},"height":{"unit":"m","exponent":1}},"lore":{"name":"Synthetic"},"graph":{"sampling":"square","jitter":0.9},"goods":[]})";
    records[3] = "[]";
    records[8] = "0,0,0";
    records[9] = "0,0,0";
    records[10] = "2,2,2";
    records[11] = "20,20,20";
    records[12] = "[]";
    records[13] = "[]";
    records[14] = "[]";
    records[15] = "[]";
    records[16] = "0,0,0";
    records[17] = "0,0,0";
    records[18] = "0,0,0";
    records[19] = "0,0,0";
    records[20] = "0,0,0";
    records[21] = "1,2,3";
    records[22] = "0,0,0";
    records[24] = "0,0,0";
    records[25] = "0,0,0";
    records[26] = "0,0,0";
    records[27] = "0,0,0";
    records[29] = "[]";
    records[30] = "[]";
    records[32] = "[]";
    records[35] = "[]";
    records[36] = "{}";
    records[37] = "[]";
    records[38] = "[]";
    records[39] = "[]";
    records[40] = "0,0,0";
    records[41] = "[]";
    records[42] = "[]";
    records[43] = "[]";
    records[44] = "0,0,0";
    records[52] = "[]";
    records[54] = "0,0,0";
    records[55] = "0,0,0";
    records[56] = "[]";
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

bool testFullLoaderSynthetic() {
    bool ok = true;
#ifndef _WIN32
    unsetenv("ENGINE_AZGAAR_POPULATION_PARSER");
#else
    _putenv_s("ENGINE_AZGAAR_POPULATION_PARSER", "");
#endif
    {
        const std::string path = writeFixture("default-population", completeSyntheticRecords());
        game::AzgaarWorld world = {};
        const bool loaded = game::azgaarWorldLoad(&world, path.c_str());
        ok &= check(loaded && world.populationDataEnabled && world.packDataValid,
                    "population parsing is enabled by default");
        game::azgaarWorldDestroy(&world);
        std::remove(path.c_str());
    }
    setPopulationParser(true);

    const std::string unknownPath = writeFixture("unknown", syntheticRecords(56, "1.162.0"));
    game::AzgaarWorld unknown = {};
    ok &= check(!game::azgaarWorldLoad(&unknown, unknownPath.c_str()), "full loader rejects unknown layout");
    game::azgaarWorldDestroy(&unknown);
    std::remove(unknownPath.c_str());

    std::vector<std::string> missingRequired = completeSyntheticRecords();
    missingRequired[7].clear();
    const std::string requiredPath = writeFixture("missing-required", missingRequired);
    game::AzgaarWorld required = {};
    ok &= check(!game::azgaarWorldLoad(&required, requiredPath.c_str()), "full loader rejects missing heights");
    game::azgaarWorldDestroy(&required);
    std::remove(requiredPath.c_str());

    std::vector<std::string> missingOptional = completeSyntheticRecords();
    missingOptional[35].clear();
    const std::string optionalPath = writeFixture("missing-optional", missingOptional);
    game::AzgaarWorld optional = {};
    const bool optionalLoaded = game::azgaarWorldLoad(&optional, optionalPath.c_str());
    ok &= check(optionalLoaded, "full loader keeps missing optional markers fail-soft");
    if (optionalLoaded) {
        ok &= check(optional.packDataValid && optional.packCellCount == 3u,
                    "missing optional markers preserve pack data");
        ok &= check(optional.markers.empty(), "missing optional markers stay empty");
    }
    game::azgaarWorldDestroy(&optional);
    std::remove(optionalPath.c_str());

    std::vector<std::string> missingPopulation = completeSyntheticRecords();
    missingPopulation[21].clear();
    const std::string populationPath = writeFixture("missing-population", missingPopulation);
    game::AzgaarWorld population = {};
    const bool populationLoaded = game::azgaarWorldLoad(&population, populationPath.c_str());
    ok &= check(populationLoaded, "missing required pack array disables only population queries");
    if (populationLoaded) {
        ok &= check(!population.packDataValid && population.packCellCount == 0u,
                    "missing required pack array invalidates pack queries");
    }
    game::azgaarWorldDestroy(&population);
    std::remove(populationPath.c_str());

    std::vector<std::string> missingReligion = completeSyntheticRecords();
    missingReligion[26].clear();
    const std::string religionPath = writeFixture("missing-religion", missingReligion);
    game::AzgaarWorld religion = {};
    const bool religionLoaded = game::azgaarWorldLoad(&religion, religionPath.c_str());
    ok &= check(religionLoaded, "full loader keeps missing optional pack array fail-soft");
    if (religionLoaded) {
        ok &= check(religion.packDataValid && religion.packCellCount == 3u,
                    "missing optional pack array preserves other pack data");
        for (u32 i = 0u; i < religion.packCellCount; ++i) {
            ok &= check(religion.packCells[i].religion == 0u, "missing optional religion defaults to zero");
        }
    }
    game::azgaarWorldDestroy(&religion);
    std::remove(religionPath.c_str());

    std::vector<std::string> malformedOptional = completeSyntheticRecords();
    malformedOptional[29] = "not-json";
    const std::string malformedPath = writeFixture("malformed-optional", malformedOptional);
    game::AzgaarWorld malformed = {};
    const bool malformedLoaded = game::azgaarWorldLoad(&malformed, malformedPath.c_str());
    ok &= check(malformedLoaded, "full loader keeps malformed optional collection fail-soft");
    if (malformedLoaded) {
        ok &= check(malformed.packDataValid && malformed.religions.empty(),
                    "malformed optional collection disables only its consumer");
    }
    game::azgaarWorldDestroy(&malformed);
    std::remove(malformedPath.c_str());

    std::vector<std::string> fidelity = completeSyntheticRecords();
    fidelity[1] = R"JSON({"units":{"distance":{"scale":1,"unit":"px"},"height":{"unit":"m","exponent":1}},"lore":{"name":"Synthetic"},"graph":{"sampling":"square","jitter":0.9},"goods":[{"i":1,"name":"Iron","tags":["ore"],"color":"#5D686E","distribution":"minHeight(50)"},{"i":2,"name":"Grain","tags":["food"],"distribution":"biome(4)"},{"i":3,"name":"Bronze","tags":["metal"],"distribution":""},42]})JSON";
    fidelity[3] = R"([{"i":0,"name":"Marine","habitability":0,"icons":{}},{"i":1,"name":"Rocky","habitability":37,"iconsDensity":120,"icons":{"rock":{"weight":2}}},{"i":2,"name":"Legacy","icons":{}}])";
    fidelity[32] = R"([{"i":1,"name":"Frozen","group":"frozen"},{"i":2,"name":"Regular","group":"regular"}])";
    fidelity[40] = "1,2,99";
    fidelity[35] = R"([{"i":1,"type":"volcanoes","name":"Test Volcano","note":"authored note","x":5,"y":5,"cell":0,"size":0.5},{"i":2,"type":"ruins","x":15,"y":15,"cell":0},{"i":3,"type":"inns","name":"Test Inn","x":25,"y":25,"cell":0},{"i":4,"type":"mystery","x":35,"y":35,"cell":0}])";
    fidelity[39] = R"([{"i":10,"type":"iceberg","cellId":1,"size":0.5,"points":[[5,5],[15,5],[15,15],[10,10],[5,15],[5,5]]},{"i":11,"type":"glacier","points":[[5,5],[15,5],[15,15],[5,15]]},{"i":12,"type":"mystery","points":[[5,5],[15,5],[15,15]]},{"i":13,"type":"iceberg","cellId":99,"points":[[0,0],[1,0]]}])";
    const std::string fidelityPath = writeFixture("fidelity", fidelity);
    game::AzgaarWorld fidelityWorld = {};
    const bool fidelityLoaded = game::azgaarWorldLoad(&fidelityWorld, fidelityPath.c_str());
    ok &= check(fidelityLoaded, "full loader accepts Phase 1 fidelity records");
    if (fidelityLoaded) {
        ok &= check(fidelityWorld.biomes.size() == 3u && fidelityWorld.biomes[1].habitability == 37u &&
                        fidelityWorld.biomes[2].habitability == 100u,
                    "biome habitability is retained and missing values are neutral");
        ok &= check(fidelityWorld.biomes[1].iconCount == 1u &&
                        std::strcmp(fidelityWorld.biomes[1].icons[0], "rock") == 0,
                    "authored rock icon is retained");
        ok &= check(fidelityWorld.riverMetadata.size() == 2u &&
                        fidelityWorld.riverMetadata[0].group == game::AZGAAR_RIVER_FROZEN &&
                        fidelityWorld.riverMetadata[1].group == game::AZGAAR_RIVER_REGULAR,
                    "regular and frozen river metadata are retained without SVG geometry");
        ok &= check(fidelityWorld.markers.size() == 4u &&
                        std::fabs(fidelityWorld.markers[0].size - 0.5f) < 0.0001f &&
                        std::fabs(fidelityWorld.markers[1].size - 1.0f) < 0.0001f,
                    "marker size is retained with a unit default");
        ok &= check(fidelityWorld.markers[0].type == "volcanoes" &&
                        fidelityWorld.markers[0].name == "Test Volcano" &&
                        fidelityWorld.markers[0].note == "authored note",
                    "marker raw type, name, and note are retained");
        ok &= check(fidelityWorld.markers[2].kind == game::AZGAAR_MARKER_INN &&
                        fidelityWorld.markers[2].disposition == game::AZGAAR_MARKER_DISPOSITION_IMPLEMENTED,
                    "new static marker kind is implemented");
        ok &= check(fidelityWorld.markers[3].kind == game::AZGAAR_MARKER_OTHER &&
                        fidelityWorld.markers[3].disposition == game::AZGAAR_MARKER_DISPOSITION_UNSUPPORTED,
                    "unknown marker type is explicitly unsupported");
        ok &= check(fidelityWorld.goods.size() == 4u &&
                        fidelityWorld.goods[0].disposition == game::AZGAAR_GOOD_DISPOSITION_IMPLEMENTED &&
                        fidelityWorld.goods[0].asset == game::AZGAAR_GOOD_ASSET_MINERAL &&
                        fidelityWorld.goods[1].disposition == game::AZGAAR_GOOD_DISPOSITION_DEFERRED &&
                        fidelityWorld.goods[2].disposition == game::AZGAAR_GOOD_DISPOSITION_DEFERRED &&
                        fidelityWorld.goods[3].disposition == game::AZGAAR_GOOD_DISPOSITION_UNSUPPORTED,
                    "goods have explicit asset and disposition registry entries");
        const game::AzgaarGood* iron = game::azgaarWorldGoodById(&fidelityWorld, 1u);
        ok &= check(iron && iron->tint[0] > 0.0f && iron->tint[1] > 0.0f && iron->tint[2] > 0.0f &&
                        game::azgaarWorldGoodById(&fidelityWorld, 99u) == nullptr &&
                        fidelityWorld.packCells[2].good == 99u,
                    "good lookup preserves authored tint and rejects unknown IDs");
        ok &= check(fidelityWorld.ice.size() == 4u &&
                        fidelityWorld.ice[0].kind == game::AZGAAR_ICE_ICEBERG &&
                        fidelityWorld.ice[0].cell == 1u &&
                        std::fabs(fidelityWorld.ice[0].size - 0.5f) < 0.0001f &&
                        fidelityWorld.ice[1].kind == game::AZGAAR_ICE_GLACIER &&
                        fidelityWorld.ice[1].cell == 0xFFFFFFFFu &&
                        fidelityWorld.ice[2].kind == game::AZGAAR_ICE_UNKNOWN &&
                        fidelityWorld.ice[3].pointsPx.size() == 4u,
                    "ice kind, size, cell, and malformed geometry metadata are retained");
    }
    game::azgaarWorldDestroy(&fidelityWorld);
    std::remove(fidelityPath.c_str());

    setPopulationParser(false);
    return ok;
}

bool testIceTriangulation() {
    bool ok = true;
    std::vector<float> points;
    std::vector<u32> indices;
    const std::vector<float> concave = {0, 0, 4, 0, 4, 4, 2, 2, 0, 4};
    ok &= check(game::azgaarIceTriangulatePolygon(concave, &points, &indices) &&
                    points.size() == 10u && indices.size() == 9u,
                "concave iceberg outline triangulates without an explicit closing point");

    const std::vector<float> duplicates = {0, 0, 2, 0, 2, 0, 2, 2, 0, 2, 0, 0};
    ok &= check(game::azgaarIceTriangulatePolygon(duplicates, &points, &indices) &&
                    points.size() == 8u && indices.size() == 6u,
                "consecutive and explicit closing duplicates are removed");

    const std::vector<float> bowTie = {0, 0, 2, 2, 0, 2, 2, 0};
    ok &= check(!game::azgaarIceTriangulatePolygon(bowTie, &points, &indices) &&
                    points.empty() && indices.empty(),
                "self-intersecting ice polygons fail atomically");
    const std::vector<float> degenerate = {0, 0, 1, 0, 2, 0};
    ok &= check(!game::azgaarIceTriangulatePolygon(degenerate, &points, &indices) &&
                    points.empty() && indices.empty(),
                "zero-area ice polygons fail atomically");
    const std::vector<float> malformed = {0, 0, 1};
    ok &= check(!game::azgaarIceTriangulatePolygon(malformed, &points, &indices) &&
                    points.empty() && indices.empty(),
                "odd-coordinate ice polygons fail atomically");

    game::AzgaarWorld maskWorld = {};
    maskWorld.widthPx = 100.0f;
    maskWorld.heightPx = 100.0f;
    maskWorld.ice.resize(2u);
    maskWorld.ice[0].id = 1u;
    maskWorld.ice[0].kind = game::AZGAAR_ICE_GLACIER;
    maskWorld.ice[0].pointsPx = {20, 20, 80, 20, 80, 80, 20, 80};
    maskWorld.ice[1].id = 2u;
    maskWorld.ice[1].kind = game::AZGAAR_ICE_GLACIER;
    maskWorld.ice[1].pointsPx = {0, 0, 2, 2, 0, 2, 2, 0};
    std::vector<u8> mask(10u * 10u * 4u, 0u);
    for (size_t i = 0u; i < 100u; ++i) mask[i * 4u] = 37u;
    const game::AzgaarIceMaskStats maskStats =
        game::azgaarIceRasterizeGlacierMask(&maskWorld, &mask, 10u, 10u);
    ok &= check(maskStats.implemented == 1u && maskStats.deferred == 1u &&
                    mask[(5u * 10u + 5u) * 4u + 1u] == 255u &&
                    mask[(5u * 10u + 5u) * 4u] == 37u &&
                    mask[1u] == 0u,
                "glacier mask rasterizes valid coverage atomically and preserves sea data");
    return ok;
}

bool testGameplayMarkerPlaceholderRegistry() {
    bool ok = true;
    setPopulationParser(true);
    setPlaceholders(false);
    std::vector<std::string> records = completeSyntheticRecords();
    records[1] = R"({"units":{"distance":{"scale":1,"unit":"px"},"height":{"unit":"m","exponent":1}},"lore":{"name":"Synthetic"},"graph":{"sampling":"square","jitter":0.9},"goods":[{"i":1,"name":"Stone","distribution":"rock"},{"i":2,"name":"Bronze","distribution":""}]})";
    records[35] = R"([{"i":1,"type":"dungeons","name":"Test Dungeon","x":5,"y":5,"cell":0},{"i":2,"type":"encounters","name":"Test Encounter","x":15,"y":15,"cell":1},{"i":3,"type":"portals","name":"Test Portal","x":25,"y":25,"cell":2},{"i":4,"type":"brigands","name":"Test Brigand","x":35,"y":35,"cell":0},{"i":5,"type":"canoes","name":"Test Canoe","x":45,"y":45,"cell":0}])";
    const std::string path = writeFixture("gameplay-marker-placeholders", records);

    setPlaceholders(true);
    game::AzgaarWorld debugWorld = {};
    const bool debugLoaded = game::azgaarWorldLoad(&debugWorld, path.c_str());
    ok &= check(debugLoaded, "full loader accepts debug gameplay-marker placeholders");
    if (debugLoaded) {
        ok &= check(debugWorld.markers.size() == 5u, "debug marker fixture count");
        for (const game::AzgaarMarker& marker : debugWorld.markers) {
            ok &= check(marker.disposition == game::AZGAAR_MARKER_DISPOSITION_PLACEHOLDER,
                        "debug deferred markers have explicit placeholder dispositions");
        }
        ok &= check(debugWorld.goods.size() == 2u &&
                        debugWorld.goods[0].disposition == game::AZGAAR_GOOD_DISPOSITION_IMPLEMENTED &&
                        debugWorld.goods[1].disposition == game::AZGAAR_GOOD_DISPOSITION_PLACEHOLDER,
                    "debug deferred goods have explicit placeholder dispositions");
    }
    game::azgaarWorldDestroy(&debugWorld);

    setPlaceholders(false);
    game::AzgaarWorld normalWorld = {};
    const bool normalLoaded = game::azgaarWorldLoad(&normalWorld, path.c_str());
    ok &= check(normalLoaded, "full loader keeps normal gameplay markers deferred");
    if (normalLoaded) {
        ok &= check(normalWorld.markers.size() == 5u, "normal marker fixture count");
        for (const game::AzgaarMarker& marker : normalWorld.markers) {
            ok &= check(marker.disposition == game::AZGAAR_MARKER_DISPOSITION_DEFERRED,
                        "normal deferred markers remain deferred");
        }
        ok &= check(normalWorld.goods.size() == 2u &&
                        normalWorld.goods[0].disposition == game::AZGAAR_GOOD_DISPOSITION_IMPLEMENTED &&
                        normalWorld.goods[1].disposition == game::AZGAAR_GOOD_DISPOSITION_DEFERRED,
                    "normal deferred goods remain deferred");
    }
    game::azgaarWorldDestroy(&normalWorld);
    std::remove(path.c_str());
    setPlaceholders(false);
    return ok;
}

bool checkReferenceWorld(const game::AzgaarWorld& world, u32 expectedCount, bool active) {
    bool ok = true;
    ok &= check(world.packDataValid, active ? "active full loader validates pack data" :
                                             "legacy full loader validates pack data");
    ok &= check(world.packCellCount == expectedCount, "full loader pack cell count");
    if (!world.packDataValid || world.packCellCount != expectedCount) return ok;

    if (active) {
        ok &= check(world.goods.size() == 71u, "active goods collection");
        ok &= check(world.markets.size() == 28u, "active markets collection");
        ok &= check(world.deals.size() == 17554u, "active deals collection");
        u32 implementedGoods = 0u, deferredGoods = 0u, unsupportedGoods = 0u;
        for (const game::AzgaarGood& good : world.goods) {
            if (good.disposition == game::AZGAAR_GOOD_DISPOSITION_IMPLEMENTED) implementedGoods++;
            else if (good.disposition == game::AZGAAR_GOOD_DISPOSITION_DEFERRED) deferredGoods++;
            else if (good.disposition == game::AZGAAR_GOOD_DISPOSITION_UNSUPPORTED) unsupportedGoods++;
        }
        u32 resourceCells = 0u, rockCells = 0u, mineralCells = 0u, unknownGoodCells = 0u;
        for (const game::AzgaarPackCell& cell : world.packCells) {
            if (cell.good == 0u) continue;
            const game::AzgaarGood* good = game::azgaarWorldGoodById(&world, cell.good);
            if (!good) {
                unknownGoodCells++;
                continue;
            }
            if (good->disposition != game::AZGAAR_GOOD_DISPOSITION_IMPLEMENTED) continue;
            resourceCells++;
            if (good->asset == game::AZGAAR_GOOD_ASSET_ROCK) rockCells++;
            else if (good->asset == game::AZGAAR_GOOD_ASSET_MINERAL) mineralCells++;
        }
        ok &= check(implementedGoods == 14u && deferredGoods == 57u && unsupportedGoods == 0u,
                    "active goods have explicit implemented/deferred dispositions");
        ok &= check(resourceCells == 49u && rockCells == 27u && mineralCells == 22u &&
                        unknownGoodCells == 0u,
                    "active resource cells match the Phase 4 target registry");
        const game::AzgaarGood* iron = game::azgaarWorldGoodById(&world, 4u);
        const game::AzgaarGood* bronze = game::azgaarWorldGoodById(&world, 57u);
        ok &= check(iron && iron->asset == game::AZGAAR_GOOD_ASSET_MINERAL &&
                        bronze && bronze->disposition == game::AZGAAR_GOOD_DISPOSITION_DEFERRED &&
                        game::azgaarWorldGoodById(&world, 999u) == nullptr,
                    "good lookup distinguishes raw resources from processed goods");
        bool marketsAssociated = true;
        const game::AzgaarSettlement* firstMarketBurg = nullptr;
        for (const game::AzgaarMarket& market : world.markets) {
            bool found = false;
            for (const game::AzgaarSettlement& settlement : world.settlements) {
                if (settlement.sourceId == market.centerBurgId) {
                    found = true;
                    if (market.id == 1u) firstMarketBurg = &settlement;
                    break;
                }
            }
            marketsAssociated &= found;
        }
        ok &= check(marketsAssociated, "every active market references its authored burg");
        ok &= check(firstMarketBurg && std::strcmp(firstMarketBurg->name, "Uzvarazzar") == 0,
                    "market centerBurgId uses the authored burg ID, not the legacy array index");
        ok &= check(world.zones.size() == 12u, "active zones collection");
        ok &= check(world.ice.size() == 6002u, "active ice collection");
        std::vector<u8> glacierMask(
            static_cast<size_t>(world.climateGridWidth) * world.climateGridHeight * 4u, 0u);
        const game::AzgaarIceMaskStats glacierMaskStats =
            game::azgaarIceRasterizeGlacierMask(&world, &glacierMask,
                                                world.climateGridWidth,
                                                world.climateGridHeight);
        ok &= check(glacierMaskStats.implemented == 32u && glacierMaskStats.deferred == 0u,
                    "all active glacier polygons rasterize into the terrain mask");
        u32 icebergs = 0u, glaciers = 0u, unknownIce = 0u, deferredIcebergs = 0u;
        u32 iceVertices = 0u, iceTriangles = 0u;
        for (const game::AzgaarIce& ice : world.ice) {
            if (ice.kind == game::AZGAAR_ICE_GLACIER) {
                glaciers++;
                continue;
            }
            if (ice.kind != game::AZGAAR_ICE_ICEBERG) {
                unknownIce++;
                continue;
            }
            std::vector<float> points;
            std::vector<u32> indices;
            if (!game::azgaarIceTriangulatePolygon(ice.pointsPx, &points, &indices)) {
                deferredIcebergs++;
                continue;
            }
            icebergs++;
            iceVertices += static_cast<u32>(points.size() / 2u);
            iceTriangles += static_cast<u32>(indices.size() / 3u);
        }
        ok &= check(icebergs == 5970u && glaciers == 32u && unknownIce == 0u &&
                        deferredIcebergs == 0u && iceVertices == 35729u && iceTriangles == 23789u,
                    "all active iceberg polygons triangulate within the recorded caps");
        ok &= check(world.journeys.size() == 1u && world.journeys[0].segments.size() == 10u,
                    "active journey collection");
        ok &= check(world.events.size() == 14u, "active events collection");
        ok &= check(world.routes.size() == 1089u, "active routes collection");
        const game::AzgaarRoute* firstSeaRoute = nullptr;
        for (const game::AzgaarRoute& route : world.routes) {
            if (route.group == game::AZGAAR_ROUTE_SEAROUTE) {
                firstSeaRoute = &route;
                break;
            }
        }
        ok &= check(firstSeaRoute && !firstSeaRoute->points.empty() &&
                        firstSeaRoute->points.front().cell != 0xFFFFFFFFu,
                    "authored route point cell IDs are retained");
        ok &= check(world.markers.size() == 408u, "active markers collection");
        u32 implementedMarkers = 0u, deferredMarkers = 0u, unsupportedMarkers = 0u;
        for (const game::AzgaarMarker& marker : world.markers) {
            if (marker.disposition == game::AZGAAR_MARKER_DISPOSITION_IMPLEMENTED) implementedMarkers++;
            else if (marker.disposition == game::AZGAAR_MARKER_DISPOSITION_DEFERRED) deferredMarkers++;
            else if (marker.disposition == game::AZGAAR_MARKER_DISPOSITION_UNSUPPORTED) unsupportedMarkers++;
        }
        ok &= check(implementedMarkers == 100u && deferredMarkers == 308u && unsupportedMarkers == 0u,
                    "every active marker has an explicit registry disposition");
        ok &= check(world.riverMetadata.size() == 510u, "active river metadata collection");
        u32 regularRivers = 0u, frozenRivers = 0u, unknownRivers = 0u;
        for (const game::AzgaarRiver& river : world.riverMetadata) {
            if (river.group == game::AZGAAR_RIVER_REGULAR) regularRivers++;
            else if (river.group == game::AZGAAR_RIVER_FROZEN) frozenRivers++;
            else unknownRivers++;
        }
        ok &= check(regularRivers == 419u && frozenRivers == 91u && unknownRivers == 0u,
                    "active regular/frozen river grouping matches FMG");
        u32 frozenGeometryRivers = 0u;
        for (const game::AzgaarRiver& river : world.rivers) {
            if (river.group == game::AZGAAR_RIVER_FROZEN && river.pointCount >= 2u) {
                frozenGeometryRivers++;
            }
        }
        ok &= check(frozenGeometryRivers == 45u,
                    "active frozen-river render target has 45 SVG centerlines");
        ok &= check(world.biomes.size() >= 13u && world.biomes[6].habitability == 100u &&
                        world.biomes[9].habitability == 12u,
                    "active biome habitability values are retained");
        u32 reducedSuitability = 0u;
        for (const game::AzgaarSettlement& settlement : world.settlements) {
            ok &= check(settlement.suitability >= 0.0f && settlement.suitability <= 1.0f,
                        "burg suitability is bounded");
            if (settlement.suitability < 0.99f) reducedSuitability++;
        }
        ok &= check(reducedSuitability > 0u, "active burg suitability uses authored biome values");

        const u32 id = 5633u;
        const game::AzgaarPackCell* cell = game::azgaarWorldPackCellAt(&world, id);
        if (!check(cell != nullptr, "active authored cell exists")) return ok;
        ok &= check(cell->biome == 9u && cell->burg == 0u && cell->culture == 11u &&
                        cell->fl == 13u && cell->s == 3u && cell->state == 5u &&
                        cell->religion == 7u && cell->province == 133u && cell->good == 0u &&
                        cell->market == 21u && cell->prosperity == 23u && cell->development == 36u,
                    "active authored pack arrays");
        ok &= check(std::fabs(cell->population - 1.6971f) < 0.0001f, "active authored population");

        u32 queryIndex = 0xFFFFFFFFu;
        game::AzgaarZoneInfo zone = {};
        game::azgaarWorldSampleZone(&world, cell->x, cell->y, &zone, &queryIndex);
        ok &= check(queryIndex == id, "active zone query selects authored cell");
        ok &= check(zone.stateId == 5u && zone.provinceId == 133u,
                    "active zone query returns authored IDs");
        ok &= check(std::strcmp(zone.stateName, "Poplarland") == 0 &&
                        std::strcmp(zone.provinceName, "Fairmarch") == 0,
                    "active zone query returns authored names");

        const float boundaries[][2] = {
            {0.0f, 0.0f},
            {static_cast<float>(world.widthPx), 0.0f},
            {0.0f, static_cast<float>(world.heightPx)},
            {static_cast<float>(world.widthPx), static_cast<float>(world.heightPx)},
            {-1.0f, -1.0f},
            {static_cast<float>(world.widthPx) + 1.0f, static_cast<float>(world.heightPx) + 1.0f},
        };
        for (const auto& boundary : boundaries) {
            const u32 indexed = game::azgaarWorldFindPackCell(&world, boundary[0], boundary[1]);
            u32 sampled = 0xFFFFFFFFu;
            game::AzgaarZoneInfo boundaryZone = {};
            game::azgaarWorldSampleZone(&world, boundary[0], boundary[1], &boundaryZone, &sampled);
            ok &= check(indexed != 0xFFFFFFFFu && sampled == indexed,
                        "active boundary query is consistent");
            if (indexed != 0xFFFFFFFFu) {
                const game::AzgaarPackCell* nearest = game::azgaarWorldPackCellAt(&world, indexed);
                ok &= check(nearest && boundaryZone.stateId == nearest->state &&
                                boundaryZone.provinceId == nearest->province,
                            "active boundary zone matches nearest cell");
            }
        }
    } else {
        const u32 id = 1000u;
        const game::AzgaarPackCell* cell = game::azgaarWorldPackCellAt(&world, id);
        if (!check(cell != nullptr, "legacy authored cell exists")) return ok;
        ok &= check(cell->biome == 6u && cell->burg == 432u && cell->culture == 4u &&
                        cell->fl == 71u && cell->river == 71u && cell->s == 22u &&
                        cell->state == 2u && cell->religion == 6u && cell->province == 99u &&
                        cell->market == 1u,
                    "legacy authored pack arrays");
        ok &= check(std::fabs(cell->population - 12.8298f) < 0.0001f, "legacy authored population");
        ok &= check(world.deals.empty(), "legacy object-form deals fail soft without zero-filled records");
    }
    return ok;
}

bool testRuralQueries() {
    bool ok = true;
    game::AzgaarWorld world = {};
    world.packDataValid = true;
    world.packCellCount = 3u;
    world.packCells.resize(3u);
    world.biomeCount = 3u;
    world.biomes.resize(3u);
    world.biomes[0].habitability = 100u;
    world.biomes[1].habitability = 50u;
    world.biomes[2].habitability = 100u;
    world.packCells[0].biome = 0u;
    world.packCells[0].population = 0.0f;
    world.packCells[1].biome = 1u;
    world.packCells[1].population = 2.0f;
    world.packCells[2].biome = 2u;
    world.packCells[2].population = 100.0f;
    ok &= check(game::azgaarWorldRuralDensity(&world, 0u) == 0.0f,
                "unpopulated cells have no rural density");
    ok &= check(std::fabs(game::azgaarWorldRuralDensity(&world, 1u) -
                          game::AZGAAR_RURAL_SITE_DENSITY_BASE) < 0.000000000001f,
                "population and habitability scale rural density");
    ok &= check(game::azgaarWorldRuralDensity(&world, 2u) == game::AZGAAR_RURAL_SITE_DENSITY_CAP,
                "dense cells are bounded by the rural density cap");
    ok &= check(game::azgaarWorldRuralDensity(&world, 3u) == 0.0f,
                "invalid pack-cell queries have no rural density");
    world.biomes[1].habitability = 0u;
    ok &= check(game::azgaarWorldRuralDensity(&world, 1u) == 0.0f,
                "unsuitable biomes have no rural density");

    std::snprintf(world.seed, sizeof(world.seed), "123");
    std::snprintf(world.mapName, sizeof(world.mapName), "First name");
    world.mapId = 456u;
    const u32 authoredSeed = game::azgaarWorldRuralSeed(&world);
    ok &= check(game::azgaarWorldContentSeed(&world) == authoredSeed,
                "rural and economic content share the authored seed");
    std::snprintf(world.mapName, sizeof(world.mapName), "Renamed map");
    ok &= check(game::azgaarWorldRuralSeed(&world) == authoredSeed &&
                    game::azgaarWorldContentSeed(&world) == authoredSeed,
                "rural and economic seeds are stable across map renames");
    world.seed[0] = '0';
    world.seed[1] = '\0';
    world.mapId = 0u;
    std::snprintf(world.mapName, sizeof(world.mapName), "Fallback one");
    const u32 fallbackSeed = game::azgaarWorldRuralSeed(&world);
    std::snprintf(world.mapName, sizeof(world.mapName), "Fallback two");
    ok &= check(game::azgaarWorldRuralSeed(&world) != fallbackSeed,
                "old maps use the documented map-name seed fallback");
    return ok;
}

struct WorldHash {
    u64 value = 1469598103934665603ull;

    void bytes(const void* data, size_t size) {
        const u8* bytes = static_cast<const u8*>(data);
        for (size_t i = 0u; i < size; ++i) {
            value ^= bytes[i];
            value *= 1099511628211ull;
        }
    }

    template <typename T>
    void pod(const T& value) {
        bytes(&value, sizeof(value));
    }

    void text(const char* text) { bytes(text, std::strlen(text) + 1u); }

    template <typename T>
    void vector(const std::vector<T>& values) {
        const u64 size = static_cast<u64>(values.size());
        pod(size);
        for (const T& value : values) pod(value);
    }
};

void hashZone(WorldHash* hash, const game::AzgaarZone& zone) {
    hash->pod(zone.id);
    hash->text(zone.name);
    hash->text(zone.type);
    hash->vector(zone.cells);
}

void hashIce(WorldHash* hash, const game::AzgaarIce& ice) {
    hash->pod(ice.id);
    hash->pod(ice.cell);
    hash->pod(ice.size);
    hash->pod(ice.kind);
    hash->text(ice.type);
    hash->vector(ice.pointsPx);
}

void hashJourney(WorldHash* hash, const game::AzgaarJourney& journey) {
    hash->pod(journey.id);
    hash->text(journey.name);
    hash->text(journey.type);
    const u64 count = static_cast<u64>(journey.segments.size());
    hash->pod(count);
    for (const game::AzgaarJourneySegment& segment : journey.segments) {
        hash->pod(segment.id);
        hash->text(segment.name);
        hash->pod(segment.from);
        hash->pod(segment.to);
        hash->text(segment.transport);
        hash->pod(segment.speed);
        hash->pod(segment.distance);
        hash->pod(segment.duration);
        hash->vector(segment.points);
    }
}

void hashEvent(WorldHash* hash, const game::AzgaarEvent& event) {
    hash->pod(event.id);
    hash->text(event.type);
    hash->text(event.name);
    hash->text(event.start);
    hash->text(event.end);
    hash->vector(event.attackers);
    hash->vector(event.defenders);
    hash->pod(event.vassal);
    hash->pod(event.suzerain);
}

u64 hashExistingWorld(const game::AzgaarWorld& world) {
    WorldHash hash;
    hash.bytes(world.winds, sizeof(world.winds));
    hash.text(world.mapName);
    hash.text(world.version);
    hash.text(world.seed);
    hash.pod(world.mapId);
    hash.pod(world.widthPx);
    hash.pod(world.heightPx);
    hash.pod(world.distanceScale);
    hash.text(world.distanceUnit);
    hash.pod(world.metersPerPixel);
    hash.text(world.heightUnit);
    hash.pod(world.heightExponent);
    hash.pod(world.maxLandHeightM);
    hash.vector(world.cells);
    hash.vector(world.heightGrid);
    hash.vector(world.biomeColorGrid);
    hash.vector(world.tempGrid);
    hash.vector(world.precGrid);
    hash.vector(world.coastGrid);
    hash.vector(world.biomeGrid);
    hash.vector(world.desertGrid);
    hash.vector(world.biomes);
    hash.vector(world.states);
    hash.vector(world.provinces);

    const u64 routeCount = static_cast<u64>(world.routes.size());
    hash.pod(routeCount);
    for (const game::AzgaarRoute& route : world.routes) {
        hash.pod(static_cast<u32>(route.group));
        hash.text(route.name);
        hash.pod(route.pointCount);
        hash.pod(route.length);
        hash.pod(route.feature);
        hash.vector(route.points);
    }
    const u64 riverCount = static_cast<u64>(world.rivers.size());
    hash.pod(riverCount);
    for (const game::AzgaarRiver& river : world.rivers) {
        hash.pod(river.id);
        hash.text(river.name);
        hash.pod(river.source);
        hash.pod(river.mouth);
        hash.pod(river.discharge);
        hash.pod(river.lengthPx);
        hash.pod(river.widthPx);
        hash.pod(river.sourceWidthPx);
        hash.pod(river.widthFactor);
        hash.pod(river.parent);
        hash.pod(river.basin);
        hash.pod(river.group);
        hash.pod(river.pointCount);
        hash.vector(river.pointsPx);
    }
    const u64 metadataCount = static_cast<u64>(world.riverMetadata.size());
    hash.pod(metadataCount);
    for (const game::AzgaarRiver& river : world.riverMetadata) {
        hash.pod(river.id);
        hash.text(river.name);
        hash.pod(river.group);
    }
    hash.vector(world.settlements);
    for (const game::AzgaarMarker& marker : world.markers) {
        hash.pod(static_cast<u32>(marker.kind));
        hash.pod(static_cast<u32>(marker.disposition));
        hash.pod(marker.id);
        hash.pod(marker.x);
        hash.pod(marker.y);
        hash.pod(marker.wx);
        hash.pod(marker.wz);
        hash.pod(marker.cell);
        hash.pod(marker.size);
        hash.text(marker.type.c_str());
        hash.text(marker.name.c_str());
        hash.text(marker.note.c_str());
    }
    return hash.value;
}

u64 hashPopulationWorld(const game::AzgaarWorld& world) {
    WorldHash hash;
    hash.pod(world.populationDataEnabled);
    hash.pod(world.packDataValid);
    hash.vector(world.packCells);
    hash.vector(world.routeLinks);
    hash.vector(world.goods);
    hash.vector(world.markets);
    hash.vector(world.deals);
    hash.vector(world.cultures);
    hash.vector(world.religions);
    hash.vector(world.states);
    hash.vector(world.provinces);
    hash.vector(world.biomes);

    const u64 zoneCount = static_cast<u64>(world.zones.size());
    hash.pod(zoneCount);
    for (const game::AzgaarZone& zone : world.zones) hashZone(&hash, zone);
    const u64 iceCount = static_cast<u64>(world.ice.size());
    hash.pod(iceCount);
    for (const game::AzgaarIce& ice : world.ice) hashIce(&hash, ice);
    const u64 journeyCount = static_cast<u64>(world.journeys.size());
    hash.pod(journeyCount);
    for (const game::AzgaarJourney& journey : world.journeys) hashJourney(&hash, journey);
    const u64 eventCount = static_cast<u64>(world.events.size());
    hash.pod(eventCount);
    for (const game::AzgaarEvent& event : world.events) hashEvent(&hash, event);
    return hash.value;
}

bool testFullLoaderReferences(const std::string& mapDir) {
    bool ok = true;
    const std::string activePath = mapDir + "/azgaar1.map";
    u64 existingOff = 0u;
    u64 existingOn = 0u;
    u64 existingRepeat = 0u;
    u64 populationOn = 0u;
    u64 populationRepeat = 0u;

    setPopulationParser(false);
    {
        game::AzgaarWorld world = {};
        const bool loaded = game::azgaarWorldLoad(&world, activePath.c_str());
        ok &= check(loaded, "active map full loader succeeds with population parser off");
        if (loaded) {
            ok &= check(!world.populationDataEnabled && !world.packDataValid && world.packCells.empty(),
                        "explicit parser-off path skips population data");
            existingOff = hashExistingWorld(world);
        }
        game::azgaarWorldDestroy(&world);
    }

    setPopulationParser(true);
    {
        game::AzgaarWorld world = {};
        const bool loaded = game::azgaarWorldLoad(&world, activePath.c_str());
        ok &= check(loaded, "active map full loader succeeds");
        if (loaded) {
            ok &= checkReferenceWorld(world, 38609u, true);
            existingOn = hashExistingWorld(world);
            populationOn = hashPopulationWorld(world);
        }
        game::azgaarWorldDestroy(&world);
    }
    {
        game::AzgaarWorld world = {};
        const bool loaded = game::azgaarWorldLoad(&world, activePath.c_str());
        ok &= check(loaded, "active map repeated full loader succeeds");
        if (loaded) {
            existingRepeat = hashExistingWorld(world);
            populationRepeat = hashPopulationWorld(world);
        }
        game::azgaarWorldDestroy(&world);
    }
    ok &= check(existingOff != 0u && existingOff == existingOn,
                "population parser leaves existing world data unchanged");
    ok &= check(existingOn == existingRepeat, "repeated loads preserve existing world hashes");
    ok &= check(populationOn != 0u && populationOn == populationRepeat,
                "repeated loads preserve population data hashes");
    std::printf("Azgaar world hashes: existing-off=0x%016llx existing-on=0x%016llx "
                "existing-repeat=0x%016llx population-on=0x%016llx population-repeat=0x%016llx\n",
                static_cast<unsigned long long>(existingOff),
                static_cast<unsigned long long>(existingOn),
                static_cast<unsigned long long>(existingRepeat),
                static_cast<unsigned long long>(populationOn),
                static_cast<unsigned long long>(populationRepeat));

    {
        game::AzgaarWorld world = {};
        const std::string path = mapDir + "/Chilerel 2026-08-11-15-35.map";
        const bool loaded = game::azgaarWorldLoad(&world, path.c_str());
        ok &= check(loaded, "legacy map full loader succeeds");
        if (loaded) ok &= checkReferenceWorld(world, 5633u, false);
        game::azgaarWorldDestroy(&world);
    }
    setPopulationParser(false);
    return ok;
}

bool testLandRouteClearance() {
    bool ok = true;
    game::AzgaarWorld world = {};
    world.widthPx = 200.0;
    world.heightPx = 200.0;
    world.metersPerPixel = 1.0;
    world.heightExponent = 1.0;
    world.cells.resize(1u);
    world.cellCount = 1u;
    world.cells[0].x = 100.0f;
    world.cells[0].y = 100.0f;
    world.cells[0].height = 30.0f;

    auto makeRoute = [](game::AzgaarRouteGroup group, float ax, float az,
                        float bx, float bz) {
        game::AzgaarRoute route = {};
        route.group = group;
        route.pointCount = 2u;
        route.points.resize(2u);
        route.points[0] = {100.0f - ax, 100.0f - az, 0u};
        route.points[1] = {100.0f - bx, 100.0f - bz, 0u};
        return route;
    };
    world.routes.push_back(makeRoute(game::AZGAAR_ROUTE_TRAIL, -50.0f, 0.0f, 50.0f, 0.0f));
    world.routes.push_back(makeRoute(game::AZGAAR_ROUTE_TRAIL, -50.0f, 100.0f, 50.0f, 100.0f));
    world.routes.push_back(makeRoute(game::AZGAAR_ROUTE_ROAD, -50.0f, 100.0f, 50.0f, 100.0f));
    world.routes.push_back(makeRoute(game::AZGAAR_ROUTE_SEAROUTE, -50.0f, -100.0f, 50.0f, -100.0f));
    game::AzgaarRoute isolatedTrail = makeRoute(game::AZGAAR_ROUTE_TRAIL, 0.0f, 50.0f, 0.0f, 50.0f);
    isolatedTrail.pointCount = 1u;
    isolatedTrail.points.resize(1u);
    world.routes.push_back(isolatedTrail);
    world.routeCount = static_cast<u32>(world.routes.size());
    game::azgaarRoadCorridorBuild(&world);

    ok &= check(game::azgaarLandRouteNear(0.0f, 0.0f),
                "trail clearance covers the segment midpoint between authored points");
    ok &= check(game::azgaarLandRouteNear(0.0f, 7.5f) &&
                    !game::azgaarLandRouteNear(0.0f, 8.5f),
                "trail clearance uses its half-width plus edge margin");
    float roadY = 123.0f;
    ok &= check(!game::azgaarRoadCorridorSample(0.0f, 0.0f, 0.0f, &roadY),
                "trail clearance does not join the roads-only height corridor");
    ok &= check(game::azgaarRoadCorridorSample(0.0f, 100.0f, 0.0f, &roadY) && roadY > 1.0f,
                "road height corridor remains available and ignores overlapping trails");
    ok &= check(!game::azgaarLandRouteNear(0.0f, -100.0f),
                "sea routes do not create ground clearance");
    ok &= check(game::azgaarLandRouteNear(0.0f, 50.0f),
                "isolated authored trail points retain clearance");
    ok &= check(!game::azgaarLandRouteNear(0.0f, 11.0f) &&
                    game::azgaarLandRouteFootprintNear(0.0f, 11.0f, 0.0f, 2.0f, 3.0f),
                "footprint clearance rejects a corner overlap with an outside centre");
    ok &= check(!game::azgaarLandRouteFootprintNear(0.0f, 12.0f, 0.0f, 2.0f, 3.0f),
                "footprint clearance accepts a disjoint footprint");

    game::azgaarRoadCorridorClear();
    return ok;
}

bool testJourneyAgents() {
    bool ok = true;
    game::AzgaarWorld world = {};
    world.widthPx = 100.0;
    world.heightPx = 100.0;
    world.metersPerPixel = 10.0;
    std::snprintf(world.distanceUnit, sizeof(world.distanceUnit), "km");

    game::AzgaarJourney journey = {};
    journey.segments.resize(2u);
    game::AzgaarJourneySegment& stay = journey.segments[0];
    stay.transport[0] = 'S';
    stay.transport[1] = 't';
    stay.transport[2] = 'a';
    stay.transport[3] = 'y';
    stay.transport[4] = '\0';
    stay.duration = 2.0f;
    stay.points.push_back({10.0f, 10.0f, 0u});

    game::AzgaarJourneySegment& walk = journey.segments[1];
    std::snprintf(walk.transport, sizeof(walk.transport), "On foot (light)");
    walk.speed = 5.0f;
    walk.points.push_back({10.0f, 10.0f, 0u});
    walk.points.push_back({20.0f, 10.0f, 0u});
    walk.points.push_back({20.0f, 20.0f, 0u});

    ok &= check(game::azgaarJourneyTransportIsStay(stay.transport),
                "Stay transport is recognized case-insensitively");
    ok &= check(game::azgaarJourneyTransportIsLand(walk.transport) &&
                    !game::azgaarJourneyTransportIsLand("Sailing boat"),
                "land and water transport domains stay distinct");
    ok &= check(game::azgaarJourneyCanUseLandAgents(&journey),
                "supported journey is eligible for land agents");
    ok &= check(std::fabs(game::azgaarJourneySpeedMetersPerSecond(&world, walk) -
                              5000.0 / 3600.0) < 1.0e-9,
                "FMG speed converts kilometres per hour to metres per second");

    game::AzgaarJourneyAgentState state = {};
    game::azgaarJourneyAgentInit(&world, &journey, &state);
    ok &= check(state.valid && !state.finished && state.segmentIndex == 0u &&
                    std::fabs(state.waitRemaining - 7200.0) < 1.0e-6 &&
                    std::fabs(state.x - 400.0) < 1.0e-6 &&
                    std::fabs(state.z - 400.0) < 1.0e-6,
                "agent starts at the authored Stay point");
    game::azgaarJourneyAgentAdvance(&world, &journey, 3600.0, &state);
    ok &= check(state.segmentIndex == 0u && std::fabs(state.waitRemaining - 3600.0) < 1.0e-6 &&
                    std::fabs(state.x - 400.0) < 1.0e-6,
                "Stay pauses without moving the agent");
    game::azgaarJourneyAgentAdvance(&world, &journey, 3600.0, &state);
    ok &= check(state.segmentIndex == 1u && std::fabs(state.x - 400.0) < 1.0e-6 &&
                    std::fabs(state.z - 400.0) < 1.0e-6,
                "journey resumes at the next authored segment");
    game::azgaarJourneyAgentAdvance(&world, &journey, 72.0, &state);
    ok &= check(std::fabs(state.x - 300.0) < 1.0e-5 && std::fabs(state.z - 400.0) < 1.0e-5,
                "agent follows the authored polyline at authored speed");
    game::azgaarJourneyAgentAdvance(&world, &journey, 72.0, &state);
    ok &= check(state.finished && std::fabs(state.x - 300.0) < 1.0e-5 &&
                    std::fabs(state.z - 300.0) < 1.0e-5,
                "agent reaches the final authored point");

    game::AzgaarJourney timed = {};
    timed.segments.resize(1u);
    timed.segments[0] = walk;
    timed.segments[0].duration = 1.0f;
    game::azgaarJourneyAgentInit(&world, &timed, &state);
    game::azgaarJourneyAgentAdvance(&world, &timed, 1800.0, &state);
    ok &= check(std::fabs(state.x - 300.0) < 1.0e-5 && std::fabs(state.z - 400.0) < 1.0e-5 &&
                    !state.finished,
                "explicit duration overrides speed");

    game::AzgaarJourneySegment malformed = walk;
    malformed.points.resize(1u);
    game::AzgaarJourneyPath path = {};
    ok &= check(!game::azgaarJourneyBuildPath(&world, malformed, &path),
                "malformed travel polyline is rejected");
    game::AzgaarJourney water = {};
    water.segments.resize(1u);
    water.segments[0] = walk;
    std::snprintf(water.segments[0].transport, sizeof(water.segments[0].transport), "Sailing boat");
    ok &= check(!game::azgaarJourneyCanUseLandAgents(&water),
                "water journey is an explicit land-agent deferral");
    ok &= check(game::azgaarJourneyTransportIsWater(water.segments[0].transport) &&
                    game::azgaarJourneyCanUseAgents(&water),
                "water journeys are eligible for domain-aware agents");
    game::AzgaarJourneyAgentState waterState = {};
    game::azgaarJourneyAgentInit(&world, &water, &waterState);
    game::azgaarJourneyAgentAdvance(&world, &water, 72.0, &waterState);
    ok &= check(std::fabs(waterState.x - 300.0) < 1.0e-5 &&
                    std::fabs(waterState.z - 400.0) < 1.0e-5,
                "water journeys use the same authored-polyline follower");

    game::AzgaarJourney air = water;
    std::snprintf(air.segments[0].transport,
                  sizeof(air.segments[0].transport),
                  "Airship");
    ok &= check(game::azgaarJourneyTransportIsAir(air.segments[0].transport) &&
                    !game::azgaarJourneyTransportIsWater(air.segments[0].transport) &&
                    game::azgaarJourneyCanUseAgents(&air),
                "air transport is distinct from water transport");
    game::AzgaarJourney unknown = water;
    std::snprintf(unknown.segments[0].transport,
                  sizeof(unknown.segments[0].transport),
                  "Teleport");
    ok &= check(game::azgaarJourneyTransportDomain(unknown.segments[0].transport) ==
                    game::AZGAAR_JOURNEY_TRANSPORT_UNKNOWN &&
                    !game::azgaarJourneyCanUseAgents(&unknown),
                "unknown transports remain explicit deferrals");
    return ok;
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
    ok &= testFullLoaderSynthetic();
    ok &= testIceTriangulation();
    ok &= testGameplayMarkerPlaceholderRegistry();
    ok &= testFullLoaderReferences(mapDir);
    ok &= testRuralQueries();
    ok &= testLandRouteClearance();
    ok &= testJourneyAgents();
    if (ok) std::puts("Azgaar map tests passed");
    return ok ? 0 : 1;
}

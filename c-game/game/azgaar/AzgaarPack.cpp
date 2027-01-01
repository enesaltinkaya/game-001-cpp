#include "azgaar/AzgaarPack.h"

#include "azgaar/Delaunator.h"
#include "Utils.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <math.h>

namespace game {
namespace {

struct PackVoronoiCell {
    std::vector<u32> neighbors;
    bool             border = false;
    bool             seen = false;
};

struct PackVoronoi {
    std::vector<PackVoronoiCell> cells;
};

struct PackSourcePoint {
    AzgaarPackPoint point;
    u32              gridCell;
    u32              height;
};

bool packError(char* error, u32 errorSize, const char* format, ...) {
    if (error && errorSize) {
        va_list args;
        va_start(args, format);
        vsnprintf(error, errorSize, format, args);
        va_end(args);
    }
    return false;
}

u32 nextHalfedge(u32 edge) {
    return edge % 3u == 2u ? edge - 2u : edge + 1u;
}

// Follow FMG's Voronoi constructor, including neighbor order. Coastal
// splitting depends on that order for deterministic pack-cell IDs.
bool buildVoronoi(const std::vector<AzgaarPackPoint>& points,
                  const std::vector<AzgaarPackPoint>& boundary,
                  PackVoronoi*                       out,
                  char*                              error,
                  u32                                errorSize) {
    const size_t total = points.size() + boundary.size();
    if (total > 0xFFFFFFFFu) return packError(error, errorSize, "Voronoi input is too large");
    for (const AzgaarPackPoint& point : points) {
        if (!isfinite(point.x) || !isfinite(point.y)) return packError(error, errorSize, "Voronoi point is not finite");
    }
    for (const AzgaarPackPoint& point : boundary) {
        if (!isfinite(point.x) || !isfinite(point.y)) return packError(error, errorSize, "Voronoi boundary point is not finite");
    }
    if (points.size() < 3u || total < 3u) {
        return packError(error, errorSize, "Voronoi input has fewer than three points");
    }

    std::vector<double> coords;
    coords.reserve(total * 2u);
    for (const AzgaarPackPoint& point : points) {
        coords.push_back(point.x);
        coords.push_back(point.y);
    }
    for (const AzgaarPackPoint& point : boundary) {
        coords.push_back(point.x);
        coords.push_back(point.y);
    }

    Delaunator delaunay = delaunatorFrom(coords.data(), static_cast<u32>(total));
    if (delaunay.trianglesLen == 0u) {
        delaunatorDestroy(&delaunay);
        return packError(error, errorSize, "Delaunay triangulation produced no triangles");
    }

    out->cells.assign(points.size(), PackVoronoiCell{});
    std::vector<u32> edges;
    for (u32 edge = 0u; edge < delaunay.trianglesLen; ++edge) {
        u32 point = delaunay.triangles[nextHalfedge(edge)];
        if (point >= points.size() || out->cells[point].seen) continue;

        edges.clear();
        i32 incoming = static_cast<i32>(edge);
        do {
            edges.push_back(static_cast<u32>(incoming));
            u32 outgoing = nextHalfedge(static_cast<u32>(incoming));
            incoming = delaunay.halfedges[outgoing];
        } while (incoming != -1 && incoming != static_cast<i32>(edge) && edges.size() < 20u);

        PackVoronoiCell& cell = out->cells[point];
        cell.seen = true;
        for (u32 e : edges) {
            u32 neighbor = delaunay.triangles[e];
            if (neighbor < points.size()) cell.neighbors.push_back(neighbor);
        }
        cell.border = edges.size() > cell.neighbors.size();
    }

    delaunatorDestroy(&delaunay);
    return true;
}

double neighborDistance(const char* sampling, double spacing) {
    const double sqrt3 = sqrt(3.0);
    const double hexSide = sqrt(2.0 / sqrt3);
    if (!sampling || strcmp(sampling, "square") == 0) return spacing;
    if (strcmp(sampling, "hexPointy") == 0) return spacing * hexSide;
    if (strcmp(sampling, "hexFlat") == 0) return spacing * hexSide;
    if (strcmp(sampling, "diamond") == 0) return spacing;
    if (strcmp(sampling, "triangle") == 0) return spacing * sqrt(4.0 / sqrt3) / sqrt3;
    return -1.0;
}

double roundDecimal(double value, int digits) {
    double scale = digits == 1 ? 10.0 : 100.0;
    return floor(value * scale + 0.5) / scale;
}

}  // namespace

bool azgaarPackBuild(AzgaarWorld* world, const AzgaarPackBuildInput& input, char* error, u32 errorSize) {
    if (error && errorSize) error[0] = '\0';
    world->packCells.clear();
    world->packCellCount = 0u;
    world->packCellGrid = AzgaarCellGrid{};
    world->packDataValid = false;

    if (!input.cells || !input.points || !input.boundary || !input.lakeFeatures) {
        return packError(error, errorSize, "pack build input is incomplete");
    }
    if (input.cells->size() != input.points->size() || input.points->empty()) {
        return packError(error, errorSize, "grid cell and point counts differ");
    }
    if (!(input.spacing > 0.0f)) {
        return packError(error, errorSize, "grid spacing must be positive");
    }

    PackVoronoi gridVoronoi;
    if (!buildVoronoi(*input.points, *input.boundary, &gridVoronoi, error, errorSize)) return false;

    double spacing = neighborDistance(input.sampling, input.spacing);
    if (spacing < 0.0) return packError(error, errorSize, "unknown FMG sampling mode '%s'", input.sampling);
    double splitDistance = spacing * (1.0 + (0.9 - input.jitter));
    double splitDistance2 = splitDistance * splitDistance;

    std::vector<PackSourcePoint> sources;
    sources.reserve(input.points->size());
    u32 retained = 0u;
    u32 midpoints = 0u;
    auto addPoint = [&](u32 gridCell, double x, double y, u32 height) {
        sources.push_back({{x, y}, gridCell, height});
    };

    for (u32 i = 0u; i < static_cast<u32>(input.points->size()); ++i) {
        const AzgaarCell& cell = (*input.cells)[i];
        const AzgaarPackPoint& point = (*input.points)[i];
        i32 type = cell.coastType;
        u32 height = static_cast<u32>(cell.height);
        bool lake = cell.feature < input.lakeFeatures->size() && (*input.lakeFeatures)[cell.feature] != 0u;

        if (cell.height < AZGAAR_SEA_LEVEL_HEIGHT && type != -1 && type != -2) continue;
        if (type == -2 && (i % 4u == 0u || lake)) continue;
        if (type == -2 && cell.feature >= input.lakeFeatures->size()) {
            return packError(error, errorSize, "grid cell %u references missing feature %u", i, cell.feature);
        }

        addPoint(i, point.x, point.y, height);
        retained++;
        if (type != 1 && type != -1) continue;
        if (gridVoronoi.cells[i].border) continue;

        for (u32 neighbor : gridVoronoi.cells[i].neighbors) {
            if (i > neighbor) continue;
            if ((*input.cells)[neighbor].coastType != type) continue;
            double dx = point.x - (*input.points)[neighbor].x;
            double dy = point.y - (*input.points)[neighbor].y;
            if (dx * dx + dy * dy < splitDistance2) continue;
            double mx = roundDecimal((point.x + (*input.points)[neighbor].x) * 0.5, 1);
            double my = roundDecimal((point.y + (*input.points)[neighbor].y) * 0.5, 1);
            addPoint(i, mx, my, height);
            midpoints++;
        }
    }

    u32 seen = 0u;
    u32 border = 0u;
    for (const PackVoronoiCell& cell : gridVoronoi.cells) {
        if (cell.seen) seen++;
        if (cell.border) border++;
    }
    utils::info("Azgaar pack grid: points=%u seen=%u border=%u retained=%u midpoints=%u",
                static_cast<u32>(input.points->size()),
                seen,
                border,
                retained,
                midpoints);

    if (sources.size() < 3u) return packError(error, errorSize, "pack filtering left fewer than three points");
    std::vector<AzgaarPackPoint> packPoints;
    packPoints.reserve(sources.size());
    for (const PackSourcePoint& source : sources) packPoints.push_back(source.point);

    PackVoronoi packVoronoi;
    if (!buildVoronoi(packPoints, *input.boundary, &packVoronoi, error, errorSize)) return false;

    world->packCells.resize(sources.size());
    for (u32 i = 0u; i < static_cast<u32>(sources.size()); ++i) {
        AzgaarPackCell& cell = world->packCells[i];
        cell = AzgaarPackCell{};
        cell.id = i;
        cell.x = static_cast<float>(sources[i].point.x);
        cell.y = static_cast<float>(sources[i].point.y);
        cell.gridCell = sources[i].gridCell;
        cell.height = sources[i].height;
    }
    world->packCellCount = static_cast<u32>(world->packCells.size());
    return true;
}

}  // namespace game

#include "azgaar/AzgaarIce.h"
#include "azgaar/AzgaarWorld.h"
#include "Utils.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace game {
namespace {

constexpr float kGeometryEpsilon = 1.0e-5f;

struct IcePoint {
    float x;
    float y;
};

float cross(const IcePoint& a, const IcePoint& b, const IcePoint& c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool samePoint(const IcePoint& a, const IcePoint& b) {
    return std::fabs(a.x - b.x) <= kGeometryEpsilon &&
           std::fabs(a.y - b.y) <= kGeometryEpsilon;
}

int orientation(const IcePoint& a, const IcePoint& b, const IcePoint& c) {
    const float value = cross(a, b, c);
    if (value > kGeometryEpsilon) return 1;
    if (value < -kGeometryEpsilon) return -1;
    return 0;
}

bool onSegment(const IcePoint& a, const IcePoint& b, const IcePoint& p) {
    return p.x >= std::min(a.x, b.x) - kGeometryEpsilon &&
           p.x <= std::max(a.x, b.x) + kGeometryEpsilon &&
           p.y >= std::min(a.y, b.y) - kGeometryEpsilon &&
           p.y <= std::max(a.y, b.y) + kGeometryEpsilon;
}

bool segmentsIntersect(const IcePoint& a, const IcePoint& b,
                       const IcePoint& c, const IcePoint& d) {
    const int abC = orientation(a, b, c);
    const int abD = orientation(a, b, d);
    const int cdA = orientation(c, d, a);
    const int cdB = orientation(c, d, b);
    if (((abC > 0 && abD < 0) || (abC < 0 && abD > 0)) &&
        ((cdA > 0 && cdB < 0) || (cdA < 0 && cdB > 0))) {
        return true;
    }
    return (abC == 0 && onSegment(a, b, c)) ||
           (abD == 0 && onSegment(a, b, d)) ||
           (cdA == 0 && onSegment(c, d, a)) ||
           (cdB == 0 && onSegment(c, d, b));
}

bool polygonIsSimple(const std::vector<IcePoint>& points) {
    const size_t count = points.size();
    for (size_t i = 0; i < count; ++i) {
        const size_t nextI = (i + 1u) % count;
        for (size_t j = i + 1u; j < count; ++j) {
            const size_t nextJ = (j + 1u) % count;
            if (j == nextI || nextJ == i) continue;
            if (segmentsIntersect(points[i], points[nextI], points[j], points[nextJ])) {
                return false;
            }
        }
    }
    return true;
}

bool pointInTriangle(const IcePoint& a, const IcePoint& b, const IcePoint& c,
                     const IcePoint& p, int winding) {
    return cross(a, b, p) * winding >= -kGeometryEpsilon &&
           cross(b, c, p) * winding >= -kGeometryEpsilon &&
           cross(c, a, p) * winding >= -kGeometryEpsilon;
}

void rasterizeGlacierPolygon(const std::vector<IcePoint>& points,
                             float mapWidthPx,
                             float mapHeightPx,
                             u32 width,
                             u32 height,
                             std::vector<u8>* rgba) {
    std::vector<float> intersections;
    intersections.reserve(points.size());
    for (u32 gy = 0u; gy < height; ++gy) {
        const float yPx = (static_cast<float>(gy) + 0.5f) * mapHeightPx /
                          static_cast<float>(height);
        intersections.clear();
        for (size_t i = 0u; i < points.size(); ++i) {
            const IcePoint& a = points[i];
            const IcePoint& b = points[(i + 1u) % points.size()];
            if ((a.y > yPx) == (b.y > yPx)) continue;
            const float t = (yPx - a.y) / (b.y - a.y);
            intersections.push_back(a.x + (b.x - a.x) * t);
        }
        std::sort(intersections.begin(), intersections.end());
        for (size_t i = 0u; i + 1u < intersections.size(); i += 2u) {
            const float x0 = intersections[i];
            const float x1 = intersections[i + 1u];
            i32 begin = static_cast<i32>(std::ceil(
                x0 * static_cast<float>(width) / mapWidthPx - 0.5f));
            i32 end = static_cast<i32>(std::floor(
                x1 * static_cast<float>(width) / mapWidthPx - 0.5f));
            begin = std::max(0, begin);
            end = std::min(static_cast<i32>(width) - 1, end);
            for (i32 gx = begin; gx <= end; ++gx) {
                const size_t pixel =
                    (static_cast<size_t>(gy) * width + static_cast<u32>(gx)) * 4u;
                (*rgba)[pixel + 1u] = 255u;
            }
        }
    }
}

}  // namespace

bool azgaarIceTriangulatePolygon(const std::vector<float>& pointsPx,
                                 std::vector<float>* outPointsPx,
                                 std::vector<u32>* outIndices) {
    if (!outPointsPx || !outIndices) return false;
    outPointsPx->clear();
    outIndices->clear();
    if (pointsPx.size() < 6u || (pointsPx.size() & 1u) != 0u) return false;

    std::vector<IcePoint> points;
    points.reserve(pointsPx.size() / 2u);
    for (size_t i = 0; i < pointsPx.size(); i += 2u) {
        const float x = pointsPx[i];
        const float y = pointsPx[i + 1u];
        if (!std::isfinite(x) || !std::isfinite(y)) return false;
        const IcePoint point = {x, y};
        if (!points.empty() && samePoint(points.back(), point)) continue;
        points.push_back(point);
    }
    if (points.size() > 1u && samePoint(points.front(), points.back())) points.pop_back();
    if (points.size() < 3u) return false;

    float twiceArea = 0.0f;
    for (size_t i = 0; i < points.size(); ++i) {
        const IcePoint& a = points[i];
        const IcePoint& b = points[(i + 1u) % points.size()];
        twiceArea += a.x * b.y - b.x * a.y;
    }
    if (std::fabs(twiceArea) <= kGeometryEpsilon || !polygonIsSimple(points)) return false;
    const int winding = twiceArea > 0.0f ? 1 : -1;

    std::vector<u32> active(points.size());
    std::iota(active.begin(), active.end(), 0u);
    std::vector<u32> triangles;
    triangles.reserve((points.size() - 2u) * 3u);
    const auto emitTriangle = [&triangles](u32 a, u32 b, u32 c) {
        triangles.push_back(a);
        triangles.push_back(b);
        triangles.push_back(c);
    };

    while (active.size() > 3u) {
        bool clipped = false;
        for (size_t position = 0; position < active.size(); ++position) {
            const u32 previous = active[(position + active.size() - 1u) % active.size()];
            const u32 current = active[position];
            const u32 next = active[(position + 1u) % active.size()];
            if (cross(points[previous], points[current], points[next]) * winding <= kGeometryEpsilon) {
                continue;
            }

            bool containsPoint = false;
            for (u32 candidate : active) {
                if (candidate == previous || candidate == current || candidate == next) continue;
                if (pointInTriangle(points[previous], points[current], points[next],
                                    points[candidate], winding)) {
                    containsPoint = true;
                    break;
                }
            }
            if (containsPoint) continue;

            emitTriangle(previous, current, next);
            active.erase(active.begin() + static_cast<std::ptrdiff_t>(position));
            clipped = true;
            break;
        }
        if (!clipped) {
            outPointsPx->clear();
            outIndices->clear();
            return false;
        }
    }

    if (cross(points[active[0]], points[active[1]], points[active[2]]) * winding <=
        kGeometryEpsilon) {
        return false;
    }
    emitTriangle(active[0], active[1], active[2]);
    if (triangles.size() != (points.size() - 2u) * 3u) {
        outIndices->clear();
        return false;
    }

    outPointsPx->reserve(points.size() * 2u);
    for (const IcePoint& point : points) {
        outPointsPx->push_back(point.x);
        outPointsPx->push_back(point.y);
    }
    *outIndices = std::move(triangles);
    return true;
}

AzgaarIceMaskStats azgaarIceRasterizeGlacierMask(const AzgaarWorld* world,
                                                  std::vector<u8>* rgba,
                                                  u32 width,
                                                  u32 height) {
    AzgaarIceMaskStats stats;
    if (!world || !rgba || width == 0u || height == 0u ||
        world->widthPx <= 0.0f || world->heightPx <= 0.0f ||
        rgba->size() < static_cast<size_t>(width) * height * 4u) {
        return stats;
    }

    const double buildStartNanos = utils::nanos();
    for (size_t i = 0u; i < static_cast<size_t>(width) * height; ++i) {
        (*rgba)[i * 4u + 1u] = 0u;
    }
    for (const AzgaarIce& ice : world->ice) {
        if (ice.kind != AZGAAR_ICE_GLACIER) continue;
        std::vector<float> pointsPx;
        std::vector<u32> triangles;
        if (!azgaarIceTriangulatePolygon(ice.pointsPx, &pointsPx, &triangles)) {
            utils::warn("Azgaar glacier %u has invalid polygon geometry; deferred", ice.id);
            stats.deferred++;
            continue;
        }
        std::vector<IcePoint> points;
        points.reserve(pointsPx.size() / 2u);
        for (size_t i = 0u; i < pointsPx.size(); i += 2u) {
            points.push_back({pointsPx[i], pointsPx[i + 1u]});
        }
        rasterizeGlacierPolygon(points, world->widthPx, world->heightPx,
                                width, height, rgba);
        stats.implemented++;
    }
    if (stats.implemented || stats.deferred) {
        utils::info("Azgaar glacier mask: %u implemented, %u deferred in %.1f ms",
                    stats.implemented, stats.deferred,
                    (utils::nanos() - buildStartNanos) * 1.0e-6);
    }
    return stats;
}

}  // namespace game

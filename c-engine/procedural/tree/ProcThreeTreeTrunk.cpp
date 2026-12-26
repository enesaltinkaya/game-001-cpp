#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        inline double jsMin(double a, double b) { return math::jsMin(a, b); }
        inline double jsMax(double a, double b) { return math::jsMax(a, b); }
        inline double smoothstep(double x, double lo, double hi) {
            if (x <= lo) return 0.0;
            if (x >= hi) return 1.0;
            const double t = (x - lo) / (hi - lo);
            return t * t * (3.0 - 2.0 * t);
        }
        [[maybe_unused]] inline double smooth(double x) {
            x = math::jsClamp01(x);
            return x * x * (3.0 - 2.0 * x);
        }
        inline double hypot3(double a, double b, double c) { return std::hypot(a, b, c); }
    }  // namespace

    // ── trunk-base.js ────────────────────────────────────────────────────────

    namespace {
        /* trunk-base.js facets(): normals from the actual flutes and fins. */
        void facets(Trunk& trunk, uint32_t rows, double foot, bool soft) {
            const uint32_t sides = trunk.sides;
            const uint32_t stride = sides + 1u;
            const double span = soft ? jsMax(1.0, math::jsRound(static_cast<double>(sides) / 26.0)) : 1.0;
            const int spanI = static_cast<int>(span);
            auto read = [&](math::Vec3& v, int row, int col) {
                const int c = ((col + static_cast<int>(sides)) % static_cast<int>(sides));
                const size_t i = 3u * (static_cast<size_t>(row) * stride + static_cast<uint32_t>(c));
                v.fromArray(trunk.wood->pos.data(), i);
            };
            math::Vec3 a, b, n, old;
            for (int row = 0; row <= static_cast<int>(rows); row++) {
                const double mix =
                    (soft ? 0.7 : 1.0) * (1.0 - smoothstep(static_cast<double>(row) / foot, 0.55, 1.0));
                if (mix == 0.0) break;
                for (int s = 0; s <= static_cast<int>(sides); s++) {
                    read(a, row, s + spanI);
                    read(n, row, s - spanI);
                    a.sub(n);
                    read(b, row + 1, s);
                    read(n, jsMax(0.0, static_cast<double>(row - 1)) == 0.0 ? 0 : row - 1, s);
                    b.sub(n);
                    n.crossVectors(b, a);
                    if (n.lengthSq() < 1e-18) continue;
                    const size_t i = 3u * (static_cast<size_t>(row) * stride + static_cast<uint32_t>(s));
                    old.fromArray(trunk.wood->nor.data(), i);
                    n.normalize();
                    if (n.dot(old) < 0.0) n.negate();
                    old.lerp(n, mix).normalize().toArray(trunk.wood->nor.data(), i);
                }
            }
        }
    }  // namespace

    void skirtTrunk(Trunk& trunk,
                    double radius,
                    double tile,
                    double height,
                    std::vector<float>& joints,
                    bool soft) {
        const uint32_t sides = trunk.sides;
        const uint32_t stride = sides + 1u;
        const double foot = std::ceil((0.31 / trunk.reach) *
                                      static_cast<double>(trunk.path.size() - 1u));
        const double rows = jsMin(static_cast<double>(trunk.path.size() - 2u), foot);
        if (rows < 4.0 || sides < 8u) return;
        auto at = [&](uint32_t row, uint32_t col) -> size_t {
            return 3u * (static_cast<size_t>(row) * stride + col);
        };
        auto outline = [&](uint32_t row) -> double {
            double sum = 0.0;
            size_t i = at(row, 0u);
            for (uint32_t s = 0; s < sides; s++, i += 3u) {
                sum += hypot3(static_cast<double>(trunk.wood->pos[i + 3u]) - trunk.wood->pos[i],
                              static_cast<double>(trunk.wood->pos[i + 4u]) - trunk.wood->pos[i + 1u],
                              static_cast<double>(trunk.wood->pos[i + 5u]) - trunk.wood->pos[i + 2u]);
            }
            return sum / (2.0 * math::kPi * radius);
        };
        facets(trunk, static_cast<uint32_t>(rows), foot, soft && trunk.plank == 0.0);
        if (trunk.plank == 0.0 || outline(1u) < 2.3) return;
        uint32_t top = 1u, end = 0u;
        while (top < static_cast<uint32_t>(rows) && outline(top) > 1.55) top++;
        while (end < top && outline(end) > 2.35) end++;
        end = (top == static_cast<uint32_t>(rows) && rows < foot)
                  ? top
                  : static_cast<uint32_t>(jsMin(static_cast<double>(end),
                                                static_cast<double>(top) - 2.0));
        if (end < 1u) return;

        std::vector<double> widths(sides, 0.0);
        for (uint32_t row = 0; row <= end; row++) {
            size_t i = at(row, 0u);
            for (uint32_t s = 0; s < sides; s++, i += 3u) {
                widths[s] += hypot3(static_cast<double>(trunk.wood->pos[i + 3u]) - trunk.wood->pos[i],
                                    static_cast<double>(trunk.wood->pos[i + 4u]) - trunk.wood->pos[i + 1u],
                                    static_cast<double>(trunk.wood->pos[i + 5u]) - trunk.wood->pos[i + 2u]) /
                             static_cast<double>(end + 1u);
            }
        }
        double total = 0.0;
        for (double w : widths) total += w;
        const double loops = jsMax(1.0, math::jsRound(total / tile));
        std::vector<float> chart(2u * stride * (top + 1u), 0.0f);
        double u = static_cast<double>(trunk.wood->uv[0]);
        for (uint32_t s = 0; s <= sides; s++) {
            double v = static_cast<double>(trunk.wood->uv[2u * (top * stride + s) + 1u]);
            for (int row = static_cast<int>(top); row >= 0; row--) {
                const size_t i = at(static_cast<uint32_t>(row), s);
                if (static_cast<uint32_t>(row) < top) {
                    const size_t j = at(static_cast<uint32_t>(row) + 1u, s);
                    v -= hypot3(static_cast<double>(trunk.wood->pos[j]) - trunk.wood->pos[i],
                                static_cast<double>(trunk.wood->pos[j + 1u]) - trunk.wood->pos[i + 1u],
                                static_cast<double>(trunk.wood->pos[j + 2u]) - trunk.wood->pos[i + 2u]) /
                         height;
                }
                const uint32_t id = static_cast<uint32_t>(row) * stride + s;
                chart[2u * id] = static_cast<float>(u);
                chart[2u * id + 1u] = static_cast<float>(v);
                const double mix = 1.0 - smoothstep(static_cast<double>(row),
                                                    static_cast<double>(end),
                                                    static_cast<double>(top));
                joints.push_back(static_cast<float>(id));
                joints.push_back(static_cast<float>(u));
                joints.push_back(static_cast<float>(v));
                joints.push_back(static_cast<float>(mix));
            }
            if (s < sides) u += (widths[s] / total) * loops;
        }
        trunk.skirt.chart = std::move(chart);
        trunk.skirt.loops = loops;
        trunk.skirt.rows = static_cast<uint32_t>(
            jsMin(static_cast<double>(top),
                  static_cast<double>(end) + static_cast<double>((top - end) >> 1)));
        trunk.skirt.valid = true;
    }

    void finAt(double a, double t, double phase, double& wave, double& reach) {
        const double turn = static_cast<double>(kFins) * a + 0.55 * std::sin(10.0 * t);
        const double index =
            std::fmod(math::jsRound(turn / (2.0 * math::kPi)), static_cast<double>(kFins));
        const double wrapped =
            std::fmod(index + static_cast<double>(kFins), static_cast<double>(kFins));
        wave = 0.5 + 0.5 * std::cos(turn);
        reach = 1.0 + 0.27 * std::sin(2.4 * wrapped + 3.0 * phase);
    }

    double finColumn(double a, double t) {
        return a - (0.62 / static_cast<double>(kFins)) * smoothstep(0.29 - t, 0.0, 0.17) *
                       std::sin(static_cast<double>(kFins) * a + 0.55 * std::sin(10.0 * t));
    }

    double finAngle(double angle, double t) {
        double a = angle;
        for (int i = 0; i < 9; i++) a = angle + a - finColumn(a, t);
        return a;
    }

    void spikeTrunk(const Recipe& p,
                    Trunk& trunk,
                    std::vector<LodGrid>& grids,
                    std::vector<float>& links,
                    uint32_t seed) {
        /* prickles[] is empty for every shipped species. */
        (void)p;
        (void)trunk;
        (void)grids;
        (void)links;
        (void)seed;
    }

    // ── junction.js ──────────────────────────────────────────────────────────

    void surface(const Trunk& trunk, double row, double col, bool uvOnly, SurfaceSample& out) {
        const double sides = static_cast<double>(trunk.sides);
        const double turn = std::floor(col / sides);
        col -= sides * turn;
        const double a = std::floor(row) * (sides + 1.0) + std::floor(col);
        const double u = std::fmod(col, 1.0);
        const double v = std::fmod(row, 1.0);
        const double b = a + (u > v ? 1.0 : sides + 1.0);
        const double c = a + sides + 2.0;
        const double w0 = 1.0 - jsMax(u, v);
        const double w1 = std::fabs(u - v);
        const double w2 = jsMin(u, v);
        auto read = [&](const float* arr, int j, int n) -> double {
            const size_t ia = static_cast<size_t>(a) * static_cast<size_t>(n) + static_cast<size_t>(j);
            const size_t ib = static_cast<size_t>(b) * static_cast<size_t>(n) + static_cast<size_t>(j);
            const size_t ic = static_cast<size_t>(c) * static_cast<size_t>(n) + static_cast<size_t>(j);
            return static_cast<double>(arr[ia]) * w0 + static_cast<double>(arr[ib]) * w1 +
                   static_cast<double>(arr[ic]) * w2;
        };
        if (uvOnly && trunk.skirt.valid && row < static_cast<double>(trunk.skirt.rows)) {
            out.u = read(trunk.skirt.chart.data(), 0, 2) + turn * trunk.skirt.loops;
            out.v = read(trunk.skirt.chart.data(), 1, 2);
            return;
        }
        if (uvOnly) {
            out.u = read(trunk.wood->uv.data(), 0, 2) + turn * trunk.loops;
            out.v = read(trunk.wood->uv.data(), 1, 2);
            return;
        }
        out.pos = math::Vec3(read(trunk.wood->pos.data(), 0, 3),
                             read(trunk.wood->pos.data(), 1, 3),
                             read(trunk.wood->pos.data(), 2, 3));
        out.normal = math::Vec3(read(trunk.wood->nor.data(), 0, 3),
                                read(trunk.wood->nor.data(), 1, 3),
                                read(trunk.wood->nor.data(), 2, 3))
                         .normalize();
        out.tint = math::Vec3(read(trunk.wood->tint.data(), 0, 3),
                              read(trunk.wood->tint.data(), 1, 3),
                              read(trunk.wood->tint.data(), 2, 3));
    }

    bool junction(const Trunk& parent,
                  double t,
                  const std::vector<math::Vec3>& points,
                  double radius,
                  Junction& out) {
        if (!(t > 0.05 && t < 0.97)) return false;
        const std::vector<math::Vec3>& path = parent.path;
        const uint32_t sides = parent.sides;
        const double row = (t / parent.reach) * static_cast<double>(path.size() - 1u);
        if (row > static_cast<double>(path.size() - 1u)) return false;
        const int i = static_cast<int>(jsMax(
            1.0, jsMin(static_cast<double>(path.size() - 2u), math::jsRound(row))));
        math::Vec3 tangent = path[static_cast<size_t>(i) + 1u].clone().sub(path[static_cast<size_t>(i) - 1u]);
        if (tangent.lengthSq() < 1e-12) return false;
        tangent.normalize();
        auto radial = [&](double s) -> math::Vec3 {
            const size_t idx = 3u * (static_cast<size_t>(i) * (sides + 1u) +
                                     static_cast<uint32_t>(math::jsRound(s)));
            return math::Vec3().fromArray(parent.wood->pos.data(), idx)
                .sub(path[static_cast<size_t>(i)]);
        };
        const math::Vec3 x = radial(0.0);
        const double r = (x.length() + radial(static_cast<double>(sides) / 2.0).length() +
                          radial(static_cast<double>(sides) / 4.0).length() +
                          radial(3.0 * static_cast<double>(sides) / 4.0).length()) /
                         4.0;
        if (radius > 0.95 * r || radius < 0.06 * r) return false;
        if (x.lengthSq() < 1e-12 || !std::isfinite(r)) return false;
        math::Vec3 xNorm = x;
        xNorm.normalize();
        math::Vec3 y = tangent.clone().cross(xNorm);
        if (y.lengthSq() < 1e-12) return false;
        y.normalize();
        const int limit = static_cast<int>((static_cast<double>(points.size() - 1u)) * 0.6);
        for (int k = 1; k <= limit; k++) {
            math::Vec3 d = points[static_cast<size_t>(k)].clone().sub(points[0]);
            math::Vec3 o = d.clone().addScaledVector(tangent, -d.dot(tangent));
            if (o.length() < r + 1.3 * radius) continue;
            o.normalize();
            d.normalize();
            const double sine = d.dot(o);
            if (sine < 0.27) return false;
            const double rise = d.dot(tangent) / sine;
            const double pitch =
                path[static_cast<size_t>(i) + 1u].distanceTo(path[static_cast<size_t>(i) - 1u]) / 2.0;
            const double centre = row + (r * rise) / pitch;
            if (centre + (1.7 * radius) / (pitch * sine) >=
                static_cast<double>(path.size() - 1u))
                return false;
            const double angle = std::atan2(o.dot(y), o.dot(xNorm));
            const math::Vec3 across = tangent.clone().cross(o);
            out.parent = const_cast<Trunk*>(&parent);
            out.points = &points;
            out.k = k;
            out.d = d;
            out.extra = 5;
            out.row = row;
            out.angle = angle;
            out.rise = rise;
            out.r = r;
            out.centre = centre;
            out.pitch = pitch;
            out.tangent = tangent;
            out.out = o;
            out.across = across;
            out.sides = static_cast<int>(sides);
            out.pathLength = static_cast<double>(path.size() - 1u);
            const math::Vec3 focusPos = points[0].clone().addScaledVector(d, r / sine);
            out.focus[0] = focusPos.x;
            out.focus[1] = focusPos.y;
            out.focus[2] = focusPos.z;
            out.focus[3] = radius * 2.25;
            out.focus[4] = o.x;
            out.focus[5] = o.y;
            out.focus[6] = o.z;
            return true;
        }
        return false;
    }

    void Junction::footprint(const math::Vec3& offset, double& rowOut, double& colOut) const {
        const double vertical = offset.dot(tangent) - rise * offset.dot(out);
        const double bend =
            std::asin(jsMax(-0.96, jsMin(0.96, (1.47 * offset.dot(across)) / r)));
        const double rawRow =
            centre + (vertical * (vertical < 0.0 ? 1.68 : 1.38) -
                      rise * r * (1.0 - std::cos(bend))) /
                         pitch;
        rowOut = jsMax(0.0, jsMin(pathLength - 1.001, rawRow));
        colOut = ((angle + bend) * static_cast<double>(sides)) / (2.0 * math::kPi);
    }

    void Junction::project(const math::Vec3& point,
                           const math::Vec3& surfacePoint,
                           double& u,
                           double& v) const {
        const math::Vec3 offset = point.clone().sub((*points)[0]);
        const double bend = std::atan2(offset.dot(across), offset.dot(out));
        const double distance = point.distanceTo(surfacePoint);
        const double vertical = offset.dot(tangent) - rise * r;
        const double side = offset.dot(across);
        const double roll =
            (distance * 0.31) / jsMax(0.001, std::hypot(side, vertical));
        const double rawV =
            row + (offset.dot(tangent) - roll * vertical) / pitch;
        const double vv = jsMax(0.0, jsMin(pathLength - 1.001, rawV));
        const double uu =
            ((angle + bend - (roll * side) / r) * static_cast<double>(sides)) /
            (2.0 * math::kPi);
        SurfaceSample s;
        surface(*parent, vv, uu, true, s);
        u = s.u;
        v = s.v;
    }

    void fitJunction(const Junction& join,
                     uint32_t start,
                     uint32_t sides,
                     const std::vector<math::Vec3>& points,
                     double tileHeight,
                     std::vector<float>& joints) {
        Trunk& parent = *join.parent;
        Batch& wood = *parent.wood;
        const uint32_t rows = static_cast<uint32_t>(join.k + join.extra);
        math::Vec3 point, n;
        for (uint32_t s = 0; s <= sides; s++) {
            const uint32_t end = start + rows * (sides + 1u) + s;
            const math::Vec3 tip = math::Vec3().fromArray(wood.pos.data(), 3u * end);
            const math::Vec3 offset = tip.clone().sub(points[static_cast<size_t>(join.k)]);
            double frow = 0.0, fcol = 0.0;
            join.footprint(offset, frow, fcol);
            SurfaceSample base;
            surface(parent, frow, fcol, false, base);
            const math::Vec3 normal = math::Vec3().fromArray(wood.nor.data(), 3u * end);
            const math::Vec3 tint = math::Vec3().fromArray(wood.tint.data(), 3u * end);
            const double r = offset.length();
            const math::Vec3 root = base.pos.clone().addScaledVector(base.normal, -0.09 * r);
            math::Vec3 a = base.pos.clone().lerp(tip, 0.57);
            a.addScaledVector(base.normal,
                              -a.clone().sub(base.pos).dot(base.normal) + 0.09 * r);
            const double len = tip.distanceTo(root);
            const math::Vec3 b =
                tip.clone().addScaledVector(join.d, -jsMin(0.38 * len, 1.22 * r));
            for (uint32_t j = 0; j <= rows; j++) {
                const uint32_t id = start + j * (sides + 1u) + s;
                const double t = static_cast<double>(j) / static_cast<double>(rows);
                const double f = 1.0 - t;
                const double w = smoothstep(t, 0.12, 0.93);
                point.copy(root)
                    .multiplyScalar(f * f * f)
                    .addScaledVector(a, 3.0 * t * f * f)
                    .addScaledVector(b, 3.0 * t * t * f)
                    .addScaledVector(tip, t * t * t)
                    .toArray(wood.pos.data(), static_cast<size_t>(id) * 3u);
                n.copy(base.normal)
                    .lerp(normal, w)
                    .normalize()
                    .toArray(wood.nor.data(), static_cast<size_t>(id) * 3u);
                n.copy(base.tint)
                    .lerp(tint, w)
                    .toArray(wood.tint.data(), static_cast<size_t>(id) * 3u);
                wood.uv[static_cast<size_t>(id) * 2u] = wood.uv[static_cast<size_t>(end) * 2u];
                wood.uv[static_cast<size_t>(id) * 2u + 1u] =
                    wood.uv[static_cast<size_t>(end) * 2u + 1u] -
                    (f * len) / tileHeight;
                double uu = 0.0, vv = 0.0;
                join.project(point, base.pos, uu, vv);
                joints.push_back(static_cast<float>(id));
                joints.push_back(static_cast<float>(uu));
                joints.push_back(static_cast<float>(vv));
                joints.push_back(static_cast<float>(1.0 - smoothstep(t, 0.06, 0.55)));
            }
        }
    }

}  // namespace engine::proctree::detail

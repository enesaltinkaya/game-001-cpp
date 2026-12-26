/*
 * rocks/minerals/{surface,crystal,geometry}.js — crystal habits, layouts and
 * the mineral mesh builder, ported from ProcThreeTree v2.27.0.
 */

#include "procedural/tree/ProcThreeTreeInternal.h"

#include "procedural/tree/ProcThreeTreeRandom.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        using math::Quat;
        using math::Vec3;
        constexpr double kPi = math::kPi;
        constexpr double kDeg = kPi / 180.0;
        constexpr double kInset = 0.044;
        constexpr double kGolden = 2.399963;

        inline bool strIs(const char* s, const char* name) {
            return s && std::strcmp(s, name) == 0;
        }
        inline bool oneOf(const char* s, const char* a, const char* b = nullptr,
                          const char* c = nullptr, const char* d = nullptr,
                          const char* e = nullptr) {
            return strIs(s, a) || (b && strIs(s, b)) || (c && strIs(s, c)) ||
                   (d && strIs(s, d)) || (e && strIs(s, e));
        }

        enum class Tag : uint8_t { Side, Tip, Cube, Base, Top, Break };

        struct Plane {
            double x, y, z, d;
            Tag tag;
        };
        struct Face {
            double nx, ny, nz;
            double ux, uy, uz;
            double vx, vy, vz;
            std::vector<std::array<double, 3>> points;
            Tag tag;
        };

        // ── crystal.js ───────────────────────────────────────────────────────

        std::vector<Plane> ring(int count, double up, double distance, Tag tag,
                                double turn = 0.0) {
            std::vector<Plane> out;
            out.reserve(static_cast<size_t>(count));
            const double s = std::sin(up * kDeg);
            const double c = std::cos(up * kDeg);
            for (int i = 0; i < count; i++) {
                const double a = (turn + (360.0 / count) * i) * kDeg;
                out.push_back({std::cos(a) * s, c, std::sin(a) * s, distance, tag});
            }
            return out;
        }
        Plane capPlane(double y, Tag tag = Tag::Top) { return {0.0, 1.0, 0.0, y, tag}; }
        Plane footPlane(double y, Tag tag = Tag::Top) { return {0.0, -1.0, 0.0, y, tag}; }
        void flipPlanes(std::vector<Plane>& faces) {
            for (Plane& f : faces) {
                f.x = -f.x;
                f.y = -f.y;
                f.z = -f.z;
            }
        }
        Plane unitPlane(double x, double y, double z, double d, Tag tag = Tag::Side) {
            const double k = 1.0 / math::hypot3(x, y, z);
            return {x * k, y * k, z * k, d, tag};
        }
        std::string planeKey(const double v[3]) {
            char key[96];
            std::snprintf(key, sizeof(key), "%g,%g,%g", v[0], v[1], v[2]);
            return key;
        }
        /* signs(): all axis permutations and sign flips of each direction, in
           the insertion order of the JS Map (first occurrence wins). */
        std::vector<Plane> signs(const std::vector<std::array<double, 3>>& list,
                                 double distance,
                                 Tag tag) {
            std::vector<std::string> order;
            std::map<std::string, Plane> seen;
            for (const auto& p : list) {
                const double axes[3][3] = {
                    {p[0], p[1], p[2]},
                    {p[1], p[2], p[0]},
                    {p[2], p[0], p[1]},
                };
                for (const auto& t : axes) {
                    for (int k = 0; k < 8; k++) {
                        double v[3] = {(k & 1) ? -t[0] : t[0], (k & 2) ? -t[1] : t[1],
                                       (k & 4) ? -t[2] : t[2]};
                        for (double& c : v)
                            if (c == 0.0) c = 0.0;  // JS n + 0 turns -0 into 0
                        const std::string key = planeKey(v);
                        if (!seen.count(key)) order.push_back(key);
                        seen[key] = unitPlane(v[0], v[1], v[2], distance, tag);
                    }
                }
            }
            std::vector<Plane> out;
            out.reserve(order.size());
            for (const std::string& k : order) out.push_back(seen[k]);
            return out;
        }
        std::vector<Plane> pointFaces(JsRandom& rng,
                                      int count,
                                      double up,
                                      double y,
                                      double turn = 0.0,
                                      double wobble = 0.07) {
            std::vector<Plane> f = ring(count, up, y * std::cos(up * kDeg), Tag::Tip, turn);
            for (Plane& p : f) p.d *= 1.0 - wobble * rng();
            return f;
        }
        void uneven(JsRandom& rng, std::vector<Plane>& faces, double amount) {
            for (Plane& f : faces) f.d *= 1.0 - amount * rng();
        }
        void append(std::vector<Plane>& out, const std::vector<Plane>& add) {
            out.insert(out.end(), add.begin(), add.end());
        }

        /* crystal.js forms: face normals and distances for each habit. */
        bool crystalForm(const char* form, JsRandom& rng, double l,
                         std::vector<Plane>& out) {
            out.clear();
            if (strIs(form, "quartz")) {
                std::vector<Plane> side = ring(6, 90.0, 1.0, Tag::Side);
                uneven(rng, side, 0.22);
                append(out, side);
                std::vector<Plane> tip = ring(6, 51.8, l * std::cos(51.8 * kDeg), Tag::Tip);
                for (size_t i = 0; i < tip.size(); i++)
                    tip[i].d *= 1.0 - (i % 2 ? 0.02 : 0.13) - 0.07 * rng();
                append(out, tip);
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "herkimer")) {
                std::vector<Plane> side = ring(6, 90.0, 1.0, Tag::Side);
                uneven(rng, side, 0.1);
                append(out, side);
                append(out, pointFaces(rng, 6, 51.8, l));
                std::vector<Plane> low = pointFaces(rng, 6, 51.8, l);
                flipPlanes(low);
                append(out, low);
            } else if (strIs(form, "beryl")) {
                std::vector<Plane> side = ring(6, 90.0, 1.0, Tag::Side);
                uneven(rng, side, 0.12);
                append(out, side);
                out.push_back(capPlane(l));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "apatite")) {
                append(out, ring(6, 90.0, 1.0, Tag::Side));
                append(out, ring(6, 40.0,
                                 l * std::cos(40.0 * kDeg) + 0.5 * std::sin(40.0 * kDeg),
                                 Tag::Tip));
                out.push_back(capPlane(l));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "barrel")) {
                append(out, ring(6, 90.0, 1.0, Tag::Side));
                append(out, ring(6, 60.0,
                                 1.03 * std::sin(60.0 * kDeg) + l * 0.44, Tag::Tip));
                out.push_back(capPlane(l));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "tourmaline")) {
                append(out, ring(3, 90.0, 0.86, Tag::Side));
                append(out, ring(3, 90.0, 1.0, Tag::Side, 60.0));
                append(out, ring(6, 90.0, 0.96, Tag::Side, 30.0));
                append(out, pointFaces(rng, 3, 27.0, l, 0.0, 0.02));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "sapphire")) {
                append(out, ring(6, 80.0, 1.0, Tag::Side));
                append(out, ring(6, 100.0, 1.0, Tag::Side));
                append(out, ring(6, 61.0, std::sin(61.0 * kDeg) * 0.62 + l * 0.36, Tag::Tip,
                                 30.0));
                out.push_back(capPlane(l));
                out.push_back(footPlane(l));
            } else if (strIs(form, "ruby")) {
                std::vector<Plane> side = ring(6, 90.0, 1.0, Tag::Side);
                uneven(rng, side, 0.1);
                append(out, side);
                append(out, ring(3, 57.6, 0.8 + l * 0.42, Tag::Tip));
                out.push_back(capPlane(l));
                out.push_back(footPlane(l));
                std::vector<Plane> low = ring(3, 57.6, 0.8 + l * 0.42, Tag::Tip);
                flipPlanes(low);
                append(out, low);
            } else if (strIs(form, "cube")) {
                std::vector<Plane> f = signs({{1.0, 0.0, 0.0}}, 1.0, Tag::Cube);
                uneven(rng, f, 0.16);
                append(out, f);
            } else if (strIs(form, "octahedron")) {
                std::vector<Plane> f = signs({{1.0, 1.0, 1.0}}, 0.72, Tag::Cube);
                uneven(rng, f, 0.09);
                append(out, f);
            } else if (strIs(form, "cuboctahedron")) {
                std::vector<Plane> f = signs({{1.0, 0.0, 0.0}}, 1.0, Tag::Cube);
                uneven(rng, f, 0.1);
                append(out, f);
                append(out, signs({{1.0, 1.0, 1.0}}, 1.18, Tag::Tip));
            } else if (strIs(form, "dodecahedron")) {
                std::vector<Plane> f = signs({{1.0, 1.0, 0.0}}, 0.92, Tag::Cube);
                uneven(rng, f, 0.06);
                append(out, f);
            } else if (strIs(form, "trapezohedron")) {
                std::vector<Plane> f = signs({{2.0, 1.0, 1.0}}, 0.94, Tag::Cube);
                uneven(rng, f, 0.04);
                append(out, f);
            } else if (strIs(form, "pyritohedron")) {
                std::vector<Plane> f = signs({{2.0, 1.0, 0.0}}, 0.92, Tag::Cube);
                if (f.size() > 12) f.resize(12);
                uneven(rng, f, 0.05);
                append(out, f);
            } else if (strIs(form, "tetrahedron")) {
                std::vector<Plane> f;
                const double a[4][3] = {{1, 1, 1}, {-1, -1, 1}, {-1, 1, -1}, {1, -1, -1}};
                for (const auto& v : a)
                    f.push_back(unitPlane(v[0], v[1], v[2], 0.55, Tag::Cube));
                uneven(rng, f, 0.14);
                append(out, f);
                const double b[4][3] = {{-1, -1, -1}, {1, 1, -1}, {1, -1, 1}, {-1, 1, 1}};
                for (const auto& v : b)
                    out.push_back(unitPlane(v[0], v[1], v[2], 1.0, Tag::Tip));
            } else if (strIs(form, "rhomb")) {
                std::vector<Plane> top = ring(3, 44.6, 0.8, Tag::Cube);
                uneven(rng, top, 0.1);
                append(out, top);
                std::vector<Plane> low = ring(3, 44.6, 0.8, Tag::Cube);
                uneven(rng, low, 0.1);
                flipPlanes(low);
                append(out, low);
            } else if (strIs(form, "scalenohedron")) {
                const double up = 90.0 - std::atan(1.0 / l) / kDeg * 0.92;
                std::vector<Plane> faces;
                for (int i = 0; i < 3; i++) {
                    for (double s : {-22.0, 22.0}) {
                        append(faces, ring(1, up, 1.0 * std::sin(up * kDeg), Tag::Side,
                                           120.0 * i + s));
                        append(faces, ring(1, 180.0 - up, 1.0 * std::sin(up * kDeg), Tag::Side,
                                           120.0 * i + 60.0 + s));
                    }
                }
                uneven(rng, faces, 0.06);
                append(out, faces);
            } else if (strIs(form, "topaz")) {
                for (double a : {62.0, 118.0, 242.0, 298.0})
                    append(out, ring(1, 90.0, 0.86, Tag::Side, a + 90.0));
                for (double a : {43.0, 137.0, 223.0, 317.0})
                    append(out, ring(1, 90.0, 0.9, Tag::Side, a + 90.0));
                for (double a : {62.0, 118.0, 242.0, 298.0})
                    append(out, ring(1, 46.0, l * std::cos(46.0 * kDeg) + 0.24, Tag::Tip,
                                     a + 90.0));
                out.push_back(unitPlane(0.0, 1.0, 0.95, l * 0.72 + 0.12, Tag::Tip));
                out.push_back(unitPlane(0.0, 1.0, -0.95, l * 0.72 + 0.12, Tag::Tip));
                out.push_back(capPlane(l));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "peridot")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.56));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.56));
                out.push_back(unitPlane(1.0, 0.0, 0.0, 1.0));
                out.push_back(unitPlane(-1.0, 0.0, 0.0, 1.0));
                for (double a : {25.0, 155.0, 205.0, 335.0})
                    append(out, ring(1, 90.0, 0.98, Tag::Side, a));
                out.push_back(unitPlane(1.0, 0.86, 0.0, l * 0.65 + 0.24, Tag::Tip));
                out.push_back(unitPlane(-1.0, 0.86, 0.0, l * 0.65 + 0.24, Tag::Tip));
                out.push_back(unitPlane(0.0, 1.0, 0.6, l * 0.86 + 0.05, Tag::Tip));
                out.push_back(unitPlane(0.0, 1.0, -0.6, l * 0.86 + 0.05, Tag::Tip));
                out.push_back(unitPlane(1.0, -0.86, 0.0, l * 0.5 + 0.2, Tag::Tip));
                out.push_back(unitPlane(-1.0, -0.86, 0.0, l * 0.5 + 0.2, Tag::Tip));
                out.push_back(footPlane(l * 0.8));
            } else if (strIs(form, "tabular")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.2 * (0.8 + 0.4 * rng()), Tag::Cube));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.2, Tag::Cube));
                for (double a : {39.0, 141.0, 219.0, 321.0})
                    out.push_back({std::cos(a * kDeg), std::sin(a * kDeg), 0.0,
                                   1.0 * (1.0 - 0.16 * rng()), Tag::Tip});
                out.push_back({0.0, 1.0, 0.0, l * 0.9, Tag::Tip});
                out.push_back({0.0, -1.0, 0.0, l * 0.9, Tag::Tip});
                out.push_back(unitPlane(0.0, 1.0, 1.3, 0.86, Tag::Tip));
                out.push_back(unitPlane(0.0, 1.0, -1.3, 0.86, Tag::Tip));
            } else if (strIs(form, "celestine")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.66));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.66));
                out.push_back(unitPlane(1.0, 0.0, 0.78, 0.94));
                out.push_back(unitPlane(-1.0, 0.0, 0.78, 0.94));
                out.push_back(unitPlane(1.0, 0.0, -0.78, 0.94));
                out.push_back(unitPlane(-1.0, 0.0, -0.78, 0.94));
                out.push_back(unitPlane(1.0, 0.78, 0.0, l * 0.62 + 0.18, Tag::Tip));
                out.push_back(unitPlane(-1.0, 0.78, 0.0, l * 0.62 + 0.18, Tag::Tip));
                out.push_back(unitPlane(0.0, 1.0, 0.8, l * 0.78 + 0.14, Tag::Tip));
                out.push_back(unitPlane(0.0, 1.0, -0.8, l * 0.78 + 0.14, Tag::Tip));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "petal")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.1, Tag::Cube));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.1, Tag::Cube));
                for (int i = 0; i < 9; i++)
                    out.push_back({std::cos(i * 40.0 * kDeg), std::sin(i * 40.0 * kDeg), 0.0,
                                   0.9 + 0.1 * rng(), Tag::Tip});
                for (int i = 0; i < 9; i++)
                    out.push_back(unitPlane(std::cos(i * 40.0 * kDeg) * 0.34,
                                            std::sin(i * 40.0 * kDeg) * 0.34,
                                            i % 2 ? 1.0 : -1.0, 0.3, Tag::Cube));
            } else if (strIs(form, "squareplate")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, l, Tag::Cube));
                out.push_back(unitPlane(0.0, 0.0, -1.0, l, Tag::Cube));
                for (double a : {0.0, 90.0, 180.0, 270.0}) {
                    const double c = std::cos(a * kDeg), s = std::sin(a * kDeg);
                    out.push_back({c, s, 0.0, 1.0 - 0.09 * rng(), Tag::Tip});
                    out.push_back(unitPlane(c, s, 1.1, 0.66 + l * 0.66, Tag::Tip));
                    out.push_back(unitPlane(c, s, -1.1, 0.66 + l * 0.66, Tag::Tip));
                }
                for (double a : {45.0, 135.0, 225.0, 315.0})
                    out.push_back({std::cos(a * kDeg), std::sin(a * kDeg), 0.0, 1.27, Tag::Tip});
            } else if (strIs(form, "hexplate")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, l, Tag::Cube));
                out.push_back(unitPlane(0.0, 0.0, -1.0, l, Tag::Cube));
                for (int i = 0; i < 6; i++)
                    out.push_back({std::cos((i * 60.0 + 30.0) * kDeg),
                                   std::sin((i * 60.0 + 30.0) * kDeg), 0.0,
                                   1.0 - 0.14 * rng(), Tag::Tip});
            } else if (strIs(form, "blade")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.24));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.24));
                out.push_back(unitPlane(1.0, 0.0, 0.3, 0.94));
                out.push_back(unitPlane(-1.0, 0.0, 0.3, 0.94));
                out.push_back(unitPlane(1.0, 0.0, -0.3, 0.94));
                out.push_back(unitPlane(-1.0, 0.0, -0.3, 0.94));
                out.push_back(unitPlane(0.3 * (rng() - 0.5), 1.0, 0.12, l, Tag::Tip));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "gypsum")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.42));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.42));
                out.push_back(unitPlane(1.0, 0.0, 0.72, 0.84));
                out.push_back(unitPlane(-1.0, 0.0, 0.72, 0.84));
                out.push_back(unitPlane(1.0, 0.0, -0.72, 0.84));
                out.push_back(unitPlane(-1.0, 0.0, -0.72, 0.84));
                out.push_back(unitPlane(0.72, 1.0, 0.3, l * 0.8, Tag::Tip));
                out.push_back(unitPlane(0.72, 1.0, -0.3, l * 0.8, Tag::Tip));
                out.push_back(unitPlane(-1.0, 1.0, 0.0, l * 0.71 + 0.3, Tag::Tip));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "stibnite")) {
                for (double a : {35.0, 145.0, 215.0, 325.0})
                    append(out, ring(1, 90.0, 0.86, Tag::Side, a));
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.72));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.72));
                for (double a : {35.0, 145.0, 215.0, 325.0})
                    append(out, ring(1, 62.0, l * std::cos(62.0 * kDeg) + 0.12, Tag::Tip, a));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "epidote")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.5));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.5));
                out.push_back(unitPlane(1.0, 0.0, 0.7, 0.8));
                out.push_back(unitPlane(-1.0, 0.0, -0.7, 0.8));
                out.push_back(unitPlane(1.0, 0.0, -1.6, 0.76));
                out.push_back(unitPlane(-1.0, 0.0, 1.6, 0.76));
                out.push_back(unitPlane(0.6, 1.0, 0.5, l * 0.78, Tag::Tip));
                out.push_back(unitPlane(-0.5, 1.0, -0.6, l * 0.78, Tag::Tip));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "tetragonal")) {
                std::vector<Plane> side = ring(4, 90.0, 1.0, Tag::Side);
                uneven(rng, side, 0.1);
                append(out, side);
                append(out, ring(4, 90.0, 1.24, Tag::Side, 45.0));
                append(out, pointFaces(rng, 4, 43.0, l, 45.0));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "apophyllite")) {
                std::vector<Plane> side = ring(4, 90.0, 1.0, Tag::Side);
                uneven(rng, side, 0.1);
                append(out, side);
                append(out, pointFaces(rng, 4, 60.0, l, 45.0, 0.05));
                out.push_back(capPlane(l * 0.93));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "dioptase")) {
                append(out, ring(6, 90.0, 1.0, Tag::Side));
                std::vector<Plane> tip =
                    ring(3, 50.6, l * std::cos(50.6 * kDeg), Tag::Tip, 30.0);
                uneven(rng, tip, 0.06);
                append(out, tip);
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "staurolite")) {
                for (double a : {25.0, 155.0, 205.0, 335.0})
                    append(out, ring(1, 90.0, 0.92, Tag::Side, a + 90.0));
                out.push_back(unitPlane(1.0, 0.0, 0.0, 0.92));
                out.push_back(unitPlane(-1.0, 0.0, 0.0, 0.92));
                out.push_back(capPlane(l));
                out.push_back(footPlane(l));
            } else if (strIs(form, "feldspar")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.72));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.72));
                out.push_back(unitPlane(1.0, 0.0, 0.6, 0.9));
                out.push_back(unitPlane(-1.0, 0.0, 0.6, 0.9));
                out.push_back(unitPlane(1.0, 0.0, -0.6, 0.9));
                out.push_back(unitPlane(-1.0, 0.0, -0.6, 0.9));
                out.push_back(unitPlane(0.44, 1.0, 0.0, l * 0.88, Tag::Tip));
                out.push_back(unitPlane(-1.0, 0.98, 0.0, l * 0.66 + 0.24, Tag::Tip));
                out.push_back(unitPlane(-0.44, -1.0, 0.0, l * 0.7, Tag::Tip));
            } else if (strIs(form, "sulfur")) {
                std::vector<Plane> f;
                const double up = 71.0;
                for (double a : {39.0, 141.0, 219.0, 321.0}) {
                    append(f, ring(1, up, 0.86, Tag::Cube, a));
                    append(f, ring(1, 180.0 - up, 0.86, Tag::Cube, a));
                }
                for (double a : {39.0, 141.0, 219.0, 321.0})
                    append(f, ring(1, 45.0, 1.05, Tag::Tip, a));
                uneven(rng, f, 0.1);
                append(out, f);
                out.push_back(capPlane(1.3));
                out.push_back(footPlane(1.4));
            } else if (strIs(form, "azurite")) {
                out.push_back(unitPlane(0.0, 0.0, 1.0, 0.45));
                out.push_back(unitPlane(0.0, 0.0, -1.0, 0.45));
                out.push_back(unitPlane(1.0, 0.0, 0.8, 0.84));
                out.push_back(unitPlane(-1.0, 0.0, 0.8, 0.84));
                out.push_back(unitPlane(1.0, 0.0, -0.8, 0.84));
                out.push_back(unitPlane(-1.0, 0.0, -0.8, 0.84));
                out.push_back(unitPlane(0.6, 1.0, 0.6, l * 0.72, Tag::Tip));
                out.push_back(unitPlane(-0.7, 1.0, 0.5, l * 0.72, Tag::Tip));
                out.push_back(unitPlane(0.0, 1.0, -0.8, l * 0.74, Tag::Tip));
                out.push_back(footPlane(l * 0.5));
            } else if (strIs(form, "needle")) {
                append(out, ring(3, 90.0, 0.8, Tag::Side, 60.0 * rng()));
                append(out, pointFaces(rng, 3, 60.0, l));
                out.push_back(footPlane(0.0, Tag::Base));
            } else if (strIs(form, "needle4")) {
                append(out, ring(4, 90.0, 0.8, Tag::Side, 90.0 * rng()));
                const double x = 0.3 * (rng() - 0.5);
                const double z = 0.3 * (rng() - 0.5);
                out.push_back(unitPlane(x, 0.96, z, l, Tag::Tip));
                out.push_back(footPlane(0.0, Tag::Base));
            } else {
                return false;
            }
            return true;
        }

        std::vector<std::array<double, 3>> clipPoly(
            const std::vector<std::array<double, 3>>& poly, const Plane& pl) {
            std::vector<std::array<double, 3>> out;
            const size_t n = poly.size();
            for (size_t i = 0; i < n; i++) {
                const auto& a = poly[i];
                const auto& b = poly[(i + 1) % n];
                const double p = a[0] * pl.x + a[1] * pl.y + a[2] * pl.z - pl.d;
                const double q = b[0] * pl.x + b[1] * pl.y + b[2] * pl.z - pl.d;
                if (p <= 0.0) out.push_back(a);
                if ((p < 0.0 && q > 0.0) || (p > 0.0 && q < 0.0)) {
                    const double t = p / (p - q);
                    out.push_back({a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]),
                                   a[2] + t * (b[2] - a[2])});
                }
            }
            return out;
        }

        std::vector<Face> polyhedron(const std::vector<Plane>& planes) {
            std::vector<Face> faces;
            for (size_t pi = 0; pi < planes.size(); pi++) {
                const Plane& plane = planes[pi];
                const double x = plane.x, y = plane.y, z = plane.z, d = plane.d;
                const bool flat = std::fabs(y) > 0.9;
                double ax = flat ? 0.0 : -x * y;
                double ay = flat ? -y * z : 1.0 - y * y;
                double az = flat ? 1.0 - z * z : -z * y;
                if (flat) ax = -x * z;
                const double k = 1.0 / math::hypot3(ax, ay, az);
                ax *= k;
                ay *= k;
                az *= k;
                const double bx = ay * z - az * y;
                const double by = az * x - ax * z;
                const double bz = ax * y - ay * x;
                const double R = 60.0;
                const double corners[4][2] = {{-R, -R}, {R, -R}, {R, R}, {-R, R}};
                std::vector<std::array<double, 3>> poly;
                poly.reserve(4);
                for (const auto& c : corners)
                    poly.push_back({d * x + c[0] * bx + c[1] * ax,
                                    d * y + c[0] * by + c[1] * ay,
                                    d * z + c[0] * bz + c[1] * az});
                for (size_t oi = 0; oi < planes.size(); oi++) {
                    if (oi == pi) continue;
                    poly = clipPoly(poly, planes[oi]);
                    if (poly.size() < 3) break;
                }
                if (poly.size() < 3) continue;
                std::vector<std::array<double, 3>> points;
                points.reserve(poly.size());
                for (size_t i = 0; i < poly.size(); i++) {
                    const auto& p = poly[i];
                    const auto& q = poly[(i + 1) % poly.size()];
                    if (math::hypot3(p[0] - q[0], p[1] - q[1], p[2] - q[2]) > 1e-4)
                        points.push_back(p);
                }
                if (points.size() < 3) continue;
                faces.push_back(Face{x, y, z, bx, by, bz, ax, ay, az, points, plane.tag});
            }
            return faces;
        }

        std::vector<Face> crystal(const char* form, JsRandom& rng, double length,
                                  bool broken) {
            std::vector<Plane> planes;
            if (!crystalForm(form, rng, length, planes)) return {};
            if (broken) {
                const double a = rng() * 2.0 * kPi;
                planes.push_back(unitPlane(std::cos(a) * 0.4, 1.0, std::sin(a) * 0.4,
                                           length * (0.5 + 0.3 * rng()), Tag::Break));
            }
            return polyhedron(planes);
        }

        // ── minerals/surface.js (types in ProcThreeTreeInternal.h) ───────────

        struct HostField {
            const StoneField* field = nullptr;
            double squash = 0.5;
            void at(const Vec3& d, Vec3& out) const {
                StoneSample s;
                field->sample(d, s);
                const double k =
                    math::jsMin(1.25, s.radius) *
                    (1.0 + 0.05 * field->noise(d.x * 3.0, d.y * 3.0, d.z * 3.0, 3.0));
                out.set(d.x * k,
                        (d.y < 0.0 ? -0.34 * std::tanh((-d.y * k) / 0.34) : d.y * k) * squash,
                        d.z * k);
            }
        };

        struct DiscOut {
            double r = 0.0, a = 0.0;
        };
        void disc(double u, double v, DiscOut& out) {
            if (!u && !v) {
                out.r = 0.0;
                out.a = 0.0;
                return;
            }
            if (std::fabs(u) > std::fabs(v)) {
                out.r = std::fabs(u);
                out.a = (kPi / 4.0) * (v / u) + (u < 0.0 ? kPi : 0.0);
            } else {
                out.r = std::fabs(v);
                out.a = kPi / 2.0 - (kPi / 4.0) * (u / v) + (v < 0.0 ? kPi : 0.0);
            }
        }

        // ── minerals/geometry.js ─────────────────────────────────────────────

        struct At {
            double tile = 0.0, x = 0.0, y = 0.0, shade = 1.0;
        };

        struct MinMesh {
            std::vector<double> pos, normal, uv, color;
            std::vector<uint32_t> index;
            std::vector<uint32_t> grids;

            uint32_t vertexCount() const { return static_cast<uint32_t>(pos.size() / 3u); }

            void pushUv(double tile, double x, double y) {
                uv.push_back(((std::fmod(tile, 3.0)) + 0.5 + x * (0.5 - kInset)) / 3.0);
                uv.push_back((std::floor(tile / 3.0) + 0.5 + y * (0.5 - kInset)) / 2.0);
            }

            uint32_t grid(uint32_t n,
                          const std::function<At(double, double, Vec3&)>& place,
                          uint32_t level = 2u) {
                const uint32_t start = vertexCount();
                Vec3 p;
                for (uint32_t row = 0; row <= n; row++) {
                    for (uint32_t col = 0; col <= n; col++) {
                        const At at = place((2.0 * col) / n - 1.0, (2.0 * row) / n - 1.0, p);
                        pos.push_back(p.x);
                        pos.push_back(p.y);
                        pos.push_back(p.z);
                        pushUv(at.tile, at.x, at.y);
                        color.push_back(at.shade);
                        color.push_back(at.shade);
                        color.push_back(at.shade);
                        normal.push_back(0.0);
                        normal.push_back(0.0);
                        normal.push_back(0.0);
                        if (row && col) {
                            const uint32_t id = start + row * (n + 1u) + col;
                            const uint32_t a = id - n - 2u;
                            index.push_back(a);
                            index.push_back(a + 1u);
                            index.push_back(id);
                            index.push_back(a);
                            index.push_back(id);
                            index.push_back(id - 1u);
                        }
                    }
                }
                grids.push_back(n);
                grids.push_back(n);
                grids.push_back(level);
                return start;
            }

            void smooth(uint32_t start, size_t first, bool weld = true) {
                for (size_t i = first; i < index.size(); i += 3u) {
                    const size_t ia = static_cast<size_t>(index[i]) * 3u;
                    const size_t ib = static_cast<size_t>(index[i + 1u]) * 3u;
                    const size_t ic = static_cast<size_t>(index[i + 2u]) * 3u;
                    const double ux = pos[ib] - pos[ia], uy = pos[ib + 1u] - pos[ia + 1u],
                                 uz = pos[ib + 2u] - pos[ia + 2u];
                    const double vx = pos[ic] - pos[ia], vy = pos[ic + 1u] - pos[ia + 1u],
                                 vz = pos[ic + 2u] - pos[ia + 2u];
                    const double x = uy * vz - uz * vy;
                    const double y = uz * vx - ux * vz;
                    const double z = ux * vy - uy * vx;
                    for (size_t k : {ia, ib, ic}) {
                        normal[k] += x;
                        normal[k + 1u] += y;
                        normal[k + 2u] += z;
                    }
                }
                if (weld) {
                    struct Sum {
                        double x = 0.0, y = 0.0, z = 0.0;
                        std::vector<size_t> ids;
                    };
                    std::map<std::string, Sum> shared;
                    for (size_t i = static_cast<size_t>(start) * 3u; i < pos.size(); i += 3u) {
                        char key[128];
                        std::snprintf(key, sizeof(key), "%lld,%lld,%lld",
                                      static_cast<long long>(math::jsRound(pos[i] * 1e5)),
                                      static_cast<long long>(math::jsRound(pos[i + 1u] * 1e5)),
                                      static_cast<long long>(math::jsRound(pos[i + 2u] * 1e5)));
                        Sum& sum = shared[key];
                        sum.x += normal[i];
                        sum.y += normal[i + 1u];
                        sum.z += normal[i + 2u];
                        sum.ids.push_back(i);
                    }
                    for (const auto& entry : shared) {
                        const Sum& sum = entry.second;
                        for (size_t i : sum.ids) {
                            normal[i] = sum.x;
                            normal[i + 1u] = sum.y;
                            normal[i + 2u] = sum.z;
                        }
                    }
                }
                for (size_t i = static_cast<size_t>(start) * 3u; i < pos.size(); i += 3u) {
                    const double len = math::hypot3(normal[i], normal[i + 1u], normal[i + 2u]);
                    const double k = 1.0 / (len != 0.0 ? len : 1.0);
                    if (k == 1.0 && !normal[i] && !normal[i + 1u] && !normal[i + 2u])
                        normal[i + 1u] = 1.0;
                    normal[i] *= k;
                    normal[i + 1u] *= k;
                    normal[i + 2u] *= k;
                }
            }

            void body(uint32_t n,
                      const std::function<At(const Vec3&, Vec3&, int, double, double)>& place,
                      uint32_t level = 2u) {
                const uint32_t start = vertexCount();
                const size_t first = index.size();
                Vec3 d;
                for (int face = 0; face < 6; face++) {
                    grid(n,
                         [&](double u, double v, Vec3& p) {
                             stoneProject(face, u, v, d);
                             return place(d, p, face, u, v);
                         },
                         level);
                }
                smooth(start, first);
            }

            struct FacetLook {
                JsRandom* rng = nullptr;
                double tone = 1.0;
                uint32_t level = 2u;
                double seat = 0.24;
                double tile = 0.0;
                bool hasTile = false;
                bool rooted = false;
            };

            void facets(const std::vector<Face>& faces,
                        const Vec3& at,
                        const Quat& turn,
                        double size,
                        const FacetLook& look) {
                JsRandom& rng = *look.rng;
                double low = std::numeric_limits<double>::infinity();
                double high = -std::numeric_limits<double>::infinity();
                for (const Face& f : faces)
                    for (const auto& pt : f.points) {
                        low = std::min(low, pt[1]);
                        high = std::max(high, pt[1]);
                    }
                for (const Face& face : faces) {
                    if (face.tag == Tag::Base) continue;
                    Vec3 n{face.nx, face.ny, face.nz};
                    n.applyQuaternion(turn);
                    const bool side = face.tag == Tag::Side;
                    const bool flat = face.tag == Tag::Cube;
                    double uLow = std::numeric_limits<double>::infinity();
                    double uHigh = -std::numeric_limits<double>::infinity();
                    double vLow = std::numeric_limits<double>::infinity();
                    double vHigh = -std::numeric_limits<double>::infinity();
                    std::vector<std::array<double, 3>> local;
                    local.reserve(face.points.size());
                    for (const auto& pt : face.points) {
                        const double a =
                            pt[0] * face.ux + pt[1] * face.uy + pt[2] * face.uz;
                        const double b =
                            pt[0] * face.vx + pt[1] * face.vy + pt[2] * face.vz;
                        uLow = std::min(uLow, a);
                        uHigh = std::max(uHigh, a);
                        vLow = std::min(vLow, b);
                        vHigh = std::max(vHigh, b);
                        local.push_back({a, b, pt[1]});
                    }
                    const double span =
                        side ? std::min(0.92, (uHigh - uLow) * 0.3)
                             : std::min(0.95, (uHigh - uLow) * 0.42);
                    const double rise = std::min(0.95, (vHigh - vLow) * 0.42);
                    const double slideU = (rng() * 2.0 - 1.0) * (1.0 - span);
                    const double slideV = (rng() * 2.0 - 1.0) * (1.0 - rise);
                    const double mirror = rng() < 0.5 ? -1.0 : 1.0;
                    const double page0 =
                        look.hasTile ? look.tile : ((side || flat) ? 0.0 : 1.0);
                    const double facet = look.tone * (0.93 + 0.07 * rng());
                    const double uSpan = (uHigh - uLow) != 0.0 ? (uHigh - uLow) : 1.0;
                    const double vSpan = (vHigh - vLow) != 0.0 ? (vHigh - vLow) : 1.0;
                    const double ySpan = (high - low) != 0.0 ? (high - low) : 1.0;
                    Vec3 p;
                    auto put = [&](size_t k) {
                        const auto& pt = face.points[k];
                        const auto& lc = local[k];
                        p.set(pt[0], pt[1], pt[2]);
                        p.applyQuaternion(turn);
                        p.multiplyScalar(size);
                        p.add(at);
                        pos.push_back(p.x);
                        pos.push_back(p.y);
                        pos.push_back(p.z);
                        normal.push_back(n.x);
                        normal.push_back(n.y);
                        normal.push_back(n.z);
                        const double du =
                            slideU + mirror * span * ((2.0 * (lc[0] - uLow)) / uSpan - 1.0);
                        const double dv =
                            side ? (2.0 * (lc[2] - low)) / ySpan - 1.0
                                 : slideV + rise * ((2.0 * (lc[1] - vLow)) / vSpan - 1.0);
                        pushUv(page0, du, dv);
                        const double rooted =
                            look.rooted
                                ? 1.0 - 0.42 * math::jsClamp01(1.0 -
                                                               (lc[2] - low) / ySpan /
                                                                   look.seat)
                                : 1.0;
                        color.push_back(facet * rooted);
                        color.push_back(facet * rooted);
                        color.push_back(facet * rooted);
                    };
                    auto mid = [&](uint32_t i, uint32_t j) {
                        const uint32_t a = i * 3u, b = j * 3u;
                        for (int c = 0; c < 3; c++) pos.push_back((pos[a + c] + pos[b + c]) / 2.0);
                        for (int c = 0; c < 3; c++)
                            normal.push_back((normal[a + c] + normal[b + c]) / 2.0);
                        for (int c = 0; c < 3; c++)
                            color.push_back((color[a + c] + color[b + c]) / 2.0);
                        const uint32_t ua = i * 2u, ub = j * 2u;
                        for (int c = 0; c < 2; c++) uv.push_back((uv[ua + c] + uv[ub + c]) / 2.0);
                    };
                    const size_t corners = face.points.size();
                    for (size_t i = 1; i + 1u < corners; i += 2u) {
                        const uint32_t base = vertexCount();
                        put(0);
                        put(i);
                        if (i + 2u < corners) {
                            put(i + 2u);
                            put(i + 1u);
                        } else {
                            mid(base, base);
                            put(i + 1u);
                            const uint32_t m = base + 2u;
                            const uint32_t a = base * 3u, b = (base + 3u) * 3u;
                            for (int c = 0; c < 3; c++) {
                                pos[m * 3u + c] = (pos[a + c] + pos[b + c]) / 2.0;
                                normal[m * 3u + c] = (normal[a + c] + normal[b + c]) / 2.0;
                                color[m * 3u + c] = (color[a + c] + color[b + c]) / 2.0;
                            }
                            const uint32_t ua = base * 2u, ub = (base + 3u) * 2u;
                            for (int c = 0; c < 2; c++)
                                uv[m * 2u + c] = (uv[ua + c] + uv[ub + c]) / 2.0;
                        }
                        index.push_back(base);
                        index.push_back(base + 1u);
                        index.push_back(base + 3u);
                        index.push_back(base);
                        index.push_back(base + 3u);
                        index.push_back(base + 2u);
                        grids.push_back(1u);
                        grids.push_back(1u);
                        grids.push_back(look.level);
                    }
                }
            }
        };

        Quat aim(const Vec3& axis, double spin) {
            Quat q;
            q.setFromUnitVectors(Vec3{0.0, 1.0, 0.0}, axis);
            Quat r;
            r.setFromAxisAngle(Vec3{0.0, 1.0, 0.0}, spin);
            q.multiplyQuaternions(q, r);
            return q;
        }

        Quat slerpQuat(Quat& a, const Quat& b, double t) {
            if (t == 0.0) return a;
            if (t == 1.0) {
                a.copy(b);
                return a;
            }
            const double x = a.x, y = a.y, z = a.z, w = a.w;
            double cosHalfTheta = w * b.w + x * b.x + y * b.y + z * b.z;
            double bw = b.w, bx = b.x, by = b.y, bz = b.z;
            if (cosHalfTheta < 0.0) {
                bw = -bw;
                bx = -bx;
                by = -by;
                bz = -bz;
                cosHalfTheta = -cosHalfTheta;
            }
            if (cosHalfTheta >= 1.0) return a;
            const double halfTheta = std::acos(cosHalfTheta);
            const double sinHalfTheta = std::sqrt(1.0 - cosHalfTheta * cosHalfTheta);
            if (std::fabs(sinHalfTheta) < 0.001) {
                a.w = 0.5 * (w + bw);
                a.x = 0.5 * (x + bx);
                a.y = 0.5 * (y + by);
                a.z = 0.5 * (z + bz);
                return a;
            }
            const double ratioA = std::sin((1.0 - t) * halfTheta) / sinHalfTheta;
            const double ratioB = std::sin(t * halfTheta) / sinHalfTheta;
            a.w = w * ratioA + bw * ratioB;
            a.x = x * ratioA + bx * ratioB;
            a.y = y * ratioA + by * ratioB;
            a.z = z * ratioA + bz * ratioB;
            return a;
        }

        struct GrowOpts {
            bool hasLength = false;
            double length = 0.0;
            bool hasSpin = false;
            double spin = 0.0;
            bool hasTurn = false;
            Quat turn;
            const char* form = nullptr;
            bool rooted = true;
            bool hasTile = false;
            double tile = 0.0;
            bool centred = false;
        };

        struct MineralBuilder {
            const Recipe& p;
            const MineralLook& look;
            uint32_t seed;
            MinMesh mesh;
            JsRandom rng;
            int fine = 1;
            int count = 1;
            Vec3 at, axis, v;
            double chipped = 0.03;

            MineralBuilder(const Recipe& p_, const MineralLook& look_, uint32_t seed_)
                : p(p_), look(look_), seed(seed_), rng(seed_) {
                fine = p.detail == Detail::Closeup ? 2 : 1;
                count = static_cast<int>(std::max(
                    1.0, math::jsRound(look.n * (look.n > 6.0 ? p.crystalCount : 1.0))));
                chipped = strIs(p.variant, "fractured") ? 0.45
                          : strIs(p.variant, "worn")  ? 0.16
                                                      : 0.03;
            }

            double grown(double t) const {
                return (look.s0 + (look.s1 - look.s0) * t) * p.crystalSize;
            }
            double longLen() { return look.l0 + (look.l1 - look.l0) * rng(); }
            double sunkOr(double fallback) const { return look.sunk >= 0.0 ? look.sunk : fallback; }

            Vec3 direction() {
                const double y = 2.0 * rng() - 1.0;
                const double a = rng() * 2.0 * kPi;
                const double r = std::sqrt(1.0 - y * y);
                return Vec3{std::cos(a) * r, y, std::sin(a) * r};
            }
            Vec3 dome(int i, int n, double reach) {
                const double y = 1.0 - reach * ((i + 0.5) / n);
                const double a = i * kGolden + 0.5 * rng();
                const double r = std::sqrt(std::max(0.0, 1.0 - y * y));
                return Vec3{std::cos(a) * r, y, std::sin(a) * r};
            }
            Vec3 outward(const Vec3& point, double squash) {
                v.set(point.x, point.y / (squash * squash), point.z);
                v.normalize();
                return v;
            }
            double rank(int i) const {
                return 16.0 + math::jsRound((100.0 * i) / std::max(1, count));
            }

            void grow(const Vec3& placeIn, const Vec3& up, double size, int i,
                      const GrowOpts& opts = GrowOpts{}) {
                const char* form = opts.form ? opts.form : look.form;
                const bool slender =
                    oneOf(form, "needle", "needle4", "blade", "epidote", "stibnite");
                const double length = opts.hasLength ? opts.length : longLen();
                const double spin = opts.hasSpin ? opts.spin : rng() * 2.0 * kPi;
                bool broken = false;
                if (!oneOf(form, "needle", "cube", "rhomb"))
                    broken = rng() < chipped * (slender ? 0.6 : 1.0);
                std::vector<Face> faces = crystal(form, rng, length, broken);
                Quat turn = opts.hasTurn ? opts.turn : aim(up, spin);
                Vec3 place = placeIn;
                if (opts.centred) {
                    double ymin = std::numeric_limits<double>::infinity();
                    double ymax = -std::numeric_limits<double>::infinity();
                    for (const Face& f : faces)
                        for (const auto& q : f.points) {
                            ymin = std::min(ymin, q[1]);
                            ymax = std::max(ymax, q[1]);
                        }
                    Vec3 upv{0.0, 1.0, 0.0};
                    upv.applyQuaternion(turn);
                    place.addScaledVector(upv, (-size * (ymax + ymin)) / 2.0);
                }
                MinMesh::FacetLook fl;
                fl.rng = &rng;
                fl.rooted = opts.rooted;
                fl.hasTile = opts.hasTile;
                fl.tile = opts.tile;
                fl.tone = 0.84 + 0.16 * rng();
                fl.level = i < 0 ? 2u : static_cast<uint32_t>(rank(i));
                mesh.facets(faces, place, turn, size, fl);
            }

            std::function<void(const Vec3&, Vec3&)> host(double squash = 0.5,
                                                         double scale = 1.0,
                                                         double offset = 0.0) {
                HostField field{&fieldRef(), squash};
                mesh.body(static_cast<uint32_t>(18 * fine),
                          [&](const Vec3& d, Vec3& out, int face, double x, double y) {
                              field.at(d, out);
                              out.multiplyScalar(scale);
                              out.y += offset;
                              return At{3.0 + (face >> 1), std::fabs(x) * 2.0 - 1.0,
                                        std::fabs(y) * 2.0 - 1.0,
                                        0.72 + 0.28 * math::jsClamp01(0.6 + d.y)};
                          });
                return [this, squash, scale, offset](const Vec3& d, Vec3& out) {
                    HostField f{&fieldRef(), squash};
                    f.at(d, out);
                    out.multiplyScalar(scale);
                    out.y += offset;
                };
            }

            const StoneField& fieldRef() const { return *field_; }
            const StoneField* field_ = nullptr;

            // ── layouts ──────────────────────────────────────────────────────

            void cluster() {
                auto surface = host(0.42, 0.92);
                for (int i = 0; i < count; i++) {
                    const double t = std::sqrt(static_cast<double>(i) / count);
                    Vec3 d = dome(i, count, 0.92);
                    surface(d, at);
                    const double reach = look.tight ? 0.55 : 1.0;
                    at.x *= reach;
                    at.z *= reach;
                    axis.copy(outward(at, 0.42));
                    axis.lerp(Vec3{0.0, 1.0, 0.0}, 0.42 - 0.2 * t);
                    axis.add(direction().multiplyScalar(0.22)).normalize();
                    const double size =
                        grown(std::pow(1.0 - t, 1.3) * (0.55 + 0.45 * rng()));
                    at.addScaledVector(axis, -size * sunkOr(0.6));
                    grow(at, axis, size, i, GrowOpts{});
                }
            }

            void druse() {
                auto surface = host(0.55);
                for (int i = 0; i < count; i++) {
                    Vec3 d = dome(i, count, 1.16);
                    surface(d, at);
                    axis.copy(outward(at, 0.55));
                    axis.add(direction().multiplyScalar(look.tumble ? 0.9 : 0.3)).normalize();
                    const double size = grown(std::pow(rng(), 1.7));
                    at.addScaledVector(axis, -size * sunkOr(0.5));
                    grow(at, axis, size, (i * 7919) % count);
                }
            }

            void perch() {
                auto surface = host(0.5);
                const bool squat = look.l1 < 1.2;
                for (int i = 0; i < count; i++) {
                    const bool major = i < look.main;
                    const double a =
                        major ? i * 2.2 + rng() * 0.7 + 0.5 : rng() * 2.0 * kPi;
                    const double r = major
                                         ? (look.main > 1 ? 0.36 : 0.05) + 0.06 * i
                                         : 0.3 + 0.6 * std::sqrt(rng());
                    v.set(std::cos(a) * r, std::sqrt(std::max(0.05, 1.0 - r * r)),
                          std::sin(a) * r);
                    v.normalize();
                    const Vec3 d = v.clone();
                    surface(d, at);
                    axis.copy(outward(at, 0.5));
                    axis.lerp(Vec3{0.0, 1.0, 0.0}, major ? 0.55 : 0.1);
                    axis.add(direction().multiplyScalar(major ? 0.16 : 0.42)).normalize();
                    const double size =
                        major ? grown(1.0 - 0.24 * i)
                              : grown(0.45 * std::pow(rng(), 1.6));
                    const double sunk = sunkOr(squat ? 0.25 : 0.35);
                    const bool flatForm = look.flat ||
                                          oneOf(look.form, "octahedron", "rhomb");
                    at.addScaledVector(axis,
                                       size * (flatForm ? 0.62 - sunk : -sunk));
                    GrowOpts opts;
                    if (flatForm) {
                        Vec3 ax = direction();
                        opts.hasTurn = true;
                        opts.turn.setFromAxisAngle(ax, look.flat ? 1.1 + 0.5 * rng()
                                                                 : kPi * rng());
                        opts.rooted = false;
                    }
                    grow(at, axis, size, major ? -1 : i, opts);
                    if (look.books && major) books(at, opts.turn, size);
                }
                if (look.mica) {
                    for (int i = 0; i < 26; i++) {
                        Vec3 d = dome(i, 26, 0.9);
                        surface(d, at);
                        axis.copy(direction());
                        GrowOpts opts;
                        opts.form = "hexplate";
                        opts.hasLength = true;
                        opts.length = 0.18;
                        opts.hasTile = true;
                        opts.tile = 2.0;  // page.second
                        opts.rooted = false;
                        grow(at, axis, 0.07 + 0.09 * rng(), i, opts);
                    }
                }
            }

            void studs() {
                auto surface = host(0.62);
                for (int i = 0; i < count; i++) {
                    Vec3 d = dome(i, count, 1.3);
                    surface(d, at);
                    const double size =
                        grown(i % 5 ? std::pow(rng(), 1.4) * 0.7 : 0.7 + 0.3 * rng());
                    at.addScaledVector(outward(at, 0.62), size * (0.55 - sunkOr(0.4)));
                    GrowOpts opts;
                    Vec3 ax = direction();
                    opts.hasTurn = true;
                    opts.turn.setFromAxisAngle(ax, kPi * rng());
                    opts.rooted = false;
                    grow(at, axis, size, i, opts);
                }
            }

            void solo() {
                for (int i = 0; i < count; i++) {
                    const double size =
                        grown(1.0 - static_cast<double>(i) / std::max(1, count));
                    const double length = longLen();
                    if (strIs(look.form, "rhomb")) {
                        JsRandom fixed(1u);
                        std::vector<Face> rh = crystal("rhomb", fixed, 1.0, false);
                        Quat down;
                        down.setFromUnitVectors(Vec3{rh[0].nx, rh[0].ny, rh[0].nz},
                                                Vec3{0.0, 1.0, 0.0});
                        const double xs[3] = {0.0, 1.15, -0.8};
                        const double zs[3] = {0.0, 0.55, 0.85};
                        at.set(xs[i < 3 ? i : 2], 0.8 * size, zs[i < 3 ? i : 2]);
                        GrowOpts opts;
                        opts.hasTurn = true;
                        Quat spin;
                        spin.setFromAxisAngle(Vec3{0.0, 1.0, 0.0}, i * 1.9 + 0.4);
                        opts.turn.multiplyQuaternions(spin, down);
                        opts.rooted = false;
                        grow(at, axis, size, -1, opts);
                        continue;
                    }
                    const bool lying = look.l1 > 1.2;
                    axis.set(1.0, lying ? 0.12 * i : 0.0, 0.55 - 0.8 * i).normalize();
                    if (strIs(look.form, "quartz"))
                        axis.set(0.5 - 0.8 * i, 1.0, 0.1 + 0.3 * i).normalize();
                    at.set(0.72 * i * size * (i % 2 ? 1.0 : -1.0), 0.0, 0.5 * i);
                    GrowOpts opts;
                    opts.hasLength = true;
                    opts.length = length;
                    opts.rooted = false;
                    grow(at, axis, size, -1, opts);
                }
                if (strIs(look.form, "quartz")) host(0.34, 0.6, -0.1);
            }

            void mass() {
                const double inner = grown(0.4);
                mesh.body(8u, [&](const Vec3& d, Vec3& out, int, double x, double y) {
                    out.copy(d);
                    out.x *= 0.8;
                    out.y *= 0.5;
                    out.z *= 0.68;
                    return At{0.0, x * 0.9, y * 0.9, 0.42};
                });
                Quat common;
                common.setFromAxisAngle(direction(), 0.5);
                for (int i = 0; i < count; i++) {
                    at = dome(i, count, 1.72);
                    at.x *= 0.86;
                    at.y *= 0.6;
                    at.z *= 0.74;
                    at.multiplyScalar(0.9 + 0.22 * rng());
                    const double size = grown(std::pow(rng(), 1.5));
                    Quat turn;
                    Vec3 ax = direction();
                    turn.setFromAxisAngle(ax, kPi * rng());
                    if (look.align) slerpQuat(turn, common, rng() < look.align ? 0.94 : 0.0);
                    const bool slim = look.l1 < 0.4;
                    if (slim) {
                        axis.copy(at).normalize();
                        axis.add(direction().multiplyScalar(0.7)).normalize();
                        turn.setFromUnitVectors(Vec3{0.0, 0.0, 1.0}, axis);
                    }
                    GrowOpts opts;
                    opts.hasTurn = true;
                    opts.turn = turn;
                    opts.rooted = false;
                    grow(at, axis, std::max(size, inner * 0.3), (i * 7919) % count, opts);
                    if (look.steps && size > grown(0.45)) hopperFace(at, turn, size);
                }
            }

            void ball() {
                if (look.half) host(0.5, 0.72, -0.2);
                const double arms = look.half ? 0.0 : 1.0;
                for (int i = 0; i < count; i++) {
                    axis = dome(i, count, look.half ? 1.04 : 1.98);
                    axis.add(direction().multiplyScalar(look.half ? 0.05 : 0.12)).normalize();
                    const double size = grown(rng());
                    GrowOpts opts;
                    opts.rooted = false;
                    opts.hasLength = true;
                    opts.length = longLen() * (arms ? 1.0 : 1.0 + 0.06 / size);
                    at.set(0.0, 0.0, 0.0);
                    grow(at, axis, size, (i * 7919) % count, opts);
                }
            }

            void rosette() {
                mesh.body(8u, [&](const Vec3& d, Vec3& out, int face, double x, double y) {
                    out.copy(d);
                    out.x *= 0.6;
                    out.y *= 0.38;
                    out.z *= 0.55;
                    const bool clayHost = strIs(look.host, "clay") && !look.sand;
                    return At{clayHost ? 3.0 + (face >> 1) : 0.0, x * 0.9, y * 0.9, 0.55};
                });
                for (int i = 0; i < count; i++) {
                    axis = dome(i, count, 1.5);
                    const double size = grown(std::pow(rng(), 1.2));
                    at.copy(axis);
                    at.x *= 0.66;
                    at.y *= 0.44;
                    at.z *= 0.6;
                    Vec3 face = direction();
                    face.cross(axis).normalize();
                    Quat turn;
                    turn.setFromUnitVectors(Vec3{0.0, 0.0, 1.0}, face);
                    at.addScaledVector(axis, size * 0.34);
                    GrowOpts opts;
                    opts.hasTurn = true;
                    opts.turn = turn;
                    opts.rooted = false;
                    grow(at, axis, size, (i * 7919) % count, opts);
                    if (look.books) books(at, turn, size);
                }
            }

            void parallel() {
                host(0.4, 0.62);
                const double lean = look.lean >= 0.0 ? look.lean : 0.3;
                for (int i = 0; i < count; i++) {
                    const double r = std::sqrt(static_cast<double>(i) / count) * 0.52;
                    const double a = i * kGolden;
                    at.set(std::cos(a) * r, -0.05, std::sin(a) * r);
                    axis.set(std::cos(a) * r * lean * 1.7, 1.0, std::sin(a) * r * lean * 1.7);
                    axis.add(direction().multiplyScalar(lean * 0.36)).normalize();
                    const double size =
                        grown(std::pow(1.0 - static_cast<double>(i) / count, 1.1) *
                              (0.6 + 0.4 * rng()));
                    GrowOpts opts;
                    opts.hasSpin = true;
                    opts.spin = look.stria ? rng() * 0.8 : 0.0;
                    grow(at, axis, size, i, opts);
                }
            }

            void jackstraw() {
                auto surface = host(0.5);
                for (int i = 0; i < count; i++) {
                    Vec3 d = dome(i, count, 0.8);
                    surface(d, at);
                    at.multiplyScalar(0.8);
                    axis.copy(direction());
                    axis.y = std::fabs(axis.y) * 0.8 + 0.1;
                    axis.addScaledVector(at, 0.5).normalize();
                    grow(at, axis, grown(std::pow(rng(), 1.4)), i);
                }
            }

            void sheaves() {
                auto surface = host(0.5);
                for (int i = 0; i < count; i++) {
                    const double size = 0.8 + 0.4 * rng();
                    Vec3 d = dome(i, count, 0.6);
                    surface(d, at);
                    axis.copy(outward(at, 0.5));
                    axis.lerp(Vec3{0.0, 1.0, 0.0}, 0.3);
                    axis.add(direction().multiplyScalar(0.3)).normalize();
                    Vec3 across = direction();
                    across.cross(axis).normalize();
                    for (int k = 0; k < 13; k++) {
                        const double fan = (k - 6) / 6.0;
                        Vec3 tilt = axis.clone().addScaledVector(across, fan * 0.62);
                        tilt.normalize();
                        Quat turn;
                        turn.setFromUnitVectors(Vec3{0.0, 1.0, 0.0}, tilt);
                        Vec3 flat{1.0, 0.0, 0.0};
                        flat.applyQuaternion(turn);
                        Vec3 proj = across.clone();
                        proj.addScaledVector(tilt, -proj.dot(tilt));
                        proj.normalize();
                        Quat align;
                        align.setFromUnitVectors(flat, proj);
                        Quat tmp;
                        tmp.multiplyQuaternions(align, turn);
                        turn = tmp;
                        GrowOpts opts;
                        opts.hasTurn = true;
                        opts.turn = turn;
                        Vec3 place = at.clone().addScaledVector(across, fan * 0.05);
                        const double csize = grown(0.5 + 0.5 * rng()) * size;
                        opts.hasLength = true;
                        opts.length = longLen() * (1.0 - 0.16 * fan * fan);
                        grow(place, tilt, csize, i, opts);
                    }
                }
            }

            void balls() {
                auto surface = host(0.5);
                for (int i = 0; i < count; i++) {
                    Vec3 d = dome(i, count, 1.02);
                    surface(d, at);
                    const double r =
                        grown((1.0 - static_cast<double>(i) / count) * (0.4 + 0.6 * rng()));
                    const double phase = rng() * 9.0;
                    const double tone = 0.88 + 0.12 * rng();
                    const double tile = i % 2;
                    const Vec3 centre = at.clone().addScaledVector(outward(at, 0.5), r * 0.25);
                    mesh.body(static_cast<uint32_t>(6 * fine),
                              [&](const Vec3& dd, Vec3& out, int, double x, double y) {
                                  const double bump =
                                      1.0 + 0.035 * std::sin(4.0 * dd.x + phase) *
                                                std::sin(5.0 * dd.z - phase) +
                                      0.02 * std::sin(9.0 * dd.y + phase);
                                  out.copy(dd).multiplyScalar(r * bump).add(centre);
                                  return At{tile,
                                            x * 0.5 + (((i * 0.37) - std::floor(i * 0.37)) - 0.5),
                                            y * 0.5 + (((i * 0.61) - std::floor(i * 0.61)) - 0.5),
                                            tone * (0.62 + 0.38 * math::jsClamp01(0.7 + dd.y))};
                              },
                              2u);
                }
            }

            void twin() {
                host(0.34);
                const double size = grown(1.0);
                Quat flat;
                flat.setFromAxisAngle(Vec3{1.0, 0.0, 0.0}, -0.75);
                at.set(0.0, 0.5, 0.1);
                for (double t : {0.0, kPi / 2.0}) {
                    GrowOpts opts;
                    opts.hasTurn = true;
                    Quat spin;
                    spin.setFromAxisAngle(Vec3{0.0, 0.0, 1.0}, t + 0.35);
                    opts.turn.multiplyQuaternions(flat, spin);
                    opts.rooted = false;
                    opts.centred = true;
                    grow(at, axis, size, -1, opts);
                }
            }

            void scepter() {
                cluster();
                axis.set(0.1, 1.0, 0.12).normalize();
                at.set(0.0, 0.0, 0.0);
                {
                    GrowOpts opts;
                    opts.hasLength = true;
                    opts.length = 8.4;
                    opts.hasSpin = true;
                    opts.spin = 0.2;
                    grow(at, axis, 0.15 * p.crystalSize, -1, opts);
                }
                const double head = 0.31 * p.crystalSize;
                at.set(0.0, 0.0, 0.0).addScaledVector(axis, 1.02 * p.crystalSize);
                GrowOpts opts;
                opts.form = "herkimer";
                opts.hasLength = true;
                opts.length = 2.25;
                opts.hasSpin = true;
                opts.spin = 0.2;
                opts.rooted = false;
                opts.hasTile = true;
                opts.tile = 1.0;  // page.tip
                grow(at, axis, head, -1, opts);
            }

            void branch(const Vec3& from, const Vec3& dir, double length, double size,
                        int depth, const Vec3& plane) {
                const double steps = std::max(
                    2.0, math::jsRound(length / (size * 0.95)));
                Vec3 point = from.clone();
                Vec3 way = dir.clone();
                for (int i = 0; i < static_cast<int>(steps); i++) {
                    const double thin =
                        size * (1.0 - (0.5 * i) / steps) * (0.8 + 0.4 * rng());
                    way.addScaledVector(direction(), look.fine ? 0.1 : 0.24).normalize();
                    point.addScaledVector(way, size * (look.fine ? 0.8 : 0.95));
                    {
                        GrowOpts opts;
                        Vec3 ax = direction();
                        opts.hasTurn = true;
                        opts.turn.setFromAxisAngle(ax, rng() * (look.fine ? 0.5 : kPi));
                        opts.rooted = false;
                        grow(point, way, thin,
                             std::min(count - 1, depth * 30 + i), opts);
                    }
                    if (depth < (look.fine ? 1 : 2) && i && i % (look.fine ? 2 : 3) == 0) {
                        const double s[2] = {-1.0, 1.0};
                        const int n = look.fine ? 2 : 1;
                        for (int k = 0; k < n; k++) {
                            const double sv = look.fine ? s[k] : (i % 2 ? 1.0 : -1.0);
                            Vec3 side = way.clone();
                            side.applyAxisAngle(plane,
                                                sv * (look.fine ? 1.05
                                                                : 0.9 + 0.3 * rng()));
                            branch(point, side,
                                   length * (0.42 - 0.2 * (i / steps)) *
                                       (0.7 + 0.5 * rng()),
                                   size * 0.74, depth + 1, plane);
                        }
                    }
                }
            }

            void dendrite() {
                host(0.36, 0.6);
                const int stems = look.fine ? 3 : 4;
                for (int i = 0; i < stems; i++) {
                    const double a = i * kGolden + 0.4;
                    axis.set(std::cos(a) * 0.55, 1.0, std::sin(a) * 0.4).normalize();
                    Vec3 plane{-std::sin(a) * 0.4, 0.1, 1.0};
                    plane.cross(axis).cross(axis).normalize();
                    at.set(std::cos(a) * 0.14, 0.05, std::sin(a) * 0.14);
                    const double length =
                        (i ? 0.75 + 0.4 * rng() : 1.35) * std::sqrt(p.crystalCount);
                    branch(at, axis, length, grown(0.75), 0, plane);
                }
            }

            void hopper() {
                for (int i = 0; i < count; i++) {
                    const double a = i * kGolden;
                    const double r = 0.62 * std::sqrt(static_cast<double>(i) / count);
                    const double size =
                        grown(1.0 - 0.75 * (static_cast<double>(i) / count));
                    at.set(std::cos(a) * r, size * 0.8 + 0.12 * i, std::sin(a) * r);
                    Quat turn;
                    Vec3 ax = direction();
                    turn.setFromAxisAngle(ax, 0.5 * rng());
                    Quat spin;
                    spin.setFromAxisAngle(Vec3{0.0, 1.0, 0.0}, rng() * 1.5);
                    Quat tmp;
                    tmp.multiplyQuaternions(turn, spin);
                    hopperFace(at, tmp, size, 5);
                }
            }

            void geode() {
                const double tall = look.tall >= 0.0 ? look.tall : 1.0;
                const double wall = look.thick >= 0.0 ? look.thick : 0.24;
                const Outline edge = makeOutline(seed, look.tall > 0.0 ? 0.45 : 1.0);
                const StoneField& field = *field_;
                Quat lean;
                lean.setFromAxisAngle(Vec3{1.0, 0.0, 0.0}, look.tall > 0.0 ? 1.42 : 0.72);
                DiscOut q;
                auto shell = [&](double r, double a, double thickness, Vec3& out) {
                    const double polar = (r * kPi) / 2.0;
                    const double side = std::sin(polar) * edge(a) -
                                        (thickness ? thickness * std::sin(polar) : 0.0);
                    const double deep = std::cos(polar) * (0.86 - thickness);
                    out.set(std::cos(a) * side, -deep, std::sin(a) * side);
                    const double rough =
                        field.noise(out.x + 2.0, out.y, out.z, thickness ? 3.4 : 2.3) *
                            (thickness ? 0.05 : 0.09) +
                        (thickness ? 0.0 : 0.035 * field.noise(out.x, out.y, out.z, 8.0));
                    const double keep = 1.0 - std::pow(r, 6.0);
                    out.multiplyScalar(1.0 + rough * keep);
                    out.z *= tall;
                    out.applyQuaternion(lean);
                };
                const uint32_t n = static_cast<uint32_t>(26 * fine);
                {
                    const uint32_t start = mesh.vertexCount();
                    const size_t first = mesh.index.size();
                    mesh.grid(n, [&](double u, double w, Vec3& out) {
                        disc(-u, w, q);
                        shell(q.r, q.a, 0.0, out);
                        return At{3.0, u, w, 0.86};
                    });
                    mesh.smooth(start, first);
                }
                {
                    const uint32_t start = mesh.vertexCount();
                    const size_t first = mesh.index.size();
                    mesh.grid(n, [&](double u, double w, Vec3& out) {
                        disc(u, w, q);
                        shell(q.r, q.a, wall, out);
                        return At{4.0, u, w, 0.7 + 0.25 * q.r * q.r};
                    });
                    mesh.smooth(start, first);
                }
                {
                    const uint32_t start = mesh.vertexCount();
                    const size_t first = mesh.index.size();
                    for (int k = 0; k < 4; k++) {
                        mesh.grid(static_cast<uint32_t>(12 * fine),
                                  [&](double u, double w, Vec3& out) {
                                      double x, y;
                                      switch (k) {
                                          case 0: x = 1.0; y = u; break;
                                          case 1: x = -u; y = 1.0; break;
                                          case 2: x = -1.0; y = -u; break;
                                          default: x = u; y = -1.0; break;
                                      }
                                      disc(x, y, q);
                                      const double t = (1.0 - w) / 2.0;
                                      Vec3 a, b;
                                      shell(1.0, q.a, 0.0, a);
                                      shell(1.0, q.a, wall, b);
                                      out.copy(a).lerp(b, t);
                                      const double chip =
                                          0.05 * wall * 4.0 * t * (1.0 - t) *
                                          field.noise(out.x * 2.0, out.y * 2.0, out.z, 5.0);
                                      Vec3 up{0.0, 1.0, 0.0};
                                      up.applyQuaternion(lean);
                                      out.addScaledVector(up, chip * 4.0);
                                      return At{5.0, u, 1.0 - 2.0 * t, 0.97};
                                  });
                    }
                    mesh.smooth(start, first);
                }
                Vec3 inside;
                for (int i = 0; i < count; i++) {
                    const double r = 0.985 * std::sqrt((i + 0.5) / count);
                    const double a = i * kGolden;
                    const double size =
                        grown(std::pow(rng(), 1.4)) * (1.0 - 0.35 * std::pow(r, 6.0));
                    shell(r, a, wall, at);
                    inside.set(0.0, -0.12, 0.0);
                    inside.applyQuaternion(lean);
                    inside.z += tall > 1.0 ? 0.02 : 0.0;
                    if (tall > 1.0) inside.y = at.y * 0.82;
                    axis.copy(inside).sub(at).normalize();
                    axis.add(direction().multiplyScalar(0.34)).normalize();
                    const int slot = (i * 7919) % count;
                    if (strIs(look.form, "puff")) {
                        at.addScaledVector(axis, size * 0.6);
                        puff(at, size, slot);
                    } else {
                        at.addScaledVector(axis, -size * 0.45);
                        grow(at, axis, size, slot);
                    }
                }
            }

            void nodule() {
                const Outline edge = makeOutline(seed);
                const StoneField& field = *field_;
                Quat lean;
                lean.setFromAxisAngle(Vec3{1.0, 0.0, 0.0}, 0.86);
                DiscOut q;
                const uint32_t n = static_cast<uint32_t>(26 * fine);
                {
                    const uint32_t start = 0;
                    const size_t first = 0;
                    mesh.grid(n, [&](double u, double w, Vec3& out) {
                        disc(-u, w, q);
                        const double polar = (q.r * kPi) / 2.0;
                        const double side = std::sin(polar) * edge(q.a);
                        out.set(std::cos(q.a) * side, -std::cos(polar) * 0.72,
                                std::sin(q.a) * side);
                        const double lump =
                            0.1 * field.noise(out.x, out.y, out.z, 2.6) +
                            0.04 * field.noise(out.x, out.y, out.z, 7.0);
                        out.multiplyScalar(1.0 + lump * (1.0 - std::pow(q.r, 6.0)));
                        out.applyQuaternion(lean);
                        return At{3.0, u, w, 0.85};
                    });
                    mesh.smooth(start, first);
                }
                {
                    const uint32_t start = mesh.vertexCount();
                    const size_t first = mesh.index.size();
                    mesh.grid(n, [&](double u, double w, Vec3& out) {
                        disc(u, w, q);
                        const double r = q.r * edge(q.a);
                        out.set(std::cos(q.a) * r, 0.0, std::sin(q.a) * r);
                        At at2{0.0, 0.0, 0.0, 1.0};
                        at2.x = 0.5 / (0.5 - kInset) + (out.x / 1.24) * 1.94;
                        at2.y = (out.z / 1.24) * 0.98;
                        out.applyQuaternion(lean);
                        return at2;
                    });
                    mesh.smooth(start, first);
                }
            }

            void solidDefault() {
                const StoneField& field = *field_;
                solidCore(nullptr, 1.0, 0.0, [&](const Vec3& d) {
                    StoneSample s;
                    field.sample(d, s);
                    return s.radius;
                });
            }

            void solidNugget() {
                NuggetField nf{field_};
                solidCore([&nf](double x, double y, double z, MoundOut& s) {
                    return nf(x, y, z, s);
                }, 0.7, 1.0, nullptr);
            }

            void solidBotryoid() {
                const MoundField mf = moundField(seed, count, look.s0 * p.crystalSize,
                                                 look.s1 * p.crystalSize);
                solidCore([&mf](double x, double y, double z, MoundOut& s) {
                    return mf(x, y, z, s);
                }, 0.74, 1.0, nullptr);
            }

            void solidCore(
                const std::function<double(double, double, double, MoundOut&)>& bump,
                double core,
                double weight,
                const std::function<double(const Vec3&)>& radius) {
                MoundOut s;
                const uint32_t n = p.detail == Detail::Closeup ? 96u : 44u;
                mesh.body(n, [&](const Vec3& d, Vec3& out, int face, double x, double y) {
                    double r;
                    if (radius) {
                        r = radius(d);
                    } else {
                        r = core + weight * bump(d.x, d.y, d.z, s);
                    }
                    out.copy(d).multiplyScalar(r);
                    out.y *= radius ? 0.7 : 0.78;
                    if (radius) out.z *= 0.84;
                    const double crease = s.crease;
                    const double shade =
                        (radius ? 1.0 : 0.66 + 0.34 * crease) *
                        (1.0 - 0.28 * math::jsClamp01(-d.y * 1.4 - 0.4));
                    return At{static_cast<double>(face), x, y, shade};
                });
            }

            void books(const Vec3& centre, const Quat& turn, double size) {
                Vec3 normal{0.0, 0.0, 1.0};
                normal.applyQuaternion(turn);
                for (int k = 1; k < 5; k++) {
                    Vec3 place = centre.clone();
                    place.addScaledVector(normal, (k % 2 ? 1.0 : -1.0) * k * size * 0.055);
                    place.addScaledVector(direction(), size * 0.05);
                    GrowOpts opts;
                    opts.hasTurn = true;
                    Quat spin;
                    spin.setFromAxisAngle(Vec3{0.0, 0.0, 1.0}, 0.12 * (rng() - 0.5));
                    opts.turn.multiplyQuaternions(turn, spin);
                    opts.rooted = false;
                    opts.hasLength = true;
                    opts.length = 0.03;
                    grow(place, normal, size * (1.0 - 0.06 * k), k * 4, opts);
                }
            }

            void puff(const Vec3& centre, double r, int slot) {
                const Vec3 place = centre.clone();
                const double phase = rng() * 9.0;
                mesh.body(static_cast<uint32_t>(6 * fine),
                          [&](const Vec3& d, Vec3& out, int, double x, double y) {
                              out.copy(d)
                                  .multiplyScalar(r * (1.0 + 0.03 * std::sin(7.0 * d.x + phase) *
                                                                 std::sin(6.0 * d.z)))
                                  .add(place);
                              return At{static_cast<double>(slot % 2), x, y,
                                        0.75 + 0.25 * math::jsClamp01(0.6 + d.y)};
                          },
                          2u);
            }

            void hopperFace(const Vec3& centre, const Quat& turn, double size,
                            int steps = 3) {
                const bool frames = steps > 3;
                const double drop = frames ? 0.085 : 0.07;
                for (int axisId = 0; axisId < 6; axisId++) {
                    Quat face;
                    if (axisId < 4)
                        face.setFromAxisAngle(Vec3{1.0, 0.0, 0.0}, (axisId * kPi) / 2.0);
                    else
                        face.setFromAxisAngle(Vec3{0.0, 0.0, 1.0},
                                              axisId == 4 ? kPi / 2.0 : -kPi / 2.0);
                    Quat tmp;
                    tmp.multiplyQuaternions(turn, face);
                    face = tmp;
                    for (int k = 0; k < steps; k++) {
                        const double outer = 1.0 - k / (steps + 0.4);
                        const double inner = 1.0 - (k + 1) / (steps + 0.4);
                        const double level = 1.0 - drop * k;
                        const double below = level - drop;
                        ringOf(centre, face, size, outer, inner, level, below,
                               k == steps - 1);
                    }
                }
            }

            void ringOf(const Vec3& centre, const Quat& face, double size, double outer,
                        double inner, double level, double below, bool last) {
                auto square = [](double r, double y) {
                    return std::vector<std::array<double, 3>>{
                        {-r, y, -r}, {-r, y, r}, {r, y, r}, {r, y, -r}};
                };
                auto put = [&](const std::vector<std::array<double, 3>>& points,
                               const double normal[3], double tile) {
                    const double e[3] = {points[1][0] - points[0][0],
                                         points[1][1] - points[0][1],
                                         points[1][2] - points[0][2]};
                    const double f[3] = {points[3][0] - points[0][0],
                                         points[3][1] - points[0][1],
                                         points[3][2] - points[0][2]};
                    const double le = math::hypot3(e[0], e[1], e[2]);
                    const double lf = math::hypot3(f[0], f[1], f[2]);
                    Face fc;
                    fc.nx = normal[0];
                    fc.ny = normal[1];
                    fc.nz = normal[2];
                    fc.ux = e[0] / le;
                    fc.uy = e[1] / le;
                    fc.uz = e[2] / le;
                    fc.vx = f[0] / lf;
                    fc.vy = f[1] / lf;
                    fc.vz = f[2] / lf;
                    fc.points = points;
                    fc.tag = Tag::Cube;
                    MinMesh::FacetLook fl;
                    fl.rng = &rng;
                    fl.tone = tile == 1.0 ? 0.7 : 0.95;
                    fl.level = 2u;
                    fl.hasTile = true;
                    fl.tile = tile;
                    mesh.facets({fc}, centre, face, size, fl);
                };
                const auto a = square(outer, level);
                const auto b = square(inner, level);
                const auto c = square(inner, below);
                for (int i = 0; i < 4; i++) {
                    const int j = (i + 1) % 4;
                    put({a[i], a[j], b[j], b[i]}, std::array<double, 3>{0.0, 1.0, 0.0}.data(),
                        0.0);
                    const double mid[3] = {(b[i][0] + b[j][0]) / 2.0, 0.0,
                                           (b[i][2] + b[j][2]) / 2.0};
                    const double k = -1.0 / math::hypot3(mid[0], mid[1], mid[2]);
                    const double nrm[3] = {mid[0] * k, mid[1] * k, mid[2] * k};
                    put({b[i], b[j], c[j], c[i]}, nrm, 1.0);
                }
                if (last)
                    put(c, std::array<double, 3>{0.0, 1.0, 0.0}.data(), 1.0);
            }

            void build() {
                const StoneField field(p, seed);
                field_ = &field;
                if (strIs(look.layout, "cluster")) cluster();
                else if (strIs(look.layout, "druse")) druse();
                else if (strIs(look.layout, "perch")) perch();
                else if (strIs(look.layout, "studs")) studs();
                else if (strIs(look.layout, "solo")) solo();
                else if (strIs(look.layout, "mass")) mass();
                else if (strIs(look.layout, "ball")) ball();
                else if (strIs(look.layout, "rosette")) rosette();
                else if (strIs(look.layout, "parallel")) parallel();
                else if (strIs(look.layout, "jackstraw")) jackstraw();
                else if (strIs(look.layout, "sheaves")) sheaves();
                else if (strIs(look.layout, "balls")) balls();
                else if (strIs(look.layout, "twin")) twin();
                else if (strIs(look.layout, "scepter")) scepter();
                else if (strIs(look.layout, "dendrite")) dendrite();
                else if (strIs(look.layout, "hopper")) hopper();
                else if (strIs(look.layout, "geode")) geode();
                else if (strIs(look.layout, "nodule")) nodule();
                else if (strIs(look.layout, "botryoid")) solidBotryoid();
                else if (strIs(look.layout, "solid")) {
                    if (strIs(look.form, "nugget")) solidNugget();
                    else solidDefault();
                }
                field_ = nullptr;
            }
        };

        /* geometry.js: build the raw mesh, then scale it to the recipe size and
           re-normalise the normals (Float32Array rounding at every store). */
        void mineralGeometry(const Recipe& p, const MineralLook& look, uint32_t seed,
                             std::vector<float>& positions,
                             std::vector<float>& normals,
                             std::vector<float>& uvs,
                             std::vector<uint32_t>& indices,
                             std::vector<LodGrid>& lodGrids) {
            MineralBuilder builder(p, look, seed);
            builder.build();
            const MinMesh& mesh = builder.mesh;

            positions.resize(mesh.pos.size());
            for (size_t i = 0; i < mesh.pos.size(); i++)
                positions[i] = f32(mesh.pos[i]);
            normals.resize(mesh.normal.size());
            for (size_t i = 0; i < mesh.normal.size(); i++)
                normals[i] = f32(mesh.normal[i]);
            uvs.resize(mesh.uv.size());
            for (size_t i = 0; i < mesh.uv.size(); i++) uvs[i] = f32(mesh.uv[i]);
            indices = mesh.index;
            lodGrids.clear();
            for (size_t i = 0; i + 2 < mesh.grids.size(); i += 3)
                lodGrids.push_back(
                    LodGrid{mesh.grids[i], mesh.grids[i + 1], mesh.grids[i + 2]});

            /* computeBoundingBox() */
            double bmin[3] = {positions[0], positions[1], positions[2]};
            double bmax[3] = {bmin[0], bmin[1], bmin[2]};
            for (size_t i = 0; i + 2 < positions.size(); i += 3) {
                for (int c = 0; c < 3; c++) {
                    bmin[c] = std::min<double>(bmin[c], positions[i + c]);
                    bmax[c] = std::max<double>(bmax[c], positions[i + c]);
                }
            }
            const double sizeX = bmax[0] - bmin[0];
            const double sizeY = bmax[1] - bmin[1];
            const double sizeZ = bmax[2] - bmin[2];
            const double centreX = (bmin[0] + bmax[0]) * 0.5;
            const double centreZ = (bmin[2] + bmax[2]) * 0.5;
            const double k = p.height / sizeY;
            const double sx = (k * p.width.value_or(1.0)) / look.naturalWidth;
            const double sz = (k * p.depth.value_or(1.0)) / look.naturalDepth;
            const double low = bmin[1];
            for (size_t i = 0; i + 2 < positions.size(); i += 3) {
                const double px = (static_cast<double>(positions[i]) - centreX) * sx;
                const double py =
                    std::max(0.0, (static_cast<double>(positions[i + 1]) - low) * k);
                const double pz = (static_cast<double>(positions[i + 2]) - centreZ) * sz;
                positions[i] = f32(px);
                positions[i + 1] = f32(py);
                positions[i + 2] = f32(pz);
                const double x = normals[i] / sx;
                const double y = normals[i + 1] / k;
                const double z = normals[i + 2] / sz;
                const double m = 1.0 / math::hypot3(x, y, z);
                normals[i] = f32(x * m);
                normals[i + 1] = f32(y * m);
                normals[i + 2] = f32(z * m);
            }
        }
    }  // namespace

    // ── rocks/minerals/surface.js shared fields ──────────────────────────────

    Outline makeOutline(uint32_t seed, double amount) {
        JsRandom rng(seed + 87u);
        Outline o;
        for (int i = 0; i < 5; i++)
            o.waves[i] = {(0.075 * amount) / (1.0 + 0.7 * i), static_cast<double>(i + 2),
                          rng() * 2.0 * kPi};
        return o;
    }

    double MoundField::operator()(double x, double y, double z, MoundOut& out) const {
        double best = 0.0, next = 0.0;
        out.id = 0.0;
        for (const Knob& k : knobs) {
            const double q = 1.0 - ((x - k.a) * (x - k.a) + (y - k.b) * (y - k.b) +
                                    (z - k.c) * (z - k.c)) /
                                      (k.size * k.size);
            if (q <= 0.0) continue;
            const double h = k.size * std::sqrt(q) * 0.72;
            if (h > best) {
                next = best;
                best = h;
                out.id = k.id;
                out.q = q;
                out.x = (x - k.a) / k.size;
                out.y = (y - k.b) / k.size;
                out.z = (z - k.c) / k.size;
            } else if (h > next) {
                next = h;
            }
        }
        out.height = best;
        out.crease = best ? math::jsClamp01((best - next) / (0.16 * high)) : 0.0;
        return best;
    }

    MoundField moundField(uint32_t seed, int count, double low, double high) {
        JsRandom rng(seed + 401u);
        MoundField mf;
        mf.high = high;
        mf.knobs.reserve(static_cast<size_t>(count));
        for (int i = 0; i < count; i++) {
            const double y = 1.0 - (2.0 * (i + 0.5)) / count;
            const double r = std::sqrt(1.0 - y * y);
            const double a = i * kGolden + 0.7 * rng();
            MoundField::Knob k;
            k.a = std::cos(a) * r;
            k.b = y + 0.1 * (rng() - 0.5);
            k.c = std::sin(a) * r;
            k.size = low + (high - low) * std::pow(rng(), 1.6);
            k.id = rng();
            mf.knobs.push_back(k);
        }
        return mf;
    }

    double NuggetField::operator()(double x, double y, double z, MoundOut& out) const {
        const double big = field->noise(x, y, z, 1.25);
        const double mid = field->noise(x + 3.0, y, z, 2.7);
        const double small = field->noise(x, y + 5.0, z, 6.0);
        const double dent = math::jsClamp01(-mid * 2.4 - 0.35);
        out.height = big * 0.3 + mid * 0.1 + small * 0.035 - 0.09 * dent;
        out.crease = math::jsClamp01(1.0 - 0.75 * dent + small * 0.5);
        return out.height;
    }

    // ── minerals/geometry.js mineralGeometry() + rock LOD path ───────────────

    void generateMineral(const Recipe& p, const MineralLook& look, uint32_t seed,
                         std::span<const double> lodFactors, Variant& out) {
        std::vector<float> positions, normals, uvs;
        std::vector<uint32_t> indices;
        std::vector<LodGrid> lodGrids;
        mineralGeometry(p, look, seed, positions, normals, uvs, indices, lodGrids);

        LodModel model;
        model.rock = true;
        model.wood = GridSource{positions.data(),
                                normals.data(),
                                uvs.data(),
                                nullptr,
                                static_cast<uint32_t>(positions.size() / 3u),
                                0u,
                                false};
        model.woodGrids = &lodGrids;
        model.leaves = 0;
        out.lods.clear();
        for (double factor : lodFactors) {
            const LodCounts counts = planGrids(model, factor);
            Lod lod;
            GridWriter bark(model.wood, counts.barkVertices, counts.barkTriangles, lod.bark,
                            true);
            GridWriter leaf(model.crown, counts.leafVertices, counts.leafTriangles, lod.leaf,
                            false);
            emitGrids(model, factor, bark, leaf);
            lod.leaf = Mesh{};
            out.lods.push_back(std::move(lod));
        }
        out.stats = MeshStats{};
        generateMineralMaps(p, look, seed, out);
    }

}  // namespace engine::proctree::detail

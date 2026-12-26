#include "procedural/tree/ProcThreeTreeInternal.h"

#include "procedural/tree/ProcThreeTreeNoise.h"
#include "procedural/tree/ProcThreeTreeRandom.h"

#include <cmath>
#include <cstring>
#include <functional>
#include <optional>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        constexpr double kPi = math::kPi;
        constexpr double kTau = kPi * 2.0;
        const double kTurn = kPi * (3.0 - std::sqrt(5.0));

        inline bool strIs(const char* a, const char* b) {
            return a && b && std::strcmp(a, b) == 0;
        }
        inline double sat(double x) { return math::jsMax(0.0, math::jsMin(1.0, x)); }
        inline double clamp01(double x) { return math::jsMin(1.0, math::jsMax(0.0, x)); }

        /* nature/brush.js helpers */
        inline math::Vec3 polar(double a, double r = 1.0, double y = 0.0) {
            return math::Vec3{std::cos(a) * r, y, std::sin(a) * r};
        }
        inline math::Vec3 shift(const math::Vec3& pt, const math::Vec3& dir, double s) {
            math::Vec3 o = pt;
            o.addScaledVector(dir, s);
            return o;
        }
        inline math::Vec3 mixVec(const math::Vec3& a, const math::Vec3& b, double t) {
            math::Vec3 o = a;
            o.lerp(b, t);
            return o;
        }
        inline math::Color shade(const math::Color& c, double x) {
            math::Color o = c;
            o.multiplyScalar(x);
            return o;
        }
        inline math::Color mixColor(const math::Color& a, const math::Color& b, double t) {
            math::Color o = a;
            o.lerp(b, t);
            return o;
        }
        inline math::Color colour(const char* hex) { return math::Color::fromHex(hex); }

        /* plants/surfaces.js frame(): orthonormal basis around an axis. */
        struct Frame {
            math::Vec3 u, v;
            explicit Frame(const math::Vec3& axis) {
                const math::Vec3 other = std::fabs(axis.x) < 0.9
                                             ? math::Vec3{1.0, 0.0, 0.0}
                                             : math::Vec3{0.0, 1.0, 0.0};
                math::Vec3 u0;
                u0.crossVectors(axis, other);
                u0.normalize();
                math::Vec3 v0;
                v0.crossVectors(axis, u0);
                u = u0;
                v = v0;
            }
            math::Vec3 operator()(double a) const {
                math::Vec3 p = u;
                p.multiplyScalar(std::cos(a));
                p.addScaledVector(v, std::sin(a));
                return p;
            }
        };

        /* grow.js Batch: float32 position/normal/uv + u32 index.  Vertex tint
           is not part of Mesh, but the paint functions still consume the RNG
           stream that produces it. */
        struct NatureBatch {
            std::vector<float> pos;
            std::vector<float> nor;
            std::vector<float> uv;
            std::vector<uint32_t> idx;
            uint32_t count = 0;
            uint32_t triangles = 0;

            void vertex(const math::Vec3& p, double u, double v) {
                pos.push_back(f32(p.x));
                pos.push_back(f32(p.y));
                pos.push_back(f32(p.z));
                nor.push_back(0.0f);
                nor.push_back(1.0f);
                nor.push_back(0.0f);
                uv.push_back(f32(u));
                uv.push_back(f32(v));
                count++;
            }
            void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
                idx.push_back(a);
                idx.push_back(b);
                idx.push_back(c);
                idx.push_back(a);
                idx.push_back(c);
                idx.push_back(d);
                triangles += 2u;
            }
        };

        /* three.js BufferGeometry.computeVertexNormals (indexed path) +
           normalizeNormals, with Float32Array storage rounding. */
        void computeVertexNormals(NatureBatch& src) {
            const uint32_t count = src.count;
            src.nor.assign(static_cast<size_t>(count) * 3u, 0.0f);
            const auto get = [&src](uint32_t i, math::Vec3& v) {
                v.x = src.pos[static_cast<size_t>(i) * 3u];
                v.y = src.pos[static_cast<size_t>(i) * 3u + 1u];
                v.z = src.pos[static_cast<size_t>(i) * 3u + 2u];
            };
            const auto normalAt = [&src](uint32_t i) {
                return math::Vec3{src.nor[static_cast<size_t>(i) * 3u],
                                  src.nor[static_cast<size_t>(i) * 3u + 1u],
                                  src.nor[static_cast<size_t>(i) * 3u + 2u]};
            };
            const auto storeNormal = [&src](uint32_t i, const math::Vec3& v) {
                src.nor[static_cast<size_t>(i) * 3u] = f32(v.x);
                src.nor[static_cast<size_t>(i) * 3u + 1u] = f32(v.y);
                src.nor[static_cast<size_t>(i) * 3u + 2u] = f32(v.z);
            };
            math::Vec3 pA, pB, pC, cb, ab;
            for (size_t i = 0; i < src.idx.size(); i += 3) {
                const uint32_t vA = src.idx[i];
                const uint32_t vB = src.idx[i + 1];
                const uint32_t vC = src.idx[i + 2];
                get(vA, pA);
                get(vB, pB);
                get(vC, pC);
                cb = pC;
                cb.sub(pB);
                ab = pA;
                ab.sub(pB);
                cb.cross(ab);
                const math::Vec3 nA = normalAt(vA);
                const math::Vec3 nB = normalAt(vB);
                const math::Vec3 nC = normalAt(vC);
                storeNormal(vA, {nA.x + cb.x, nA.y + cb.y, nA.z + cb.z});
                storeNormal(vB, {nB.x + cb.x, nB.y + cb.y, nB.z + cb.z});
                storeNormal(vC, {nC.x + cb.x, nC.y + cb.y, nC.z + cb.z});
            }
            for (uint32_t i = 0; i < count; i++) {
                math::Vec3 v = normalAt(i);
                v.normalize();
                storeNormal(i, v);
            }
        }

        /* ── nature/brush.js makeBrush() ────────────────────────────────────── */

        struct StemOptions {
            uint32_t rows = 1u;
            uint32_t cols = 0u;  // 0 -> close ? 7 : 5
            uint32_t tile = 0u;
            uint32_t minRows = 1u;
            uint32_t minCols = 3u;
            bool fine = false;
            bool flutter = false;
        };

        struct BeadOptions {
            math::Vec3 axis{0.0, 1.0, 0.0};
            uint32_t rows = 0u;  // 0 -> close ? 7 : 5
            uint32_t cols = 0u;  // 0 -> close ? 11 : 8
            double depth = 1.0;
            double angle = 0.0;
            uint32_t tile = 3u;
            bool fine = false;
            uint32_t minRows = 2u;
            uint32_t minCols = 4u;
        };

        struct BladeOptions {
            math::Vec3 axis{0.0, 1.0, 0.0};
            uint32_t rows = 0u;  // 0 -> broad ? (close ? 16 : 10) : close ? 12 : 7
            uint32_t cols = 0u;  // 0 -> broad ? (close ? 8 : 6) : close ? 6 : 4
            uint32_t tile = 1u;
            double arch = 0.0;
            double fold = 0.18;
            double power = 0.72;
            double flare = 0.0;
            double twist = 0.0;
            double ripple = 0.0;
            double curve = 0.0;
            bool fine = false;
            uint32_t minRows = 3u;
            uint32_t minCols = 2u;
            bool flutter = false;
        };

        math::Vec3 noSculpt(const math::Vec3& pt, const math::Vec3&, double, double,
                            const math::Vec3&, const math::Vec3&, const math::Vec3&) {
            return pt;
        }
        math::Color noPaint(double t, double, const math::Color& c, const math::Vec3&) {
            return shade(c, 0.78 + 0.26 * t);
        }

        struct NatureBrush {
            NatureBatch batch;
            std::vector<uint32_t> grids;  // rows, cols, flags triples
            std::vector<uint32_t> seams;
            const Recipe& p;
            const NatureSpec& m;
            JsRandom& rng;
            bool close = false;
            math::Color base;
            math::Color accent;
            double phase = 0.0;

            NatureBrush(const Recipe& p_, const NatureSpec& m_, JsRandom& rng_)
                : p(p_), m(m_), rng(rng_) {
                close = p.detail == Detail::Closeup;
                base = colour(p.leaf);
                accent = colour(p.tips);
                phase = rng() * kTau;
            }

            double random() { return rng() * 2.0 - 1.0; }
            math::Color varied(const math::Color& c, double k = 0.28) {
                return shade(c, 1.0 + random() * p.variation * k);
            }

            template <typename Sample>
            void patch(uint32_t rows, uint32_t cols, uint32_t tile, Sample&& sample,
                       bool wrap, uint32_t minRows, uint32_t minCols,
                       bool fine = false, bool flutter = false, bool wisp = false) {
                const uint32_t start = batch.count;
                const uint32_t flags = (fine ? 4096u : 0u) | (wrap ? 8192u : 0u) |
                                       (flutter ? kFlutterGrid : 0u) | (wisp ? kWispGrid : 0u);
                grids.push_back(rows);
                grids.push_back(cols);
                grids.push_back(minRows * 64u + minCols + flags);
                for (uint32_t j = 0; j <= rows; j++) {
                    const double t = static_cast<double>(j) / static_cast<double>(rows);
                    for (uint32_t i = 0; i <= cols; i++) {
                        const double u = static_cast<double>(i) / static_cast<double>(cols);
                        math::Vec3 pt;
                        math::Color c;
                        sample(wrap && i == cols ? 0.0 : u, t, j, i, pt, c);
                        const uint32_t k = batch.count;
                        batch.vertex(pt,
                                     (static_cast<double>(tile % 2u) + 0.024 + 0.952 * u) / 2.0,
                                     (static_cast<double>(tile >> 1u) + 0.024 + 0.952 * t) / 2.0);
                        if (j && i) batch.quad(k - cols - 2u, k - cols - 1u, k, k - 1u);
                    }
                    if (wrap) {
                        seams.push_back(start + j * (cols + 1u));
                        seams.push_back(start + j * (cols + 1u) + cols);
                    }
                }
            }

            template <typename PathFn, typename RadiusFn, typename SculptFn, typename PaintFn>
            void sweep(const PathFn& path, const RadiusFn& radius, const math::Color& c,
                       uint32_t rows, uint32_t cols, uint32_t tile,
                       SculptFn sculpt, PaintFn paint,
                       uint32_t minRows, uint32_t minCols, bool fine, bool flutter) {
                bool hasSide = false;
                math::Vec3 centre, axis, side, other;
                double r = 0.0;
                patch(rows, cols, tile,
                      [&](double u, double t, uint32_t /*j*/, uint32_t i,
                          math::Vec3& pt, math::Color& col) {
                          if (!i) {
                              centre = path(t);
                              axis = path(math::jsMin(1.0, t + 0.001));
                              axis.sub(path(math::jsMax(0.0, t - 0.001)));
                              axis.normalize();
                              if (axis.lengthSq() < 0.1) axis.set(0.0, 1.0, 0.0);
                              if (!hasSide || std::fabs(axis.dot(side)) > 0.998) {
                                  Frame f(axis);
                                  side = f(0.0);
                                  hasSide = true;
                              } else {
                                  side.addScaledVector(axis, -axis.dot(side));
                                  side.normalize();
                              }
                              other = axis;
                              other.cross(side);
                              r = radius(t);
                          }
                          const double a = u * kTau;
                          pt = shift(centre, side, std::cos(a) * r);
                          pt.addScaledVector(other, std::sin(a) * r);
                          const math::Vec3 point = sculpt(pt, centre, t, a, axis, side, other);
                          col = paint(t, a, c, point);
                          pt = point;
                      },
                      true, minRows, minCols, fine, flutter);
            }

            void stem(const math::Vec3& a, const math::Vec3& b, double r, double s,
                      const math::Color& c, const StemOptions& opt = {}) {
                const uint32_t cols = opt.cols ? opt.cols : (close ? 7u : 5u);
                sweep([&](double t) { return mixVec(a, b, t); },
                      [&](double t) { return r + (s - r) * t; },
                      c, opt.rows, cols, opt.tile, noSculpt, noPaint,
                      opt.minRows, opt.minCols, opt.fine, opt.flutter);
            }

            void bead(const math::Vec3& at, double w, double h, const math::Color& c,
                      const BeadOptions& opt = {}) {
                const uint32_t rows = opt.rows ? opt.rows : (close ? 7u : 5u);
                const uint32_t cols = opt.cols ? opt.cols : (close ? 11u : 8u);
                const Frame ring(opt.axis);
                patch(rows, cols, opt.tile,
                      [&](double u, double t, uint32_t, uint32_t, math::Vec3& pt, math::Color& col) {
                          const double a = u * kTau;
                          const double lat = kPi * (t - 0.5);
                          const double z = std::sin(lat);
                          const double r = w * math::jsMax(0.004, std::cos(lat));
                          pt = shift(at, opt.axis, h * z);
                          pt.addScaledVector(ring(opt.angle), std::cos(a) * r);
                          pt.addScaledVector(ring(opt.angle + kPi / 2.0), std::sin(a) * r * opt.depth);
                          col = shade(c, 0.79 + 0.31 * t);
                      },
                      true, opt.minRows, opt.minCols, opt.fine, false);
            }

            void blade(const math::Vec3& at, const math::Vec3& d, double length, double rise,
                       double width, const math::Color& c, const BladeOptions& opt) {
                const bool broad = width >= 0.044 && !opt.fine;
                const uint32_t rows = opt.rows ? opt.rows
                                               : (broad ? (close ? 16u : 10u) : close ? 12u : 7u);
                const uint32_t cols = opt.cols ? opt.cols
                                               : (broad ? (close ? 8u : 6u) : close ? 6u : 4u);
                math::Vec3 side = d;
                side.cross(opt.axis);
                side.normalize();
                math::Vec3 n = side;
                n.cross(d);
                n.normalize();
                const math::Color tint = varied(c, 0.2);
                auto path = [&](double t) {
                    math::Vec3 p = shift(at, d, length * t);
                    p.addScaledVector(opt.axis, rise * t + opt.arch * 4.0 * t * (1.0 - t));
                    p.addScaledVector(side, opt.curve * t * t);
                    return p;
                };
                patch(rows, cols, opt.tile,
                      [&](double u, double t, uint32_t, uint32_t, math::Vec3& pt, math::Color& col) {
                          const double x = u * 2.0 - 1.0;
                          const double b = std::fabs(x);
                          const double w = width *
                                           (0.012 + std::pow(math::jsMax(0.0, std::sin(kPi * t)), opt.power) *
                                                        (1.0 + opt.flare * (t - 0.5)));
                          pt = path(t);
                          pt.addScaledVector(side, x * w * std::cos(t * opt.twist));
                          pt.addScaledVector(n, w * (opt.fold * x * x + x * std::sin(t * opt.twist) +
                                                     opt.ripple * std::sin(17.0 * t + 5.0 * x) * b));
                          const double ridge = opt.tile == 1u && cols >= 6u
                                                   ? 0.11 * std::pow(1.0 - b, 12.0)
                                                   : 0.0;
                          col = shade(tint, (0.59 + 0.54 * std::sqrt(t)) *
                                                (1.0 - 0.095 * b + ridge +
                                                 0.05 * std::cos(7.0 * x + 6.0 * t)));
                      },
                      false, opt.minRows, opt.minCols, opt.fine, opt.flutter);
            }

            void bloom(const math::Vec3& at, double r, const math::Color& c,
                       uint32_t petals, uint32_t layers, double cup,
                       const math::Vec3& axis, bool small, bool flutter = false) {
                const Frame dir(axis);
                const math::Color heart = colour("#e9af32");
                const double point = 0.55;
                const double spread = 1.0;
                for (uint32_t l = 0; l < layers; l++) {
                    const double k = static_cast<double>(l) / static_cast<double>(layers);
                    const uint32_t n = static_cast<uint32_t>(math::jsMax(
                        3.0, math::jsRound(static_cast<double>(petals) * (1.0 - 0.35 * k))));
                    for (uint32_t i = 0; i < n; i++) {
                        const double a = phase +
                                         ((static_cast<double>(i) + 0.04 * random()) * kTau) /
                                             static_cast<double>(n) +
                                         static_cast<double>(l) * kTurn;
                        const double radius = r * (1.0 - 0.73 * k) * (0.97 + 0.055 * random());
                        const bool wide = n <= 6u && !small;
                        const double rise = (cup + 0.74 * k + 0.065 * random()) * r;
                        BladeOptions bo;
                        bo.axis = axis;
                        bo.tile = 2u;
                        bo.arch = r * (0.095 - 0.32 * k);
                        bo.fold = 0.33;
                        bo.power = point;
                        bo.flare = 0.37;
                        bo.twist = random() * 0.28;
                        bo.ripple = 0.055;
                        bo.cols = small ? 2u : wide ? (close ? 12u : 8u) : close ? 6u : 4u;
                        bo.rows = small ? 4u : wide ? (close ? 16u : 12u) : close ? 9u : 6u;
                        bo.flutter = flutter;
                        bo.fine = l >= 2u;
                        bo.minRows = 2u;
                        blade(shift(at, axis, k * r * 0.13), dir(a), radius * spread, rise,
                              radius * math::jsMin(0.67, 4.25 / static_cast<double>(n)),
                              shade(c, 1.0 - 0.28 * k), bo);
                    }
                }
                bead(shift(at, axis, r * (0.18 + 0.16 * cup)),
                     (r * 0.235) / (1.0 + 0.55 * cup), r * 0.18, heart,
                     BeadOptions{axis, 4u, 8u, 1.0, 0.0, 3u, false, 2u, 4u});
                bead(at, r * 0.09, r * 0.09, base,
                     BeadOptions{axis, 3u, 5u, 1.0, 0.0, 0u, true, 2u, 4u});
                if (close && !small && layers < 3u) {
                    for (uint32_t i = 0; i < 16u; i++) {
                        math::Vec3 pt = shift(at, dir(static_cast<double>(i) * kTurn),
                                              0.22 * r * std::sqrt(static_cast<double>(i) / 16.0));
                        pt.addScaledVector(axis, r * (0.34 + 0.1 * rng()));
                        bead(pt, r * 0.043, r * 0.061, varied(heart),
                             BeadOptions{math::Vec3{0.0, 1.0, 0.0}, 3u, 4u, 1.0, 0.0, 3u, true, 2u, 4u});
                    }
                }
            }

            std::vector<LodGrid> lodGrids() const {
                std::vector<LodGrid> out;
                out.reserve(grids.size() / 3u);
                for (size_t i = 0; i + 2u < grids.size(); i += 3u) {
                    out.push_back(LodGrid{grids[i] & 0xFFFFu, grids[i + 1u] & 0xFFFFu,
                                          grids[i + 2u] & 0xFFFFu});
                }
                return out;
            }

            /* nature/brush.js finish(): centre, scale to height, compute normals
               and weld the normals of wrapped seams. */
            void finish(Mesh& foliage) {
                const uint32_t count = batch.count;
                double minX = batch.pos[0], minY = batch.pos[1], minZ = batch.pos[2];
                double maxX = minX, maxY = minY, maxZ = minZ;
                for (uint32_t i = 0; i < count; i++) {
                    const double x = batch.pos[static_cast<size_t>(i) * 3u];
                    const double y = batch.pos[static_cast<size_t>(i) * 3u + 1u];
                    const double z = batch.pos[static_cast<size_t>(i) * 3u + 2u];
                    if (x < minX) minX = x;
                    if (y < minY) minY = y;
                    if (z < minZ) minZ = z;
                    if (x > maxX) maxX = x;
                    if (y > maxY) maxY = y;
                    if (z > maxZ) maxZ = z;
                }
                const double cy = minY;
                const double cx = (minX + maxX) / 2.0;
                const double cz = (minZ + maxZ) / 2.0;
                const double s = p.height / (maxY - minY);
                const double variantScale = strIs(p.variant, "compact")    ? 0.67
                                            : strIs(p.variant, "spreading") ? 1.42
                                                                            : 1.0;
                const double scale = s * p.spread * variantScale;
                for (uint32_t i = 0; i < count; i++) {
                    const double y =
                        (static_cast<double>(batch.pos[static_cast<size_t>(i) * 3u + 1u]) - cy) * s;
                    const double x =
                        (static_cast<double>(batch.pos[static_cast<size_t>(i) * 3u]) - cx) * scale +
                        y * p.lean;
                    const double z =
                        (static_cast<double>(batch.pos[static_cast<size_t>(i) * 3u + 2u]) - cz) * scale;
                    batch.pos[static_cast<size_t>(i) * 3u] = f32(x);
                    batch.pos[static_cast<size_t>(i) * 3u + 1u] = f32(y);
                    batch.pos[static_cast<size_t>(i) * 3u + 2u] = f32(z);
                }
                computeVertexNormals(batch);
                for (size_t i = 0; i + 1u < seams.size(); i += 2u) {
                    const uint32_t a = seams[i], b = seams[i + 1u];
                    math::Vec3 vec{batch.nor[static_cast<size_t>(a) * 3u],
                                   batch.nor[static_cast<size_t>(a) * 3u + 1u],
                                   batch.nor[static_cast<size_t>(a) * 3u + 2u]};
                    vec.add(math::Vec3{batch.nor[static_cast<size_t>(b) * 3u],
                                       batch.nor[static_cast<size_t>(b) * 3u + 1u],
                                       batch.nor[static_cast<size_t>(b) * 3u + 2u]});
                    vec.normalize();
                    batch.nor[static_cast<size_t>(a) * 3u] = f32(vec.x);
                    batch.nor[static_cast<size_t>(a) * 3u + 1u] = f32(vec.y);
                    batch.nor[static_cast<size_t>(a) * 3u + 2u] = f32(vec.z);
                    batch.nor[static_cast<size_t>(b) * 3u] = f32(vec.x);
                    batch.nor[static_cast<size_t>(b) * 3u + 1u] = f32(vec.y);
                    batch.nor[static_cast<size_t>(b) * 3u + 2u] = f32(vec.z);
                }
                foliage.positions = std::move(batch.pos);
                foliage.normals = std::move(batch.nor);
                foliage.uvs = std::move(batch.uv);
                foliage.indices = std::move(batch.idx);
            }
        };

        /* ── nature/organs.js ───────────────────────────────────────────────── */

        void needle(NatureBrush& b, const math::Vec3& at, const math::Vec3& dir,
                    double length, double width, const math::Color& c,
                    bool fine = true, const math::Vec3* across = nullptr) {
            math::Vec3 side;
            if (across) {
                side = *across;
            } else {
                side = dir;
                side.cross(math::Vec3{0.0, 1.0, 0.0});
            }
            if (side.lengthSq() < 1e-6) side.set(1.0, 0.0, 0.0);
            side.normalize();
            b.patch(1u, 1u, 0u,
                    [&](double u, double t, uint32_t, uint32_t, math::Vec3& pt, math::Color& col) {
                        pt = shift(at, dir, length * t);
                        pt.addScaledVector(side, (u - 0.5) * width * (1.0 - 0.92 * t));
                        col = shade(c, 0.86 + 0.3 * t);
                    },
                    false, 1u, 1u, fine, false);
        }

        void strand(NatureBrush& b, const std::function<math::Vec3(double)>& path,
                    double width, const math::Color& c, uint32_t rows = 3u,
                    bool fine = true, const math::Vec3& side = math::Vec3{0.0, 1.0, 0.0},
                    bool flutter = false) {
            math::Vec3 across = side;
            across.normalize();
            b.patch(rows, 1u, 3u,
                    [&](double u, double t, uint32_t, uint32_t, math::Vec3& pt, math::Color& col) {
                        pt = path(t);
                        pt.addScaledVector(across, (u - 0.5) * width * (1.0 - 0.75 * t));
                        col = shade(c, 0.86 + 0.22 * t);
                    },
                    false,
                    static_cast<uint32_t>(math::jsMin(2.0, static_cast<double>(rows))), 1u,
                    fine, flutter);
        }

        struct CrestPoint {
            math::Vec3 pt;
            math::Vec3 o;
        };

        struct PleatOptions {
            uint32_t ribs = 0u;
            double depth = 0.2;
            uint32_t rows = 24u;
            math::Color ridge;
            double tint = 0.3;
            uint32_t minRows = 10u;
            std::function<math::Color(double, const math::Color&)> tone;
        };

        std::vector<std::vector<CrestPoint>> pleated(
            NatureBrush& b,
            const std::function<math::Vec3(double)>& path,
            const std::function<double(double)>& radius,
            const math::Color& c,
            const PleatOptions& opt) {
            const uint32_t ribs = opt.ribs;
            std::vector<std::vector<CrestPoint>> lines(ribs);
            const uint32_t step = b.close ? 2u : 1u;
            const uint32_t rows =
                b.close ? static_cast<uint32_t>(math::jsRound(static_cast<double>(opt.rows) * 1.5))
                        : opt.rows;
            const uint32_t cols = ribs * 2u * step;
            b.sweep(path, radius, c, rows, cols, 3u,
                    [&](const math::Vec3& pt, const math::Vec3& o, double /*t*/, double a,
                        const math::Vec3&, const math::Vec3&, const math::Vec3&) -> math::Vec3 {
                        const double phase = (a * static_cast<double>(ribs)) / kTau;
                        const double valley =
                            1.0 - std::fabs(2.0 * (phase - std::floor(phase)) - 1.0);
                        math::Vec3 point = mixVec(pt, o, opt.depth * std::pow(valley, 0.8));
                        const double k = math::jsRound(phase);
                        if (k < static_cast<double>(ribs) && std::fabs(phase - k) < 0.001) {
                            lines[static_cast<size_t>(k)].push_back({point, o});
                        }
                        return point;
                    },
                    [&](double t, double a, const math::Color& cc, const math::Vec3&) -> math::Color {
                        const double phase = (a * static_cast<double>(ribs)) / kTau;
                        const double valley =
                            1.0 - std::fabs(2.0 * (phase - std::floor(phase)) - 1.0);
                        const math::Color body = mixColor(cc, opt.ridge, opt.tint * (1.0 - valley));
                        return shade(opt.tone ? opt.tone(t, body) : body, 1.06 - 0.4 * valley);
                    },
                    opt.minRows, 9u, false, false);
            return lines;
        }

        struct Areole {
            math::Vec3 pt, out, along, side;
            double t = 0.0;
            uint32_t k = 0u, j = 0u;
        };

        void areoles(const std::vector<std::vector<CrestPoint>>& lines, uint32_t tiers,
                     const std::function<void(const Areole&)>& visit,
                     double from = 0.03, double to = 0.985) {
            for (uint32_t k = 0; k < lines.size(); k++) {
                const std::vector<CrestPoint>& line = lines[k];
                for (uint32_t j = 0; j < tiers; j++) {
                    const double t =
                        from + ((to - from) * (static_cast<double>(j) +
                                               0.5 * static_cast<double>(k % 2u))) /
                                   static_cast<double>(tiers);
                    const double x = t * static_cast<double>(line.size() - 1u);
                    const double fi = std::floor(x);
                    const size_t i = static_cast<size_t>(
                        math::jsMin(static_cast<double>(line.size() - 2u), fi));
                    math::Vec3 pt = mixVec(line[i].pt, line[i + 1u].pt, x - fi);
                    math::Vec3 out = pt;
                    out.sub(mixVec(line[i].o, line[i + 1u].o, x - fi));
                    if (out.lengthSq() < 1e-9) continue;
                    math::Vec3 along = line[i + 1u].pt;
                    along.sub(line[i].pt);
                    along.normalize();
                    out.addScaledVector(along, -out.dot(along));
                    out.normalize();
                    math::Vec3 side = along;
                    side.cross(out);
                    side.normalize();
                    visit(Areole{pt, out, along, side, t, k, j});
                }
            }
        }

        void spines(NatureBrush& b, const Areole& a, uint32_t n, double length, double width,
                    const math::Color& c, double lean = 0.5, double spin = 0.4,
                    bool fine = true) {
            for (uint32_t i = 0; i < n; i++) {
                const double q = spin +
                                 (static_cast<double>(i) * kTau) / static_cast<double>(n) +
                                 static_cast<double>(a.k) * 0.7 + 0.5 * b.random();
                math::Vec3 dir = a.along;
                dir.multiplyScalar(std::cos(q));
                dir.addScaledVector(a.side, std::sin(q));
                dir.addScaledVector(a.out, lean * (0.7 + 0.6 * b.rng()));
                dir.normalize();
                math::Vec3 across = dir;
                across.cross(a.out);
                const double len = length * (0.72 + 0.5 * b.rng());
                const math::Color col = b.varied(c, 0.5);
                needle(b, a.pt, dir, len, width, col, fine, &across);
            }
        }

        struct CorollaOptions {
            math::Vec3 axis{0.0, 1.0, 0.0};
            uint32_t petals = 5u;
            uint32_t layers = 1u;
            double cup = 0.3;
            double width = 0.42;
            double blunt = 5.0;
            double waist = 0.62;
            bool hasThroat = false;
            math::Color throat;
            double curl = 0.12;
            uint32_t rows = 6u;
            uint32_t cols = 4u;
            double fold = 0.12;
            double inner = 0.62;
            double start = 0.02;
            double ruffle = 0.0;
            double square = 0.0;
            double dome = 0.0;
            double bowl = 0.0;
            bool hasSpin = false;
            double spin = 0.0;
            bool hasEye = false;
            math::Color eye;
            bool fine = false;
            bool flutter = false;
        };

        void corolla(NatureBrush& b, const math::Vec3& at, double r, const math::Color& c,
                     const CorollaOptions& opt) {
            const Frame dir(opt.axis);
            const math::Color throat = opt.hasThroat ? opt.throat : shade(c, 0.8);
            const double spin = opt.hasSpin ? opt.spin : b.phase;
            for (uint32_t l = 0; l < opt.layers; l++) {
                const double k = opt.layers > 1u
                                     ? static_cast<double>(l) /
                                           static_cast<double>(opt.layers - 1u)
                                     : 0.0;
                const uint32_t n = static_cast<uint32_t>(math::jsMax(
                    3.0, math::jsRound(static_cast<double>(opt.petals) * (1.0 - 0.35 * k))));
                const double size = r * (1.0 - (1.0 - opt.inner) * k);
                for (uint32_t i = 0; i < n; i++) {
                    const double a = spin +
                                     ((static_cast<double>(i) +
                                       static_cast<double>(l % 2u) * 0.5 + 0.06 * b.random()) *
                                      kTau) /
                                         static_cast<double>(n) +
                                     static_cast<double>(l) * 0.13;
                    const math::Vec3 out = dir(a);
                    const math::Vec3 side = dir(a + kPi / 2.0);
                    const double lift = opt.cup + k * (1.25 - 0.55 * opt.cup);
                    const math::Color tint = b.varied(c, 0.14);
                    const double reach = size / std::sqrt(1.0 + 0.55 * lift * lift);
                    b.patch(
                        opt.rows, opt.cols, 2u,
                        [&](double u, double t, uint32_t, uint32_t, math::Vec3& pt,
                            math::Color& col) {
                            const double x = 2.0 * u - 1.0;
                            const double w =
                                size * opt.width *
                                (0.06 + std::pow(t, opt.waist) *
                                            math::jsMax(opt.square,
                                                        std::sqrt(math::jsMax(
                                                            0.0, 1.0 - std::pow(t, opt.blunt)))) *
                                            1.12);
                            const double z =
                                size * (lift * (std::pow(t, 0.75 + opt.bowl) -
                                                opt.curl * 1.6 * std::pow(t, 3.0)) +
                                        opt.fold * x * x * (0.4 + w / size));
                            const double wave = opt.ruffle * size * t * t *
                                                std::sin(9.0 * x + 7.0 * t +
                                                         static_cast<double>(i) * 2.1) *
                                                std::fabs(x);
                            pt = shift(at, out,
                                       opt.start * r +
                                           reach *
                                               (t + (std::sin(t * kPi * 0.6) - t) *
                                                        math::jsMin(1.0, opt.bowl)) *
                                               (1.0 - (0.1 + 0.12 * opt.bowl) * x * x * t));
                            pt.addScaledVector(side, x * w);
                            pt.addScaledVector(opt.axis,
                                               z + wave +
                                                   (static_cast<double>(l) * 0.015 +
                                                    opt.dome * k) *
                                                       r);
                            col = shade(mixColor(throat, tint, clamp01(t * 3.2 - 0.12)),
                                        0.94 + 0.12 * t - 0.05 * x * x);
                        },
                        false, 2u, 2u,
                        opt.fine || (l > 0u && l < opt.layers - 1u && i % 2u == 1u),
                        opt.flutter);
                }
            }
            if (opt.hasEye) {
                b.bead(shift(at, opt.axis, r * (0.05 + 0.1 * opt.cup)), r * 0.13, r * 0.13,
                       opt.eye, BeadOptions{opt.axis, 4u, 6u, 1.0, 0.0, 3u,
                                                         false, 2u, 4u});
            }
        }

        struct TrumpetOptions {
            double flare = 1.6;
            double lobes = 5.0;
            double sag = 0.0;
            uint32_t rows = 6u;
            uint32_t cols = 10u;
            double cut = 0.5;
            bool hasTip = false;
            math::Color tip;
            double waist = 0.62;
        };

        void trumpet(NatureBrush& b, const math::Vec3& at, const math::Vec3& dir,
                     double length, double r, const math::Color& c,
                     const TrumpetOptions& opt) {
            const double mouth = 0.7;
            const math::Color tip = opt.hasTip ? opt.tip : c;
            b.sweep(
                [&](double t) {
                    math::Vec3 p = shift(at, dir, length * t);
                    p.addScaledVector(math::Vec3{0.0, 1.0, 0.0}, -opt.sag * length * t * t);
                    return p;
                },
                [&](double t) {
                    return r * (0.3 +
                                opt.waist * std::sin(math::jsMin(1.0, t * 1.7) * kPi * 0.5) +
                                (opt.flare - 0.9) *
                                    std::pow(clamp01((t - mouth) / (1.0 - mouth)), 1.6));
                },
                c, opt.rows, opt.cols, 2u,
                [&](const math::Vec3& pt, const math::Vec3&, double t, double a,
                    const math::Vec3&, const math::Vec3&, const math::Vec3&) -> math::Vec3 {
                    math::Vec3 p = pt;
                    p.addScaledVector(dir,
                                      opt.cut * r * std::cos(opt.lobes * a) *
                                          clamp01((t - mouth) / (1.0 - mouth)));
                    return p;
                },
                [&](double t, double, const math::Color& col, const math::Vec3&) -> math::Color {
                    return shade(mixColor(col, tip, clamp01(t * 3.0 - 1.6)), 0.86 + 0.2 * t);
                },
                3u, 5u, false, false);
        }

        /* ── nature/arid.js cactus() ────────────────────────────────────────── */

        void globe(NatureBrush& b);
        void cushion(NatureBrush& b);
        void columnar(NatureBrush& b);

        void cactus(NatureBrush& b) {
            const NatureSpec& m = b.m;
            const char* f = m.form;
            const double w = m.width;
            const math::Color straw = colour("#eed499");

            if (strIs(f, "pear") || strIs(f, "ears") || strIs(f, "beavertail") ||
                strIs(f, "galapageia")) {
                const bool woody = strIs(f, "galapageia");
                const bool flowers = strIs(f, "beavertail");
                const bool ears = strIs(f, "ears");
                std::function<void(const math::Vec3&, double, double, double, uint32_t)> pad;
                pad = [&](const math::Vec3& pt, double a, double tilt, double size,
                          uint32_t depth) {
                    const math::Vec3 axis = polar(a, std::sin(tilt), std::cos(tilt));
                    const math::Vec3 side = polar(a, std::cos(tilt), -std::sin(tilt));
                    const math::Vec3 face = polar(a + kPi / 2.0);
                    const double radius = w * size;
                    const double h = (flowers ? 0.29 : 0.245) * size;
                    const math::Color c = b.varied(b.base);
                    const math::Vec3 center = shift(pt, axis, h * 0.82);
                    auto surface = [&](double t, double u) {
                        const double z = std::sin(t);
                        const double r = radius * std::cos(t) * (1.0 + 0.17 * z);
                        math::Vec3 p = shift(center, axis, h * z);
                        p.addScaledVector(side, r * std::cos(u));
                        p.addScaledVector(face, r * 0.235 * std::sin(u));
                        return p;
                    };
                    b.patch(b.close ? 20u : 12u, b.close ? 28u : 16u, 3u,
                            [&](double u, double t, uint32_t, uint32_t, math::Vec3& out,
                                math::Color& col) {
                                out = surface((t - 0.5) * 3.135, u * kTau);
                                col = shade(c, 0.74 + 0.42 * t);
                            },
                            true, 5u, 6u, false, false);
                    if (ears) {
                        const math::Color gold = colour("#f0cf62");
                        for (int j = -6; j <= 6; j++) {
                            for (int k = 0; k < 18; k++) {
                                const double theta =
                                    ((static_cast<double>(k) +
                                      0.5 * static_cast<double>(j & 1)) *
                                     kTau) /
                                    18.0;
                                const math::Vec3 at = surface(static_cast<double>(j) * 0.2, theta);
                                const double sgn = std::sin(theta);
                                const double sg = sgn > 0.0 ? 1.0 : (sgn < 0.0 ? -1.0 : 1.0);
                                math::Vec3 out = face;
                                out.multiplyScalar(sg);
                                out.addScaledVector(side, 0.5 * std::cos(theta));
                                out.normalize();
                                for (int i = 0; i < (b.close ? 5 : 3); i++) {
                                    const double q = static_cast<double>(i) * 2.1 +
                                                     static_cast<double>(k) +
                                                     static_cast<double>(j);
                                    math::Vec3 dir = out;
                                    dir.addScaledVector(side, 0.75 * std::cos(q));
                                    dir.addScaledVector(axis, 0.75 * std::sin(q));
                                    dir.normalize();
                                    const math::Color col = b.varied(gold);
                                    needle(b, shift(at, dir, -radius * 0.012), dir,
                                           radius * 0.12, radius * 0.085, col, i > 0);
                                }
                            }
                        }
                    } else {
                        for (int j = -3; j <= 3; j++) {
                            for (int k = 0; k < 10; k++) {
                                const double theta =
                                    ((static_cast<double>(k) +
                                      0.5 * static_cast<double>(j & 1)) *
                                     kTau) /
                                    10.0;
                                const math::Vec3 at =
                                    surface(static_cast<double>(j) * 0.318, theta);
                                b.bead(at, radius * 0.028, radius * 0.038, straw,
                                       BeadOptions{
                                           math::Vec3{0.0, 1.0, 0.0}, 3u, 4u, 1.0, 0.0, 3u,
                                           true, 2u, 4u});
                            }
                        }
                    }
                    if (depth) {
                        for (int sign : {-1, 1}) {
                            if (depth == 1u && b.rng() < 0.3) continue;
                            const double surfT = 0.91 + b.rng() * 0.2;
                            const double aArg = a + b.random() * 0.58;
                            const double tiltArg =
                                tilt * 0.49 +
                                static_cast<double>(sign) * (0.36 + 0.34 * b.rng());
                            pad(surface(surfT, sign == 1 ? 0.0 : kPi), aArg, tiltArg,
                                size * 0.79, depth - 1u);
                        }
                    } else if (woody) {
                        if (b.rng() < 0.38) {
                            b.bloom(surface(1.49, 0.0), radius * 0.384, b.accent, 9u, 1u,
                                    0.617, axis, true);
                        }
                    } else if (flowers || (!ears && b.rng() > 0.33)) {
                        const math::Vec3 head = surface(1.48, 0.0);
                        if (flowers) {
                            b.bloom(head, radius * 0.7, b.accent, 10u, 2u, 0.53, axis, false);
                        } else {
                            b.bead(head, radius * 0.26, radius * 0.43, b.accent,
                                   BeadOptions{
                                       axis, b.close ? 7u : 5u, b.close ? 11u : 8u, 1.0,
                                       0.0, 3u, false, 2u, 4u});
                        }
                    }
                };
                for (uint32_t i = 0; i < (ears ? 1u : 3u); i++) {
                    pad(math::Vec3{0.0, 0.0, 0.0}, b.phase + static_cast<double>(i) * kTurn,
                        i ? 0.76 : 0.05, 1.0 - static_cast<double>(i) * 0.11,
                        ears ? 2u : flowers ? 1u : 2u);
                }
                return;
            }
            if (strIs(f, "barrel") || strIs(f, "fishhook") || strIs(f, "globose") ||
                strIs(f, "melocactus")) {
                globe(b);
                return;
            }
            if (strIs(f, "finger")) {
                cushion(b);
                return;
            }
            columnar(b);
        }

        /* ── nature/arid.js globe() ─────────────────────────────────────────── */

        void globe(NatureBrush& b) {
            const NatureSpec& m = b.m;
            const char* f = m.form;
            const double w = m.width;
            const uint32_t ribs = static_cast<uint32_t>(m.count);
            const bool golden = strIs(f, "barrel");
            const bool hooked = strIs(f, "fishhook");
            const bool lily = strIs(f, "globose");
            const bool melo = strIs(f, "melocactus");
            const double body = lily ? 0.72 : 1.0;
            auto path = [&](double t) {
                return math::Vec3{0.0, body * (0.5 - 0.5 * std::cos(t * kPi)), 0.0};
            };
            const math::Color spine =
                colour(golden ? "#f6cd4b" : hooked ? "#b5533a" : lily ? "#a5825a" : "#c9a273");
            const math::Color pale =
                colour(golden ? "#ffe9a0" : hooked ? "#d9b08c" : "#e8dcc0");
            auto radius = [&](double t) {
                return w * std::pow(math::jsMax(0.02, std::sin(kPi * t)), 0.66);
            };
            PleatOptions po;
            po.ribs = ribs;
            po.depth = golden ? 0.17 : lily ? 0.13 : 0.2;
            po.rows = golden ? 22u : 24u;
            po.ridge = mixColor(b.base, pale, golden ? 0.75 : 0.35);
            po.tint = 0.7;
            po.tone = [](double t, const math::Color& c) { return shade(c, 0.78 + 0.34 * t); };
            auto lines = pleated(b, path, radius, b.varied(b.base), po);
            const double width = w * (golden ? 0.022 : 0.017);
            areoles(
                lines, golden ? 16u : hooked ? 13u : 11u,
                [&](const Areole& a) {
                    if (golden) {
                        const double long_ = w * (0.2 + 0.06 * a.t);
                        spines(b, a, b.close ? 11u : 8u, long_, width, spine, 0.55,
                               static_cast<double>(a.j), true);
                        math::Vec3 dir = a.out;
                        dir.addScaledVector(a.along, -0.45);
                        dir.normalize();
                        needle(b, a.pt, dir, long_ * 1.15, width * 1.4, pale, false, &a.side);
                    } else if (hooked) {
                        spines(b, a, b.close ? 10u : 6u, w * 0.17, width * 0.8, pale, 0.35,
                               static_cast<double>(a.j), true);
                        const double reach = w * (0.24 + 0.05 * b.random());
                        const math::Color col = b.varied(spine);
                        strand(b,
                               [&](double t) {
                                   math::Vec3 p = shift(a.pt, a.out, reach * std::sin(t * 2.3));
                                   p.addScaledVector(a.along,
                                                     reach * (0.38 * t - 0.62 * std::pow(t, 4.0)));
                                   return p;
                               },
                               w * 0.034, col, 4u, false, a.side, false);
                    } else {
                        spines(b, a, b.close ? 9u : lily ? 5u : 6u,
                               w * (lily ? 0.09 : 0.2), width * (lily ? 0.8 : 1.25), spine,
                               0.6, static_cast<double>(a.j), true);
                    }
                },
                0.1, lily ? 0.92 : 0.955);
            if (melo) {
                const math::Color wool = colour("#efe3d2");
                const double top = 0.95, h = 0.3;
                b.sweep(
                    [&](double t) {
                        return math::Vec3{0.0, top + h * (t < 0.7 ? t / 0.7 : 1.0), 0.0};
                    },
                    [&](double t) {
                        return w * 0.42 *
                               (t < 0.7 ? 1.0
                                        : std::sqrt(math::jsMax(
                                              0.0004,
                                              1.0 - std::pow((t - 0.7) / 0.3, 2.0))));
                    },
                    wool, 10u, 20u, 3u, noSculpt,
                    [&](double t, double a, const math::Color& c, const math::Vec3&) {
                        return shade(mixColor(c, b.accent,
                                              0.18 + 0.2 * (0.5 + 0.5 * std::sin(9.0 * a + 23.0 * t))),
                                     0.74 + 0.3 * t);
                    },
                    6u, 10u, false, false);
                for (uint32_t i = 0; i < 420u; i++) {
                    const double t = static_cast<double>(i) / 420.0;
                    const double a = static_cast<double>(i) * kTurn;
                    const bool side = t < 0.62;
                    const math::Vec3 pt =
                        side ? polar(a, w * 0.415, top + h * (t / 0.62))
                             : polar(a, w * 0.41 * std::sqrt((t - 0.62) / 0.38), top + h);
                    math::Vec3 dir =
                        side ? polar(a, 0.9, 0.55)
                             : polar(a, 0.5 * std::sqrt((t - 0.62) / 0.38), 1.0);
                    dir.normalize();
                    const double len = w * (0.075 + 0.04 * b.rng());
                    const math::Color col = b.varied(
                        mixColor(b.accent, colour("#8e3a26"), b.rng() * 0.6));
                    needle(b, pt, dir, len, w * 0.02, col, i % 3u != 0u);
                }
                for (uint32_t i = 0; i < 9u; i++) {
                    const double a = b.phase + static_cast<double>(i) * kTurn;
                    const math::Vec3 at =
                        polar(a, w * 0.3 * std::sqrt((static_cast<double>(i) + 0.5) / 9.0),
                              top + h * 0.98);
                    math::Vec3 dir = polar(a, 0.25, 1.0);
                    dir.normalize();
                    TrumpetOptions to;
                    to.rows = 4u;
                    to.cols = 6u;
                    trumpet(b, at, dir, w * 0.17, w * 0.035, colour("#e85a94"), to);
                }
                return;
            }
            if (golden || hooked) {
                const math::Color felt = golden ? pale : colour("#e3c79f");
                for (uint32_t i = 0; i < 90u; i++) {
                    const double r = std::sqrt(static_cast<double>(i) / 90.0);
                    const double a = static_cast<double>(i) * kTurn;
                    math::Vec3 dir = polar(a, 0.75 * r, 1.0);
                    dir.normalize();
                    const math::Color col = b.varied(felt);
                    needle(b, polar(a, w * 0.24 * r, 1.0 - 0.012 * r), dir, w * 0.1,
                           w * 0.045, col, i % 2u == 1u);
                }
            }
            if (golden) return;
            for (uint32_t i = 0; i < (lily ? 3u : 7u); i++) {
                const double a =
                    static_cast<double>(i) * (lily ? 2.2 : kTurn) + b.phase;
                if (lily) {
                    const math::Vec3 from = polar(a, 0.66 * w, 0.52);
                    const math::Vec3 lean = polar(a);
                    auto tube = [&](double t) {
                        math::Vec3 p = shift(from, lean, w * (0.62 * t + 0.1 * std::sin(t * kPi)));
                        p.addScaledVector(math::Vec3{0.0, 1.0, 0.0},
                                          (0.44 - static_cast<double>(i) * 0.05) *
                                              std::pow(t, 1.25));
                        return p;
                    };
                    const math::Vec3 end = tube(1.0);
                    math::Vec3 axis = end;
                    axis.sub(tube(0.9));
                    axis.normalize();
                    const math::Color skin = mixColor(colour("#7d8257"), b.accent, 0.12);
                    b.sweep(
                        tube,
                        [&](double t) { return w * (0.062 + 0.07 * std::pow(t, 2.2)); },
                        skin, 8u, 8u, 3u, noSculpt,
                        [&](double t, double, const math::Color& c, const math::Vec3&) {
                            return shade(mixColor(c, b.accent, 0.6 * std::pow(t, 3.0)),
                                         0.86 + 0.2 * t);
                        },
                        4u, 3u, false, false);
                    for (uint32_t k = 0; k < 26u; k++) {
                        const double t = 0.08 + (0.84 * static_cast<double>(k)) / 26.0;
                        const double q = static_cast<double>(k) * kTurn;
                        math::Vec3 out = polar(q, 1.0, 0.35);
                        out.normalize();
                        math::Vec3 dir = out;
                        dir.addScaledVector(axis, 0.8);
                        dir.normalize();
                        const math::Color col = b.varied(colour("#a89a7c"));
                        needle(b, shift(tube(t), out, w * (0.055 + 0.07 * std::pow(t, 2.2))),
                               dir, w * 0.09, w * 0.03, col);
                    }
                    CorollaOptions co;
                    co.axis = axis;
                    co.petals = 12u;
                    co.layers = 2u;
                    co.cup = 0.42;
                    co.inner = 0.78;
                    co.width = 0.2;
                    co.blunt = 2.2;
                    co.hasThroat = true;
                    co.throat = colour("#fff1ee");
                    co.curl = 0.3;
                    corolla(b, shift(end, axis, -0.03 * w), w * 0.5, b.accent, co);
                    for (uint32_t k = 0; k < 12u; k++) {
                        math::Vec3 dir = axis;
                        dir.addScaledVector(polar(static_cast<double>(k) * kTurn), 0.24);
                        dir.normalize();
                        needle(b, end, dir, w * 0.2, w * 0.022, colour("#f4e07a"));
                    }
                } else {
                    const math::Vec3 at = polar(a, w * 0.3, 0.965);
                    math::Vec3 axis = polar(a, 0.35, 1.0);
                    axis.normalize();
                    CorollaOptions co;
                    co.axis = axis;
                    co.petals = 11u;
                    co.layers = 2u;
                    co.cup = 0.9;
                    co.inner = 0.75;
                    co.width = 0.24;
                    co.blunt = 2.4;
                    co.hasThroat = true;
                    co.throat = colour("#a3301c");
                    corolla(b, at, w * 0.2, b.accent, co);
                }
            }
        }

        /* ── nature/arid.js cushion() ───────────────────────────────────────── */

        void cushion(NatureBrush& b) {
            const NatureSpec& m = b.m;
            const double w = m.width;
            const uint32_t count = static_cast<uint32_t>(m.count);
            const uint32_t ribs = 9u;
            for (uint32_t i = 0; i < count; i++) {
                const double a = static_cast<double>(i) * kTurn + b.phase;
                const double reach = std::sqrt(static_cast<double>(i) / static_cast<double>(count));
                const double h = i ? 0.99 - reach * 0.53 + b.random() * 0.188 : 1.0;
                const double r = w * (1.0 + 0.17 * b.random());
                const math::Color c = b.varied(b.base);
                auto path = [&](double t) {
                    return polar(a, reach * (w * std::sqrt(static_cast<double>(count)) * 0.91 +
                                             t * 0.32) +
                                        0.026 * t * t,
                                 h * t);
                };
                auto rad = [&](double t) {
                    return r * (0.91 + 0.09 * std::sin(kPi * t)) *
                           std::sqrt(math::jsMax(
                               0.0003, 1.0 - std::pow(clamp01((t - 0.903) / 0.097), 2.0)));
                };
                auto parameter = [&](double t) {
                    return t < 0.8 ? (t * 0.903) / 0.8
                                   : 0.903 + 0.097 * std::sin((t - 0.8) * kPi * 2.5);
                };
                b.sweep(
                    [&](double t) { return path(parameter(t)); },
                    [&](double t) { return rad(parameter(t)); }, c,
                    b.close ? 46u : 29u, ribs * (b.close ? 4u : 3u), 0u,
                    [&](const math::Vec3& pt, const math::Vec3& o, double, double a2,
                        const math::Vec3&, const math::Vec3&, const math::Vec3&) {
                        return mixVec(o, pt, 0.938 + 0.073 * std::cos(ribs * a2));
                    },
                    [&](double t, double a2, const math::Color& cc, const math::Vec3&) {
                        return shade(cc, 0.81 + 0.24 * t + 0.15 * std::cos(ribs * a2));
                    },
                    15u, 9u, false, false);
                for (uint32_t j = 1; j < 16u; j++) {
                    for (uint32_t k = 0; k < ribs; k++) {
                        const double t = (static_cast<double>(j) +
                                          0.4 * static_cast<double>(k % 2u)) /
                                         16.0;
                        const double a2 = (kTau * static_cast<double>(k)) /
                                          static_cast<double>(ribs);
                        math::Vec3 pos = path(t);
                        pos.addScaledVector(polar(a2), rad(t));
                        const math::Vec3 side = polar(a2 + kPi / 2.0);
                        const math::Vec3 out = polar(a2);
                        const double radius = r * (0.35 + 0.11 * b.rng());
                        for (uint32_t z = 0; z < (b.close ? 12u : 7u); z++) {
                            const double q = static_cast<double>(z) * kTurn +
                                             static_cast<double>(j);
                            math::Vec3 dir = polar(a2 + kPi / 2.0, std::cos(q), std::sin(q));
                            dir.addScaledVector(out, 0.36);
                            math::Vec3 normal = side;
                            normal.multiplyScalar(-std::sin(q));
                            normal.addScaledVector(math::Vec3{0.0, 1.0, 0.0}, std::cos(q));
                            b.patch(
                                1u, 1u, 0u,
                                [&](double x, double y, uint32_t, uint32_t, math::Vec3& pt,
                                    math::Color& col) {
                                    pt = shift(pos, dir, y * radius);
                                    pt.addScaledVector(normal,
                                                       (x - 0.5) * radius * (0.21 - 0.2 * y));
                                    col = shade(b.accent, 0.78 + y * 0.86);
                                },
                                false, 1u, 1u, true, false);
                        }
                    }
                }
            }
        }

        /* ── nature/arid.js columnar() ──────────────────────────────────────── */

        struct Coat {
            uint32_t ribs;
            double depth;
            double tiers;
            double stars;
            double reach;
            const char* hex;
            const char* ridgeHex;
        };

        const Coat* coatOf(const char* f) {
            static const Coat coats[] = {
                {15u, 0.2, 17.0, 4.0, 0.34, "#b9a07c", "#b7ae83"},   // saguaro
                {13u, 0.2, 13.0, 2.0, 0.42, "#4a3a2c", "#8f8a62"},   // pipe
                {8u, 0.32, 13.0, 3.0, 0.5, "#6e5a48", "#a4ad8c"},    // cereus
                {16u, 0.12, 15.0, 0.0, 0.0, "#ece8df", "#cfd0c2"},   // wool
                {18u, 0.1, 17.0, 4.0, 0.8, "#fbfaf2", "#e3e5da"},    // torch
                {6u, 0.42, 16.0, 5.0, 0.75, "#a3854f", "#9aa06c"},   // mandacaru
                {9u, 0.28, 16.0, 5.0, 0.55, "#e2b04a", "#d9d0a0"},   // pachycladus
                {14u, 0.2, 13.0, 3.0, 0.4, "#5d4a34", "#a9a878"},    // thouarsii
                {14u, 0.16, 16.0, 5.0, 0.62, "#e6c574", "#c9a457"},  // nesioticus
            };
            static const char* names[] = {"saguaro", "pipe", "cereus", "wool", "torch",
                                          "mandacaru", "pachycladus", "thouarsii",
                                          "nesioticus"};
            for (int i = 0; i < 9; i++) {
                if (strIs(f, names[i])) return &coats[i];
            }
            return nullptr;
        }

        void columnar(NatureBrush& b) {
            const NatureSpec& m = b.m;
            const char* f = m.form;
            const double w = m.width;
            const uint32_t count = static_cast<uint32_t>(m.count);
            const bool lava = strIs(f, "nesioticus");
            const bool jointed = strIs(f, "thouarsii");
            const bool hairy = strIs(f, "wool");
            const bool torch = strIs(f, "torch");
            const bool apple = strIs(f, "cereus");
            const bool mandacaru = strIs(f, "mandacaru");
            const bool blue = strIs(f, "pachycladus");
            const bool saguaro = strIs(f, "saguaro");
            const Coat* coat = coatOf(f);
            if (!coat) return;
            const uint32_t ribs = coat->ribs;
            const double depth = coat->depth;
            const double tiers = coat->tiers;
            const double stars = coat->stars;
            const double reach = coat->reach;
            const math::Color spine = colour(coat->hex);
            const math::Color ridge = colour(coat->ridgeHex);

            std::function<void(const std::function<math::Vec3(double)>&, double, bool, double)>
                column;
            column = [&](const std::function<math::Vec3(double)>& path, double r, bool main,
                         double size) {
                math::Color c = b.varied(b.base, 0.2);
                if (lava) c = mixColor(c, colour("#8a6b3f"), main ? 0.25 : 0.6);
                if (hairy || torch) c = mixColor(c, colour("#c4c8bb"), 0.6);
                auto rad = [&](double t) {
                    return r * (jointed ? 0.907 - 0.172 * std::cos(8.0 * kPi * t)
                                        : 0.9 + 0.1 * std::sin(kPi * t)) *
                           std::sqrt(math::jsMax(
                               0.0009, 1.0 - std::pow(clamp01((t - 0.93) / 0.07), 2.0)));
                };
                auto parameter = [&](double t) {
                    return t < 0.8 ? (t * 0.93) / 0.8
                                   : 0.93 + 0.07 * std::sin((t - 0.8) * kPi * 2.5);
                };
                const double rowBase =
                    saguaro ? (main ? 24.0 : 17.0) : lava ? 14.0 : (apple || mandacaru) ? 15.0 : 20.0;
                PleatOptions po;
                po.ribs = ribs;
                po.depth = depth;
                po.rows = static_cast<uint32_t>(
                    math::jsRound(rowBase * (size < 0.7 ? 0.7 : 1.0)));
                po.ridge = ridge;
                po.tint = (hairy || torch) ? 0.8 : 0.55;
                po.tone = [&](double t, const math::Color& col) {
                    const math::Color body =
                        blue ? mixColor(col, colour("#79b7c4"), 0.3 * t)
                             : mandacaru
                                   ? mixColor(colour("#7b7358"), col,
                                              clamp01(t * 4.0 + (main ? 0.0 : 0.6)))
                                   : col;
                    return shade(body, 0.84 + 0.22 * t);
                };
                auto lines = pleated(b, [&](double t) { return path(parameter(t)); },
                                     [&](double t) { return rad(parameter(t)); }, c, po);
                const uint32_t tiersCount = static_cast<uint32_t>(
                    b.close ? math::jsRound(tiers * 1.5) : math::jsRound(tiers * size));
                areoles(
                    lines, tiersCount,
                    [&](const Areole& a) {
                        if (hairy) {
                            const uint32_t n = a.t > 0.45 ? 7u : 5u;
                            for (uint32_t i = 0; i < n; i++) {
                                const double long_ =
                                    r * (0.85 + 0.85 * a.t) * (0.7 + 0.6 * b.rng());
                                const double lean = 0.9 * b.random();
                                const double curl = b.random();
                                const math::Color col = b.varied(
                                    mixColor(spine, colour("#b9b2a2"),
                                             0.35 * b.rng() * (1.1 - a.t)),
                                    0.15);
                                strand(
                                    b,
                                    [&](double t) {
                                        math::Vec3 p = shift(
                                            a.pt, a.out,
                                            r * (0.16 + 0.2 * static_cast<double>(i) * 0.3) *
                                                std::sin(math::jsMin(1.0, t * 1.6) * kPi * 0.6));
                                        p.addScaledVector(
                                            a.side,
                                            long_ * (lean * t * 0.45 +
                                                     0.1 * curl * std::sin(5.0 * t)));
                                        p.addScaledVector(
                                            math::Vec3{0.0, 1.0, 0.0},
                                            long_ * ((a.t > 0.9 ? 0.36 : 0.18) *
                                                         std::sin(math::jsMin(1.0, 2.2 * t) *
                                                                  kPi * 0.5) -
                                                     t * 0.98));
                                        return p;
                                    },
                                    r * 0.06, col, 3u, i > 0u, a.side, false);
                            }
                            return;
                        }
                        const double long_ = r * reach * (torch ? 0.75 + 0.5 * a.t : 1.0);
                        spines(b, a, b.close ? static_cast<uint32_t>(stars + 3.0)
                                             : static_cast<uint32_t>(stars),
                               long_, r * (torch ? 0.05 : 0.055), spine,
                               torch ? 0.75 : 0.7, static_cast<double>(a.j) * 1.3,
                               !(torch && a.j % 2u));
                        if (blue && a.t > 0.6) {
                            needle(b, a.pt, a.out, r * 0.2, r * 0.2, colour("#f4efe0"),
                                   true, &a.side);
                        }
                    },
                    0.02, (hairy || torch || lava) ? 0.99 : 0.94);
                if (torch) {
                    for (uint32_t i = 0; i < 4u; i++) {
                        const double a =
                            b.phase + static_cast<double>(i) * kTurn + r * 700.0;
                        const double t = 0.7 + b.rng() * 0.22;
                        math::Vec3 dir = polar(a, 1.0, 0.12 + 0.2 * b.random());
                        dir.normalize();
                        math::Vec3 pt = path(t);
                        pt.addScaledVector(polar(a), r * 0.6);
                        TrumpetOptions to;
                        to.flare = 1.15;
                        to.cut = 0.15;
                        to.rows = 5u;
                        to.cols = 6u;
                        trumpet(b, pt, dir, r * 1.9, r * 0.24,
                                mixColor(b.accent, colour("#8d1f3f"), 0.45), to);
                    }
                }
                if (apple && main) {
                    for (uint32_t i = 0; i < 2u; i++) {
                        const double a =
                            b.phase + static_cast<double>(i) * kTurn + r * 900.0;
                        math::Vec3 pt = path(0.62 + b.rng() * 0.26);
                        pt.addScaledVector(polar(a), r * 1.35);
                        math::Vec3 axis = polar(a, 0.9, 0.3);
                        axis.normalize();
                        b.bead(pt, 0.6 * r, 0.72 * r, b.varied(b.accent),
                               BeadOptions{axis, 6u, 9u, 1.0, 0.0, 3u,
                                                        false, 2u, 4u});
                    }
                }
                if (saguaro && main) {
                    for (uint32_t i = 0; i < 9u; i++) {
                        const double a = static_cast<double>(i) * kTurn;
                        const math::Vec3 at =
                            polar(a, w * (0.42 + 0.3 * static_cast<double>(i % 2u)),
                                  0.985 - 0.01 * static_cast<double>(i % 2u));
                        math::Vec3 axis = polar(a, 0.7, 1.0);
                        axis.normalize();
                        const math::Vec3 tip = shift(at, axis, w * 0.42);
                        StemOptions so;
                        so.cols = 6u;
                        b.stem(at, tip, w * 0.1, w * 0.14,
                               mixColor(b.base, b.accent, 0.25), so);
                        if (i % 3u) {
                            b.bead(tip, w * 0.15, w * 0.2,
                                   mixColor(b.base, b.accent, 0.35),
                                   BeadOptions{axis, 4u, 6u, 1.0, 0.0, 3u,
                                                            false, 2u, 4u});
                        } else {
                            CorollaOptions co;
                            co.axis = axis;
                            co.petals = 9u;
                            co.cup = 0.35;
                            co.width = 0.36;
                            co.blunt = 4.0;
                            co.hasThroat = true;
                            co.throat = colour("#f0d37a");
                            co.hasEye = true;
                            co.eye = colour("#efc75c");
                            co.rows = 4u;
                            corolla(b, tip, w * 0.46, b.accent, co);
                        }
                    }
                }
            };

            if (lava) {
                for (uint32_t i = 0; i < count; i++) {
                    const double a = b.phase + static_cast<double>(i) * kTurn;
                    const double u = static_cast<double>(i) / static_cast<double>(count);
                    const double r = 0.089 + 0.608 * u;
                    const double rise = (1.0 - 0.778 * u) * (0.83 + 0.144 * b.random());
                    const double rr = w * (1.0 + 0.169 * b.random());
                    column([&](double t) {
                        return polar(a, r * (0.27 + 0.73 * t), rise * std::pow(t, 1.36));
                    }, rr, u < 0.418, 1.0 - 0.45 * u);
                }
                return;
            }
            if (jointed) {
                auto mainPath = [&](double t) {
                    return polar(b.phase, 0.024 * std::sin(4.0 * t), t);
                };
                column(mainPath, w, true, 1.0);
                for (uint32_t i = 0; i < count; i++) {
                    const double a = b.phase + kTurn * static_cast<double>(i);
                    const double t = 0.183 + (0.444 * static_cast<double>(i)) /
                                                 static_cast<double>(count);
                    const double h = (0.98 - t) * (0.651 + 0.214 * b.rng());
                    auto arm = [&](double s) {
                        math::Vec3 p = mainPath(t);
                        p.add(polar(a, 0.194 * (1.0 - std::pow(1.0 - s, 2.74)), h * s));
                        return p;
                    };
                    column(arm, w * 0.712, false, 0.8);
                    if (i % 2u == 0u) {
                        const math::Vec3 joint = arm(0.484);
                        column([&](double s) {
                            math::Vec3 p = joint;
                            p.add(polar(a + 1.19,
                                        0.099 * (1.0 - std::pow(1.0 - s, 3.0)),
                                        h * s * 0.446));
                            return p;
                        }, w * 0.544, false, 0.5);
                        math::Vec3 pt = arm(0.814);
                        pt.add(polar(a, w * 0.701));
                        b.bead(pt, w * 0.272, w * 0.48, b.accent);
                    }
                }
                return;
            }
            if (mandacaru || blue || apple) {
                auto mainPath = [](double t) {
                    return math::Vec3{0.018 * std::sin(4.0 * t), t, 0.0};
                };
                column(mainPath, w * (mandacaru ? 1.15 : 1.0), true, 1.0);
                for (uint32_t i = 0; i < count; i++) {
                    const double a = static_cast<double>(i) * kTurn + b.phase;
                    const double start =
                        (apple ? 0.1 : 0.13) +
                        (apple ? 0.36 : 0.49) *
                            (static_cast<double>(i) / static_cast<double>(count));
                    const double r =
                        (blue ? 0.25 : apple ? 0.27 : 0.21) * (0.72 + 0.42 * b.rng());
                    const double rise = (0.98 - start) * (0.58 + 0.4 * b.rng());
                    auto arm = [&](double t) {
                        math::Vec3 p = mainPath(start);
                        p.addScaledVector(
                            polar(a, r * (1.0 - std::pow(1.0 - t, 3.4)) + 0.03 * t,
                                  rise * std::pow(t, 1.3)),
                            1.0);
                        return p;
                    };
                    column(arm, w * 0.78, false, 0.85);
                    if (i % 2u == 0u) {
                        const math::Vec3 joint = arm(0.44);
                        column([&](double t) {
                            math::Vec3 p = joint;
                            p.addScaledVector(
                                polar(a + 0.96, 0.13 * (1.0 - std::pow(1.0 - t, 3.0)),
                                      rise * t * 0.45),
                                1.0);
                            return p;
                        }, w * 0.6, false, 0.5);
                    }
                    if (i % 3u == 0u && !apple) {
                        const math::Vec3 axis = polar(a, 0.85, 0.52);
                        if (blue) {
                            math::Vec3 pt = arm(0.894);
                            pt.add(polar(a, w * 0.71));
                            b.bead(pt, w * 0.421, w * 0.61, b.accent);
                        } else {
                            math::Vec3 at = arm(0.9);
                            at.add(polar(a, w * 0.5));
                            TrumpetOptions to;
                            to.flare = 1.3;
                            to.cut = 0.0;
                            trumpet(b, at, axis, w * 2.0, w * 0.24,
                                    mixColor(b.base, b.accent, 0.25), to);
                            CorollaOptions co;
                            co.axis = axis;
                            co.petals = 12u;
                            co.layers = 2u;
                            co.cup = 0.4;
                            co.width = 0.22;
                            co.blunt = 2.4;
                            co.inner = 0.8;
                            co.hasThroat = true;
                            co.throat = colour("#f4efc4");
                            corolla(b, shift(at, axis, w * 1.85), w * 1.25, b.accent, co);
                        }
                    }
                }
                return;
            }
            if (saguaro) {
                column([](double t) { return math::Vec3{0.013 * std::sin(5.0 * t), t, 0.0}; },
                       w * 1.12, true, 1.0);
                for (uint32_t i = 0; i < count; i++) {
                    const double a = static_cast<double>(i) * kTurn + b.phase;
                    const double height =
                        0.26 + static_cast<double>(i) * 0.105 + 0.04 * b.random();
                    const double span = 0.176 + 0.069 * b.rng();
                    const double length = (0.87 - height) * (0.69 + 0.35 * b.rng());
                    const double rr = w * (0.62 + 0.2 * b.rng());
                    column([&](double t) {
                        return polar(a,
                                     span * (1.0 - std::pow(1.0 - t, 5.0)) +
                                         0.013 * std::sin(5.0 * t) + 0.034 * t,
                                     height + length * std::pow(t, 1.7));
                    }, rr, false, 0.75);
                }
                return;
            }
            const bool pipe = strIs(f, "pipe");
            for (uint32_t i = 0; i < count; i++) {
                const double a = static_cast<double>(i) * kTurn + b.phase;
                const double r = std::sqrt(static_cast<double>(i) / static_cast<double>(count));
                const double h = i ? 0.99 - r * (pipe ? 0.3 : 0.24) + b.random() * 0.188 : 1.0;
                const double rr = w * (1.0 + 0.17 * b.random());
                column([&](double t) {
                    return pipe ? polar(a,
                                        r * (w * std::sqrt(static_cast<double>(count)) * 0.62 +
                                             0.27 * (1.0 - std::pow(1.0 - t, 3.2))) +
                                            0.02 * t,
                                        h * std::pow(t, 1.18))
                                : polar(a,
                                        r * (w * std::sqrt(static_cast<double>(count)) * 0.91 +
                                             t * 0.1) +
                                            0.02 * t * t,
                                        h * t);
                }, rr, !i, 1.0);
            }
        }

        /* ── nature/texture.js paintNature() ────────────────────────────────── */

        /* Cactus skins (the four shipped cacti): waxy, cactus crack scale,
           ribbed tile 1, pleated tile 2 and the plain waxy tile 3. */
        void paintNature(const Recipe& p, const NatureSpec& m, uint32_t seed,
                         NoiseSource& field, MapBuffers& out) {
            const uint32_t n = out.n;
            const bool cactus = strIs(m.kind, "cactus");
            const double ribs = 6.0 + static_cast<double>(seed % 8u);
            const double veins = p.veins;
            const double roughness = p.roughness;
            for (uint32_t y = 0, k = 0; y < n; y++) {
                for (uint32_t x = 0; x < n; x++, k++) {
                    const double tile =
                        static_cast<double>(static_cast<double>(x) >= static_cast<double>(n) / 2.0) +
                        static_cast<double>(static_cast<double>(y) >= static_cast<double>(n) / 2.0) *
                            2.0;
                    const double u =
                        (((static_cast<double>(x) + 0.5) * 2.0) / static_cast<double>(n));
                    const double v =
                        (((static_cast<double>(y) + 0.5) * 2.0) / static_cast<double>(n));
                    const double uu = std::fmod(u, 1.0);
                    const double vv = std::fmod(v, 1.0);
                    const double q = std::fabs(uu - 0.5) * 2.0;
                    const double grain = field.noise(uu, vv, 89.0, 101.0) - 0.5;
                    const double warp = field.noise(uu, vv, 6.0, 9.0) - 0.5;
                    const double cloud = field.noise(uu, vv, 12.0, 19.0) - 0.5;
                    double elevation = 0.49 + 0.083 * grain + 0.15 * cloud + 0.23 * warp;
                    double shade = 0.943 + 0.087 * cloud + 0.072 * grain + 0.096 * warp;
                    if (tile == 0.0) {
                        const double fibre = field.noise(uu + 0.017 * warp, vv, 43.0, 5.0);
                        const double crack =
                            math::jsMax(0.0, 0.35 - fibre) * (cactus ? 0.2 : 0.6);
                        elevation -= 0.1 * fibre + 0.17 * warp + 0.08 * cloud;
                        elevation += 0.24 * fibre - 0.36 * crack;
                        shade += 0.11 * (fibre - 0.55) - crack * 0.3;
                    } else if (tile == 1.0) {
                        const double coord = vv * ribs - q * 0.98 - q * q * 0.42;
                        const double rib =
                            std::exp(-q * 58.0) +
                            std::pow(math::jsMax(0.0, std::cos(2.0 * kPi * coord)), 12.0) *
                                0.54;
                        const double network =
                            std::exp(-field.cells(uu, vv, 27.0, 33.0) * 16.0);
                        elevation -= 0.16 * warp + 0.09 * cloud;
                        elevation += 0.4 * (0.26 * rib + 0.108 * network);
                        shade += veins * (0.124 * rib + 0.047 * network - 0.032);
                    } else if (tile == 2.0) {
                        const double pleat = std::sin(uu * 95.0 + 5.0 * vv + warp) * 0.1;
                        elevation -= 0.17 * warp + 0.11 * cloud;
                        shade += 0.045 - 0.06 * warp;
                        elevation += pleat * 0.097 + grain * 0.012;
                        shade += 0.045 * pleat - 0.048 * std::pow(1.0 - vv, 3.0);
                    } else {
                        elevation = 0.5 + 0.06 * grain + 0.04 * cloud;
                        shade = 0.97 + 0.05 * grain + 0.05 * cloud;
                    }
                    const double h =
                        math::jsMin(1.0, math::jsMax(0.0, 0.5 + (elevation - 0.5) * (veins / 0.74)));
                    out.height[k] = f32(h);
                    const size_t l = static_cast<size_t>(k) * 4u;
                    out.albedo[l] = clamp8(shade * 255.0);
                    out.albedo[l + 1u] = clamp8((shade + 0.015 * cloud) * 255.0);
                    out.albedo[l + 2u] = clamp8((shade - 0.02 * warp) * 255.0);
                    out.albedo[l + 3u] = 255;
                    out.orm[l] = clamp8(205.0 + static_cast<double>(out.height[k]) * 55.0);
                    out.orm[l + 1u] = clamp8(
                        255.0 * math::jsMax(0.16, roughness + 0.082 * grain + 0.11 * cloud));
                    out.orm[l + 3u] = clamp8(255.0 * static_cast<double>(out.height[k]));
                }
            }
        }

        void generateNatureMaps(const Recipe& p, const NatureSpec& m, uint32_t seed,
                                Variant& out) {
            const uint32_t n =
                static_cast<uint32_t>(p.resolution != 0.0 ? p.resolution : 128.0);
            MapBuffers mb;
            mb.n = n;
            mb.height.assign(static_cast<size_t>(n) * n, 0.0f);
            mb.albedo.assign(static_cast<size_t>(n) * n * 4u, 0);
            mb.normal.assign(static_cast<size_t>(n) * n * 4u, 0);
            mb.orm.assign(static_cast<size_t>(n) * n * 4u, 0);

            NoiseSource field(seed + 13u);
            paintNature(p, m, seed, field, mb);

            /* maps.js normal pass for leaf maps (wood factor 0.009). */
            for (uint32_t j = 0; j < n; j++) {
                for (uint32_t x = 0; x < n; x++) {
                    const uint32_t i = j * n + x;
                    const double dx =
                        (static_cast<double>(mb.height[j * n + ((x + n - 1u) % n)]) -
                         static_cast<double>(mb.height[j * n + ((x + 1u) % n)])) *
                        static_cast<double>(n) * 0.009;
                    const double dy =
                        (static_cast<double>(mb.height[((j + n - 1u) % n) * n + x]) -
                         static_cast<double>(mb.height[((j + 1u) % n) * n + x])) *
                        static_cast<double>(n) * 0.009;
                    const double f = 127.0 / math::hypot3(dx, dy, 1.0);
                    mb.normal[static_cast<size_t>(i) * 4u] = clamp8(128.0 + dx * f);
                    mb.normal[static_cast<size_t>(i) * 4u + 1u] = clamp8(128.0 + dy * f);
                    mb.normal[static_cast<size_t>(i) * 4u + 2u] = clamp8(128.0 + f);
                    mb.normal[static_cast<size_t>(i) * 4u + 3u] = 255;
                }
            }
            /* maps.js: ORM alpha carries the height field on leaf maps. */
            for (size_t i = 0; i < mb.height.size(); i++) {
                mb.orm[i * 4u + 3u] = clamp8(255.0 * sat(static_cast<double>(mb.height[i])));
            }

            out.barkWidth = 1;
            out.barkHeight = 1;
            out.barkRgba = {255, 255, 255, 255};
            out.leafWidth = n;
            out.leafHeight = n;
            out.leafRgba = std::move(mb.albedo);
        }
    }  // namespace

    // ── nature/geometry.js growNature() ──────────────────────────────────────

    void generateNature(const Recipe& p,
                        const Profile& profile,
                        uint32_t seed,
                        std::span<const double> lodFactors,
                        Variant& out) {
        const NatureSpec& m = profile.nature;
        JsRandom rng(seed);
        NatureBrush brush(p, m, rng);
        cactus(brush);
        Mesh foliage;
        brush.finish(foliage);
        std::vector<LodGrid> crownGrids = brush.lodGrids();
        LodModel model;
        model.nature = true;
        model.crown = GridSource{foliage.positions.data(),
                                 foliage.normals.data(),
                                 foliage.uvs.data(),
                                 foliage.indices.data(),
                                 brush.batch.count,
                                 static_cast<uint32_t>(foliage.indices.size()),
                                 false};
        model.crownGrids = &crownGrids;
        model.leaves = static_cast<uint32_t>(crownGrids.size());
        out.lods.clear();
        for (double factor : lodFactors) {
            const LodCounts counts = planGrids(model, factor);
            Lod lod;
            lod.bark = Mesh{};  /* emptyBark: zero vertices and index */
            GridWriter bark(model.wood, counts.barkVertices, counts.barkTriangles, lod.bark, false);
            GridWriter leaf(model.crown, counts.leafVertices, counts.leafTriangles, lod.leaf, false);
            emitGrids(model, factor, bark, leaf);
            out.lods.push_back(std::move(lod));
        }
        out.stats = MeshStats{};
        generateNatureMaps(p, m, seed, out);
    }

}  // namespace engine::proctree::detail

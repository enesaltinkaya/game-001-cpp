// Port of ProcThreeTree v2.27.0 plants/tree-fruit.js (fruit solids appended to
// the crown after the blades) and countries/new-zealand/forest-models.js
// forestForms (aril/burr).  See plans/proctree-catalog.md Phase B Task F.

#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <unordered_map>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        const double kTurn = math::kPi * (3.0 - std::sqrt(5.0));
        constexpr double kPatch = 3.0 / 128.0;
        const math::Vec3 kDown{0.0, -1.0, 0.0};
        const math::Vec3 kUp{0.0, 1.0, 0.0};

        inline bool sameStr(const char* a, const char* b) {
            return a != nullptr && b != nullptr && std::strcmp(a, b) == 0;
        }
        inline math::Vec3 vadd(const math::Vec3& a, const math::Vec3& b, double t) {
            return a.clone().addScaledVector(b, t);
        }
        inline double egg(double t) {
            return std::pow(std::sin(math::kPi * t), 0.92);
        }
        inline double ball(double t) { return std::sin(math::kPi * t); }

        /* plants/surfaces.js frame(): orthonormal basis around an axis. */
        struct Frame {
            math::Vec3 u, v;
            explicit Frame(const math::Vec3& axis) {
                math::Vec3 ex = std::fabs(axis.x) < 0.9 ? math::Vec3(1.0, 0.0, 0.0)
                                                        : math::Vec3(0.0, 1.0, 0.0);
                u.crossVectors(axis, ex).normalize();
                v.crossVectors(axis, u);
            }
            math::Vec3 operator()(double a) const {
                return u.clone().multiplyScalar(std::cos(a)).addScaledVector(v, std::sin(a));
            }
        };

        /* tree-fruit.js brush(): grid solids, cords, papery sheets and hairs. */
        struct Brush {
            Batch& batch;
            std::vector<LodGrid>& grids;
            bool fine = false;
            double flat = 1.0;
            bool treeMesh = false;
            double shrink = 1.0;

            Brush(Batch& batch_, std::vector<LodGrid>& grids_, bool fine_,
                  double flat_, bool treeMesh_, double shrink_)
                : batch(batch_), grids(grids_), fine(fine_), flat(flat_),
                  treeMesh(treeMesh_), shrink(shrink_) {}

            using GridFn =
                std::function<math::Color(double, double, int, int, math::Vec3&, int)>;
            using ShapeFn = std::function<double(double, double, int, int)>;
            using PaintFn = std::function<double(double, double, int, int)>;

            void grid(uint32_t rows, uint32_t cols, uint32_t flags, const GridFn& at) {
                if (!fine) {
                    rows = static_cast<uint32_t>(
                        math::jsMax(1.0, math::jsRound(static_cast<double>(rows) * 0.6)));
                    cols = static_cast<uint32_t>(math::jsMax(
                        cols > 2u ? 3.0 : 1.0,
                        math::jsRound(static_cast<double>(cols) * 0.6)));
                }
                grids.push_back(LodGrid{rows, cols, flags});
                math::Vec3 p;
                for (uint32_t j = 0; j <= rows; j++) {
                    for (uint32_t i = 0; i <= cols; i++) {
                        const double t = static_cast<double>(j) / static_cast<double>(rows);
                        const double u = static_cast<double>(i) / static_cast<double>(cols);
                        const math::Color c =
                            at(t, u, static_cast<int>(j), static_cast<int>(i), p,
                               static_cast<int>(cols));
                        batch.vertex(
                            p, kDown,
                            flat ? kPatch : 0.85 + (0.05 * static_cast<double>(i)) /
                                                        static_cast<double>(cols),
                            flat ? kPatch * flat : 0.6 + (0.05 * static_cast<double>(j)) /
                                                             static_cast<double>(rows),
                            c);
                        if (i && j) {
                            const uint32_t k = batch.count - 1u;
                            if ((i + j) % 2u)
                                batch.quad(k - 1u, k - cols - 2u, k - cols - 1u, k);
                            else
                                batch.quad(k - cols - 2u, k - cols - 1u, k, k - 1u);
                        }
                    }
                }
            }

            /* A cord that leaves along dir, then hangs. */
            void cord(const math::Vec3& a,
                      const math::Vec3& b,
                      double r,
                      const math::Color& colour,
                      double sag = 0.0,
                      int sides = 4,
                      int steps = 1) {
                math::Vec3 axis = b.clone().sub(a);
                axis.normalize();
                Frame ray(axis);
                const uint32_t flags = 8192u | (sag != 0.0 ? (2u << 6) : 0u);
                grid(static_cast<uint32_t>(steps), static_cast<uint32_t>(sides), flags,
                     [&](double t, double, int, int i, math::Vec3& q, int) -> math::Color {
                         q.copy(a).lerp(b, t).addScaledVector(kDown, -sag * 4.0 * t * (1.0 - t));
                         q.addScaledVector(
                             ray(static_cast<double>(i % sides) *
                                 ((2.0 * math::kPi) / static_cast<double>(sides))),
                             r);
                         return colour;
                     });
            }

            /* Solid of revolution from its stalk end along axis. */
            void solid(const math::Vec3& base,
                       const math::Vec3& axis,
                       double length,
                       double radius,
                       const ShapeFn& shape,
                       const PaintFn& paint,
                       const math::Color& a,
                       const math::Color& b,
                       int rows,
                       int cols,
                       double bend = 0.0,
                       int least = 4) {
                Frame ray(axis);
                const math::Vec3 side = ray(0.0);
                const uint32_t flags = 8192u | (3u << 6) | static_cast<uint32_t>(least);
                grid(static_cast<uint32_t>(rows), static_cast<uint32_t>(cols), flags,
                     [&](double t, double, int j, int i, math::Vec3& q,
                         int n) -> math::Color {
                         const int k = i % n;
                         const double angle =
                             (static_cast<double>(k) * 2.0 * math::kPi) / static_cast<double>(n);
                         const bool end = t == 0.0 || t == 1.0;
                         q.copy(base).addScaledVector(
                             axis, length * (0.5 - 0.5 * std::cos(math::kPi * t)));
                         if (bend != 0.0)
                             q.addScaledVector(side, bend * length * std::sin(math::kPi * t));
                         q.addScaledVector(
                             ray(angle),
                             radius * math::jsMax(0.012, end ? 0.012 : shape(t, angle, j, k)));
                         math::Color c = a;
                         c.lerp(b, math::jsMax(0.0, math::jsMin(1.0, paint(t, angle, j, k))));
                         return c;
                     });
            }

            /* A thin papery wing between two edges. */
            void sheet(const math::Vec3& base,
                       const math::Vec3& axis,
                       const math::Vec3& side,
                       const math::Vec3& normal,
                       double length,
                       double width,
                       const math::Color& colour,
                       const math::Color& edge,
                       double cup = 0.0) {
                grid(length < 0.09 ? 4u : 7u, 2u, 3u << 6,
                     [&](double t, double u, int, int, math::Vec3& q,
                         int) -> math::Color {
                         const double x = u * 2.0 - 1.0;
                         const double w =
                             width * (0.06 +
                                      0.94 * std::pow(std::sin(math::kPi *
                                                               (0.04 + 0.92 * t)),
                                                      0.62));
                         q.copy(base).addScaledVector(axis, length * t).addScaledVector(
                             side, x * w);
                         q.addScaledVector(normal,
                                           cup * width * (x * x + 0.4 * std::sin(5.0 * t)));
                         math::Color c = colour;
                         c.lerp(edge, std::fabs(x));
                         return c;
                     });
            }

            void hair(const math::Vec3& root,
                      const math::Vec3& out,
                      const math::Vec3& side,
                      double len,
                      double w,
                      const math::Color& a,
                      const math::Color& c) {
                grids.push_back(LodGrid{1u, 1u, 4096u});
                const uint32_t k = batch.count;
                const double u = treeMesh ? 0.875 : kPatch;
                const double v = (u == kPatch) ? kPatch * shrink : 0.625;
                const double ts[4] = {0.0, 0.0, 1.0, 1.0};
                const double xs[4] = {-1.0, 1.0, -0.15, 0.15};
                const math::Color* cs[4] = {&a, &a, &c, &c};
                for (int idx = 0; idx < 4; idx++) {
                    math::Vec3 p = vadd(root, out, len * ts[idx]);
                    p.addScaledVector(side, w * xs[idx]);
                    p.addScaledVector(kDown, len * 0.2 * ts[idx]);
                    batch.vertex(p, out, u, v, *cs[idx]);
                }
                batch.quad(k, k + 1u, k + 3u, k + 2u);
            }
        };

        struct FruitState {
            double size = 0.0;
            math::Color a, b, wood, nut, dark;
            bool fine = false;
            JsRandom* rng = nullptr;
            double phase = 0.0;
            math::Vec3 out, root, tip, base, axis;
            double extra = 0.0;
            double group = 0.0;
            const char* site = nullptr;
            const char* form = nullptr;

            math::Vec3 level(double x) const {
                return math::Vec3(std::cos(x), 0.0, std::sin(x));
            }
            math::Vec3 fan(int i, int n, double spread) const {
                const double w =
                    n == 1 ? 0.12
                           : spread * std::sqrt(((i % 7) + 0.6) / std::min(n, 7));
                const double aa = phase + static_cast<double>(i) * kTurn;
                return math::Vec3(std::cos(aa) * w, -1.0, std::sin(aa) * w).normalize();
            }
            void hang(Brush& brush, double drop, double r, double sag = 0.0) {
                tip = vadd(base, kDown, drop);
                tip.addScaledVector(out, extra);
                brush.cord(base, tip, r, wood, extra * 0.25 + sag * drop, 5,
                           extra != 0.0 ? 3 : 1);
            }
        };

        void drupe(Brush& b,
                   const math::Vec3& base,
                   const math::Vec3& axis,
                   double r,
                   const math::Color& a,
                   const math::Color& c,
                   int i,
                   int rows = 4,
                   int cols = 6) {
            const double rem = std::fmod(static_cast<double>(i) * 0.618, 1.0);
            const double alpha = rem * rem;
            auto paint = [alpha](double, double, int, int) { return alpha; };
            auto shape = [](double t, double, int, int) { return ball(t); };
            b.solid(base, axis, 2.0 * r, r, shape, paint, a, c, rows, cols, 0.0, 3);
        }

        using ShapeFn = Brush::ShapeFn;
        using PaintFn = Brush::PaintFn;

        // ── forms ────────────────────────────────────────────────────────────

        void formKnobbly(Brush& b, FruitState& s) {
            const double len = s.size * (0.72 + 0.36 * (*s.rng)());
            s.hang(b, s.size * (0.18 + 0.3 * (*s.rng)()), s.size * 0.028);
            const double lean = 0.07 * ((*s.rng)() - 0.5);
            ShapeFn shape = [&](double t, double a, int j, int i) {
                return egg(t) * (1.0 + 0.09 * std::cos(2.0 * a + s.phase) +
                                 (((i + j) % 2) ? 0.055 : -0.055));
            };
            PaintFn paint = [](double, double, int j, int i) {
                return ((i + j) % 2) ? 0.0 : 0.85;
            };
            b.solid(s.tip, s.axis, len, len * 0.29, shape, paint, s.a, s.b, 16, 22,
                    lean, 6);
        }

        void formSpiny(Brush& b, FruitState& s) {
            const double len = s.size * (0.82 + 0.25 * (*s.rng)());
            s.hang(b, s.size * 0.75, s.size * 0.032);
            ShapeFn shape = [](double t, double, int j, int i) {
                return egg(t) * (((i + j) % 2) ? 1.17 : 0.84);
            };
            PaintFn paint = [](double, double, int j, int i) {
                return ((i + j) % 2) ? 0.0 : 0.95;
            };
            b.solid(s.tip, s.axis, len, len * 0.4, shape, paint, s.a, s.b, 13, 20,
                    0.0, 6);
        }

        void formSoursop(Brush& b, FruitState& s) {
            const double len = s.size * (0.78 + 0.34 * (*s.rng)());
            s.hang(b, s.size * 0.34, s.size * 0.045);
            ShapeFn shape = [&](double t, double a, int j, int i) {
                return egg(t) * (1.12 - 0.34 * t) *
                       (1.0 + 0.07 * std::cos(a + s.phase)) *
                       (((i + j) % 2) ? 1.05 : 0.97);
            };
            PaintFn paint = [](double, double, int j, int i) {
                return ((i + j) % 2) ? 0.9 : 0.1;
            };
            b.solid(s.tip, s.axis, len, len * 0.4, shape, paint, s.a, s.b, 15, 18,
                    0.04, 6);
            if (s.fine) {
                Frame ray(s.axis);
                for (int k = 0; k < 60; k++) {
                    const double t = 0.08 + 0.84 * ((k + 0.5) / 60.0);
                    const math::Vec3 out = ray(static_cast<double>(k) * kTurn);
                    const math::Vec3 q =
                        vadd(vadd(s.tip, s.axis,
                                  len * (0.5 - 0.5 * std::cos(math::kPi * t))),
                             out, len * 0.385 * egg(t) * (1.12 - 0.34 * t));
                    math::Vec3 dir = out.clone();
                    dir.addScaledVector(s.axis, 0.45).normalize();
                    math::Vec3 side = out.clone();
                    side.cross(s.axis);
                    b.hair(q, dir, side, len * 0.1, len * 0.028, s.b, s.b);
                }
            }
        }

        void formScaled(Brush& b, FruitState& s) {
            const double len = s.size * (0.85 + 0.25 * (*s.rng)());
            s.hang(b, s.size * (sameStr(s.site, "twig") ? 0.2 : 0.42), s.size * 0.045);
            ShapeFn shape = [](double t, double, int j, int i) {
                return egg(t) * (1.09 - 0.24 * t) * (((i + j) % 2) ? 1.07 : 0.92);
            };
            PaintFn paint = [](double, double, int j, int i) {
                return ((i + j) % 2) ? 0.0 : 1.0;
            };
            b.solid(s.tip, s.axis, len, len * 0.52, shape, paint, s.a, s.b, 10, 14,
                    0.0, 5);
        }

        void formRound(Brush& b, FruitState& s) {
            const double len = s.size * (0.85 + 0.25 * (*s.rng)());
            const double ripe = (*s.rng)();
            s.hang(b, s.size * 0.4, s.size * 0.05);
            ShapeFn shape = [](double t, double, int, int) { return ball(t); };
            PaintFn paint = [&](double t, double a, int, int) {
                return 0.5 * ripe +
                       0.45 * (1.0 - t) * (0.6 + 0.4 * std::cos(a + s.phase));
            };
            b.solid(s.tip, s.axis, len, len * 0.5, shape, paint, s.a, s.b, 8, 12,
                    0.0, 5);
            const math::Vec3 tip2 = vadd(s.tip, s.axis, len * 0.965);
            ShapeFn one = [](double, double, int, int) { return 1.0; };
            b.solid(tip2, s.axis, len * 0.055, len * 0.11, one, one, s.wood, s.wood,
                    2, 5, 0.0, 3);
        }

        void formEgg(Brush& b, FruitState& s) {
            const double len = s.size * (0.85 + 0.25 * (*s.rng)());
            s.hang(b, s.size * 0.12, s.size * 0.03);
            ShapeFn shape = [](double t, double, int, int) { return egg(t); };
            PaintFn paint = [](double t, double a, int, int) {
                return 0.8 - t + 0.15 * std::cos(3.0 * a);
            };
            b.solid(s.tip, s.axis, len, len * 0.36, shape, paint, s.a, s.b, 9, 12,
                    0.0, 5);
        }

        void formPod(Brush& b, FruitState& s) {
            const double len = s.size * (0.85 + 0.25 * (*s.rng)());
            s.hang(b, s.size * 0.42, s.size * 0.035);
            ShapeFn shape = [](double t, double a, int, int) {
                return std::pow(std::sin(math::kPi * t), 0.7) *
                       (1.0 + 0.035 * std::cos(5.0 * a));
            };
            PaintFn paint = [](double, double, int j, int k) {
                return 0.35 + 0.3 * std::sin(k * 7.0 + j * 11.0);
            };
            b.solid(s.tip, s.axis, len, len * 0.29, shape, paint, s.a, s.b, 10, 12,
                    0.0, 5);
        }

        void formBell(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                math::jsRound(s.group * (0.7 + 0.6 * (*s.rng)())));
            s.hang(b, s.size * 0.5, s.size * 0.035);
            for (int i = 0; i < n; i++) {
                const double len = s.size * (0.8 + 0.3 * (*s.rng)());
                const math::Vec3 ax = s.fan(i, n, 0.75);
                const math::Vec3 foot = vadd(s.tip, ax, s.size * 0.32);
                b.cord(s.tip, foot, s.size * 0.02, s.wood);
                ShapeFn shape = [](double t, double a, int, int) {
                    const double body =
                        t < 0.93
                            ? 0.14 + 0.9 * std::pow(std::sin(math::kPi * 0.5 *
                                                             std::min(1.0, t * 1.24)),
                                                    1.4)
                            : 0.62;
                    return body * (1.0 + 0.05 * std::cos(4.0 * a));
                };
                PaintFn paint = [](double t, double, int, int) {
                    return std::pow(1.0 - t, 1.6);
                };
                b.solid(foot, ax, len, len * 0.46, shape, paint, s.a, s.b, 8, 10,
                        0.0, 5);
                const math::Vec3 cap = vadd(foot, ax, len * 0.96);
                ShapeFn one = [](double, double, int, int) { return 1.0; };
                PaintFn zero = [](double, double, int, int) { return 0.0; };
                b.solid(cap, ax, len * 0.08, len * 0.2, one, zero, s.wood, s.wood,
                        2, 5, 0.0, 3);
            }
        }

        void formCashew(Brush& b, FruitState& s) {
            const double len = s.size * (0.85 + 0.3 * (*s.rng)());
            const double ripe = (*s.rng)();
            s.hang(b, s.size * 0.9, s.size * 0.035);
            ShapeFn shape = [](double t, double, int, int) {
                return (0.42 + 0.62 * t) * std::pow(std::sin(math::kPi * t), 0.42);
            };
            PaintFn paint = [ripe](double t, double, int, int) {
                return ripe > 0.62 ? 0.9 : 0.55 * (1.0 - t);
            };
            b.solid(s.tip, s.axis, len, len * 0.36, shape, paint, s.a, s.b, 8, 11,
                    0.0, 5);
            Frame fr(s.axis);
            const math::Vec3 side = fr(s.phase);
            const math::Vec3 nutBase =
                vadd(vadd(s.tip, s.axis, len * 1.05), side, -len * 0.24);
            ShapeFn eggShape = [](double t, double, int, int) { return egg(t); };
            PaintFn paintNut = [](double, double, int, int) { return 0.3; };
            b.solid(nutBase, side, len * 0.48, len * 0.15, eggShape, paintNut, s.nut,
                    s.wood, 6, 7, -0.18, 4);
        }

        void formStar(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                1.0 + std::floor(s.group * (*s.rng)()));
            s.hang(b, s.size * 0.35, s.size * 0.02);
            for (int i = 0; i < n; i++) {
                const math::Vec3 ax = s.fan(i, n, 0.5);
                const double len = s.size * (0.85 + 0.25 * (*s.rng)());
                ShapeFn shape = [](double t, double, int, int k) {
                    return egg(t) * ((k % 2) ? 0.47 : 1.0);
                };
                PaintFn paint = [](double, double, int, int k) {
                    return (k % 2) ? 0.75 : 0.1;
                };
                b.solid(s.tip, ax, len, s.size * 0.31, shape, paint, s.a, s.b, 7,
                        10, 0.0, 10);
            }
        }

        void formHairy(Brush& b, FruitState& s) {
            s.hang(b, s.size * 0.9, s.size * 0.05);
            const int n = static_cast<int>(
                math::jsRound(s.group * (0.7 + 0.6 * (*s.rng)())));
            for (int i = 0; i < n; i++) {
                const math::Vec3 ax = s.fan(i, n, 1.0);
                const double r = s.size * 0.42;
                const math::Vec3 foot =
                    vadd(vadd(s.tip, kDown,
                              (static_cast<double>(i) / static_cast<double>(n)) *
                                  s.size * 1.5),
                         ax, s.size * 0.4);
                const math::Vec3 from =
                    vadd(s.tip, kDown,
                         (static_cast<double>(i) / static_cast<double>(n)) * s.size * 1.2);
                b.cord(from, foot, s.size * 0.025, s.wood, 0.0, 3);
                ShapeFn ballShape = [](double t, double, int, int) { return ball(t); };
                PaintFn paint = [](double, double, int, int) { return 0.1; };
                b.solid(foot, ax, 2.2 * r, r, ballShape, paint, s.a, s.b, 5, 7);
                Frame ray(ax);
                for (int k = 0; k < 22; k++) {
                    const double z = 1.0 - (2.0 * (k + 0.5)) / 22.0;
                    const double w = std::sqrt(1.0 - z * z);
                    const math::Vec3 out =
                        ray(static_cast<double>(k) * kTurn).multiplyScalar(w).addScaledVector(
                            ax, z);
                    const math::Vec3 root = vadd(vadd(foot, ax, 1.1 * r), out, 0.9 * r);
                    math::Vec3 side = out.clone();
                    side.cross(ax);
                    side.normalize();
                    b.hair(root, out, side, r * 0.9, r * 0.1, s.a, s.b);
                }
            }
        }

        void formBunch(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                math::jsRound(s.group * (0.7 + 0.6 * (*s.rng)())));
            const double drop = s.size * std::sqrt(static_cast<double>(n)) * 1.15;
            s.hang(b, drop, s.size * 0.06);
            for (int i = 0; i < n; i++) {
                const double t = (i + 0.5) / static_cast<double>(n);
                const math::Vec3 node =
                    vadd(s.root, s.tip.clone().sub(s.root), 0.35 + 0.65 * t);
                const math::Vec3 ax = s.fan(i, 7, 1.3);
                const math::Vec3 foot =
                    vadd(node, ax, s.size * (0.75 + 0.5 * (i % 2)));
                b.cord(node, foot, s.size * 0.03, s.wood, 0.0, 3);
                drupe(b, foot, ax, s.size * 0.5, s.a, s.b, i, 5, 7);
            }
        }

        void formCorymb(Brush& b, FruitState& s) {
            const int n = static_cast<int>(math::jsRound(
                s.group * (s.fine ? 1.0 : 0.66) * (0.7 + 0.5 * (*s.rng)())));
            const double reach =
                s.size * std::sqrt(static_cast<double>(n)) * 1.05;
            s.hang(b, reach * 0.75, s.size * 0.09);
            for (int i = 0; i < n; i++) {
                const double t =
                    std::sqrt((static_cast<double>(i) + 0.5) / static_cast<double>(n));
                math::Vec3 q =
                    vadd(s.tip, s.level(static_cast<double>(i) * kTurn + s.phase), reach * t);
                q.addScaledVector(kDown, reach * (0.62 * t * t - 0.35));
                if (i % 3 == 0) b.cord(s.tip, q, s.size * 0.06, s.wood, 0.0, 3);
                drupe(b, q, kDown, s.size * 0.54, s.a, s.b, i, 3, 4);
            }
        }

        void formAxil(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                math::jsRound(s.group * (0.6 + 0.7 * (*s.rng)())));
            for (int i = 0; i < n; i++) {
                math::Vec3 out =
                    s.level(static_cast<double>(i) * kTurn + s.phase);
                out.y = 0.7 * std::cos(i * 2.1);
                out.normalize();
                math::Vec3 q =
                    vadd(s.root, out, s.size * (0.75 + 0.22 * (i % 4)));
                q.y -= s.size * 1.1;
                if (i % 2) b.cord(s.root, q, s.size * 0.07, s.wood, 0.0, 3);
                drupe(b, q, kDown, s.size * 0.52, s.a, s.b, i, 4, 6);
            }
        }

        void formStalked(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                math::jsRound(s.group * (0.7 + 0.6 * (*s.rng)())));
            for (int i = 0; i < n; i++) {
                const math::Vec3 fan = s.fan(i, n, 0.7);
                const double dist = s.size * (3.4 + 1.6 * (*s.rng)());
                const math::Vec3 q = vadd(s.root, fan, dist);
                b.cord(s.root, q, s.size * 0.07, s.wood, 0.0, 3);
                drupe(b, q, kDown, s.size * 0.55, s.a, s.b, i, 5, 7);
            }
        }

        void formString(Brush& b, FruitState& s) {
            const int n = static_cast<int>(math::jsRound(
                s.group * (s.fine ? 1.0 : 0.66) * (0.7 + 0.5 * (*s.rng)())));
            const double drop = s.size * n * 0.62;
            s.hang(b, drop, s.size * 0.08);
            for (int i = 0; i < n; i++) {
                const double t = (i + 0.4) / static_cast<double>(n);
                const math::Vec3 node =
                    vadd(s.root, s.tip.clone().sub(s.root), t);
                const math::Vec3 q =
                    vadd(node, s.level(static_cast<double>(i) * kTurn + s.phase),
                         s.size * (2.1 - 1.4 * t));
                drupe(b, q, kDown, s.size * 0.5, s.a, s.b, i, 3, 4);
            }
        }

        void formFigs(Brush& b, FruitState& s) {
            const int arms = 3;
            const int each = static_cast<int>(math::jsRound(
                (s.group / arms) * (0.7 + 0.6 * (*s.rng)())));
            s.hang(b, s.size * 3.2, s.size * 0.17);
            for (int a = 0; a < arms; a++) {
                const math::Vec3 from =
                    vadd(s.root, s.tip.clone().sub(s.root), 0.45 + 0.27 * a);
                math::Vec3 temp =
                    s.level(static_cast<double>(a) * kTurn + s.phase)
                        .multiplyScalar(0.72);
                temp.add(s.out.clone().multiplyScalar(0.3));
                math::Vec3 end = vadd(from, temp, s.size * 4.2);
                end.y -= s.size * (2.4 + 2.0 * (*s.rng)());
                b.cord(from, end, s.size * 0.1, s.wood, 0.0, 4);
                for (int i = 0; i < each; i++) {
                    const math::Vec3 node = from.clone().lerp(
                        end, 0.2 + (0.8 * (static_cast<double>(i) + 0.7)) /
                                       static_cast<double>(each));
                    math::Vec3 ax =
                        s.level(static_cast<double>(i) * kTurn + a);
                    ax.addScaledVector(kDown, 0.5).normalize();
                    const double ripe = std::fmod(
                        static_cast<double>(i) * 0.618 + static_cast<double>(a) * 0.37 +
                            s.phase,
                        1.0);
                    const math::Vec3 base = vadd(node, ax, s.size * 0.12);
                    ShapeFn shape = [](double t, double, int, int) {
                        return (0.45 + 0.6 * t) *
                               std::pow(std::sin(math::kPi * t), 0.55);
                    };
                    PaintFn paint = [ripe](double, double, int, int) {
                        return ripe > 0.5 ? 0.95 : 0.1;
                    };
                    b.solid(base, ax, s.size, s.size * 0.52, shape, paint, s.a,
                            s.b, 5, 7);
                }
            }
        }

        void formWings(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                math::jsRound(s.group * (0.6 + 0.8 * (*s.rng)())));
            for (int i = 0; i < n; i++) {
                const math::Vec3 ax = s.fan(i, n, 2.1);
                const double len = s.size * (0.8 + 0.35 * (*s.rng)());
                const math::Vec3 foot =
                    vadd(vadd(s.root, kDown, i * s.size * 0.12), ax,
                         s.size * 0.3);
                b.cord(s.root, foot, s.size * 0.022, s.wood, 0.0, 3);
                Frame fr(ax);
                const math::Vec3 side = fr(s.phase + i * 2.2);
                math::Vec3 nrm = ax.clone();
                nrm.cross(side);
                const math::Color& col = (i % 2) ? s.a : s.b;
                b.sheet(foot, ax, side, nrm, len, len * 0.36, col, s.b, 0.16);
                if (s.fine) {
                    const math::Vec3 base = vadd(foot, ax, len * 0.18);
                    ShapeFn eggShape = [](double t, double, int, int) { return egg(t); };
                    PaintFn zero = [](double, double, int, int) { return 0.0; };
                    b.solid(base, ax, len * 0.6, len * 0.075, eggShape, zero,
                            s.dark, s.a, 3, 3);
                }
            }
        }

        void formFourwing(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                math::jsRound(s.group * (0.7 + 0.6 * (*s.rng)())));
            for (int i = 0; i < n; i++) {
                const math::Vec3 ax = s.fan(i, n, 0.85);
                const double len = s.size * (0.85 + 0.3 * (*s.rng)());
                const math::Vec3 foot =
                    vadd(vadd(s.root, kDown, i * s.size * 0.18), ax,
                         s.size * 0.32);
                b.cord(s.root, foot, s.size * 0.022, s.wood, 0.0, 3);
                ShapeFn shape = [](double t, double, int, int k) {
                    return std::pow(std::sin(math::kPi * t), 0.5) *
                           ((k % 2) ? 0.17 : 1.0);
                };
                PaintFn paint = [](double, double, int, int k) {
                    return (k % 2) ? 1.0 : 0.0;
                };
                const int rows = s.size < 0.06 ? 4 : 6;
                b.solid(foot, ax, len, len * 0.43, shape, paint, s.a, s.b, rows,
                        8, 0.0, 8);
            }
        }

        void formBalloon(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                1.0 + std::floor(s.group * (*s.rng)()));
            s.hang(b, s.size * 0.45, s.size * 0.035);
            for (int i = 0; i < n; i++) {
                const math::Vec3 ax = s.fan(i, n, 0.6);
                const double len = s.size * (0.85 + 0.3 * (*s.rng)());
                const math::Vec3 foot = vadd(s.tip, ax, s.size * 0.3);
                b.cord(s.tip, foot, s.size * 0.025, s.wood, 0.0, 3);
                ShapeFn shape = [](double t, double a, int, int) {
                    return std::sin(math::kPi * std::pow(t, 0.6)) *
                           (0.86 + 0.24 * std::cos(3.0 * a));
                };
                PaintFn paint = [](double t, double a, int, int) {
                    return 0.3 + 0.35 * std::cos(3.0 * a) + 0.25 * t;
                };
                b.solid(foot, ax, len, len * 0.46, shape, paint, s.a, s.b, 8, 12,
                        0.0, 6);
            }
        }

        void formDisc(Brush& b, FruitState& s) {
            const int n = static_cast<int>(
                1.0 + std::floor(s.group * (*s.rng)()));
            s.hang(b, s.size * 0.4, s.size * 0.025);
            for (int i = 0; i < n; i++) {
                const math::Vec3 ax = s.fan(i, n, 0.75);
                const double len = s.size * (0.85 + 0.25 * (*s.rng)());
                Frame ray(ax);
                const double a = s.phase + i * 2.2;
                const math::Vec3 nrm = ray(a + math::kPi / 2.0);
                const math::Vec3 side = ray(a);
                b.sheet(s.tip, ax, side, nrm, len, len * 0.5, s.a, s.a, 0.12);
                const math::Vec3 base =
                    vadd(vadd(s.tip, ax, len * 0.5), nrm, -len * 0.12);
                ShapeFn shape = [](double t, double, int j, int k) {
                    return ball(t) * (((k + j) % 2) ? 1.12 : 0.9);
                };
                PaintFn paint = [](double, double, int, int) { return 1.0; };
                b.solid(base, nrm, len * 0.24, len * 0.21, shape, paint, s.a,
                        s.b, 4, 12, 0.0, 6);
            }
        }

        void formBean(Brush& b, FruitState& s) {
            const int n = static_cast<int>(std::max(
                1.0, math::jsRound(s.group * (0.6 + 0.8 * (*s.rng)()))));
            s.hang(b, s.size * 0.2, s.size * 0.02);
            for (int i = 0; i < n; i++) {
                const math::Vec3 ax = s.fan(i, n, 0.42);
                const double len = s.size * (0.7 + 0.45 * (*s.rng)());
                const double slim = s.size > 0.4 ? 0.026 : 0.075;
                const double bend = 0.1 * ((*s.rng)() - 0.5) + 0.05;
                ShapeFn shape = [&](double t, double a, int, int) {
                    const double fat =
                        1.0 + (s.size > 0.4 ? 0.0 : 0.12 * std::sin(t * 26.0));
                    return std::pow(std::sin(math::kPi * t), 0.3) *
                           (0.75 + 0.3 * std::cos(2.0 * a)) * fat;
                };
                PaintFn paint = [](double t, double, int, int) {
                    return 0.5 + 0.4 * std::sin(t * 31.0);
                };
                b.solid(s.tip, ax, len, len * slim, shape, paint, s.a, s.b, 9, 6,
                        bend, 4);
            }
        }

        void formSausage(Brush& b, FruitState& s) {
            const double len = s.size * (0.75 + 0.4 * (*s.rng)());
            const double drop = s.size * (2.2 + 3.0 * (*s.rng)());
            s.hang(b, drop, s.size * 0.022, 0.02);
            ShapeFn shape = [](double t, double, int, int) {
                return std::pow(std::sin(math::kPi * t), 0.4);
            };
            PaintFn paint = [](double, double, int j, int k) {
                return 0.4 + 0.4 * std::sin(5.0 * k + 3.0 * j);
            };
            b.solid(s.tip, s.axis, len, len * 0.125, shape, paint, s.a, s.b, 10,
                    12, 0.03, 5);
        }

        // ── countries/new-zealand/forest-models.js forestForms ───────────────

        void formAril(Brush& b, FruitState& s) {
            const int n = static_cast<int>(std::max(
                2.0, math::jsRound(s.group * (0.6 + 0.7 * (*s.rng)()))));
            s.hang(b, s.size * 0.8, s.size * 0.07);
            const math::Color seed = math::Color::fromHex("#15100f");
            const math::Color bract = math::Color::fromHex("#8a6b45");
            for (int i = 0; i < n; i++) {
                const math::Vec3 ax = s.fan(i, n, 1.5);
                const math::Vec3 foot =
                    vadd(vadd(s.tip, kDown, s.size * 0.35 * i), ax,
                         s.size * (0.7 + 0.3 * (i % 2)));
                const math::Vec3 root = vadd(s.tip, kDown, s.size * 0.3 * i);
                b.cord(root, foot, s.size * 0.05, bract, 0.0, 3);
                ShapeFn shape1 = [](double t, double, int, int) {
                    return std::pow(std::sin(math::kPi * std::min(0.62, t)), 0.7);
                };
                PaintFn paint1 = [](double, double, int, int) { return 0.3; };
                b.solid(foot, ax, s.size * 0.62, s.size * 0.46, shape1, paint1,
                        bract, s.b, 3, 6);
                ShapeFn shape2 = [](double t, double, int j, int k) {
                    return std::pow(std::sin(math::kPi * t), 0.8) *
                           (((j + k) % 2) ? 1.06 : 0.92);
                };
                PaintFn zero = [](double, double, int, int) { return 0.0; };
                b.solid(vadd(foot, ax, s.size * 0.18), ax, s.size * 0.8,
                        s.size * 0.43, shape2, zero, s.a, s.a, 4, 7);
                ShapeFn shape3 = [](double t, double, int, int) {
                    return std::sin(math::kPi * t);
                };
                b.solid(vadd(foot, ax, s.size * 0.66), ax, s.size * 0.56,
                        s.size * 0.33, shape3, zero, seed, seed, 3, 6);
            }
        }

        void formBurr(Brush& b, FruitState& s) {
            const int n = static_cast<int>(std::max(
                3.0, math::jsRound(s.group * (0.7 + 0.6 * (*s.rng)()))));
            const double spread =
                s.size * std::sqrt(static_cast<double>(n)) * 0.85;
            s.hang(b, s.size * 0.5, s.size * 0.07);
            for (int i = 0; i < n; i++) {
                const math::Vec3 w =
                    s.level(static_cast<double>(i) * 2.4 + s.phase);
                const double q =
                    std::sqrt((static_cast<double>(i) + 0.5) / static_cast<double>(n));
                math::Vec3 at = vadd(s.tip, w, spread * q);
                at.y += s.size * (0.9 - 0.7 * q);
                math::Vec3 ax = w.clone().multiplyScalar(0.6 * q);
                ax.add(kUp);
                ax.normalize();
                b.cord(s.tip, at, s.size * 0.045, s.wood, 0.0, 3);
                const double r = s.size * 0.3;
                ShapeFn shape = [](double t, double, int, int) {
                    return std::sin(math::kPi * t);
                };
                PaintFn zero = [](double, double, int, int) { return 0.0; };
                b.solid(at, ax, 2.0 * r, r, shape, zero, s.a, s.a, 5, 7);
                Frame ray(ax);
                const int spikes = s.fine ? 46 : 16;
                for (int k = 0; k < spikes; k++) {
                    const double z = 1.0 - (2.0 * (k + 0.5)) / spikes;
                    math::Vec3 out =
                        ray(static_cast<double>(k) * 2.39996)
                            .multiplyScalar(std::sqrt(1.0 - z * z));
                    out.addScaledVector(ax, z);
                    const math::Vec3 root = vadd(vadd(at, ax, r), out, 0.86 * r);
                    math::Vec3 side = out.clone();
                    side.cross(ax);
                    side.normalize();
                    b.hair(root, out, side, r * 0.95,
                           r * (s.fine ? 0.09 : 0.17), s.a, s.b);
                }
            }
        }

        void dispatchForm(Brush& b, FruitState& s) {
            const char* f = s.form;
            if (sameStr(f, "knobbly")) formKnobbly(b, s);
            else if (sameStr(f, "spiny")) formSpiny(b, s);
            else if (sameStr(f, "soursop")) formSoursop(b, s);
            else if (sameStr(f, "scaled")) formScaled(b, s);
            else if (sameStr(f, "round")) formRound(b, s);
            else if (sameStr(f, "egg")) formEgg(b, s);
            else if (sameStr(f, "pod")) formPod(b, s);
            else if (sameStr(f, "bell")) formBell(b, s);
            else if (sameStr(f, "cashew")) formCashew(b, s);
            else if (sameStr(f, "star")) formStar(b, s);
            else if (sameStr(f, "hairy")) formHairy(b, s);
            else if (sameStr(f, "bunch")) formBunch(b, s);
            else if (sameStr(f, "corymb")) formCorymb(b, s);
            else if (sameStr(f, "axil")) formAxil(b, s);
            else if (sameStr(f, "stalked")) formStalked(b, s);
            else if (sameStr(f, "string")) formString(b, s);
            else if (sameStr(f, "figs")) formFigs(b, s);
            else if (sameStr(f, "wings")) formWings(b, s);
            else if (sameStr(f, "fourwing")) formFourwing(b, s);
            else if (sameStr(f, "balloon")) formBalloon(b, s);
            else if (sameStr(f, "disc")) formDisc(b, s);
            else if (sameStr(f, "bean")) formBean(b, s);
            else if (sameStr(f, "sausage")) formSausage(b, s);
            else if (sameStr(f, "aril")) formAril(b, s);
            else if (sameStr(f, "burr")) formBurr(b, s);
        }

        struct FruitSiteS {
            math::Vec3 base, out;
            int32_t branch = 0;
            double t = 0.0;
            double extra = 0.0;
            double clear = 0.0;
        };

        /* tree-fruit.js outerTips(): prefer shoots at the edge of the crown. */
        std::vector<FruitSiteS> outerTips(const Recipe& p,
                                          const std::vector<FruitTip>& tips,
                                          const FruitSpec& spec) {
            std::vector<FruitSiteS> result;
            if (tips.empty()) return result;
            if (sameStr(spec.site, "twig")) {
                std::vector<const FruitTip*> all;
                for (const FruitTip& tip : tips) {
                    if (tip.base.y > 0.24 * p.height) all.push_back(&tip);
                }
                const int n = static_cast<int>(
                    std::min(spec.count, static_cast<double>(all.size())));
                for (int k = 0; k < n; k++) {
                    const size_t idx = static_cast<size_t>(std::floor(
                        ((static_cast<double>(k) + 0.5) *
                         static_cast<double>(all.size())) /
                        static_cast<double>(n)));
                    const FruitTip& tip = *all[idx];
                    FruitSiteS site;
                    site.base = tip.base;
                    site.out = math::Vec3(tip.base.x, 0.0, tip.base.z).normalize();
                    site.branch = tip.branch;
                    site.extra = 0.0;
                    site.clear = 0.0;
                    result.push_back(site);
                }
                return result;
            }
            auto bin = [&](const math::Vec3& b) -> int {
                const int band =
                    static_cast<int>(std::floor((8.0 * b.y) / p.height));
                const int bearing = static_cast<int>(
                    std::floor((std::atan2(b.z, b.x) / math::kPi + 1.0) * 5.99));
                return 12 * band + bearing;
            };
            std::unordered_map<int, double> widest;
            for (const FruitTip& tip : tips) {
                const int key = bin(tip.base);
                const double dist = std::hypot(tip.base.x, tip.base.z);
                auto it = widest.find(key);
                if (it == widest.end()) widest.emplace(key, dist);
                else it->second = std::max(it->second, dist);
            }
            struct Ranked {
                int idx = 0;
                double reach = 0.0;
            };
            std::vector<Ranked> ranked;
            ranked.reserve(tips.size());
            for (size_t i = 0; i < tips.size(); i++) {
                const FruitTip& tip = tips[i];
                const int key = bin(tip.base);
                const double dist = std::hypot(tip.base.x, tip.base.z);
                const double w = widest[key];
                ranked.push_back(Ranked{static_cast<int>(i), dist - w});
            }
            std::stable_sort(ranked.begin(), ranked.end(),
                             [](const Ranked& m, const Ranked& n) {
                                 if (m.reach != n.reach) return m.reach > n.reach;
                                 return m.idx < n.idx;
                             });
            const int n = static_cast<int>(
                std::min(spec.count, static_cast<double>(tips.size())));
            const double keepCount = std::max(
                static_cast<double>(n), std::ceil(static_cast<double>(tips.size()) * 0.3));
            std::vector<Ranked> outer(ranked.begin(),
                                      ranked.begin() + static_cast<size_t>(keepCount));
            std::sort(outer.begin(), outer.end(),
                      [](const Ranked& m, const Ranked& n) { return m.idx < n.idx; });
            const double clear = p.height * 0.1 * p.leafSize;
            for (int k = 0; k < n; k++) {
                const size_t idx = static_cast<size_t>(std::floor(
                    ((static_cast<double>(k) + 0.5) *
                     static_cast<double>(outer.size())) /
                    static_cast<double>(n)));
                const FruitTip& tip = tips[static_cast<size_t>(outer[idx].idx)];
                FruitSiteS site;
                site.base = tip.base;
                site.out = math::Vec3(tip.base.x, 0.0, tip.base.z).normalize();
                site.branch = tip.branch;
                site.extra = 0.0;
                site.clear = clear;
                result.push_back(site);
            }
            return result;
        }

        /* tree-fruit.js oldWood(): fruit on the bole and heavy limbs. */
        std::vector<FruitSiteS> oldWood(const Recipe& p,
                                        const std::vector<FruitLimb>& limbs,
                                        const Batch& wood,
                                        const FruitSpec& spec,
                                        JsRandom& rng) {
            std::vector<FruitSiteS> sites;
            std::vector<const FruitLimb*> boughs;
            for (size_t i = 1; i < limbs.size(); i++) {
                if (!limbs[i].path.empty() && limbs[i].path.back().y > 0.2 * p.height)
                    boughs.push_back(&limbs[i]);
            }
            const FruitLimb* trunk = limbs.empty() ? nullptr : &limbs[0];
            const double onTrunk =
                sameStr(spec.site, "trunk") ? math::jsRound(spec.count * 0.45) : 0.0;
            math::Vec3 c;
            const int count = static_cast<int>(spec.count);
            for (int k = 0; k < count; k++) {
                const bool bole = static_cast<double>(k) < onTrunk || boughs.empty();
                if (bole && !sameStr(spec.site, "trunk")) break;
                const FruitLimb* limb = nullptr;
                if (bole) {
                    limb = trunk;
                } else {
                    const double frac = std::fmod(
                        (static_cast<double>(k) - onTrunk) * 0.618034 + rng() * 0.05,
                        1.0);
                    const size_t bi =
                        static_cast<size_t>(std::floor(frac * static_cast<double>(boughs.size())));
                    limb = bi < boughs.size() ? boughs[bi] : nullptr;
                }
                if (limb == nullptr) continue;
                double t;
                if (bole) {
                    t = 0.17 + 0.5 * ((static_cast<double>(k) + 0.6 * rng()) /
                                      std::max(1.0, onTrunk));
                } else if (sameStr(spec.form, "sausage")) {
                    t = 0.42 + 0.5 * rng();
                } else {
                    t = 0.12 + 0.42 * rng();
                }
                const uint32_t start = limb->start, sides = limb->sides,
                               segments = limb->segments;
                const int32_t branch = limb->branch;
                const int row = static_cast<int>(std::max(
                    1.0, std::min(static_cast<double>(segments) - 1.0,
                                  math::jsRound(t * static_cast<double>(segments)))));
                math::Vec3 atTemp;
                auto at = [&](int s) -> math::Vec3& {
                    const size_t off =
                        3u * (static_cast<size_t>(start) +
                              static_cast<size_t>(row) *
                                  (static_cast<size_t>(sides) + 1u) +
                              static_cast<size_t>(s));
                    atTemp.x = static_cast<double>(wood.pos[off]);
                    atTemp.y = static_cast<double>(wood.pos[off + 1u]);
                    atTemp.z = static_cast<double>(wood.pos[off + 2u]);
                    return atTemp;
                };
                c.set(0.0, 0.0, 0.0);
                for (uint32_t s = 0; s < sides; s++) c.add(at(static_cast<int>(s)));
                c.divideScalar(static_cast<double>(sides));
                int pick = static_cast<int>(
                    std::floor(rng() * static_cast<double>(sides)));
                if (!bole) {
                    double low = std::numeric_limits<double>::infinity();
                    const double lean = (rng() - 0.5) * 1.1;
                    for (uint32_t s = 0; s < sides; s++) {
                        math::Vec3 d = at(static_cast<int>(s));
                        d.sub(c).normalize();
                        const double score = d.y + lean * (d.x + d.z);
                        if (score < low) {
                            low = score;
                            pick = static_cast<int>(s);
                        }
                    }
                }
                const math::Vec3 base = at(pick).clone();
                math::Vec3 out = base.clone().sub(c);
                const double radius = out.length();
                if (radius < 1e-5) continue;
                out.divideScalar(radius);
                if (base.y < spec.size * 2.0 + 0.25) continue;
                math::Vec3 moved = base.clone();
                moved.addScaledVector(out, -0.25 * std::min(radius, 0.05));
                out.y = std::max(0.0, out.y);
                FruitSiteS site;
                site.base = moved;
                site.out = out;
                site.branch = branch;
                site.t = static_cast<double>(row) / static_cast<double>(segments);
                site.extra =
                    spec.size *
                    (bole ? (sameStr(spec.form, "soursop") ? 0.62 : 0.36) : 0.12) *
                    (0.8 + 0.4 * rng());
                site.clear = 0.0;
                sites.push_back(site);
            }
            return sites;
        }

    namespace {
        /* tree-fruit.js normals(): smooth each fruit grid from its triangles and
           weld the first and last column of closed tubes. */
        void fruitNormals(Batch& batch,
                          uint32_t first,
                          uint32_t firstTriangle,
                          const std::vector<LodGrid>& grids) {
            for (size_t i = static_cast<size_t>(first) * 3u;
                 i < static_cast<size_t>(batch.count) * 3u; i++)
                batch.nor[i] = 0.0f;
            math::Vec3 a, b, c;
            for (size_t i = static_cast<size_t>(firstTriangle) * 3u;
                 i < static_cast<size_t>(batch.triangles) * 3u; i += 3u) {
                const uint32_t ia = batch.idx[i];
                const uint32_t ib = batch.idx[i + 1u];
                const uint32_t ic = batch.idx[i + 2u];
                a.fromArray(batch.pos.data(), static_cast<size_t>(ia) * 3u);
                b.fromArray(batch.pos.data(), static_cast<size_t>(ib) * 3u).sub(a);
                c.fromArray(batch.pos.data(), static_cast<size_t>(ic) * 3u).sub(a);
                b.cross(c);
                for (uint32_t k = 0; k < 3u; k++) {
                    const size_t vi = static_cast<size_t>(batch.idx[i + k]) * 3u;
                    batch.nor[vi] = static_cast<float>(
                        static_cast<double>(batch.nor[vi]) + b.x);
                    batch.nor[vi + 1u] = static_cast<float>(
                        static_cast<double>(batch.nor[vi + 1u]) + b.y);
                    batch.nor[vi + 2u] = static_cast<float>(
                        static_cast<double>(batch.nor[vi + 2u]) + b.z);
                }
            }
            uint32_t start = first;
            for (const LodGrid& g : grids) {
                const uint32_t rows = g.rows, cols = g.cols;
                for (uint32_t j = 0; j <= rows; j++) {
                    const size_t l =
                        (static_cast<size_t>(start) +
                         static_cast<size_t>(j) * static_cast<size_t>(cols + 1u)) *
                        3u;
                    const size_t r = l + static_cast<size_t>(cols) * 3u;
                    if (g.flags & 8192u) {
                        for (size_t x = 0; x < 3u; x++) {
                            const float sum = batch.nor[l + x] + batch.nor[r + x];
                            batch.nor[l + x] = sum;
                            batch.nor[r + x] = sum;
                        }
                    }
                    for (uint32_t i = 0; i <= cols; i++) {
                        const size_t o = l + static_cast<size_t>(i) * 3u;
                        math::Vec3 v;
                        v.fromArray(batch.nor.data(), o);
                        v.normalize();
                        v.toArray(batch.nor.data(), o);
                    }
                }
                start += (rows + 1u) * (cols + 1u);
            }
        }
    }  // namespace
    }  // namespace

    bool treeFruitSpec(const Recipe& p, FruitSpec& out) {
        if (p.organ != Organ::Native) return false;
        if (p.asset != Asset::None) return false;
        if (!(p.density > 0.05)) return false;
        if (p.cutHeight != 0.0 && p.cutBranches == CutBranches::Clear) return false;
        switch (p.habit) {
            case Habit::Sapling:
            case Habit::Winter:
            case Habit::Dead:
            case Habit::Charred:
            case Habit::Pollarded:
            case Habit::Uprooted:
                return false;
            default:
                break;
        }
        const PlantRecord* rec = plantRecordFind("fruit", p.species);
        if (rec == nullptr) return false;
        out.form = rec->str("form");
        out.site = rec->str("site");
        out.colour = rec->str("colour");
        out.second = rec->str("second");
        out.count = rec->num("count");
        out.size = rec->num("size");
        out.group = rec->num("group");
        out.presetHeight = rec->num("presetHeight");
        return out.form != nullptr && out.site != nullptr && out.colour != nullptr &&
               out.second != nullptr;
    }

    bool fruitPatch(const Recipe& p, const Profile& profile) {
        if (profile.isTreeMesh) return false;
        FruitSpec spec;
        return treeFruitSpec(p, spec);
    }

    void paintFruitPatch(MapBuffers& out) {
        const uint32_t n = out.n;
        const uint32_t size =
            static_cast<uint32_t>(std::ceil((5.0 * static_cast<double>(n)) / 128.0));
        for (uint32_t y = 1; y <= size; y++) {
            for (uint32_t x = 1; x <= size; x++) {
                const size_t k = (static_cast<size_t>(y) * n + x) * 4u;
                out.albedo[k] = 255;
                out.albedo[k + 1u] = 255;
                out.albedo[k + 2u] = 255;
                out.albedo[k + 3u] = 255;
                out.normal[k] = 128;
                out.normal[k + 1u] = 128;
                out.normal[k + 2u] = 255;
                out.normal[k + 3u] = 255;
                out.orm[k] = 255;
                out.orm[k + 1u] = 130;
                out.orm[k + 2u] = 0;
                out.orm[k + 3u] = 255;
            }
        }
    }

    void growFruit(Batch& batch,
                   const Recipe& p,
                   const Profile& profile,
                   uint32_t seed,
                   const FruitSpec& spec,
                   const std::vector<FruitTip>& tips,
                   const std::vector<FruitLimb>& limbs,
                   const Batch& wood,
                   FruitClusters& out) {
        JsRandom rng(seed + 60607u);
        const bool fine = p.detail == Detail::Closeup;
        const double scale = std::min(
            1.0, std::max(0.3, spec.presetHeight > 0.0 ? p.height / spec.presetHeight
                                                       : 1.0));
        std::vector<FruitSiteS> sites;
        if (sameStr(spec.site, "tip") || sameStr(spec.site, "twig"))
            sites = outerTips(p, tips, spec);
        else
            sites = oldWood(p, limbs, wood, spec, rng);
        if (sites.empty()) return;

        out.present = true;
        out.first = batch.count;
        const uint32_t firstTriangle = batch.triangles;
        const bool treeMesh = profile.isTreeMesh;
        const double shrink = 1.0;
        Brush b(batch, out.grids, fine, treeMesh ? 0.0 : shrink, treeMesh, shrink);

        const math::Color a = math::Color::fromHex(spec.colour);
        const math::Color c = math::Color::fromHex(spec.second);
        const double size = spec.size * scale *
                            (spec.size < 0.03 ? 1.6
                                              : spec.size < 0.15 ? 1.4 : 1.2);
        const math::Color wood0 = math::Color::fromHex("#6b5638");
        const math::Color nut = math::Color::fromHex("#7f8468");
        for (const FruitSiteS& site : sites) {
            const bool keep = spec.size >= 0.06 && (out.mounts.size() % 3u) == 0u;
            FruitMount mount;
            mount.branch = site.branch;
            mount.t = site.t;
            mount.keep = keep;
            mount.start = batch.count;
            mount.gridStart = static_cast<uint32_t>(out.grids.size());
            out.mounts.push_back(mount);

            math::Vec3 base = site.base;
            if (site.clear != 0.0) {
                const double fall = sameStr(spec.form, "corymb")
                                        ? -0.06
                                        : 0.12 + 0.22 * rng();
                base = vadd(vadd(site.base, site.out, site.clear * 0.3), kDown,
                            site.clear * fall);
                b.cord(site.base, base,
                       std::min(size * 0.05, 0.004 + site.clear * 0.008), wood0,
                       0.0, 3);
            }
            const double phase = rng() * 2.0 * math::kPi;
            FruitState s;
            s.size = size;
            s.a = a;
            s.b = c;
            s.wood = wood0;
            s.nut = nut;
            s.dark = a;
            s.dark.multiplyScalar(0.92);
            s.fine = fine;
            s.rng = &rng;
            s.phase = phase;
            s.out = site.out;
            s.root = base;
            s.tip = base;
            s.base = base;
            s.extra = site.extra;
            s.group = spec.group;
            s.site = spec.site;
            s.form = spec.form;
            s.axis = math::Vec3(0.12 * std::cos(phase), -1.0,
                                0.12 * std::sin(phase))
                         .normalize();
            dispatchForm(b, s);
        }
        fruitNormals(batch, out.first, firstTriangle, out.grids);
    }

}  // namespace engine::proctree::detail

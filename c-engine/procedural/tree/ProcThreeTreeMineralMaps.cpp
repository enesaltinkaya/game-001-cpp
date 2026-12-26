/*
 * rocks/minerals/material.js paintMineral() — the painted atlas for the 100
 * mineral species (host stone, crystal faces, geodes, nodules and the massive
 * solid forms).  Ported from ProcThreeTree v2.27.0.
 */

#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        using Rgb = std::array<double, 3>;

        inline bool strIs(const char* s, const char* name) {
            return s && std::strcmp(s, name) == 0;
        }
        inline double clamp(double x) { return math::jsMax(0.0, math::jsMin(1.0, x)); }
        inline double mix(double a, double b, double t) { return a + (b - a) * t; }
        inline Rgb blend(const Rgb& a, const Rgb& b, double t) {
            return {mix(a[0], b[0], t), mix(a[1], b[1], t), mix(a[2], b[2], t)};
        }
        inline double line(double x, double k) { return clamp(1.0 - std::fabs(x) * k); }
        inline double smooth(double a, double b, double x) {
            const double t = clamp((x - a) / (b - a));
            return t * t * (3.0 - 2.0 * t);
        }
        inline Rgb ramp(const Rgb* stops, size_t count, double t) {
            const double q = clamp(t) * static_cast<double>(count - 1u);
            const size_t i = static_cast<size_t>(
                std::min<double>(static_cast<double>(count - 2u), std::floor(q)));
            return blend(stops[i], stops[i + 1u], q - static_cast<double>(i));
        }
        inline Rgb rgbHex(const char* hex) {
            double out[3] = {1.0, 1.0, 1.0};
            math::rgbFromHex(hex, out);
            return {out[0], out[1], out[2]};
        }
        inline Rgb mul(const Rgb& c, double k) { return {c[0] * k, c[1] * k, c[2] * k}; }

        /* Thin oxide films run through these colours as they thicken. */
        const char* kFilmHex[8] = {"#c79a4a", "#c0603f", "#a03a72", "#5a3fa8",
                                   "#2f62b8", "#2f9aa0", "#7fae5a", "#d0b54a"};
        const char* kPlayHex[6] = {"#2a49b8", "#1f8fc4", "#23b48a",
                                   "#7fc244", "#e0a02c", "#d0482f"};
        const char* kWhite = "#f7f7f2";

        struct Px {
            Rgb colour{1.0, 1.0, 1.0};
            double height = 0.5;
            double rough = 0.0;
            double metal = 0.0;
            double ao = 1.0;
        };
        struct Cell {
            double id = 0.0, hue = 0.0, dx = 0.0, dy = 0.0, dz = 0.0;
            double centre = 0.0, edge = 0.0;
        };

        void cellular(const StoneField& field, double x, double y, double z, double f,
                      Cell& out) {
            x *= f;
            y *= f;
            z *= f;
            double first = 9.0, second = 9.0;
            const double i = std::floor(x), j = std::floor(y), k = std::floor(z);
            for (int n = 0; n < 27; n++) {
                const double a = i - 1.0 + (n % 3);
                const double b = j - 1.0 + ((n / 3) % 3);
                const double c = k - 1.0 + (n / 9);
                const double dx = x - a - 0.5 - 0.45 * field.lattice(a, b, c);
                const double dy = y - b - 0.5 - 0.45 * field.lattice(a + 31.0, b, c);
                const double dz = z - c - 0.5 - 0.45 * field.lattice(a, b - 11.0, c);
                const double d = dx * dx + dy * dy + dz * dz;
                if (d < first) {
                    second = first;
                    first = d;
                    out.id = field.lattice(a + 7.0, b + 3.0, c);
                    out.hue = field.lattice(a, b + 17.0, c + 5.0);
                    out.dx = dx;
                    out.dy = dy;
                    out.dz = dz;
                } else if (d < second) {
                    second = d;
                }
            }
            out.centre = std::sqrt(first);
            out.edge = std::sqrt(second) - std::sqrt(first);
        }

        struct Ctx {
            const Recipe& p;
            const MineralLook& look;
            const StoneField& field;
            uint32_t seed;
            Rgb main, second, tint, speck;
            Cell cell;
            Px px;
            MoundOut mound;
            double finish = 1.0;
        };

        /* Host stone shared by the crystal layouts, mirrored so its corners join up. */
        void hostStone(Ctx& c, int side, double x, double y, Px& px) {
            const double f = c.look.scale * c.p.grain.value_or(1.0);
            const double u = (x + 1.0) / 2.0, v = (y + 1.0) / 2.0;
            double dx, dy, dz;
            if (side == 0) {
                dx = 1.0;
                dy = v;
                dz = u;
            } else if (side == 1) {
                dx = u;
                dy = 1.0;
                dz = v;
            } else {
                dx = u;
                dy = v;
                dz = 1.0;
            }
            const double len = math::hypot3(dx, dy, dz);
            dx = dx / len * 1.3;
            dy = dy / len * 1.3;
            dz = dz / len * 1.3;
            const double macro = c.field.noise(dx, dy, dz, 2.1);
            const double mid = c.field.noise(dx + 3.0, dy, dz, 7.0 * f);
            const double grit = c.field.noise(dx, dy + 2.0, dz, 24.0 * f);
            const double fine = c.field.noise(dx, dy, dz + 5.0, 72.0);
            double mark = clamp((mid * 0.7 + grit * 0.9 + 0.1) * 1.8) * c.look.speckles;
            double bump = 0.0;
            if (strIs(c.look.host, "schist")) {
                const double bed =
                    c.field.noise(0.4, dy * 1.6 + 0.24 * dx + 0.1 * macro, 1.7, 30.0);
                mark = clamp(0.3 + bed) * c.look.speckles;
                bump = 0.1 * bed;
                px.metal = 0.25 * clamp(grit * 2.0);
            } else if (strIs(c.look.host, "pegmatite") || strIs(c.look.host, "marble") ||
                       strIs(c.look.host, "feldspar") || strIs(c.look.host, "quartz")) {
                cellular(c.field, dx + 0.03 * mid, dy, dz, 15.0 * f, c.cell);
                const double dark =
                    strIs(c.look.host, "pegmatite")
                        ? smooth(0.45, 0.6, c.cell.id) * clamp(0.6 + mid)
                        : 0.0;
                mark = (0.5 * clamp(0.5 + 0.7 * c.cell.hue) + 0.8 * dark) * c.look.speckles;
                bump = 0.05 * c.cell.id - 0.06 * line(c.cell.edge, 9.0);
            }
            const double stain = clamp(0.2 + 0.9 * macro + 0.5 * mid);
            const double shade = 0.97 - 0.16 * stain + 0.12 * mid + 0.1 * grit + 0.06 * fine;
            const double pit = clamp((-grit - 0.5) * 1.5) * clamp(0.5 - 2.0 * macro);
            const Rgb base = blend(c.tint, c.speck, mark);
            const double chan[3] = {0.02, 0.07, 0.15};
            for (int i = 0; i < 3; i++)
                px.colour[i] = base[i] * shade * (1.0 - 0.35 * pit) *
                               (1.0 - chan[i] * stain);
            if (c.look.sand)
                for (int i = 0; i < 3; i++) px.colour[i] *= 0.95 + 0.14 * fine;
            px.height = 0.5 + bump + 0.1 * mid + 0.09 * grit + 0.04 * fine - 0.12 * pit;
            px.rough = 0.88 - 0.12 * clamp(mark);
            px.ao = 1.0 - 0.4 * pit;
        }

        struct Needle {
            double a, b, slope, reach, width;
        };

        /* The crystal-face painter, shared by the page layouts and the geode. */
        struct PageState {
            std::vector<Needle> needles;
            Rgb film[8];
            Rgb play[6];
            Rgb white;
        };

        PageState makePageState(Ctx& c) {
            PageState st;
            JsRandom rng(c.seed + 9u);
            const int n = c.look.needles ? 170 : 0;
            st.needles.reserve(static_cast<size_t>(n));
            for (int i = 0; i < n; i++) {
                const double a = rng() * 2.2 - 1.1;
                const double b = rng() * 2.4 - 1.2;
                const double half = rng() - 0.5;
                const double spread = rng() < 0.7 ? 0.5 : 2.4;
                const double slope = half * spread;
                const double reach = 0.15 + 0.6 * rng();
                const double width = 0.004 + 0.007 * rng();
                st.needles.push_back({a, b, slope, reach, width});
            }
            for (int i = 0; i < 8; i++) st.film[i] = rgbHex(kFilmHex[i]);
            for (int i = 0; i < 6; i++) st.play[i] = rgbHex(kPlayHex[i]);
            st.white = rgbHex(kWhite);
            return st;
        }

        Rgb filmOf(const PageState& st, double t) {
            return ramp(st.film, 8, t - std::floor(t));
        }

        double accentAt(Ctx& c, double v, double u, double patch) {
            const char* zone = c.look.zone;
            if (strIs(zone, "base")) return 1.0 - smooth(0.02, 0.5, v + 0.09 * patch);
            if (strIs(zone, "tip")) return smooth(0.5, 0.72, v + 0.06 * patch);
            if (strIs(zone, "bands"))
                return clamp(0.35 + 0.8 * c.field.noise(0.3, v + 0.006 * patch, 4.2, 7.0)) *
                       0.6;
            if (strIs(zone, "edge")) return clamp(0.5 - 0.8 * patch) * 0.55;
            if (strIs(zone, "perthite"))
                return clamp(c.field.noise(u * 0.5 + 0.05 * patch, v * 7.0 + 0.3 * patch, 2.2,
                                           7.0) *
                                 2.6 -
                             0.35) *
                       0.8;
            if (strIs(zone, "none")) return 0.0;
            return clamp(0.22 + 0.7 * patch);
        }

        void crystalFace(Ctx& c, const PageState& st, double tile, double x, double y,
                         Px& px) {
            const double v = (y + 1.0) / 2.0, u = x;
            const double z = tile * 5.3;
            const double patch = c.field.noise(u, y, z, 1.6);
            const double cloud = c.field.noise(u + 0.2 * patch, y, z + 2.0, 4.0);
            const double mid = c.field.noise(u, y, z + 7.0, 11.0);
            const double fine = c.field.noise(u, y, z, 46.0);
            const double along = 0.6 * c.field.noise(u * 1.7, y * 0.05, z + 3.0, 17.0) +
                                 0.6 * c.field.noise(u * 1.7, y * 0.03, z, 46.0);
            const double across = 0.6 * c.field.noise(u * 0.05, y * 2.4, z + 3.0, 15.0) +
                                  0.6 * c.field.noise(u * 0.03, y * 2.4, z + 1.0, 44.0);
            const double zone =
                accentAt(c, (tile == 1.0 && !strIs(c.look.zone, "patch")) ? 0.93 : v, u,
                         patch);
            Rgb colour = blend(c.main, c.second, zone);
            const bool metallic = c.p.metal > 0.5;
            const double wisp =
                c.look.veil *
                (clamp(cloud * 1.7 + 0.5 * mid - 0.12) * 0.6 +
                 0.5 * line(c.field.noise(u + 0.3 * cloud, y, z + 5.0, 2.4) + 0.05 * fine,
                            16.0));
            if (!metallic) colour = blend(colour, st.white, clamp(wisp) * 0.55);
            double shade = 1.0 + 0.07 * patch + 0.06 * cloud + 0.03 * fine;
            const double strength = tile == 1.0 ? 0.2 : 1.0;
            const double groove = c.look.stria > 0.0   ? along * c.look.stria * strength
                                  : c.look.stria < 0.0 ? -across * c.look.stria * strength
                                                       : 0.0;
            shade += groove * (metallic ? 0.09 : 0.055);
            double bump = 0.045 * groove + 0.004 * fine + 0.01 * mid;
            bump += 0.03 * cloud;
            px.rough = c.p.roughness * (1.0 + 0.35 * mid + 0.4 * std::fabs(groove)) +
                       0.05 * clamp(-cloud);
            if (c.look.cleave) {
                const double crack =
                    line(c.field.noise(u * 0.4 + y * 0.7, 2.1, z, 5.0) + 0.02 * mid, 26.0) +
                    line(c.field.noise(u * 0.8 - y * 0.5, 4.4, z, 4.0), 30.0);
                shade += (metallic ? -0.25 : 0.2) * crack;
                bump -= 0.1 * crack;
            }
            if (metallic) {
                px.metal = c.p.metal *
                           (1.0 - 0.45 * zone * (strIs(c.look.zone, "patch") ? 1.0 : 0.0));
                px.rough += 0.12 * clamp(patch) + 0.16 * zone;
                if (c.look.tarnish) {
                    const double tt =
                        0.12 +
                        (strIs(c.look.layout, "hopper")
                             ? 0.95 * (0.5 + 0.5 * c.field.noise(u, y, z, 1.1)) + 0.3 * tile
                             : 0.7 * patch + 0.3 * cloud);
                    const Rgb oxide = filmOf(st, tt);
                    colour = blend(colour, oxide,
                                   c.look.tarnish * (0.45 + 0.4 * clamp(0.5 + cloud)));
                }
            } else {
                px.metal = c.p.metal * 0.8;
            }
            if (c.look.sheen) {
                px.metal = std::max(px.metal, 0.2 * c.look.sheen);
                const double crease = line(c.field.noise(u, y, z, 3.4), 18.0);
                shade += 0.12 * crease;
                bump -= 0.05 * crease;
            }
            if (c.look.sand) {
                const double grain = c.field.noise(u, y, z, 74.0);
                const double clump = c.field.noise(u, y, z + 4.0, 21.0);
                shade += 0.16 * grain + 0.12 * clump;
                bump += 0.07 * grain + 0.06 * clump;
                px.rough = 0.9;
            }
            if (strIs(c.look.form, "puff")) {
                shade += 0.06 * c.field.noise(u, y, z, 60.0);
                bump += 0.12 * c.field.noise(u, y, z, 60.0);
            }
            if (strIs(c.look.form, "satin")) {
                shade += 0.05 * c.field.noise(u, y, z, 34.0);
                bump += 0.05 * c.field.noise(u, y, z, 34.0) + 0.03 * fine;
            }
            if (!st.needles.empty() && tile != 1.0) {
                for (const Needle& nd : st.needles) {
                    const double t = y - nd.b;
                    if (std::fabs(t) > nd.reach) continue;
                    const double hit = clamp(1.4 - std::fabs(u - nd.a - nd.slope * t * 0.35) /
                                                       nd.width);
                    if (hit) {
                        colour = blend(colour, c.second, hit * 0.92);
                        px.metal = std::max(px.metal, 0.3 * hit);
                    }
                }
            }
            for (int i = 0; i < 3; i++) px.colour[i] = clamp(colour[i] * shade);
            px.height = 0.5 + bump;
        }

        /* A second mineral that shares the specimen. */
        void otherMineral(Ctx& c, double x, double y, Px& px) {
            const Rgb mica = rgbHex("#b9b3a0");
            const double a = c.field.noise(x, y, 3.1, 5.0);
            const double b = c.field.noise(x, y, 8.4, 30.0);
            for (int i = 0; i < 3; i++) px.colour[i] = mica[i] * (1.0 + 0.16 * a + 0.08 * b);
            px.metal = 0.25;
            px.rough = 0.24 + 0.1 * b;
        }

        void geodeTile(Ctx& c, const PageState& st, const Rgb* rim, size_t rimCount,
                       double bands, double tile, double x, double y, Px& px) {
            const double layers = bands ? bands : 4.0;
            if (tile < 3.0) {
                crystalFace(c, st, tile, x, y, px);
                return;
            }
            if (tile == 3.0) {
                const double r = math::hypot3(x, y, 0.0);
                const double a = c.field.noise(x, y, 1.3, 2.6);
                const double b = c.field.noise(x, y, 4.1, 9.0);
                const double cc = c.field.noise(x, y, 2.2, 30.0);
                const double d = c.field.noise(x, y, 6.0, 78.0);
                const double pit = clamp((-b - 0.2) * 2.0);
                const Rgb base =
                    blend(c.tint, c.speck, clamp(0.25 + 0.7 * a + 0.5 * cc) * c.look.speckles);
                for (int i = 0; i < 3; i++)
                    px.colour[i] = base[i] * (0.92 + 0.12 * b + 0.12 * cc + 0.08 * d) *
                                   (1.0 - 0.35 * pit) * (0.94 + 0.06 * r);
                px.height = 0.5 + 0.16 * b + 0.1 * cc + 0.04 * d - 0.1 * pit;
                px.rough = 0.93;
                px.ao = 1.0 - 0.4 * pit;
                return;
            }
            if (tile == 4.0) {
                crystalFace(c, st, 0.0, x, -0.6, px);
                const double a = c.field.noise(x, y, 1.0, 14.0);
                for (int i = 0; i < 3; i++) px.colour[i] *= 0.8 + 0.2 * a;
                px.height = 0.5 + 0.2 * a;
                px.rough = 0.4;
                return;
            }
            /* Tile 5 crosses the wall: rind at the top, crystals at the bottom. */
            const double u = x, t = (1.0 - y) / 2.0;
            const double m = std::fabs(u);
            const double wave = 0.05 * c.field.noise(m, 0.4, 2.0, 3.0) +
                                0.02 * c.field.noise(m, y, 7.0, 15.0);
            const double depth = clamp(t + wave);
            const double fine = c.field.noise(m, y, 3.0, 60.0);
            const double grit = c.field.noise(m, y, 9.0, 26.0);
            const double rind = 1.0 - smooth(0.1, 0.19, depth);
            const double q = clamp((depth - 0.14) / 0.6) * layers;
            const double ii = std::floor(q);
            auto pick = [&](double k) { return 0.5 + 0.5 * c.field.lattice(k, 5.0, 9.0); };
            auto shadeOf = [&](double k) {
                return ramp(rim, rimCount,
                            bands ? pick(k) : k / layers + 0.2 * (pick(k) - 0.5));
            };
            Rgb colour = blend(shadeOf(ii), shadeOf(ii + 1.0), smooth(0.55, 1.0, q - ii));
            const double spar = smooth(0.74, 0.86, depth);
            crystalFace(c, st, 0.0, m * 0.9, -0.55 + 0.2 * fine, px);
            const Rgb inner = px.colour;
            const double comb = c.field.noise(m * 3.0, y * 0.4, 5.0, 22.0);
            colour = blend(colour, inner, spar);
            const Rgb crust =
                blend(c.tint, c.speck,
                      clamp(0.3 + c.field.noise(m, y, 8.0, 22.0)) * c.look.speckles);
            const Rgb mixed = blend(colour, crust, rind);
            for (int i = 0; i < 3; i++)
                px.colour[i] = clamp(mixed[i] * (0.95 + 0.06 * fine + 0.08 * grit +
                                                 0.12 * comb * spar));
            px.rough = mix(mix(0.58, 0.42, spar), 0.92, rind);
            px.height = 0.5 + 0.06 * fine + 0.06 * grit + 0.14 * comb * spar +
                        0.1 * rind * fine;
            px.metal = 0.0;
        }

        void noduleTile(Ctx& c, const PageState& st, const Outline& edge, const Rgb* bands,
                        size_t bandCount, double tile, double x, double y, Px& px) {
            if (tile >= 3.0) {
                const double a = c.field.noise(x, y, 1.3, 2.6);
                const double b = c.field.noise(x, y, 4.1, 9.0);
                const double cc = c.field.noise(x, y, 2.2, 32.0);
                const Rgb base =
                    blend(c.tint, c.speck, clamp(0.25 + 0.6 * a + 0.6 * cc) * c.look.speckles);
                for (int i = 0; i < 3; i++)
                    px.colour[i] = base[i] * (0.9 + 0.14 * b + 0.14 * cc);
                px.height = 0.5 + 0.16 * b + 0.1 * cc;
                px.rough = 0.92;
                return;
            }
            /* The first two pages hold one continuous sawn face. */
            const double wide = x + (tile - 0.5) / (0.5 - kStoneInset);
            const double gx = (wide / 1.94) * 1.24, gz = (y / 0.98) * 1.24;
            const double angle = std::atan2(gz, gx);
            const double r = math::hypot3(gx, gz, 0.0) / edge(angle);
            const double slow = c.field.noise(gx, gz, 1.7, 1.5);
            const double mid = c.field.noise(gx, gz, 4.2, 4.5);
            const double fine = c.field.noise(gx, gz, 8.0, 42.0);
            const double rind = smooth(0.93, 0.965, r + 0.012 * mid);
            Rgb colour{1.0, 1.0, 1.0};
            px.rough = c.p.roughness;
            if (strIs(c.look.form, "agate")) {
                const double corner =
                    0.09 * std::fabs(std::sin(angle * 2.5 + slow * 1.4)) * (1.0 - r) *
                    smooth(0.12, 0.5, r);
                const double q = (r + corner + 0.1 * slow + 0.016 * mid) * 44.0;
                const double ii = std::floor(q);
                auto pick = [&](double k) { return 0.5 + 0.5 * c.field.lattice(k, 3.0, 2.0); };
                const double heart = smooth(0.4, 0.3, r + 0.09 * slow);
                auto tone = [&](double k) { return ramp(bands, std::min<size_t>(4, bandCount), pick(k)); };
                colour = blend(tone(ii), tone(ii + 1.0), smooth(0.5, 0.95, q - ii));
                auto red = [&](double k) {
                    return ramp(bands + std::min<size_t>(4, bandCount),
                                bandCount > 4 ? bandCount - 4 : 0, pick(k + 40.0));
                };
                if (bandCount > 4)
                    colour = blend(colour, blend(red(ii), red(ii + 1.0), smooth(0.4, 1.0, q - ii)),
                                   heart);
                cellular(c.field, gx, gz, 0.2, 16.0, c.cell);
                const double druse = smooth(0.2, 0.16, r + 0.1 * slow + 0.04 * mid);
                const double spar =
                    0.62 + 0.24 * c.cell.hue + 0.3 * line(c.cell.edge, 7.0);
                const Rgb quartz{0.86 * spar, 0.85 * spar, 0.86 * spar};
                colour = blend(colour, quartz, druse);
                if (bandCount > 4)
                    colour = blend(colour, bands[4], 0.75 * line(r - 0.86 + 0.02 * slow, 40.0));
                px.height = 0.5 + 0.004 * fine;
            } else if (strIs(c.look.form, "thunderegg")) {
                const double star =
                    0.42 + 0.17 * std::cos(5.0 * angle + 0.8 + 0.8 * slow) + 0.08 * mid +
                    0.05 * slow;
                const double inside = smooth(0.02, -0.01, r - star);
                const double q = (r / star) * 9.0 + 0.5 * slow;
                const double ii = std::floor(q);
                auto pick = [&](double k) { return 0.5 + 0.5 * c.field.lattice(k, 7.0, 4.0); };
                const size_t off = std::min<size_t>(3, bandCount);
                const size_t cnt = bandCount - off;
                const Rgb core = blend(ramp(bands + off, cnt, pick(ii)),
                                       ramp(bands + off, cnt, pick(ii + 1.0)),
                                       smooth(0.5, 1.0, q - ii));
                cellular(c.field, gx, gz, 0.3, 8.0, c.cell);
                const double spot = smooth(0.42, 0.3, c.cell.centre);
                const Rgb shell = mul(blend(bands[0], bands[1],
                                            clamp(0.35 + 0.8 * mid + 0.5 * spot * c.cell.id)),
                                      0.95 + 0.12 * fine);
                colour = blend(blend(shell, bands[2], 0.85 * line(r - star - 0.018, 34.0)), core,
                               inside);
                px.rough = mix(0.5, c.p.roughness, inside);
                px.height = 0.5 + 0.02 * fine * (1.0 - inside);
            } else {
                cellular(c.field, gx + 0.05 * mid, gz + 0.05 * slow, 0.4, 2.1, c.cell);
                const double width = 0.34 * smooth(1.0, 0.35, r) + 0.05;
                const double vein = c.cell.edge / width + 0.12 * mid;
                const Rgb mud = mul(bands[0], 0.92 + 0.12 * mid + 0.12 * fine);
                const double filled = smooth(1.04, 0.96, vein);
                const Rgb calcite = blend(
                    blend(bands[1], bands[2], smooth(0.9, 0.62, vein)), bands[3],
                    smooth(0.34, 0.1, vein + 0.1 * fine));
                colour = blend(mud, mul(calcite, 0.96 + 0.1 * fine), filled);
                px.rough = mix(0.62, 0.2, filled);
                px.height = 0.5 + 0.02 * fine;
            }
            const Rgb crust = blend(c.tint, c.speck, clamp(0.4 + mid));
            const Rgb out = blend(colour, crust, rind);
            for (int i = 0; i < 3; i++) px.colour[i] = clamp(out[i] * (1.0 + 0.03 * slow));
            px.rough = mix(px.rough, 0.9, rind);
        }

        // ── solidPainter ─────────────────────────────────────────────────────

        void solidTile(Ctx& c,
                       const PageState& st,
                       const std::function<double(double, double, double, MoundOut&)>* bumpFn,
                       double tile,
                       double a,
                       double b,
                       Px& px) {
            if (tile > 5.0) return;
            math::Vec3 d;
            stoneProject(static_cast<int>(tile), a, b, d);
            double x = 0.0, y = 0.0, z = 0.0, cut = 0.0, crack = 0.0;
            MoundOut& m = c.mound;
            if (bumpFn) {
                const double r = 0.74 + (*bumpFn)(d.x, d.y, d.z, m);
                x = d.x * r;
                y = d.y * r;
                z = d.z * r;
            } else {
                StoneSample s;
                c.field.sample(d, s);
                x = s.x;
                y = s.y;
                z = s.z;
                cut = s.cut;
                crack = s.crack;
            }
            const double g = c.p.grain.value_or(1.0);
            const double slow = c.field.noise(x, y, z, 1.5);
            const double mid = c.field.noise(x + 0.2 * slow, y, z, 5.0);
            const double small = c.field.noise(x, y, z, 14.0 * g);
            const double fine = c.field.noise(x, y, z, 48.0 * g);
            const double warp = 0.16 * slow + 0.05 * mid;
            Rgb colour = c.main;
            double shade = 1.0, bump = 0.05 * mid + 0.04 * small + 0.015 * fine;
            double rough = c.p.roughness, metal = 0.0, ao = 1.0 - 0.45 * crack;
            const char* form = c.look.form;
            if (strIs(form, "cloud")) {
                const double heal =
                    line(c.field.noise(x + warp, y, z, 2.3) + 0.03 * small, 26.0) +
                    0.8 * line(c.field.noise(x, y + warp, z + 4.0, 3.1) + 0.03 * mid, 32.0);
                colour = blend(c.main, c.second, clamp(0.2 + 0.8 * slow + 0.35 * mid) * 0.8);
                colour = blend(colour, Rgb{0.98, 0.96, 0.95},
                               clamp(heal) * 0.5 * c.look.veil + 0.12 * clamp(small));
                shade = 1.0 + 0.05 * mid;
                rough += 0.12 * clamp(small);
            } else if (strIs(form, "sparkle")) {
                cellular(c.field, x, y, z, 26.0 * g, c.cell);
                const double glint = clamp(c.cell.id * 3.0 - 1.9);
                colour = blend(c.main, c.second, clamp(0.3 + 0.6 * slow + 0.4 * small) * 0.6);
                shade = 0.96 + 0.1 * c.cell.hue + 0.45 * glint;
                metal = 0.55 * glint;
                rough -= 0.2 * glint;
                bump += 0.05 * c.cell.hue;
            } else if (strIs(form, "chatoyant")) {
                const double across = 0.78 * y + 0.5 * x + 0.05 * slow +
                                      0.022 * c.field.noise(x, z, 0.3, 6.0);
                const double band = c.field.noise(0.4, across, 1.9, 8.5) +
                                    0.35 * c.field.noise(0.8, across, 4.1, 26.0);
                const double sheen =
                    0.5 + 0.5 * std::sin(band * 5.0 + 3.5 * (0.6 * x - 0.4 * z) + 1.5 * slow);
                const double fibre = c.field.noise(across * 1.4, x * 0.5 - y * 0.7, z * 0.3, 64.0);
                const Rgb stops[4] = {mul(c.main, 0.42), c.main, blend(c.main, c.second, 0.6),
                                      c.second};
                colour = ramp(stops, 4, clamp(0.5 + 0.75 * band) * 0.62 + 0.38 * sheen);
                shade = 0.96 + 0.13 * fibre;
                bump = 0.01 * fibre;
                metal = 0.22 * sheen;
            } else if (strIs(form, "satin")) {
                colour = blend(c.main, c.second,
                               clamp(0.25 + 0.75 * slow + 0.4 * m.q - 0.2));
                shade = 0.86 + 0.16 * m.crease + 0.03 * fine;
                bump = 0.02 * fine + 0.02 * small;
                ao = 0.55 + 0.45 * m.crease;
            } else if (strIs(form, "glow")) {
                const double band =
                    c.field.noise(0.4, 0.7 * x + 0.6 * y - 0.3 * z + 0.4 * warp, 2.2, 7.0);
                colour = blend(c.main, c.second, clamp(0.3 + 0.7 * slow + 0.45 * band) * 0.8);
                shade = 0.95 + 0.08 * mid + 0.03 * fine;
                bump = 0.02 * small + 0.01 * fine;
            } else if (strIs(form, "breccia")) {
                cellular(c.field, x + 0.9 * warp + 0.08 * mid, y + 0.14 * mid,
                         z + 0.5 * warp + 0.03 * small, 2.6 + 1.1 * slow, c.cell);
                const double id = c.cell.id, hue = c.cell.hue, edge = c.cell.edge;
                const double vein = clamp((0.07 + 0.16 * mid + 0.05 * slow - edge) * 13.0);
                const double lines =
                    c.field.noise(0.4, edge + 0.4 * x * hue + 0.08 * small, id * 3.0, 12.0);
                const Rgb stops[3] = {mul(c.main, 0.62), c.main,
                                      blend(c.main, Rgb{0.86, 0.52, 0.2}, 0.55)};
                colour = ramp(stops, 3, 0.5 + 0.42 * id + 0.24 * lines);
                colour = blend(colour,
                               blend(c.second, Rgb{0.95, 0.93, 0.88}, clamp(0.5 + small)),
                               vein * 0.92);
                shade = 0.96 + 0.06 * small + 0.04 * fine;
                bump = 0.03 * small - 0.04 * vein;
            } else if (strIs(form, "rind")) {
                const double crust =
                    smooth(0.22, 0.4, slow * 0.9 + 0.35 * mid + 0.3 * d.y - 0.03);
                colour = blend(c.main, c.second,
                               clamp(0.3 + 1.1 * mid * 0.7 +
                                     0.5 * c.field.noise(0.3, y + 0.6 * warp, 1.0, 9.0)) *
                                   0.8);
                const Rgb earth = mul(blend(c.tint, c.speck, clamp(0.5 + small)),
                                      0.9 + 0.2 * mid);
                colour = blend(colour, earth, crust);
                shade = 0.97 + 0.06 * fine;
                rough = mix(rough, 0.9, crust);
                bump += crust * (0.1 + 0.08 * small);
            } else if (strIs(form, "opal")) {
                const double seam =
                    c.field.noise(x * 0.8 + 0.5 * warp, y * 1.5, z * 0.8, 2.4) + 0.12 * mid;
                const double open = smooth(0.0, 0.06, seam);
                cellular(c.field, x + 0.14 * mid + 0.03 * small, y + 0.08 * small, z, 7.0,
                         c.cell);
                const double flash =
                    clamp(0.35 + 0.55 * c.cell.id + 0.5 * slow + 0.28 * mid);
                colour = blend(ramp(st.play, 6, flash * 0.86), c.main,
                               0.22 + 0.25 * clamp(-c.cell.hue));
                colour = blend(colour, c.second, 0.24 * clamp(c.cell.hue));
                const Rgb iron = mul(
                    blend(c.tint, c.speck,
                          clamp(0.4 + 0.8 * small +
                                0.4 * c.field.noise(0.3, y + warp, 2.0, 22.0))),
                    0.95 + 0.2 * mid);
                colour = blend(iron, colour, open);
                shade = 0.98 + 0.12 * line(c.cell.edge, 12.0) * open;
                rough = mix(0.72, rough, open);
                bump = mix(0.08 * small + 0.05 * mid, 0.004 * fine, open);
            } else if (strIs(form, "labrador")) {
                const double plane = 0.62 * x + 0.5 * y - 0.35 * z;
                const double zone = c.field.noise(0.3, plane + 0.18 * warp, 2.2, 3.2) +
                                    0.35 * c.field.noise(x, y, z, 3.0);
                const double flash = smooth(-0.12, 0.3, zone);
                const double lath = c.field.noise(0.6 * plane, x - z, y * 0.3, 26.0);
                const Rgb stops[4] = {rgbHex("#1c3f9c"), c.second, rgbHex("#35b7b4"),
                                      rgbHex("#c0a03c")};
                const Rgb hue = ramp(stops, 4,
                                     clamp(0.32 + 0.5 * slow +
                                           0.45 * c.field.noise(x, y, z + 3.0, 2.6)));
                colour = blend(mul(c.main, 0.9 + 0.3 * mid), hue, flash * 0.85);
                const double crackle =
                    line(c.field.noise(0.3, plane * 1.1 + 0.02 * mid, 6.0, 13.0), 13.0) +
                    0.7 * line(c.field.noise(2.0, x - 0.8 * z + 0.02 * small, 1.0, 9.0), 16.0);
                shade = 0.94 + 0.16 * lath - 0.34 * clamp(crackle);
                metal = 0.3 * flash;
                bump = 0.02 * lath - 0.07 * crackle;
            } else if (strIs(form, "lapis")) {
                const double calcite =
                    clamp((c.field.noise(x + warp, y * 1.4, z, 3.4) + 0.4 * mid + 0.2 * small -
                           0.52) *
                          2.6) +
                    0.6 * line(c.field.noise(x, y + warp, z, 2.7), 22.0) * clamp(mid * 3.0);
                const double speckle = c.field.noise(x, y, z, 30.0);
                const double run =
                    clamp(0.4 + 1.4 * c.field.noise(x * 0.7, y * 2.0 + warp, z, 3.0));
                const double pyrite =
                    clamp((speckle + 0.3 * small - 0.5 + 0.12 * run) * 9.0) * run;
                colour = blend(c.main, mul(c.main, 0.5), clamp(0.4 - mid - 0.5 * small));
                colour = blend(colour, Rgb{0.82, 0.84, 0.88}, clamp(calcite) * 0.62);
                colour = blend(colour, c.second, pyrite);
                shade = 0.98 + 0.1 * small + 0.08 * fine;
                metal = 0.95 * pyrite;
                rough = mix(rough, 0.24, pyrite);
            } else if (strIs(form, "web")) {
                cellular(c.field, x + 0.3 * warp, y, z, 4.2, c.cell);
                const double web = clamp((0.1 + 0.08 * mid - c.cell.edge) * 12.0) *
                                   clamp(0.6 + slow * 1.4);
                const double earth = clamp(1.0 - m.crease * 1.7);
                colour = blend(c.main, c.second, clamp(0.3 + 0.6 * slow + 0.3 * small) * 0.7);
                colour = blend(colour, blend(c.tint, Rgb{0.16, 0.1, 0.07}, 0.4),
                               clamp(web * 0.85 + earth * 0.8));
                shade = 0.95 + 0.07 * small + 0.05 * fine;
                ao = 0.6 + 0.4 * m.crease;
                rough += 0.2 * web;
                bump = 0.03 * small + 0.02 * fine - 0.05 * web;
            } else if (strIs(form, "swirl")) {
                const double ax = x + 0.34 * c.field.noise(x, y, z, 2.2);
                const double ay = y + 0.34 * c.field.noise(x + 5.0, y, z,2.2);
                const double bend = c.field.noise(ax, ay, z, 2.4);
                const double fibre = c.field.noise(bend * 2.2, ax * 0.35, ay * 0.35, 24.0) +
                                     0.5 * c.field.noise(bend * 2.4, z * 0.3, ax * 0.3, 62.0);
                const Rgb stops[4] = {mul(c.main, 0.5), c.main, blend(c.main, c.second, 0.55),
                                      c.second};
                colour = ramp(stops, 4, clamp(0.5 + 0.5 * fibre + 0.5 * bend));
                const double dark =
                    clamp((c.field.noise(x, y, z + 9.0, 6.0) + 0.4 * small - 0.42) * 5.0);
                colour = blend(colour, Rgb{0.1, 0.08, 0.1}, dark * 0.85);
                metal = 0.12 * clamp(fibre);
                bump = 0.03 * fibre;
            } else if (strIs(form, "kidney")) {
                colour = blend(c.main, c.second,
                               clamp(0.12 + 0.35 * slow + 0.8 * (1.0 - m.crease)));
                const double ray = c.field.noise(m.x * 0.6, m.z * 0.6, m.id * 3.0, 32.0);
                shade = 0.9 + 0.12 * m.crease + 0.05 * ray;
                metal = c.p.metal * m.crease;
                rough = mix(0.75, rough, m.crease) + 0.05 * small;
                if (c.look.tarnish)
                    colour = blend(colour, filmOf(st, 0.3 + slow + 0.3 * m.id),
                                   c.look.tarnish * clamp(0.3 + mid));
                bump = 0.012 * ray + 0.01 * fine;
                ao = 0.5 + 0.5 * m.crease;
            } else if (strIs(form, "malachite")) {
                const double depth =
                    (1.0 - std::sqrt(std::max(0.0, 1.0 - m.q))) * 9.0 + 0.5 * slow +
                    0.12 * mid + 5.0 * m.id;
                const double ii = std::floor(depth);
                auto pick = [&](double k) { return 0.5 + 0.5 * c.field.lattice(k, 11.0, 6.0); };
                const double t = mix(pick(ii), pick(ii + 1.0), smooth(0.35, 0.9, depth - ii));
                const Rgb stops[4] = {mul(c.main, 0.5), c.main, blend(c.main, c.second, 0.55),
                                      c.second};
                colour = ramp(stops, 4, t);
                shade = 0.9 + 0.1 * m.crease + 0.04 * fine;
                ao = 0.6 + 0.4 * m.crease;
                bump = 0.02 * (t - 0.5) + 0.01 * fine;
            } else if (strIs(form, "tarnish")) {
                const double t = 0.35 + 0.62 * slow + 0.4 * mid + 0.16 * small;
                colour = blend(c.main, filmOf(st, t), 0.78 * c.p.metal);
                const double gangue =
                    clamp((c.field.noise(x + 7.0, y, z, 3.1) + 0.3 * small - 0.46) * 6.0);
                colour = blend(colour, blend(c.tint, c.speck, clamp(0.5 + small)), gangue);
                shade = 0.9 + 0.14 * small + 0.08 * fine;
                metal = c.p.metal * (1.0 - gangue);
                rough += 0.14 * clamp(small) + 0.4 * gangue;
                bump = 0.09 * mid + 0.09 * small + 0.03 * fine;
            } else if (strIs(form, "banded")) {
                const double bed = y + 0.16 * x + 0.05 * z + 0.24 * warp +
                                   0.018 * c.field.noise(x, y, z, 9.0);
                const double q = bed * 11.0;
                const double ii = std::floor(q);
                auto pick = [&](double k) { return 0.5 + 0.5 * c.field.lattice(k, 2.0, 13.0); };
                const double t = mix(pick(ii), pick(ii + 1.0), smooth(0.8, 0.98, q - ii));
                const double thin = c.field.noise(0.3, bed, 2.0, 60.0);
                const double iron = smooth(0.56, 0.42, t);
                const double gold = smooth(0.88, 0.93, t);
                colour = blend(mul(c.second, 1.0 + 0.22 * thin),
                               mul(c.main, 0.85 + 0.25 * thin), iron);
                colour = blend(colour, Rgb{0.8, 0.55, 0.2}, gold * 0.85);
                shade = 0.96 + 0.1 * small + 0.06 * fine;
                metal = c.p.metal * iron;
                rough = mix(0.5, rough, iron);
                bump = 0.05 * (iron - 0.5) + 0.03 * thin + 0.03 * small;
            } else if (strIs(form, "cinnabar")) {
                const double vein =
                    clamp((0.32 + 0.9 * c.field.noise(x + warp, y, z, 2.6) + 0.45 * mid +
                           0.3 * small) *
                          2.0);
                colour = blend(blend(c.second, c.tint, clamp(0.4 + small)),
                               blend(c.main, mul(c.main, 0.5), clamp(0.25 - small - 0.4 * fine)),
                               vein);
                shade = 0.96 + 0.1 * fine;
                const double spark = clamp((fine - 0.4) * 5.0) * vein;
                metal = c.p.metal * vein + 0.4 * spark;
                rough = mix(0.6, rough, vein) - 0.15 * spark;
                bump = 0.08 * small + 0.05 * fine + 0.04 * vein;
            } else if (strIs(form, "pisolite")) {
                cellular(c.field, x, y, z, 6.4 * g, c.cell);
                const double r = 0.33 + 0.12 * c.cell.hue;
                const double inside = smooth(r + 0.03, r - 0.03, c.cell.centre);
                const double ring = 0.5 + 0.5 * std::sin((c.cell.centre / r) * 9.0);
                const Rgb pellet =
                    blend(mul(c.main, 0.72), c.second,
                          clamp(0.4 + 0.5 * c.cell.id + 0.2 * ring));
                colour = blend(blend(c.main, c.second, clamp(0.35 + 0.6 * slow + 0.3 * small)),
                               pellet, inside);
                shade = 0.95 + 0.1 * small + 0.1 * fine;
                bump = inside * 0.32 *
                           std::sqrt(std::max(0.0, 1.0 - std::pow(c.cell.centre / r, 2.0))) +
                       0.05 * small + 0.04 * fine;
                ao *= 1.0 - 0.35 * line(c.cell.centre - r, 14.0);
            } else if (strIs(form, "nugget")) {
                colour = blend(c.main, c.second, clamp(0.35 + 0.6 * mid + 0.4 * small));
                const double dirt = clamp((0.34 - m.crease) * 2.2);
                colour = blend(colour, Rgb{0.24, 0.17, 0.1}, dirt * 0.7);
                shade = 0.95 + 0.06 * small + 0.05 * fine;
                metal = c.p.metal * (1.0 - 0.7 * dirt);
                rough += 0.12 * fine + 0.35 * dirt;
                bump = 0.06 * small + 0.035 * fine - 0.1 * clamp(-small * 3.0 - 0.9);
                ao = 0.65 + 0.35 * m.crease;
            } else if (strIs(form, "goldvein")) {
                const double path =
                    c.field.noise(x + warp, y, z, 2.1) + 0.12 * mid + 0.05 * small;
                const double vein =
                    clamp((0.13 + 0.16 * mid + 0.16 * small - std::fabs(path)) * 14.0) *
                    clamp((0.75 + 1.4 * slow + mid) * 2.0);
                const double rust = clamp(1.0 - std::fabs(path) * 5.0) * clamp(0.4 + mid);
                colour = blend(c.main, Rgb{0.98, 0.97, 0.94},
                               clamp(0.4 + slow + 0.4 * small) * 0.7);
                colour = blend(colour, Rgb{0.62, 0.42, 0.24}, rust * 0.5);
                colour = blend(colour, c.second, clamp(vein));
                shade = 0.95 + 0.07 * small + 0.05 * fine;
                metal = c.p.metal * clamp(vein);
                rough = mix(0.5, rough, clamp(vein));
                bump = 0.05 * small + 0.12 * clamp(vein) * (0.7 + fine);
            }
            const double worn = 1.0 - 0.18 * cut;
            for (int i = 0; i < 3; i++)
                px.colour[i] = clamp(colour[i] * shade * worn * (1.0 - 0.35 * crack));
            px.height = 0.5 + bump - 0.12 * crack;
            px.rough = rough + 0.2 * crack;
            px.metal = metal;
            px.ao = ao;
        }

    }  // namespace

    void paintMineral(const Recipe& p, const MineralLook& look, uint32_t seed,
                      const double tint[3], MapBuffers& out) {
        const uint32_t n = out.n;
        const bool solid =
            strIs(look.layout, "solid") || strIs(look.layout, "botryoid");
        const StoneField field(p, seed);
        Ctx c{p, look, field, seed, {}, {}, {}, {}, {}, {}, {}, {}};
        c.main = rgbHex(p.mineral ? p.mineral : "#ffffff");
        c.second = rgbHex(p.accent ? p.accent : "#ffffff");
        c.tint = {tint[0], tint[1], tint[2]};
        c.speck = rgbHex(look.speckle);
        c.finish = strIs(p.variant, "polished") ? 0.45 : strIs(p.variant, "worn") ? 1.7 : 1.0;

        PageState st = makePageState(c);
        Outline edge = makeOutline(seed);
        Rgb rim[3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
        for (int i = 0; i < look.rimCount && i < 3; i++) rim[i] = rgbHex(look.rim[i]);
        Rgb bands[6] = {};
        for (int i = 0; i < look.bandColoursCount && i < 6; i++)
            bands[i] = rgbHex(look.bandColours[i]);
        MoundField mounds;
        const bool hasMounds = strIs(look.layout, "botryoid");
        if (hasMounds) {
            const int count = static_cast<int>(
                std::max(1.0, math::jsRound(look.n * p.crystalCount)));
            mounds = moundField(seed, count, look.s0 * p.crystalSize,
                                look.s1 * p.crystalSize);
        }
        NuggetField nugget{&field};
        const bool isNugget = !hasMounds && strIs(look.form, "nugget");
        std::function<double(double, double, double, MoundOut&)> bump;
        if (hasMounds)
            bump = [&mounds](double x, double y, double z, MoundOut& m) {
                return mounds(x, y, z, m);
            };
        else if (isNugget)
            bump = [&nugget](double x, double y, double z, MoundOut& m) {
                return nugget(x, y, z, m);
            };
        const double relief = p.relief.value_or(1.0);

        for (uint32_t j = 0, i = 0; j < n; j++) {
            for (uint32_t k = 0; k < n; k++, i++) {
                const double u = (3.0 * (k + 0.5)) / n;
                const double v = (2.0 * (j + 0.5)) / n;
                const double col = std::floor(u), row = std::floor(v);
                Px& px = c.px;
                px.height = 0.5;
                px.rough = p.roughness;
                px.metal = 0.0;
                px.ao = 1.0;
                const double tile = col + 3.0 * row;
                const double fx = (u - col - 0.5) / (0.5 - kStoneInset);
                const double fy = (v - row - 0.5) / (0.5 - kStoneInset);
                if (solid) {
                    solidTile(c, st, bump ? &bump : nullptr, tile, fx, fy, px);
                } else if (strIs(look.layout, "geode")) {
                    geodeTile(c, st, rim, look.rimCount ? look.rimCount : 1u, look.bands, tile, fx,
                              fy, px);
                } else if (strIs(look.layout, "nodule")) {
                    noduleTile(c, st, edge, bands,
                               look.bandColoursCount ? look.bandColoursCount : 1u, tile, fx,
                               fy, px);
                } else if (tile >= 3.0) {
                    hostStone(c, static_cast<int>(tile - 3.0), fx, fy, px);
                } else if (tile == 2.0 && look.mica) {
                    otherMineral(c, fx, fy, px);
                } else {
                    crystalFace(c, st, tile, fx, fy, px);
                }
                const size_t l = static_cast<size_t>(i) * 4u;
                for (int ch = 0; ch < 3; ch++) out.albedo[l + ch] = clamp8(255.0 * px.colour[ch]);
                out.albedo[l + 3u] = 255;
                out.orm[l] = clamp8(255.0 * clamp(px.ao));
                out.orm[l + 1u] = clamp8(255.0 * clamp(std::max(0.06, px.rough * c.finish)));
                out.orm[l + 2u] = clamp8(255.0 * clamp(px.metal));
                const double h = clamp(0.5 + (px.height - 0.5) * relief);
                out.height[i] = f32(h);
                out.orm[l + 3u] = clamp8(255.0 * h);
            }
        }
    }

    void generateMineralMaps(const Recipe& p, const MineralLook& look, uint32_t seed,
                             Variant& out) {
        const uint32_t n = static_cast<uint32_t>(
            p.barkResolution != 0.0 ? p.barkResolution : p.resolution);
        MapBuffers m;
        m.n = n;
        m.height.assign(static_cast<size_t>(n) * n, 0.0f);
        m.albedo.assign(static_cast<size_t>(n) * n * 4u, 0);
        m.normal.assign(static_cast<size_t>(n) * n * 4u, 0);
        m.orm.assign(static_cast<size_t>(n) * n * 4u, 0);
        double tint[3] = {1.0, 1.0, 1.0};
        math::rgbFromHex(p.matrix ? p.matrix : p.bark, tint);
        paintMineral(p, look, seed, tint, m);

        /* maps.js normal pass, wood factor 0.008 */
        for (uint32_t j = 0, i = 0; j < n; j++) {
            for (uint32_t x = 0; x < n; x++, i++) {
                const double dx =
                    (static_cast<double>(m.height[j * n + ((x + n - 1u) % n)]) -
                     static_cast<double>(m.height[j * n + ((x + 1u) % n)])) *
                    static_cast<double>(n) * 0.008;
                const double dy =
                    (static_cast<double>(m.height[((j + n - 1u) % n) * n + x]) -
                     static_cast<double>(m.height[((j + 1u) % n) * n + x])) *
                    static_cast<double>(n) * 0.008;
                const double f = 127.0 / math::hypot3(dx, dy, 1.0);
                m.normal[static_cast<size_t>(i) * 4u] = clamp8(128.0 + dx * f);
                m.normal[static_cast<size_t>(i) * 4u + 1u] = clamp8(128.0 + dy * f);
                m.normal[static_cast<size_t>(i) * 4u + 2u] = clamp8(128.0 + f);
                m.normal[static_cast<size_t>(i) * 4u + 3u] = 255;
            }
        }

        /* bakeCavities(height, orm, n) */
        const uint32_t mask = n - 1u;
        const uint32_t steps[3] = {1u, std::max(2u, n >> 8), std::max(4u, n >> 6)};
        for (uint32_t y = 0, i = 0; y < n; y++) {
            for (uint32_t x = 0; x < n; x++, i++) {
                const double h = static_cast<double>(m.height[i]);
                double occlusion = 0.0;
                for (int k = 0; k < 3; k++) {
                    const uint32_t d = steps[k];
                    const double near =
                        (static_cast<double>(m.height[y * n + ((x - d) & mask)]) +
                         static_cast<double>(m.height[y * n + ((x + d) & mask)]) +
                         static_cast<double>(m.height[((y - d) & mask) * n + x]) +
                         static_cast<double>(m.height[((y + d) & mask) * n + x])) *
                        0.25;
                    occlusion +=
                        clamp(((near - h) * static_cast<double>(n) * 0.013) /
                              static_cast<double>(d)) *
                        0.22;
                }
                const size_t idx = static_cast<size_t>(i) * 4u;
                m.orm[idx] = clamp8(static_cast<double>(m.orm[idx]) * (1.0 - occlusion));
            }
        }

        out.barkWidth = n;
        out.barkHeight = n;
        out.barkRgba = m.albedo;
        out.leafWidth = 1;
        out.leafHeight = 1;
        out.leafRgba = {255, 255, 255, 255};
    }

}  // namespace engine::proctree::detail

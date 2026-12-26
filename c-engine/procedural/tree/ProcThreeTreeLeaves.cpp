#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        inline bool same(const char* a, const char* b) {
            return a != nullptr && b != nullptr && std::strcmp(a, b) == 0;
        }
        inline double sat(double x) { return math::jsClamp01(x); }
        inline double smooth(double x) { return x * x * (3.0 - 2.0 * x); }
        inline double mix(double a, double b, double t) { return a + (b - a) * t; }

        inline const char* marginKey(Margin margin) {
            switch (margin) {
                case Margin::Entire: return "entire";
                case Margin::Serrate: return "serrate";
                case Margin::Double: return "double";
                case Margin::Scalloped: return "scalloped";
                case Margin::Spiny: return "spiny";
                case Margin::Wavy: return "wavy";
                default: return "native";
            }
        }
        inline const char* venationKey(Venation v) {
            switch (v) {
                case Venation::Pinnate: return "pinnate";
                case Venation::Palmate: return "palmate";
                case Venation::Parallel: return "parallel";
                case Venation::Arcuate: return "arcuate";
                case Venation::Marginal: return "marginal";
                case Venation::Forked: return "forked";
                default: return "native";
            }
        }

        /* leaf-design.js edgeOffset(). */
        double edgeOffset(const char* style, double phase, double depth) {
            const double x = phase - std::floor(phase);
            if (same(style, "serrate")) return depth * (x - 0.72);
            if (same(style, "double"))
                return depth * (0.66 * x + 0.34 * std::fmod(x * 3.0, 1.0) - 0.66);
            if (same(style, "scalloped")) return depth * (std::sin(x * math::kPi) - 0.84);
            if (same(style, "spiny")) {
                const double a = std::fabs(2.0 * x - 1.0);
                return depth * (std::pow(a, 0.62) - 0.64 + std::pow(a, 14.0) * 0.41);
            }
            if (same(style, "wavy")) return depth * std::sin(phase * math::kPi * 2.0);
            return 0.0;
        }

        /* leaf-design.js outlineWidth().  Only the forms/blades present in the
           shipped recipes are represented; giantForms and acuminate are absent
           from the dumped profile table. */
        double outlineWidth(const char* form, double f, double x, double side,
                            double variant, const Profile& profile, const Recipe& p,
                            double outline) {
            const double arch = std::sin(f * math::kPi);
            if (same(form, "mixed")) {
                static const char* const mixed[4] = {"ellipse", "mitten", "lobed", "mitten"};
                form = mixed[static_cast<int>(variant) & 3];
            }
            if (same(form, "rhombic")) {
                const double shoulder = 0.255 + 0.038 * side + 0.018 * variant;
                const double u = f / shoulder;
                outline = 0.916 * (u < 1.0
                                       ? std::pow(u * (2.0 - u), 0.48)
                                       : std::pow((1.0 - f) / (1.0 - shoulder), 0.83));
            } else if (same(form, "fiddle")) {
                outline = std::pow(arch, 0.41) *
                          (0.72 + 0.43 * f -
                           0.37 * std::exp(-std::pow(f - 0.44, 2.0) * 48.0));
            } else if (same(form, "spoon")) {
                outline = 0.95 * std::pow(arch, 0.42) * (0.25 + 1.6 * f * f);
            } else if (same(form, "bilobed")) {
                outline = 0.92 * std::pow(arch, 0.33);
            } else if (same(form, "mitten")) {
                outline = std::pow(arch, 0.57) * (0.64 + 0.14 * f);
                if (side == (variant == 3.0 ? -1.0 : 1.0)) {
                    outline += 0.38 * std::exp(-std::pow(f - 0.45, 2.0) * 93.0) -
                               0.27 * std::exp(-std::pow(f - 0.55, 2.0) * 137.0);
                }
            } else if (same(form, "lobed")) {
                const double count = profile.lobes.value_or(2.0);
                const double dip = std::pow(
                    0.5 + 0.5 * std::cos((f - 0.175 * x - 0.031 * side) * math::kPi *
                                             2.0 * count +
                                         0.54 +
                                         0.25 * std::sin(18.0 * f + variant)),
                    2.65);
                outline = 0.91 * std::pow(arch, 0.51) *
                          (1.0 - profile.depth.value_or(0.49) * dip);
            }

            const char* blade = profile.blade;
            if (same(blade, "Dwarf Birch")) {
                outline = 0.92 * std::pow(arch, 0.43) * (0.91 + 0.21 * f);
            } else if (same(blade, "Cork Oak")) {
                outline = 0.84 * std::pow(arch, 0.46) * (1.07 - 0.11 * f);
            } else if (same(blade, "European Beech") || same(blade, "American Beech") ||
                       same(blade, "European Hornbeam")) {
                outline = 0.9 * std::pow(arch, 0.57) * (1.13 - 0.26 * f) *
                          (1.0 - 0.4 * std::pow(f, 7.0));
            } else if (same(blade, "Lenga Beech")) {
                outline = 0.91 * std::pow(arch, 0.46) * (1.09 - 0.15 * f);
            } else if (same(blade, "Black Alder")) {
                outline = 0.91 * std::pow(arch, 0.42) * (0.71 + 0.55 * f);
            } else if (same(blade, "Black Tupelo") || same(blade, "Common Box") ||
                       same(blade, "Argan Tree")) {
                outline = 0.9 * std::pow(arch, 0.46) * (0.76 + 0.45 * f);
            } else if (same(blade, "Eastern Cottonwood")) {
                outline = 0.94 * std::pow(
                                     math::jsMin(f / 0.214, (1.0 - f) / 0.786), 0.86);
            } else if (same(blade, "Japanese Zelkova") || same(blade, "Apple Tree")) {
                outline = 0.87 * std::pow(arch, 0.59) * (1.2 - 0.42 * f) *
                          (1.0 - 0.34 * std::pow(f, 6.0));
            } else if (same(blade, "Sweet Orange")) {
                outline = f < 0.134
                              ? 0.157 * std::sin(f * math::kPi / 0.134) + 0.028
                              : 0.88 * std::pow(
                                           std::sin((f - 0.134) * math::kPi / 0.866), 0.57);
            } else if (same(blade, "Indian Banyan") || same(blade, "Southern Magnolia") ||
                       same(blade, "Moreton Bay Fig")) {
                outline = 0.87 * std::pow(arch, 0.44) * (0.86 + 0.24 * f) *
                          (1.0 - 0.33 * std::pow(f, 10.0));
            } else if (same(blade, "Big Sagebrush")) {
                const double tip = 0.934 + 0.058 * std::cos(7.5 * x + side * 0.22);
                outline = f > tip ? 0.0
                                  : 0.91 * std::pow(arch, 0.26) * (0.21 + 1.15 * f);
            } else if (same(blade, "Rosemary")) {
                outline = 0.84 * std::pow(arch, 0.19) * (0.8 + 0.3 * f);
            } else if (same(blade, "Coast Banksia") || same(blade, "Old Man Banksia")) {
                outline = 0.92 * std::pow(arch, 0.32) * (0.52 + 0.81 * f);
            } else if (same(blade, "Golden Wattle") ||
                       same(blade, "Himalayan Rhododendron")) {
                outline = 0.75 * std::pow(arch, 0.58) * (0.69 + 0.6 * f);
            } else if (same(blade, "Lilly Pilly") || same(blade, "Surinam Cherry") ||
                       same(blade, "Chilean Firebush")) {
                outline = 0.86 * std::pow(arch, 0.59) * (1.08 - 0.2 * f) *
                          (1.0 - 0.53 * std::pow(f, 6.0));
            } else if (same(blade, "Orchid Tree")) {
                outline = 0.92 * std::pow(arch, 0.4) * (1.12 - 0.2 * f);
            } else if (same(blade, "Silver Birch")) {
                const double shoulder = 0.274 + 0.022 * side + 0.011 * variant;
                const double rise = math::jsMin(1.0, f / shoulder);
                const double taper =
                    math::jsMax(0.0, (f - shoulder) / (1.0 - shoulder));
                outline = 0.92 * std::pow(rise * (2.0 - rise), 0.66) *
                          (1.0 - std::pow(taper, 1.55)) *
                          (1.0 - 0.58 * std::pow(taper, 2.0));
                if (p.margin == Margin::Native) {
                    outline += edgeOffset("double", f * 10.0 + 0.16 * side + 0.07 * variant,
                                          0.108) *
                               arch;
                }
            } else if (same(blade, "River Birch")) {
                outline = 0.92 *
                          std::pow(math::jsMin(f / 0.53, (1.0 - f) / 0.47), 0.75);
            } else if (same(blade, "Paper Birch")) {
                outline = 0.89 * std::pow(arch, 0.5) * (1.23 - 0.46 * f) *
                          (1.0 - 0.32 * std::pow(f, 6.0));
            } else if (same(blade, "Himalayan Birch")) {
                outline = 0.86 * std::pow(arch, 0.62) * (1.13 - 0.27 * f) *
                          (1.0 - 0.54 * std::pow(f, 8.0));
            } else if (same(blade, "Mountain Birch")) {
                outline = 0.92 * std::pow(arch, 0.48) * (1.07 - 0.17 * f);
            } else if (same(blade, "Quaking Aspen")) {
                outline = 0.91 * std::pow(arch, 0.45) * (1.16 - 0.38 * f) *
                          (1.0 - 0.49 * std::pow(f, 6.0));
            }

            if (blade != nullptr && same(form, "lance")) {
                outline = (0.87 - std::fabs(profile.bend.value_or(0.0)) * 0.49) *
                          std::pow(arch, 0.72) * (1.25 - 0.56 * f);
            }
            if (same(blade, "Coconut Palm") || same(blade, "Cuban Royal Palm") ||
                same(blade, "Chilean Wine Palm")) {
                const bool wine = same(blade, "Chilean Wine Palm");
                const double taper =
                    wine ? 3.83 : same(blade, "Cuban Royal Palm") ? 2.37 : 1.81;
                outline = (wine ? 0.89 : 0.79) *
                          std::pow(1.0 - std::pow(f, taper), 0.69) *
                          (0.64 + 0.36 * (1.0 - std::pow(1.0 - f, 9.0)));
                if (same(blade, "Coconut Palm") && static_cast<int>(variant) % 2 &&
                    f > 0.983 - 0.138 * std::exp(-x * 24.0)) {
                    outline = 0.0;
                }
            } else if (same(blade, "Canary Island Date Palm") ||
                       same(blade, "Date Palm")) {
                outline = (same(blade, "Date Palm") ? 0.87 : 0.94) *
                          std::pow(1.0 - f, 0.64) * (0.67 + 1.04 * f);
            } else if (same(blade, "Kauri")) {
                outline = 0.906 * std::pow(arch, 0.26) * (0.69 + 0.58 * f) *
                          (1.0 - 0.135 * std::pow(f, 12.0));
            } else if (same(blade, "Outeniqua Yellowwood")) {
                outline = 0.823 * std::pow(arch, 0.44) * (1.22 - 0.59 * f) *
                          (1.0 - 0.55 * std::pow(f, 7.0));
            }

            if (profile.oak != nullptr) {
                const bool red = same(profile.oak, "pointed");
                const bool bur = same(profile.oak, "waist");
                const double lobes = profile.lobes.value_or(red ? 5.0 : 4.0);
                const double phase =
                    (f - (red ? 0.182 : 0.12) * x) * lobes + 0.17 * side +
                    0.074 * std::sin(16.0 * f + variant) + 0.083 * variant +
                    0.053 * std::sin(f * 27.0 + 1.3 * side) +
                    0.036 * side * std::sin(f * 11.0 + variant);
                const double d = std::fabs(phase - math::jsRound(phase)) * 2.0;
                const double wave =
                    red ? std::pow(1.0 - d, 0.79) +
                              0.176 * std::sin(3.9 * math::kPi * d) *
                                  std::sin(math::kPi * d)
                        : std::pow(math::jsMax(0.0, 1.0 - d * d), 0.65);
                const double depth =
                    profile.depth.value_or(bur ? 0.54 : red ? 0.57 : 0.46);
                outline = std::pow(arch, 0.43) * (0.73 + 0.32 * f) *
                          (1.0 - depth + depth * wave);
                outline *= 1.0 + 0.057 * std::sin(11.0 * f + side + variant) +
                           0.038 * std::sin(23.0 * f + side * 2.0);
                if (bur) outline += 0.16 * std::exp(-std::pow(f - 0.732, 2.0) * 63.0);
                if (red) outline *= 1.0 - 0.28 * std::pow(f, 7.0);
                if (bur) {
                    outline *= 0.89 + 0.13 * f -
                               0.59 * std::exp(-std::pow(f - 0.46, 2.0) * 162.0);
                }
                if (same(blade, "English Oak")) {
                    const double ear = (f - 0.055 - 0.012 * side) / 0.062;
                    outline = math::jsMax(
                        outline, 0.43 * std::sqrt(math::jsMax(0.0, 1.0 - ear * ear)));
                } else if (!red && !bur) {
                    outline += 0.18 * std::exp(-std::pow(f - 0.064, 2.0) * 490.0);
                }
            }

            const double teeth = profile.teeth.value_or(12.0);
            if (p.margin != Margin::Native) {
                outline += edgeOffset(marginKey(p.margin), f * teeth + 0.19 * side,
                                      p.toothDepth);
            }
            outline *= 1.0 + p.taper * (f - 0.5) + side * p.asymmetry * arch;
            if (p.apex > 0.0) {
                outline *= 1.0 - 0.91 * sat((f - 1.0 + p.apex) * 2.0 / p.apex);
            }
            return math::jsMin(0.974, outline);
        }

        /* leaf-design.js veinPattern(). */
        double veinPattern(const Recipe& p, double signedVal, double f, double outline,
                           double ribs, double speck) {
            const double x = std::fabs(signedVal);
            const double width = p.veinWidth != 0.0 ? p.veinWidth : 1.0;
            const double mid = std::exp(-x * 64.0 / width);
            double q = f - 0.27 * x - 0.11 * x * x + 9e-3 * speck;
            const char* ven = venationKey(p.venation);
            if (same(ven, "parallel")) {
                q = x * (0.67 + 0.26 * f);
            } else if (same(ven, "palmate")) {
                q = std::atan2(signedVal, (f - 0.095) * 1.53) / math::kPi;
            } else if (same(ven, "arcuate")) {
                q = f - 0.64 * x * x - 0.14 * x;
            } else if (same(ven, "forked")) {
                const double radius = std::hypot(x, f);
                const double angle = std::atan2(x, f) * ribs;
                return 0.8 * std::exp(-std::fabs(std::sin(
                                          angle * (radius > 0.66 ? 4.0
                                                   : radius > 0.31 ? 2.0
                                                                   : 1.0))) *
                                      9.0 / width);
            }
            const double rib =
                std::exp(-std::fabs(q * ribs - math::jsRound(q * ribs)) * 23.0 / width);
            const double border = same(ven, "marginal")
                                      ? std::exp(-std::fabs(x - outline * 0.89) * 57.0 /
                                                 width)
                                      : 0.0;
            return mid + 0.72 * rib * (1.0 - 0.6 * x) + 0.81 * border +
                   0.137 * std::exp(-std::fabs(std::sin(133.0 * q + 35.0 * x + speck)) *
                                    8.0);
        }

        struct LeafSample {
            bool alpha = false;
            double vein = 0.0;
        };

        /* foliage.js broadleafSpray().  Profile fields absent from the dumped
           table (bifoliate, equalPairs, slender, lobedPinnae, petiolule, curve,
           stagger, terminalWidth, finePinnules, alternatePinnules) default to
           the JS undefined values for the shipped recipes. */
        void broadleafSpray(const Profile& profile, double x, double v, double side,
                            double variant, LeafSample& out) {
            const double pairs = profile.pairs.value_or(0.0);
            const bool terminal = profile.terminal.value_or(true);
            const double pinnae = profile.pinnae.value_or(0.0);
            const double tooth = profile.tooth.value_or(0.0);
            const double start = pairs == 1.0 ? 0.334 : 0.117;
            const double end = pairs == 1.0 ? start : (terminal ? 0.671 : 0.799);
            const double pitch = pairs == 1.0 ? 0.45 : (end - start) / (pairs - 1.0);
            const double rise = profile.rise.value_or(0.145);
            const double along =
                (v - start - rise * x - 0.023 * x * x -
                 0.011 * x * std::sin(12.0 * v + variant + 2.4 * side)) /
                    pitch;
            const double i = math::jsMin(pairs - 1.0, math::jsMax(0.0, math::jsRound(along)));
            const double age = i / math::jsMax(1.0, pairs - 1.0);
            const double span = 0.936 - 0.257 * age * age;
            const double reach = span * (0.976 + 0.024 * std::sin(4.8 * i + variant + side));
            const double t = x / reach;
            const double row = along - i;
            const double d = std::fabs(row);
            const bool axis = x < 0.024 && v > 3e-3 &&
                              v < end + (terminal ? 0.15 : 0.023);
            const double tipBase = end + 0.014;
            const double apex = sat((v - tipBase) / (0.975 - tipBase));
            const double edge =
                1.0 - tooth * (1.0 - std::fmod(8.0 * t + 0.22 * variant, 1.0));
            const double terminalWidth =
                (pairs == 1.0 ? 0.309 : 0.176) *
                std::pow(std::sin(math::kPi * apex), 0.64) * (0.87 + 0.24 * apex);
            const bool tip = terminal &&
                             x < terminalWidth *
                                     (1.0 - tooth * (1.0 - std::fmod(8.0 * apex, 1.0)));
            bool lateral = false;
            double vein = 0.0;
            if (t < 1.0 && d < 0.69) {
                if (pinnae != 0.0) {
                    const bool longPinnules = pairs == 3.0 && pinnae >= 10.0;
                    const double sweep =
                        longPinnules ? 1.65 + 0.42 * std::sin(11.0 * t + i + side) : 0.72;
                    const double cell = t * (pinnae + 0.42) - sweep * d - 0.27;
                    const double distance = std::fabs(cell - math::jsRound(cell));
                    const double span2 =
                        longPinnules
                            ? 0.348 + 0.045 * std::sin(2.7 * math::jsRound(cell) + i +
                                                       variant)
                            : pairs == 2.0 ? 0.21 : 0.451;
                    const double fraction = d / (span2 * (1.0 - 0.37 * t * t));
                    const double w =
                        (0.35 + 0.042 * std::sin(4.0 * cell + i + variant)) *
                        std::pow(std::sin(math::kPi * sat(fraction)), 0.53);
                    lateral = (d < (longPinnules ? 0.021 : 0.048) &&
                               t * pinnae < pinnae - 0.65) ||
                              (cell > -0.48 && cell < pinnae - 0.5 && fraction < 1.0 &&
                               distance < w);
                    vein = 0.71 * std::exp(-d * 26.0) +
                           0.52 * std::exp(-distance * 19.0);
                } else {
                    const double blade = math::jsMax(0.0, t);
                    const double width =
                        0.427 * std::pow(std::sin(math::kPi * blade), 0.68);
                    lateral = d < width * edge;
                    vein = 0.91 * std::exp(-d * 31.0) +
                           0.37 * std::exp(-std::fabs(std::sin(22.0 * t - 6.0 * d +
                                                              0.3 * side)) *
                                           9.0);
                }
            }
            out.alpha = axis || tip || lateral;
            out.vein = axis || tip
                           ? std::exp(-x * 54.0) +
                                 0.32 * std::exp(-std::fabs(std::sin(23.0 * apex -
                                                                    13.0 * x)) *
                                                 9.0)
                           : vein;
        }

        /* foliage.js leaflet2(). */
        void leaflet2(const Profile& profile, double x, double v, double side,
                      double variant, LeafSample& out) {
            if (profile.blade != nullptr && profile.pairs.value_or(0.0) != 0.0) {
                broadleafSpray(profile, x, v, side, variant, out);
                return;
            }
            const double pairs = profile.pairs.value_or(6.0);
            const double pinnae = profile.pinnae.value_or(0.0);
            const bool terminal = profile.terminal.value_or(true);
            const double last = terminal ? 0.69 : 0.745;
            const double start = pairs == 1.0 ? 0.37 : 0.13;
            const double step = pairs == 1.0 ? 0.46 : (last - start) / (pairs - 1.0);
            const double row =
                (v - start - x * (pairs == 1.0 ? 0.28 : 0.141) - 0.015 * x * x) / step +
                0.045 * side;
            const double id = math::jsMin(pairs - 1.0, math::jsMax(0.0, math::jsRound(row)));
            const double length =
                (0.91 - 0.28 * std::pow(id / math::jsMax(1.0, pairs - 1.0), 2.0)) *
                (0.96 + 0.037 * std::sin(id * 29.0 + variant + side));
            const double t = sat((x - 0.01) / length);
            const double secondary = t * pinnae + 0.14 * side;
            const double d = std::fabs(row - id);
            const double width =
                (pinnae != 0.0 ? 0.45 : 0.42) *
                std::pow(std::sin(t * math::kPi), pinnae != 0.0 ? 0.34 : 0.61);
            const double serration =
                pinnae != 0.0
                    ? 1.0 - 0.67 * std::pow(std::fabs(std::sin(math::kPi * secondary)), 6.0)
                    : 1.0;
            const double tipStart = pairs == 1.0 ? 0.48 : last;
            const double tip = sat((v - tipStart) / (0.97 - tipStart));
            const double mid =
                terminal && x < (0.156 + (pairs == 1.0 ? 0.218 : 0.0)) *
                                    std::pow(std::sin(tip * math::kPi), 0.65)
                    ? 1.0
                    : 0.0;
            const bool stalk = x < 0.028 && v > 0.0 &&
                               v < (terminal ? 0.82 : last + 0.026);
            out.alpha = stalk || mid != 0.0 || (x < length && d < width * serration);
            out.vein = (mid != 0.0 || stalk)
                           ? std::exp(-x * 47.0)
                           : 0.78 * std::exp(-d * 24.0) +
                                 0.35 * std::exp(-std::fabs(std::sin(
                                                     math::kPi * secondary + 3.0 * d)) *
                                                 8.0);
        }

        /* foliage.js needles2(). */
        void needles2(const Profile& profile, double x, double v, double side,
                      double variant, LeafSample& out) {
            if (profile.scales.value_or(false)) {
                const double rows = profile.rows.value_or(7.0);
                const double phase =
                    (v - profile.rise.value_or(0.37) * x) * rows + side * 0.26;
                const double row = math::jsRound(phase);
                const double reach =
                    (0.76 + 0.09 * std::cos(row * 16.0 + variant)) *
                    (1.0 - 0.036 * row);
                const double overlap =
                    std::fabs(std::sin((x * 16.0 + v * 19.0) * math::kPi));
                const double width = (0.34 + 0.088 * overlap) * sat((reach - x) * 4.0);
                out.alpha = (x < 0.095 * (1.0 - v * 0.64) && v < 0.97) ||
                            (row >= 1.0 && row <= rows - 2.0 &&
                             std::fabs(phase - row) < width);
                out.vein = 0.44 * overlap +
                           0.32 * std::exp(-std::fabs(phase - row) * 12.0);
                return;
            }
            const double pairs = profile.pairs.value_or(15.0);
            const double tuft = profile.tuft.value_or(1.0);
            const double rise = profile.rise.value_or(0.32);
            const double stem = 1.0 - rise * 0.96;
            const double pitch = (stem - 0.065) / pairs;
            const double row =
                (v - 0.065 - rise * x - 0.038 * x * x * side -
                 0.027 * x * (1.0 - x) * std::sin(7.0 * v + variant)) /
                    pitch +
                0.16 * side;
            const double cap = sat((v - stem + pitch) / (1.0 - stem + pitch));
            const double angle = std::atan2(x, cap);
            const double fan =
                angle * (tuft == 1.0 ? 21.0 : 26.0) +
                0.56 * std::sin(5.0 * angle + variant + side) + 0.31 * cap;
            const double spike = math::jsRound(fan / math::kPi);
            const double end =
                0.82 + 0.125 * std::cos(4.9 * spike + variant + side) - 0.19 * x;
            const bool crown =
                cap > 0.0 && angle < 0.64 && cap < end &&
                std::fabs(std::sin(fan)) * cap < 0.59 * sat((end - cap) * 7.0);
            bool alpha = crown ||
                         (x < 0.037 * (1.0 - 0.64 * cap) && v >= 0.0 && v < 0.961);
            double vein = 0.0;
            for (int j = 0; j < static_cast<int>(tuft); j++) {
                const double k = (static_cast<double>(j) + 0.5) / tuft - 0.5;
                const double local =
                    row + k * x * (tuft > 2.0 ? 2.05 : 1.05) +
                    0.19 * std::sin(v * 15.0 + side + variant) * x;
                const double id = math::jsRound(local);
                if (id < 0.0 || id >= pairs) continue;
                const double jitter =
                    std::sin(13.53 * id + 22.7 * static_cast<double>(j) + variant + side);
                const double length =
                    (0.792 + 0.158 * jitter) *
                    (0.66 + 0.34 * std::sin(math::kPi * (id + 0.5) / pairs));
                if (x > length) continue;
                const double d = std::fabs(local - id + 0.26 * jitter * x +
                                           0.105 * std::sin(5.7 * id + variant));
                const double endWidth = sat((length - x) * 8.0 + 0.03);
                const double width =
                    profile.thin.value_or(1.0) *
                    (tuft == 1.0 ? 0.37 : tuft == 2.0 ? 0.237 : 0.12) * endWidth;
                if (d < width) {
                    alpha = true;
                    vein = math::jsMax(vein, 0.59 * (1.0 - d / width));
                }
            }
            out.alpha = alpha;
            out.vein = vein + 0.42 * std::exp(-x * 54.0);
        }

        /* maps.js paintLeaves(). */
        void paintLeavesImpl(const Recipe& p, const Profile& profile,
                             NoiseSource& noise, uint32_t seed,
                             const double tint[3], MapBuffers& out) {
            const uint32_t n = out.n;
            const Shape organShape = profile.organShape;
            const bool fruitShape = profile.fruitShape;
            const bool floweringShape = profile.floweringShape;
            const bool extra = profile.customOrgan;
            const bool mixed = fruitShape || floweringShape || organShape == Shape::Cone;
            const bool conifer = profile.spruce.present || profile.pine.present ||
                                 profile.branchlet.present;
            const double bend = profile.bend.value_or(0.0);
            const double ribs = profile.ribs.value_or(8.0);
            const double teeth = profile.teeth.value_or(0.0);
            const double petiole = profile.petiole.value_or(0.0);
            const bool hasPetiole = petiole != 0.0;
            const bool needled = profile.needled.value_or(false);
            const bool scales = profile.scales.value_or(false);
            const bool pinnae = profile.pinnae.value_or(0.0) != 0.0;
            const char* form = profile.form;
            const char* blade = profile.blade;
            const double spots = p.spots;
            const double leafRoughness = p.leafRoughness;
            const double veins = p.veins;
            const double veinWidth = p.veinWidth != 0.0 ? p.veinWidth : 1.0;
            const double marginDepth = p.toothDepth;
            const Margin margin = p.margin;
            double tipTint[3] = {1.0, 1.0, 1.0};
            math::rgbFromHex(p.tips ? p.tips : "#ffffff", tipTint);
            JsRandom rng(seed);

            if (conifer) {
                paintConifer(p, profile, seed, tint, tipTint, out,
                             mixed ? 2u : profile.isTreeMesh ? 3u : 4u);
                if (!mixed) return;
            }

            for (uint32_t j = 0, i2 = 0; j < n; j++) {
                for (uint32_t k = 0; k < n; k++, i2++) {
                    const double grain = rng() - 0.5;
                    if (conifer && j < n / 2u) continue;
                    double u = (static_cast<double>(k) + 0.5) / n;
                    double v = (static_cast<double>(j) + 0.5) / n;
                    double t = 0.0;
                    const int variant = static_cast<int>(std::floor(2.0 * u)) +
                                        2 * static_cast<int>(std::floor(2.0 * v));
                    const double mottled = noise.noise(u, v, 25.0, 28.0);
                    const double speck = noise.noise(u, v, 151.0, 167.0);
                    const double mottling = noise.noise(u, v, 64.0, 51.0);
                    u = std::fmod(u * 2.0, 1.0);
                    v = (std::fmod(v * 2.0, 1.0) - 0.021) / 0.958;
                    const double signedVal =
                        2.0 * u - 1.0 +
                        std::sin(v * math::kPi) *
                            (0.035 * std::sin(v * 4.0 + variant * 3.0) +
                             bend * (variant % 2 ? 1.0 : -1.0));
                    const double x = std::fabs(signedVal);
                    const double side = signedVal > 0.0 ? 1.0
                                        : signedVal < 0.0 ? -1.0
                                                           : 0.0;
                    const double serration =
                        0.016 * std::sin(163.0 * v + variant) +
                        9e-3 * std::sin(274.0 * v + side) +
                        0.014 * (speck - 0.5);
                    const double f =
                        hasPetiole ? sat((v - petiole) / (0.999 - petiole))
                                   : sat((v - 0.069) / 0.93);
                    const double lobes = std::sin(math::kPi * f);
                    double outline = 0.87 * std::pow(lobes, 0.74) * (1.28 - 0.56 * f) +
                                     serration;
                    double lateral =
                        f - (0.29 + 0.037 * variant) * x - 0.092 * x * x +
                        0.034 * std::sin(8.0 * f + variant) * x + 0.012 * side;
                    if (form != nullptr) {
                        double tooth = teeth != 0.0 && margin == Margin::Native
                                           ? 0.026 * std::cos(f * math::kPi * 2.0 * teeth +
                                                              0.44 * side + variant) +
                                                 0.012 * std::cos(f * math::kPi * 4.0 * teeth +
                                                                  variant)
                                           : 0.0;
                        const double arch = std::pow(lobes, 0.64);
                        if (same(form, "hackberry")) {
                            const double offset = side * (variant % 2 ? 1.0 : -1.0);
                            const double base = 0.026 * (1.0 + offset);
                            const double along = sat((f - base) / (1.0 - base));
                            outline = std::pow(std::sin(math::kPi * along), 0.48) *
                                      (1.34 - 1.25 * along - 0.044 * offset);
                            tooth *= sat((along - 0.26) * 6.0) * sat((1.0 - along) * 10.0);
                        } else if (same(form, "elm")) {
                            const double base =
                                0.054 * (1.0 + side * (variant % 2 ? 1.0 : -1.0));
                            const double progress = sat((f - base) / (1.0 - base));
                            outline = 0.91 * std::pow(std::sin(math::kPi * progress), 0.56) *
                                      (1.27 - 0.61 * progress);
                            if (progress == 0.0) outline = -0.05;
                        } else if (same(form, "chestnut")) {
                            outline = std::pow(lobes, 0.54) * (1.0 - 0.33 * f) +
                                      0.09 * std::pow(0.5 + 0.5 * std::cos(f * teeth *
                                                                          math::kPi * 2.0),
                                                      6.0);
                        } else if (same(form, "triangle")) {
                            outline = 0.93 * std::pow(lobes, 0.245) * (1.36 - 1.24 * f);
                        } else if (same(form, "diamond")) {
                            outline = 0.92 * std::pow(lobes, 0.71) * (1.47 - 0.99 * f);
                        } else if (same(form, "pointed")) {
                            outline = 0.91 * arch * (1.27 - 0.69 * f);
                        } else if (same(form, "ovate")) {
                            outline = 0.91 * arch * (1.29 - 0.61 * f);
                        } else if (same(form, "obovate") || same(form, "mucronate")) {
                            outline = 0.87 * std::pow(lobes, same(form, "mucronate") ? 0.56
                                                                                   : 0.48) *
                                      (0.59 + 0.75 * f);
                        } else if (same(form, "oblong")) {
                            outline = 0.87 * std::pow(lobes, 0.45);
                        } else if (same(form, "lance")) {
                            outline = 0.83 * std::pow(lobes, 0.72) * (1.28 - 0.63 * f);
                        } else if (same(form, "strap")) {
                            outline = 0.8 * std::pow(lobes, 0.24) * (1.16 - 0.43 * f);
                        } else {
                            outline = 0.9 * arch;
                        }
                        outline = math::jsMin(0.94 - bend * std::sin(math::kPi * f),
                                              outline + tooth + 4e-3 * (speck - 0.5));
                        lateral = f - x * (0.22 + 0.075 * variant) - 0.086 * x * x +
                                  0.012 * side;
                    }
                    if (form == nullptr &&
                        (p.shape == Shape::Wattle || p.shape == Shape::Lance ||
                         p.shape == Shape::Frond)) {
                        outline = 0.9 * std::pow(lobes, 0.63) *
                                      (0.99 + 0.18 * std::sin(f * math::kPi * 2.0)) +
                                  serration * 0.26;
                    }
                    if (p.shape == Shape::Round) {
                        outline = 0.94 * std::pow(lobes, 0.53) * (1.12 - 0.49 * f) +
                                  0.023 * std::sin(f * (teeth != 0.0 ? teeth : 18.0) *
                                                       math::kPi * 2.0 +
                                                   variant);
                        if (same(form, "notched")) {
                            outline = 0.89 * std::pow(lobes, 0.4) * (0.64 + 0.71 * f) +
                                      0.022 * std::sin(f * teeth * math::kPi * 2.0 +
                                                       variant);
                        }
                    }
                    outline = outlineWidth(form, f, x, side, variant, profile, p, outline);
                    const bool stem = x < (hasPetiole ? 0.022 : 0.029) && v >= 0.0 &&
                                      v < 0.49;
                    double alpha = (f > 0.0 && f < 1.0 && x < outline) || stem ? 1.0
                                                                              : 0.0;
                    if (same(blade, "English Oak") && !stem &&
                        f < 0.042 * std::exp(-x * 7.0)) {
                        alpha = 0.0;
                    }
                    if (same(form, "notched") &&
                        f > 0.965 - 0.093 * std::exp(-x * 11.0)) {
                        alpha = 0.0;
                    }
                    const double rib = std::exp(-x * 66.0);
                    if (same(blade, "English Oak")) {
                        lateral = f - 0.12 * x +
                                  (0.17 * side + 0.083 * variant +
                                   0.074 * std::sin(16.0 * f + variant)) /
                                      ribs;
                    }
                    const double dist =
                        std::fabs(lateral * ribs - math::jsRound(lateral * ribs));
                    const double network =
                        std::fabs(std::sin(lateral * 142.0 - 31.0 * x + speck * 0.76 +
                                           1.7 * mottling));
                    double vein = rib + 0.73 * std::exp(-dist * 23.0) * (1.0 - 0.78 * x) +
                                  0.23 * std::exp(-network * 9.0);
                    if (same(form, "hackberry")) {
                        const double basal = 0.048 + 0.22 * x + 0.65 * x * x;
                        vein = math::jsMax(vein,
                                           0.93 * std::exp(-std::fabs(f - basal) * 86.0));
                    }
                    if (same(form, "strap") || p.shape == Shape::Frond) {
                        vein = rib + 0.43 * std::exp(
                                           -std::fabs(std::sin(x * (1.0 + 0.5 * f) * ribs *
                                                               math::kPi)) *
                                           7.0);
                    }
                    if (same(blade, "Outeniqua Yellowwood")) {
                        vein = 1.37 * rib +
                               0.36 * std::exp(-std::fabs(x - 0.12) * 36.0) +
                               0.16 * std::exp(-std::fabs(std::sin(19.0 * x + 1.2 * f)) *
                                               6.0);
                    }
                    if (p.shape == Shape::Tulip) {
                        const double top =
                            same(blade, "American Tulip Tree")
                                ? 0.837 + 0.15 * x +
                                      0.011 * std::sin(9.0 * x + variant)
                                : 0.79 + 0.19 * x +
                                      0.017 * std::sin(5.0 * x + variant);
                        const double base = 0.02 + 0.32 * x * x;
                        const double waist =
                            same(blade, "American Tulip Tree")
                                ? 0.97 - 0.34 *
                                            std::exp(-std::pow(f - 0.53, 2.0) * 136.0) -
                                      0.14 * f
                                : 0.92 - 0.43 *
                                            std::exp(-std::pow(f - 0.56, 2.0) * 86.0) -
                                      0.42 * f * f * f;
                        alpha = stem || (f > base && f < top &&
                                         x < waist + serration * 0.3)
                                    ? 1.0
                                    : 0.0;
                    }
                    if (p.shape == Shape::Pleated) {
                        const double vertical = (v - 0.16) * 1.3;
                        const double a = std::atan2(signedVal, vertical);
                        const double radius = std::hypot(signedVal, vertical);
                        const double folds = profile.fingers.value_or(21.0) + variant;
                        const double phase = a * folds + 0.08 * std::sin(27.0 * radius);
                        const double split3 = std::fabs(std::sin(phase));
                        const double rim =
                            0.941 + 0.024 * std::sin(13.0 * a + variant) -
                            profile.split.value_or(0.3) * std::pow(split3, 13.0) -
                            0.065 * split3;
                        alpha = stem || (std::fabs(a) < 1.47 && radius < rim) ? 1.0
                                                                               : 0.0;
                        if (blade != nullptr) {
                            const double segment = math::jsRound(phase / math::kPi);
                            const double tip =
                                0.924 + 0.029 * std::cos(4.7 * segment + variant) -
                                0.032 * std::fabs(a);
                            const double depth =
                                profile.split.value_or(0.42) *
                                (1.0 + 0.097 * std::cos(7.1 * segment));
                            const double edge =
                                tip - depth * std::pow(split3, 9.0) -
                                0.056 * std::pow(split3, 2.0) -
                                0.067 * std::exp(-split3 * 11.0);
                            alpha = stem || (std::fabs(a) < 1.47 && radius < edge) ? 1.0
                                                                                  : 0.0;
                        }
                        vein = 0.57 * split3 +
                               0.34 * std::exp(-std::fabs(std::sin(phase * 4.0)) * 7.0);
                        t = 0.28 * split3 + 0.14 * radius;
                    }
                    const bool flower3 = mixed && variant >= 2;
                    const bool plume = p.shape == Shape::Brush || p.shape == Shape::Silk;
                    const bool flameShape =
                        p.shape == Shape::Flame || p.shape == Shape::Silk;
                    if (organShape == Shape::Bloom && flower3) {
                        const double dy = (f - 0.5) * 1.74;
                        const double angle = std::atan2(signedVal, dy);
                        const double count = 5.0;
                        const double wave = angle * count +
                                            0.105 * std::sin(angle * 5.0 + variant);
                        const double rad = std::hypot(signedVal, dy);
                        const double rim = 0.693 + 0.132 * std::cos(wave) -
                                           0.038 * std::cos(2.0 * wave);
                        alpha = stem || (f > 0.0 && f < 1.0 && rad < rim) ? 1.0 : 0.0;
                        vein = 0.48 * std::exp(-std::fabs(std::sin(wave * 0.5)) * rad *
                                               39.0) +
                               0.23 * std::exp(-std::fabs(std::sin(angle * count * 4.0)) *
                                               rad * 8.0);
                        t = 0.31 * sat(rad * 1.45);
                    } else if (organShape == Shape::Wattle && flower3) {
                        const double row = std::floor(f * 5.0);
                        const double d = std::hypot(
                            (signedVal - (std::fmod(row, 2.0) != 0.0 ? 0.27 : -0.27)) *
                                2.35,
                            (f * 5.0 - row - 0.5) * 1.47);
                        alpha = stem || (f > 0.0 && f < 1.0 &&
                                         (x < 0.033 || d < 0.77 + 0.18 * speck))
                                    ? 1.0
                                    : 0.0;
                        vein = 0.6 * (1.0 - sat(d)) + 0.28 * grain;
                    } else if (p.shape == Shape::Maple || p.shape == Shape::Star ||
                               (profile.lobes.has_value() && p.shape == Shape::Bloom)) {
                        const bool star = p.shape == Shape::Star;
                        const double count = profile.lobes.value_or(5.0);
                        const double depth = profile.depth.value_or(0.52);
                        const bool red = same(profile.palm, "red");
                        const double dy = red || same(profile.palm, "sugar")
                                              ? (f - 0.309) * 1.47
                                              : (f - 0.386) * 1.63;
                        const double angle = std::atan2(signedVal, dy);
                        const double radial = std::hypot(signedVal, dy);
                        const bool trident = same(profile.palm, "trident");
                        const double spread = trident ? 3.52 : red ? 0.64 : 0.0;
                        const double a = angle * count +
                                         0.081 * std::sin(3.0 * angle + variant) +
                                         spread * std::sin(angle);
                        const double sector =
                            std::fabs(a / (2.0 * math::kPi) -
                                      math::jsRound(a / (2.0 * math::kPi))) *
                            2.0;
                        const double wave = 1.0 - sector;
                        const char* style = profile.palm;
                        const double tip =
                            1.0 - depth +
                            depth * std::pow(wave, same(style, "star") ? 1.21
                                                  : star ? 1.65
                                                         : 1.19);
                        const double heel =
                            star ? 0.87 + 0.08 * std::cos(angle)
                                 : 0.81 + 0.148 * std::cos(angle) -
                                       0.16 * std::pow(math::jsMax(0.0, -std::cos(angle)),
                                                       4.0);
                        const double lobule =
                            star ? 0.0
                                 : (0.119 * std::cos(3.0 * a) +
                                    0.035 * std::cos(6.0 * a)) *
                                       wave * (1.0 - wave) * 3.65;
                        const double tooth =
                            profile.tooth.value_or(0.023) *
                            (std::sin(45.0 * angle + variant) +
                             0.48 * std::sin(91.0 * angle + side));
                        double bladeEdge = (tip + lobule) * heel;
                        if (style != nullptr) {
                            const double basal = sat((-std::cos(angle) - 0.1) * 1.32);
                            const bool broad = same(style, "broad");
                            const bool sugar = same(style, "sugar");
                            const bool fine = same(style, "fine");
                            const double web = std::sin(wave * math::kPi);
                            const double shoulder =
                                broad ? 0.105
                                : sugar ? 0.09
                                : same(style, "silver") ? 0.043
                                : fine ? -0.051
                                       : 0.032;
                            const double lobule2 =
                                same(style, "star") ? 0.0
                                : fine ? 0.037
                                : sugar ? 0.156
                                        : 0.123;
                            const double lobe =
                                std::pow(wave, same(style, "star") ? 1.49
                                             : fine ? 1.13
                                                    : 1.0) +
                                web * (shoulder +
                                       lobule2 * std::cos(3.8 * a + side * 0.28));
                            const double cut = red ? 0.45
                                               : sugar ? 0.39
                                               : broad ? 0.38
                                               : same(style, "star") ? 0.15
                                                                     : 0.28;
                            const double reach =
                                (0.972 - 0.09 * std::fabs(std::sin(angle))) *
                                (1.0 - basal * cut);
                            const double sinus = broad ? depth * 1.23 : depth;
                            bladeEdge = reach * (1.0 - sinus + sinus * lobe) +
                                        0.023 * std::sin(3.0 * a + variant) * web;
                            bladeEdge *= 0.994 + 0.033 * std::sin(3.0 * angle + variant) +
                                         0.028 * std::sin(8.0 * angle);
                        }
                        if (trident) {
                            const double upper =
                                0.56 + 0.42 * std::pow(wave, 1.4) +
                                0.025 * std::sin(6.0 * angle + variant);
                            bladeEdge = mix(upper, 0.604 + 0.21 * std::cos(angle),
                                            sat((std::fabs(angle) - 1.03) * 3.2));
                        }
                        if (same(style, "hawthorn")) {
                            const double lobe = std::pow(0.5 + 0.5 * std::cos(a), 0.82);
                            bladeEdge = (0.67 + 0.29 * std::cos(angle)) *
                                        (1.0 - depth + depth * lobe);
                        }
                        if (same(style, "rounded")) {
                            const double lobe = std::pow(0.5 + 0.5 * std::cos(a), 0.63);
                            bladeEdge = heel * (1.0 - depth + depth * lobe) *
                                        (1.0 + 0.057 * std::sin(3.0 * a + variant));
                        }
                        const double edge =
                            bladeEdge +
                            (margin == Margin::Native
                                 ? tooth
                                 : edgeOffset(marginKey(margin),
                                              angle * (teeth != 0.0 ? teeth : 12.0) /
                                                  math::kPi,
                                              marginDepth));
                        alpha = stem || (f > 0.0 && f < 1.0 && radial < edge) ? 1.0
                                                                               : 0.0;
                        const double line = std::fabs(std::sin(a * 0.5)) * radial;
                        const double branch =
                            std::fabs(std::sin(radial * 26.0 - 6.0 * line));
                        vein = 0.89 * std::exp(-line * 32.0) +
                               0.46 * std::exp(-branch * 11.0) +
                               0.17 * std::exp(-network * 8.0);
                        if (style != nullptr) {
                            const double cross =
                                radial * std::sin(sector * math::kPi / count);
                            const double fork =
                                (radial - 0.85 * cross) * 7.0 + 0.18 * side +
                                0.021 * speck;
                            vein = 1.18 * std::exp(-cross * 86.0) +
                                   0.55 * std::exp(-std::fabs(fork - math::jsRound(fork)) *
                                                   24.0) *
                                       sat(radial * 3.0) +
                                   0.17 * std::exp(-network * 8.0);
                        }
                    }
                    if (!flower3 &&
                        (p.shape == Shape::Needle || p.shape == Shape::Pine ||
                         scales || needled || p.shape == Shape::Compound ||
                         flameShape || pinnae)) {
                        LeafSample sample;
                        if (scales || needled || p.shape == Shape::Needle ||
                            p.shape == Shape::Pine) {
                            needles2(profile, x, v, side, variant, sample);
                        } else {
                            leaflet2(profile, x, v, side, variant, sample);
                        }
                        alpha = sample.alpha ? 1.0 : 0.0;
                        vein = sample.vein;
                    }
                    if (!flower3) {
                        if (same(form, "cordate") && p.apex > 0.0) {
                            const double narrow = 1.0 - 0.7 * p.apex;
                            const double lower = sat(f / narrow);
                            const double width =
                                0.92 * std::pow(std::sin(math::kPi * lower), 0.49) *
                                    (1.36 - 0.86 * lower) + 0.078 * f;
                            const double tip = 0.078 * (1.0 - f) / (1.0 - narrow);
                            alpha = stem || (f > 0.023 + 0.117 * std::exp(-x * 6.0) &&
                                             x < (f < narrow ? width : tip))
                                        ? 1.0
                                        : 0.0;
                        }
                        if (!stem && f < p.basalNotch * std::exp(-x * 5.0)) alpha = 0.0;
                        const double splitTip = p.splitTip;
                        if (splitTip != 0.0 &&
                            f > 1.0 - splitTip * std::exp(-x * 5.0)) {
                            alpha = 0.0;
                        }
                        if (p.venation != Venation::Native) {
                            vein = veinPattern(p, signedVal, f, outline, ribs, speck);
                        } else if (veinWidth != 1.0) {
                            vein = std::pow(math::jsMax(0.0, vein), 1.0 / veinWidth);
                        }
                    }
                    if (u < 2.0 / n || u > 1.0 - 2.0 / n || v <= 0.0 || v >= 1.0) {
                        alpha = 0.0;
                    }
                    const double freckles =
                        smooth(sat((0.47 * mottled + 0.38 * mottling + 0.15 * speck -
                                    0.69) *
                                   12.0)) *
                        spots;
                    const double edge3 = sat((x - outline + 0.065) * 14.0) * 0.08;
                    vein *= veins;
                    const double mottle =
                        0.136 * (mottled - 0.5) + 0.092 * (mottling - 0.5) +
                        0.053 * (speck - 0.5) + 0.048 * grain;
                    out.height[i2] = f32(0.093 * (1.0 - x) + 0.059 * vein +
                                         0.165 * mottle - 0.031 * freckles +
                                         0.01 * std::sin(45.0 * x + f * 15.0));
                    t = sat(t + 0.36 * v + 0.24 * vein + 0.07 * variant +
                            0.43 * mottle + edge3);
                    if (mixed && !extra) {
                        t = flower3 ? 0.96 + 0.04 * t : 0.055 * t;
                    }
                    const double ao = 0.81 + 0.18 * f - 0.19 * freckles;
                    const double rough =
                        leafRoughness - 0.12 * vein + 0.12 * grain + 0.15 * freckles;
                    const double value =
                        0.82 + 0.18 * f + mottle + 0.226 * vein - 0.25 * freckles;
                    const double rust = freckles * 0.84;
                    const size_t idx = static_cast<size_t>(i2) * 4u;
                    for (int c = 0; c < 3; c++) {
                        double colour = mix(tint[c], tipTint[c], t);
                        if (p.shape == Shape::Bloom && flower3) {
                            colour = mix(colour, 1.0,
                                         0.06 + 0.26 * sat(0.5 + std::sin(v * 8.0) * 0.5));
                        }
                        if (plume && flower3) {
                            colour = mix(colour, 1.0,
                                         (p.shape == Shape::Silk ? 0.75 : 0.27) *
                                             sat(1.0 - 1.53 * f));
                        }
                        colour = mix(colour,
                                     c == 0 ? 0.47 : c == 1 ? 0.25 : 0.106, rust);
                        out.albedo[idx + static_cast<size_t>(c)] =
                            clamp8(255.0 * value * colour);
                    }
                    out.albedo[idx + 3u] = clamp8(alpha * 255.0);
                    out.orm[idx] = clamp8(ao * 255.0);
                    out.orm[idx + 1u] = clamp8(rough * 255.0);
                    out.orm[idx + 3u] = 255;
                }
            }
            if (profile.shrubs.present) {
                paintShrubBlooms(p, profile, seed, out);
            }
        }

        /* ── plants/shrub-blooms.js ─────────────────────────────────────── */

        using Rgb = std::array<double, 3>;

        inline Rgb rgb4(const char* hex) {
            Rgb out{0.0, 0.0, 0.0};
            if (hex == nullptr) return out;
            const char* s = hex;
            if (*s == '#') s++;
            for (int i = 0; i < 3; i++) {
                int v = 0;
                for (int k = 0; k < 2; k++) {
                    const char ch = s[i * 2 + k];
                    int d = 0;
                    if (ch >= '0' && ch <= '9') d = ch - '0';
                    else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
                    else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
                    v = v * 16 + d;
                }
                out[static_cast<size_t>(i)] = static_cast<double>(v) / 255.0;
            }
            return out;
        }
        inline Rgb mix9(const Rgb& a, const Rgb& b, double t) {
            return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t,
                    a[2] + (b[2] - a[2]) * t};
        }
        inline Rgb lit2(const Rgb& a, double t) {
            return {a[0] * t, a[1] * t, a[2] * t};
        }

        struct ShrubStyle {
            const char* form = nullptr;
            double cm = 0.0, count = 0.0, petals = 0.0, width = 0.0;
            double eyeSize = 0.0, cup = 0.0, pale = 0.0;
            double stamens = 0.0, stamenLength = 0.0, antherSize = 0.0;
            double n = 0.0, floret = 1.0, cards = 0.0, rise = 0.0, lift = 0.0;
            double apart = 0.0, w = 0.0, nod = 0.0, splay = 0.0, lean = 0.0;
            double young = 0.0, gapEvery = 0.0, shade = 0.0, foot = 0.0;
            double axis = 0.0, size = 1.0;
            bool sided = false, loose = false, gap = false, bud = false;
            const char* throat = nullptr;
            const char* head = nullptr;
            const char* kind = nullptr;
            const char* tip = nullptr;
            const char* eye = nullptr;
            const char* thread = nullptr;
            const char* anther = nullptr;
            const char* gapCol = nullptr;
            const char* stem = nullptr;
            const char* mouth = nullptr;
            const char* taper = nullptr;
            const char* top = nullptr;
        };

        const ShrubStyle* shrubStyle(const char* species) {
            static const ShrubStyle rosemary = [] {
                ShrubStyle s;
                s.form = "face";
                s.cm = 2.5;
                s.count = 1100.0;
                s.petals = 4.0;
                s.width = 0.4;
                s.tip = "notch";
                s.eye = "#eef0ff";
                s.eyeSize = 0.14;
                s.cup = 0.2;
                return s;
            }();
            static const ShrubStyle hydrangea = [] {
                ShrubStyle s;
                s.form = "patch";
                s.cm = 19.0;
                s.count = 62.0;
                s.head = "globe";
                s.n = 13.0;
                s.gapCol = "#39549a";
                s.petals = 4.0;
                s.width = 0.56;
                s.pale = 0.35;
                s.eye = "#e9efff";
                s.eyeSize = 0.1;
                s.cards = 12.0;
                s.rise = 0.8;
                s.lift = 0.1;
                s.apart = 0.8;
                return s;
            }();
            static const ShrubStyle laurel = [] {
                ShrubStyle s;
                s.form = "patch";
                s.cm = 12.0;
                s.count = 58.0;
                s.head = "dome";
                s.n = 10.0;
                s.petals = 5.0;
                s.width = 0.6;
                s.tip = "round";
                s.pale = 0.5;
                s.eye = "#d5688a";
                s.eyeSize = 0.13;
                s.stamens = 10.0;
                s.stamenLength = 0.62;
                s.thread = "#f7e3e8";
                s.anther = "#a3365a";
                s.antherSize = 0.07;
                s.cards = 8.0;
                return s;
            }();
            static const ShrubStyle heather = [] {
                ShrubStyle s;
                s.form = "spike";
                s.cm = 5.4;
                s.count = 560.0;
                s.kind = "bell";
                s.w = 0.15;
                s.n = 22.0;
                s.floret = 0.1;
                s.nod = -0.7;
                s.splay = 0.2;
                s.sided = true;
                s.lean = 0.55;
                s.young = 0.4;
                s.gapEvery = 7.0;
                return s;
            }();
            if (same(species, "Rosemary")) return &rosemary;
            if (same(species, "Bigleaf Hydrangea")) return &hydrangea;
            if (same(species, "Mountain Laurel")) return &laurel;
            if (same(species, "Common Heather")) return &heather;
            return nullptr;
        }

        double cardWidth(const ShrubStyle& s) {
            if (s.w != 0.0) return s.w;
            if (same(s.form, "spike")) return 0.17;
            if (same(s.form, "tube")) return 0.24;
            if (same(s.form, "bracts")) return 0.4;
            if (same(s.form, "brush")) return 1.0;
            if (same(s.form, "panicle")) return 0.36;
            return 0.5;
        }

        struct Ink {
            double c[3] = {0.0, 0.0, 0.0};
            double h = 0.0;
        };

        struct Canvas {
            MapBuffers* buffers = nullptr;
            uint32_t n = 0;
            uint32_t cell = 0;
            uint32_t x0 = 0;
            uint32_t y0 = 0;
            double aspect = 1.0;
            double sx = 1.0;
            double sy = 1.0;
            Ink ink;

            Canvas(MapBuffers& out, uint32_t tile, double aspect_, const Rgb& ground)
                : buffers(&out), n(out.n), cell(out.n / 2u),
                  x0(tile % 2u * cell), y0((tile >> 1u) * cell), aspect(aspect_) {
                sx = cell * 0.495 / aspect;
                sy = cell * 0.495;
                for (uint32_t y = 0; y < cell; y++) {
                    for (uint32_t x = 0; x < cell; x++) {
                        const uint32_t i = (y0 + y) * n + x0 + x;
                        const size_t k = static_cast<size_t>(i) * 4u;
                        for (int c = 0; c < 3; c++) {
                            buffers->albedo[k + static_cast<size_t>(c)] =
                                clamp8(ground[static_cast<size_t>(c)] * 255.0);
                        }
                        buffers->albedo[k + 3u] = 0;
                        buffers->orm[k] = 235;
                        buffers->orm[k + 1u] = 168;
                        buffers->height[i] = 0.0f;
                    }
                }
            }

            uint32_t at(uint32_t x, uint32_t y) const {
                return (y0 + y) * n + x0 + x;
            }

            template <typename F>
            void draw(double cx, double cy, double radius, double angle, F fn,
                      double shadow = 0.035) {
                const double X = cell * 0.5 + cx * sx;
                const double Y = cell * 0.5 + cy * sy;
                const double reach = radius + shadow;
                const int xa = static_cast<int>(
                    math::jsMax(2.0, std::floor(X - reach * sx)));
                const int xb = static_cast<int>(
                    math::jsMin(cell - 3.0, std::ceil(X + reach * sx)));
                const int ya = static_cast<int>(
                    math::jsMax(2.0, std::floor(Y - reach * sy)));
                const int yb = static_cast<int>(
                    math::jsMin(cell - 3.0, std::ceil(Y + reach * sy)));
                const double ca = std::cos(angle);
                const double sa = std::sin(angle);
                const double pixel = 1.0 / math::jsMin(sx, sy);
                for (int y = ya; y <= yb; y++) {
                    for (int x = xa; x <= xb; x++) {
                        const double u = (static_cast<double>(x) + 0.5 - X) / sx;
                        const double v = (static_cast<double>(y) + 0.5 - Y) / sy;
                        const double d = fn(u * ca + v * sa, v * ca - u * sa, ink);
                        const uint32_t i = at(static_cast<uint32_t>(x),
                                              static_cast<uint32_t>(y));
                        const size_t k = static_cast<size_t>(i) * 4u;
                        const double cover = math::jsClamp01(d / pixel + 0.5);
                        if (cover <= 0.0) {
                            if (shadow != 0.0 && d > -shadow &&
                                buffers->albedo[k + 3u] != 0) {
                                const double s = 1.0 - 0.34 * (1.0 + d / shadow);
                                for (int c = 0; c < 3; c++) {
                                    buffers->albedo[k + static_cast<size_t>(c)] =
                                        clamp8(static_cast<double>(
                                                   buffers->albedo[k +
                                                                   static_cast<size_t>(c)]) *
                                               s);
                                }
                            }
                            continue;
                        }
                        const double old =
                            static_cast<double>(buffers->albedo[k + 3u]) / 255.0;
                        const double keep = old != 0.0 ? cover : 1.0;
                        for (int c = 0; c < 3; c++) {
                            const double cur = static_cast<double>(
                                buffers->albedo[k + static_cast<size_t>(c)]);
                            buffers->albedo[k + static_cast<size_t>(c)] =
                                clamp8(cur + (255.0 * ink.c[c] - cur) * keep);
                        }
                        buffers->albedo[k + 3u] =
                            clamp8(255.0 * math::jsMax(old, cover));
                        const double h = static_cast<double>(buffers->height[i]);
                        buffers->height[i] = f32(h + (ink.h - h) * keep);
                    }
                }
            }
        };

        void petal(Canvas& art, double x, double y, double angle, double length,
                   double width, const Rgb& colour, const Rgb& base,
                   const char* tip, double shade = 1.0) {
            const bool point = same(tip, "point");
            const bool strap = same(tip, "strap");
            const double mid = length / 2.0;
            art.draw(x + std::cos(angle) * mid, y + std::sin(angle) * mid,
                     std::hypot(mid, width), angle,
                     [&](double u, double v, Ink& ink) {
                         const double s = u / length + 0.5;
                         const double q = std::fabs(v);
                         if (s < 0.0) return -1.0;
                         if (s > 1.02) {
                             return (1.0 - s) * length - math::jsMax(0.0, q - width);
                         }
                         double w =
                             point
                                 ? std::pow(std::sin(math::kPi *
                                                     std::pow(sat(s), 0.72)),
                                            0.8) *
                                       (1.06 - 0.3 * s)
                             : strap ? std::pow(std::sin(math::kPi *
                                                         sat(0.08 + 0.89 * s)),
                                                0.32)
                                     : std::pow(std::sin(math::kPi *
                                                         std::pow(sat(s), 1.55) *
                                                             0.94 +
                                                         0.12),
                                                0.55) *
                                           (0.62 + 0.42 * s);
                         w *= width;
                         if (same(tip, "crumple")) {
                             w *= 1.0 + 0.07 * std::sin(31.0 * s + 5.0 * angle);
                         }
                         double d = math::jsMin(
                             w - q, (1.0 - s) * length * (point ? 0.6 : 1.4));
                         if (same(tip, "notch") || same(tip, "heart")) {
                             const double cut =
                                 (same(tip, "heart") ? 0.13 : 0.075) * length;
                             d = math::jsMin(d, (1.0 - s) * length - cut +
                                                    q * cut / (0.4 * width));
                         }
                         const double across = q / math::jsMax(w, 1e-4);
                         const double vein = 0.05 * std::sin(v / width * 19.0) * s;
                         const double crease =
                             same(tip, "crumple")
                                 ? 0.05 * std::sin(v / width * 11.0 + s * 9.0) +
                                       0.04 * std::sin(s * 23.0)
                                 : 0.0;
                         const double value =
                             shade * (0.9 + 0.12 * s - 0.1 * std::exp(-across * 9.0) -
                                      0.07 * std::pow(across, 4.0) + vein + crease);
                         const double t = sat(s * 1.9);
                         for (int c = 0; c < 3; c++) {
                             ink.c[c] = (base[static_cast<size_t>(c)] +
                                         (colour[static_cast<size_t>(c)] -
                                          base[static_cast<size_t>(c)]) *
                                             t) *
                                        value;
                         }
                         ink.h = 0.05 + 0.09 * (1.0 - across * across) + 0.1 * s;
                         return d;
                     },
                     0.022 + length * 0.05);
        }

        void disc(Canvas& art, double x, double y, double r, const Rgb& colour,
                  double dome = 0.45, double squash = 1.0, double shadow = 0.02,
                  double gloss = 0.0) {
            art.draw(x, y, r, 0.0,
                     [&](double u, double v, Ink& ink) {
                         const double d = std::hypot(u, v / squash) / r;
                         const double bulge = std::sqrt(math::jsMax(0.0, 1.0 - d * d));
                         const double spot =
                             gloss * std::exp(-((std::pow(u / r + 0.3, 2.0) +
                                                 std::pow(v / r / squash - 0.36, 2.0)) *
                                                16.0));
                         for (int c = 0; c < 3; c++) {
                             ink.c[c] = colour[static_cast<size_t>(c)] *
                                            (1.0 - dome + dome * bulge) +
                                        spot;
                         }
                         ink.h = 0.1 + 0.25 * bulge;
                         return (1.0 - d) * r;
                     },
                     shadow);
        }

        void line(Canvas& art, double x, double y, double u, double v, double r,
                  const Rgb& colour, const Rgb& end, double taper = 0.6,
                  double shadow = 0.0) {
            const double dx = u - x;
            const double dy = v - y;
            const double len = std::hypot(dx, dy);
            if (len == 0.0) return;
            art.draw((x + u) / 2.0, (y + v) / 2.0, len / 2.0 + r,
                     std::atan2(dy, dx),
                     [&](double a, double b, Ink& ink) {
                         const double s = sat(a / len + 0.5);
                         const double w = r * (1.0 + (taper - 1.0) * s);
                         const double d =
                             w - std::hypot(math::jsMax(0.0, std::fabs(a) - len / 2.0), b);
                         const double round = 1.0 - 0.35 * std::pow(b / w, 2.0);
                         for (int c = 0; c < 3; c++) {
                             ink.c[c] = (colour[static_cast<size_t>(c)] +
                                         (end[static_cast<size_t>(c)] -
                                          colour[static_cast<size_t>(c)]) *
                                             s) *
                                        round;
                         }
                         ink.h = 0.14 * round;
                         return d;
                     },
                     shadow);
        }

        void bell(Canvas& art, double x, double y, double angle, double length,
                  double width, const Rgb& colour, const Rgb& mouth, bool urn,
                  double lobes, double shade) {
            art.draw(x + std::cos(angle) * length / 2.0,
                     y + std::sin(angle) * length / 2.0,
                     std::hypot(length, width * 2.0) / 1.7, angle,
                     [&](double u, double v, Ink& ink) {
                         const double s = u / length + 0.5;
                         const double q = v / width;
                         if (s < 0.0) {
                             return math::jsMin(s * length,
                                                (0.3 - std::fabs(q)) * width);
                         }
                         if (s > 1.25) return -length;
                         const double w =
                             urn ? std::pow(std::sin(math::kPi *
                                                     math::jsMin(0.9, 0.07 + s * 0.88)),
                                            0.55) *
                                       (1.02 - 0.16 * s) +
                                   0.32 * std::exp(-std::pow(s - 1.0, 2.0) * 90.0)
                                 : 0.42 + 0.2 * s + 0.6 * std::pow(s, 5.0);
                         const double edge =
                             1.0 - 0.1 * (0.5 - 0.5 * std::cos(q * math::kPi * lobes));
                         const double across = std::fabs(q) / w;
                         const double value =
                             shade * (1.04 - 0.36 * across * across) *
                             (0.93 + 0.05 * std::cos(q * 13.0));
                         const double t = sat((s - (urn ? 0.86 : 0.66)) * 6.0);
                         for (int c = 0; c < 3; c++) {
                             ink.c[c] = (colour[static_cast<size_t>(c)] +
                                         (mouth[static_cast<size_t>(c)] -
                                          colour[static_cast<size_t>(c)]) *
                                             t) *
                                        value;
                         }
                         ink.h = 0.1 + 0.24 * (1.0 - across * across);
                         return math::jsMin((w - std::fabs(q)) * width,
                                            (edge - s) * length);
                     },
                     0.03);
        }

        void corolla(Canvas& art, double x, double y, double r, double spin,
                     const ShrubStyle& s, const Rgb& colour, double shade = 1.0,
                     double squash = 1.0, double lean = 0.0) {
            const double petals = s.petals != 0.0 ? s.petals : 5.0;
            const Rgb base = s.throat != nullptr
                                 ? rgb4(s.throat)
                                 : s.pale != 0.0
                                       ? mix9(colour, Rgb{1.0, 1.0, 1.0}, s.pale)
                                       : lit2(colour, 0.9);
            const double reach = r;
            for (int i = 0; i < static_cast<int>(petals); i++) {
                const double j = i % 2 ? petals - (i >> 1) - 1.0
                                       : static_cast<double>(i >> 1);
                const double a = spin + j * 2.0 * math::kPi / petals;
                const double c2 = std::cos(a - lean) * squash;
                const double q = std::sin(a - lean);
                const double angle = std::atan2(q, c2) + lean;
                const double k = std::hypot(c2, q);
                petal(art, x, y, angle,
                      reach * k * (1.0 + 0.05 * std::sin(i * 7.0 + spin)),
                      reach * (s.width != 0.0 ? s.width : 0.46) *
                          (0.55 + 0.45 * squash),
                      colour, base, s.tip,
                      shade * (0.95 + 0.06 * std::sin(i * 5.3 + spin * 3.0)));
            }
        }

        void centre(Canvas& art, double x, double y, double r, double spin,
                    const ShrubStyle& s, const Rgb& colour, JsRandom& rng) {
            (void)colour;
            const bool hasEye = s.eye != nullptr;
            const Rgb eye = hasEye ? rgb4(s.eye) : Rgb{0.0, 0.0, 0.0};
            if (s.stamens != 0.0) {
                const double longReach =
                    r * (s.stamenLength != 0.0 ? s.stamenLength : 0.4);
                const Rgb thread = rgb4(s.thread != nullptr ? s.thread : "#f2efc8");
                const Rgb dot = rgb4(s.anther != nullptr ? s.anther : "#e8b93a");
                for (int i = 0; i < static_cast<int>(s.stamens); i++) {
                    const double a =
                        spin + i * math::kPi * (3.0 - std::sqrt(5.0));
                    const double reach =
                        longReach * (0.45 + 0.6 * std::sqrt((i + 1.0) / s.stamens)) *
                        (0.88 + 0.2 * rng());
                    const double u = x + std::cos(a) * reach;
                    const double v = y + std::sin(a) * reach;
                    line(art, x, y, u, v, r * 0.014 + 3e-3, thread, thread, 0.8);
                    disc(art, u, v, r * (s.antherSize != 0.0 ? s.antherSize : 0.045),
                         dot, 0.35, 1.0, 0.01);
                }
            }
            if (!hasEye) return;
            const double size = r * (s.eyeSize != 0.0 ? s.eyeSize : 0.13);
            disc(art, x, y, size, eye, 0.42, 1.0, 0.03);
            if (size > 0.05) {
                for (int i = 0; i < 26; i++) {
                    const double a =
                        i * math::kPi * (3.0 - std::sqrt(5.0));
                    const double d = size * 0.92 * std::sqrt(i / 26.0);
                    disc(art, x + std::cos(a) * d, y + std::sin(a) * d,
                         size * 0.14, lit2(eye, 0.78 + 0.45 * rng()), 0.3, 1.0,
                         0.0);
                }
            }
        }

        struct SpikeEntry {
            double t, x, z, k;
        };

        void paintFlowerArt(Canvas& art, const ShrubStyle& s, const Rgb& colour,
                            const Rgb& green, JsRandom rng) {
            if (same(s.form, "face")) {
                corolla(art, 0.0, 0.0, 0.95, 0.3, s, colour);
                centre(art, 0.0, 0.0, 0.95, 0.3, s, colour, rng);
                return;
            }
            if (same(s.form, "patch")) {
                const double n = s.n != 0.0 ? s.n : 14.0;
                const double r =
                    (s.floret != 0.0 ? s.floret : 1.0) * 0.92 / std::sqrt(n) * 1.15;
                if (s.loose) {
                    for (int i = 0; i < static_cast<int>(n); i++) {
                        const double a =
                            i * math::kPi * (3.0 - std::sqrt(5.0));
                        const double d = (0.98 - r) * std::sqrt((i + 0.3) / n);
                        line(art, 0.0, 0.0, std::cos(a) * d, std::sin(a) * d,
                             0.022, green, green, 0.8);
                    }
                } else {
                    disc(art, 0.0, 0.0, 0.6,
                         s.gapCol != nullptr
                             ? lit2(rgb4(s.gapCol), 0.8)
                             : lit2(colour, 0.62),
                         0.1, 1.0, 0.0);
                }
                for (int i = static_cast<int>(n) - 1; i >= 0; i--) {
                    const double a =
                        i * math::kPi * (3.0 - std::sqrt(5.0));
                    const double d = (0.98 - r) * std::sqrt((i + 0.3) / n);
                    const double x = std::cos(a) * d;
                    const double y = std::sin(a) * d;
                    const double spin = rng() * 6.0;
                    const double tone = 0.88 + 0.17 * rng();
                    corolla(art, x, y, r, spin, s, colour, tone);
                    centre(art, x, y, r, spin, s, colour, rng);
                }
                return;
            }
            if (same(s.form, "spike")) {
                const double n = s.n != 0.0 ? s.n : 60.0;
                const double R = art.aspect * 0.97;
                const double foot = s.foot != 0.0 ? s.foot : 0.12;
                const Rgb stem = s.stem != nullptr ? rgb4(s.stem) : green;
                line(art, 0.0, -1.0, 0.0, 0.86,
                     s.axis != 0.0 ? s.axis : 0.022, stem, stem, 0.4);
                auto outline = [&](double t) {
                    if (same(s.taper, "cone")) {
                        return 0.32 + 0.68 * std::sqrt(sat((1.0 - t) * 1.12)) *
                                          math::jsMin(1.0, 0.72 + 3.0 * t);
                    }
                    if (same(s.taper, "blunt")) {
                        return std::sqrt(math::jsMax(
                            0.015,
                            1.0 - std::pow(math::jsMax(
                                      0.0,
                                      math::jsMax((t - 0.97) / 0.05,
                                                  (0.08 - t) / 0.12)),
                                  2.0)));
                    }
                    if (same(s.taper, "round")) {
                        return std::sqrt(math::jsMax(0.1, 1.0 - std::pow(2.0 * t - 1.0, 2.0)));
                    }
                    return math::jsMin(1.0, (1.0 - t) * 3.2 + 0.32);
                };
                std::vector<SpikeEntry> all(static_cast<size_t>(n));
                for (int i = 0; i < static_cast<int>(n); i++) {
                    const double t = (i + 0.5) / n;
                    const double phi =
                        i * math::kPi * (3.0 - std::sqrt(5.0)) + 0.3 * rng();
                    all[static_cast<size_t>(i)] = {t, std::sin(phi), std::cos(phi),
                                                   rng()};
                }
                std::stable_sort(all.begin(), all.end(),
                                 [](const SpikeEntry& a, const SpikeEntry& b) {
                                     return a.z < b.z;
                                 });
                const double r =
                    (s.floret != 0.0 ? s.floret : 0.2) *
                    (s.size != 0.0 ? s.size : 1.0);
                const Rgb mouth =
                    s.mouth != nullptr ? rgb4(s.mouth) : colour;
                for (const SpikeEntry& e : all) {
                    if (s.gapEvery != 0.0 &&
                        std::fmod(e.t * s.gapEvery, 1.0) > 0.62) {
                        continue;
                    }
                    const double y = -1.0 + 2.0 * (foot + (0.97 - foot) * e.t);
                    const double young =
                        1.0 - (s.young != 0.0 ? s.young : 0.45) * e.t * e.t;
                    const double size2 = r * young;
                    const double edge = math::jsMax(
                        0.0,
                        R * outline(e.t) -
                            size2 * (same(s.kind, "hair") ? 0.0 : 0.8));
                    const double tone =
                        (s.shade != 0.0 ? s.shade : 0.78) + 0.18 * (e.z + 1.0) / 2.0 +
                        0.1 * e.k;
                    const Rgb tint =
                        s.top != nullptr
                            ? mix9(colour, rgb4(s.top), sat((e.t - 0.55) * 3.0))
                            : colour;
                    if (same(s.kind, "bell") || same(s.kind, "tube")) {
                        const double nod = s.nod != 0.0 ? s.nod : 1.0;
                        const double angle =
                            math::kPi / 2.0 * nod +
                            (s.nod == 0.0 ? (e.x < 0.0 ? math::kPi : 0.0)
                                          : -e.x * (s.splay != 0.0 ? s.splay : 0.7));
                        const double len = size2 * 1.7;
                        const double X0 =
                            (s.sided ? 1.1 * std::fabs(e.x) - 0.35 : e.x) * edge * 0.55;
                        line(art, 0.0, y - 0.07, X0, y, 0.011, stem, stem, 0.8);
                        bell(art, X0, y, angle, len,
                             size2 * (same(s.kind, "tube") ? 0.42 : 0.66),
                             lit2(tint, 1.0), mouth, same(s.kind, "bell"), 5.0,
                             tone + 0.06);
                        continue;
                    }
                    /* berry/pea/bract/fluff/plain corolla kinds are not used by
                       the shipped shrub styles. */
                }
                return;
            }
        }

        void paintShrubBloomsImpl(const Recipe& p, const Profile& profile,
                                  uint32_t seed, MapBuffers& out) {
            if (!profile.shrubs.present) return;
            const ShrubStyle* style = shrubStyle(p.species);
            if (style == nullptr || style->form == nullptr) return;
            if (p.shape != Shape::Bloom || p.organ != Organ::Native) return;
            const Rgb green =
                lit2(mix9(rgb4(p.leaf), rgb4("#8d9a4e"), 0.35), 1.05);
            auto petal2 = [](const char* hex) {
                const Rgb c = rgb4(hex);
                const double mn = math::jsMin(c[0], math::jsMin(c[1], c[2]));
                if (mn > 0.78 && c[1] >= c[2]) {
                    return mix9(c, Rgb{1.0, 1.0, 1.0}, 0.7);
                }
                return c;
            };
            const Rgb flowerColour = petal2(p.tips);
            {
                Canvas art(out, 2u, 2.0 * cardWidth(*style), flowerColour);
                paintFlowerArt(art, *style, flowerColour, green,
                               JsRandom(seed + 811u + 2u));
            }
            const Rgb stalk = style->stem != nullptr ? rgb4(style->stem) : green;
            Canvas art(out, 3u, 1.0, stalk);
            art.draw(0.0, 0.0, 2.0, 0.0,
                     [&](double u, double v, Ink& ink) {
                         for (int c = 0; c < 3; c++) {
                             ink.c[c] = stalk[static_cast<size_t>(c)] *
                                        (1.0 - 0.3 * u * u);
                         }
                         return 0.97 - math::jsMax(std::fabs(u), std::fabs(v));
                     },
                     0.0);
        }

        /* ── tree-flower-geometry.js / tree-flowers.js ─────────────────── */

        struct FlowerSketch {
            int count = 0;
            int triangles = 0;
            std::vector<double> pos;
            std::vector<double> tint;
            std::vector<uint32_t> idx;

            void vertex(const math::Vec3& p, const math::Vec3& /*n*/, double /*u*/,
                        double /*v*/, const math::Color& c) {
                count++;
                pos.push_back(p.x);
                pos.push_back(p.y);
                pos.push_back(p.z);
                tint.push_back(c.r);
                tint.push_back(c.g);
                tint.push_back(c.b);
            }
            void tri(uint32_t a, uint32_t b, uint32_t c) {
                triangles++;
                idx.push_back(a);
                idx.push_back(b);
                idx.push_back(c);
            }
            void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
                tri(a, b, c);
                tri(a, c, d);
            }
        };

        struct FlowerItem {
            math::Vec3 base;
            math::Vec3 dir;
            double len = 1.0;
            math::Color green;
            math::Color tint;
            double phase = 0.0;
        };

        struct FlowerSpan {
            double unit = 1.0;
            double high = 0.0;
            double width = 0.0;
        };

        struct LatheRow {
            double z, r;
        };
        struct LatheOpt {
            double radius = 1.0;
            double half = 1.0;
            double ribs = 0.0;
            double rib = 0.0;
            double spin = 0.0;
            double blend = 1.0;
            int panel = 3;
        };

        const std::vector<LatheRow>& latheRows(const char* kind) {
            static const std::vector<LatheRow> nut = {
                {-1.0, 0.0}, {-0.72, 0.72}, {0.0, 1.0}, {0.6, 0.72}, {1.0, 0.0}};
            static const std::vector<LatheRow> sphere = {
                {-1.0, 0.0}, {-0.78, 0.62}, {-0.25, 0.97}, {0.35, 0.94},
                {0.82, 0.57}, {1.0, 0.0}};
            static const std::vector<LatheRow> ball = {
                {-1.0, 0.0}, {-0.6, 0.8}, {0.35, 0.94}, {1.0, 0.0}};
            static const std::vector<LatheRow> bead = {
                {-1.0, 0.0}, {0.05, 1.0}, {1.0, 0.0}};
            if (same(kind, "nut")) return nut;
            if (same(kind, "sphere")) return sphere;
            if (same(kind, "bead")) return bead;
            return ball;
        }

        struct AcrossFn {
            math::Vec3 a, b;
            math::Vec3 operator()(double angle) const {
                math::Vec3 v = a;
                v.multiplyScalar(std::cos(angle));
                v.addScaledVector(b, std::sin(angle));
                return v;
            }
        };

        AcrossFn acrossFn(const math::Vec3& axis) {
            math::Vec3 a;
            const math::Vec3 ref = std::fabs(axis.z) < 0.9
                                       ? math::Vec3{0.0, 0.0, 1.0}
                                       : math::Vec3{1.0, 0.0, 0.0};
            a.crossVectors(axis, ref);
            a.normalize();
            math::Vec3 b;
            b.crossVectors(axis, a);
            return {a, b};
        }

        const char* flowerColour(const Recipe& p, const FlowerSpec& spec) {
            if (spec.colour != nullptr) return spec.colour;
            return p.tips != nullptr ? p.tips : "#ffffff";
        }

        /* tree-flower-geometry.js buildFlower().  The shipped tree-flower
           specs use head ball (fruit) and head spike (puff); other kinds and
           heads are not represented in the dumped FlowerSpec table. */
        void buildFlower(FlowerSketch& batch, const FlowerSpec& spec,
                         const Recipe& p, const FlowerItem& item, bool full) {
            const math::Vec3 base = item.base;
            const math::Vec3 dir = item.dir;
            const double len = item.len;
            math::Vec3 u;
            u.crossVectors(dir, std::fabs(dir.x) < 0.9 ? math::Vec3{1.0, 0.0, 0.0}
                                                      : math::Vec3{0.0, 1.0, 0.0});
            u.normalize();
            math::Vec3 w;
            w.crossVectors(dir, u);
            const char* own = flowerColour(p, spec);
            math::Color petal2 = math::Color::fromHex(own != nullptr ? own : "#ffffff");
            std::vector<math::Color> shades2;
            if (spec.shadeCount > 0 && spec.colour != nullptr && own == spec.colour) {
                for (int i = 0; i < spec.shadeCount; i++) {
                    shades2.push_back(math::Color::fromHex(spec.shades[i]));
                }
            }
            math::Color stalk2 =
                spec.stalk != nullptr ? math::Color::fromHex(spec.stalk) : item.green;
            math::Vec3 out;
            math::Color shade;
            const bool fine = full && (spec.hasN ? spec.n[1] : 1.0) <= 36.0;
            (void)fine;
            const double turn = math::kPi * (3.0 - std::sqrt(5.0));

            auto put = [&](const math::Vec3& at, int panel, double s, double t,
                           const math::Color& c, double light = 1.0) -> uint32_t {
                out = base;
                out.addScaledVector(u, at.x * len);
                out.addScaledVector(w, at.y * len);
                out.addScaledVector(dir, at.z * len);
                shade.copy(c);
                shade.multiply(item.tint);
                shade.multiplyScalar(light);
                batch.vertex(out, dir,
                             0.5 + 0.25 * (panel % 2 + 0.055 + 0.89 * s),
                             0.5 + 0.25 * ((panel >> 1) + 0.055 + 0.89 * t),
                             shade);
                return static_cast<uint32_t>(batch.count - 1);
            };

            auto lathe = [&](const math::Vec3& at, const math::Vec3& axis,
                             const std::vector<LatheRow>& rows, int sides,
                             const math::Color& low, const math::Color& high,
                             const LatheOpt& o) {
                const AcrossFn ray = acrossFn(axis);
                math::Color c2;
                uint32_t last = 0;
                bool wasPoint = false;
                for (size_t j = 0; j < rows.size(); j++) {
                    const double t =
                        static_cast<double>(j) / static_cast<double>(rows.size() - 1);
                    const uint32_t first = static_cast<uint32_t>(batch.count);
                    const bool point3 = rows[j].r == 0.0;
                    c2 = low;
                    c2.lerp(high, math::jsMin(1.0, t / o.blend));
                    const int count = point3 ? 0 : sides;
                    for (int i = 0; i <= count; i++) {
                        const double a = o.spin + 2.0 * math::kPi * i / sides;
                        const double reach =
                            rows[j].r * o.radius *
                            (1.0 + o.rib * std::cos(o.ribs * (a - o.spin)) *
                                       (o.ribs != 0.0 && rows[j].r > 0.3 ? 1.0
                                                                        : 0.0));
                        math::Vec3 pos = at;
                        pos.addScaledVector(axis, rows[j].z * o.half);
                        pos.addScaledVector(ray(a), reach);
                        put(pos, o.panel, static_cast<double>(i) / sides, t, c2,
                            0.9 + 0.12 * t);
                    }
                    if (j != 0) {
                        for (int i = 0; i < sides; i++) {
                            if (wasPoint) {
                                batch.tri(last, first + static_cast<uint32_t>(i),
                                          first + static_cast<uint32_t>(i) + 1u);
                            } else if (point3) {
                                batch.tri(last + static_cast<uint32_t>(i),
                                          last + static_cast<uint32_t>(i) + 1u,
                                          first);
                            } else {
                                batch.quad(last + static_cast<uint32_t>(i),
                                           last + static_cast<uint32_t>(i) + 1u,
                                           first + static_cast<uint32_t>(i) + 1u,
                                           first + static_cast<uint32_t>(i));
                            }
                        }
                    }
                    last = first;
                    wasPoint = point3;
                }
            };

            auto stem = [&](const math::Vec3& from, const math::Vec3& to,
                            double r2, const math::Color& c2, int sides) {
                math::Vec3 axis = to;
                axis.sub(from);
                const double half = axis.length();
                axis.normalize();
                std::vector<LatheRow> rows{{0.0, 1.0}, {1.0, 0.72}};
                LatheOpt o;
                o.radius = r2;
                o.half = half;
                o.panel = 0;
                lathe(from, axis, rows, full ? sides + 1 : 3, c2, c2, o);
            };

            auto filament = [&](const math::Vec3& from, const math::Vec3& to,
                                double r2, const math::Color& c2,
                                const math::Color& tipCol, int i2) {
                math::Vec3 axis = to;
                axis.sub(from);
                axis.normalize();
                const AcrossFn ray = acrossFn(axis);
                const math::Vec3 side = ray(i2 * 1.7);
                const uint32_t k = put(from, 3, 0.5, 0.0, c2, 0.92);
                math::Vec3 p1 = to;
                p1.addScaledVector(side, r2);
                put(p1, 3, 0.2, 1.0, tipCol);
                math::Vec3 p2 = to;
                p2.addScaledVector(side, -r2);
                put(p2, 3, 0.8, 1.0, tipCol);
                batch.tri(k, k + 1u, k + 2u);
            };

            auto pedicel = [&](const math::Vec3& from, const math::Vec3& to,
                               int i2) {
                if (full) {
                    stem(from, to, 7e-3, stalk2, 3);
                } else {
                    filament(from, to, 8e-3, stalk2, stalk2, i2);
                }
            };

            auto flower3 = [&](const math::Vec3& at, const math::Vec3& axis,
                               double reach, double spin, int i2) {
                if (!shades2.empty()) {
                    petal2 = shades2[static_cast<size_t>(i2) % shades2.size()];
                }
                if (same(spec.kind, "fruit")) {
                    const char* profileName = spec.profile != nullptr ? spec.profile
                                                                     : "ball";
                    math::Color deep = petal2;
                    deep.multiplyScalar(spec.shade != 0.0 ? spec.shade : 0.82);
                    const int sides = spec.hasSides ? static_cast<int>(spec.sides[1])
                                                    : (full ? 12 : 5);
                    LatheOpt o;
                    o.radius = reach * (spec.girth != 0.0 ? spec.girth : 1.0);
                    o.half = reach;
                    o.spin = spin;
                    o.panel = 3;
                    lathe(at, axis, latheRows(profileName), sides, deep, petal2, o);
                    return;
                }
                if (same(spec.kind, "puff")) {
                    const AcrossFn ray = acrossFn(axis);
                    const int count =
                        spec.hasHairs ? static_cast<int>(spec.hairs[1]) : 24;
                    const double cover = 1.0;
                    for (int i = 0; i < count; i++) {
                        const double z =
                            1.0 - (2.0 * i + 1.0) / static_cast<double>(count) * cover;
                        const double a = spin + static_cast<double>(i) * turn;
                        math::Vec3 way = ray(a);
                        way.multiplyScalar(std::sqrt(math::jsMax(0.0, 1.0 - z * z)));
                        way.addScaledVector(axis, z);
                        const double core = spec.core != 0.0 ? spec.core : 0.1;
                        math::Vec3 foot = at;
                        foot.addScaledVector(way, reach * core * 0.8);
                        math::Vec3 tipPos = at;
                        tipPos.addScaledVector(
                            way, reach * (0.93 + 0.09 * std::sin(i * 13.0)));
                        filament(foot, tipPos,
                                 reach * (spec.hair != 0.0 ? spec.hair : 0.05) *
                                     (full ? 0.62 : 1.0),
                                 petal2, petal2, i);
                    }
                    if (spec.core != 0.0) {
                        LatheOpt o;
                        o.radius = reach * spec.core;
                        o.half = reach * spec.core;
                        o.panel = 3;
                        lathe(at, axis, latheRows("sphere"), full ? 10 : 5, petal2,
                              petal2, o);
                    }
                    return;
                }
            };

            const char* head = spec.head != nullptr ? spec.head : "one";
            if (same(head, "ball")) {
                const double stemZ = spec.stem != 0.0 ? spec.stem : 0.3;
                const math::Vec3 hub{0.0, 0.0, stemZ};
                const double reach = spec.r != 0.0 ? spec.r : 0.3;
                stem(math::Vec3{0.0, 0.0, 0.0}, hub,
                     spec.stemWidth != 0.0 ? spec.stemWidth : 0.014, stalk2, 3);
                const int n = spec.hasN ? static_cast<int>(spec.n[1]) : 1;
                const double cover = spec.cover != 0.0 ? spec.cover : 0.8;
                const double f = spec.f != 0.0 ? spec.f : 0.4;
                for (int i = 0; i < n; i++) {
                    const double t = (i + 0.5) / static_cast<double>(n);
                    const double a = static_cast<double>(i) * turn + item.phase;
                    const double z = 1.0 - 2.0 * t * cover;
                    const double q = std::sqrt(math::jsMax(0.0, 1.0 - z * z));
                    const math::Vec3 axis{q * std::cos(a), q * std::sin(a), z};
                    math::Vec3 at = hub;
                    at.addScaledVector(axis, reach * (1.0 + 0.1 * std::sin(i * 17.0)));
                    const bool twigs = full || n < 8;
                    if (twigs) pedicel(hub, at, i);
                    flower3(at, axis, f * (0.94 + 0.1 * std::cos(i * 5.0)),
                            static_cast<double>(i) * 1.9, i);
                }
                return;
            }
            if (same(head, "spike")) {
                const double z0 = spec.from != 0.0 ? spec.from : 0.2;
                const double reach = spec.r != 0.0 ? spec.r : 0.1;
                stem(math::Vec3{0.0, 0.0, 0.0}, math::Vec3{0.0, 0.0, 0.96},
                     spec.stemWidth != 0.0 ? spec.stemWidth : 0.014, stalk2, 3);
                const int n = spec.hasN ? static_cast<int>(spec.n[1]) : 1;
                const double taper = spec.taper != 0.0 ? spec.taper : 0.35;
                const double shrink = spec.shrink != 0.0 ? spec.shrink : 0.35;
                const double f = spec.f != 0.0 ? spec.f : 0.4;
                for (int i = 0; i < n; i++) {
                    const double t = (i + 0.5) / static_cast<double>(n);
                    const double a = static_cast<double>(i) * turn + item.phase;
                    const double z = z0 + (1.0 - z0) * t;
                    const double q = reach * (1.0 - taper * t);
                    const double lean = 0.4;
                    const math::Vec3 at{q * std::cos(a), q * std::sin(a), z};
                    const math::Vec3 axis{std::cos(lean) * std::cos(a),
                                          std::cos(lean) * std::sin(a),
                                          std::sin(lean)};
                    const bool twigs = full || n < 8;
                    if (twigs && q > 0.03) {
                        pedicel(math::Vec3{0.0, 0.0, math::jsMax(0.0, z - q * 0.5)},
                                at, i);
                    }
                    flower3(at, axis, f * (1.0 - shrink * t),
                            static_cast<double>(i) * 1.9, i);
                }
                return;
            }
        }

        FlowerSpan flowerSpan(const FlowerSpec& spec, const Recipe& p) {
            FlowerSketch sketch;
            FlowerItem item;
            item.base = math::Vec3{0.0, 0.0, 0.0};
            item.dir = math::Vec3{0.0, 0.0, 1.0};
            item.len = 1.0;
            item.green = math::Color::fromHex(p.leaf != nullptr ? p.leaf : "#ffffff");
            item.tint = math::Color::fromHex("#ffffff");
            item.phase = 0.0;
            buildFlower(sketch, spec, p, item, true);
            double high = 0.01;
            double wide = 0.01;
            for (size_t i = 0; i + 2 < sketch.pos.size(); i += 3) {
                high = math::jsMax(high, sketch.pos[i + 2]);
                wide = math::jsMax(wide, std::hypot(sketch.pos[i], sketch.pos[i + 1]));
            }
            const double unit = 1.0 / math::jsMax(high, 2.0 * wide);
            return {unit, high * unit, math::jsMin(0.5, math::jsMax(0.09, wide * unit))};
        }

        void paintFlowersImpl(const Recipe& p, const Profile& profile, uint32_t seed,
                              MapBuffers& out) {
            if (!profile.hasFlower) return;
            const FlowerSpec& spec = profile.flower;
            const uint32_t n = out.n;
            const uint32_t side = n / 2u;
            const FlowerSpan span = flowerSpan(spec, p);
            std::vector<float> depth(static_cast<size_t>(side) * side);
            const double tilt =
                (spec.head == nullptr || same(spec.head, "one")) ? 0.95 : 0.35;
            for (uint32_t tile = 0; tile < 2u; tile++) {
                FlowerSketch sketch;
                FlowerItem item;
                item.base = math::Vec3{0.0, 0.0, 0.0};
                item.dir = math::Vec3{0.0, 0.0, 1.0};
                item.len = span.unit;
                item.green =
                    math::Color::fromHex(p.leaf != nullptr ? p.leaf : "#ffffff");
                item.tint = math::Color::fromHex("#ffffff");
                item.phase = static_cast<double>(tile) * 1.3;
                buildFlower(sketch, spec, p, item, true);
                const double s = std::sin(tilt);
                const double c = std::cos(tilt);
                const int count = sketch.count;
                std::vector<double> xs(static_cast<size_t>(count));
                std::vector<double> ys(static_cast<size_t>(count));
                std::vector<double> zs(static_cast<size_t>(count));
                double low = 0.0, high = 0.01, wide = 0.01;
                double mean[3] = {0.0, 0.0, 0.0};
                for (int i = 0; i < count; i++) {
                    const double px = sketch.pos[static_cast<size_t>(i) * 3u];
                    const double py = sketch.pos[static_cast<size_t>(i) * 3u + 1u];
                    const double pz = sketch.pos[static_cast<size_t>(i) * 3u + 2u];
                    xs[static_cast<size_t>(i)] = px;
                    ys[static_cast<size_t>(i)] = pz * c - py * s;
                    zs[static_cast<size_t>(i)] = pz * s + py * c;
                    low = math::jsMin(low, ys[static_cast<size_t>(i)]);
                    high = math::jsMax(high, ys[static_cast<size_t>(i)]);
                    wide = math::jsMax(wide, std::fabs(px));
                    for (int k = 0; k < 3; k++) {
                        mean[k] += sketch.tint[static_cast<size_t>(i) * 3u +
                                               static_cast<size_t>(k)] /
                                   static_cast<double>(count);
                    }
                }
                wide = math::jsMax(wide, span.width * 0.98);
                double front = -1e9;
                for (double z : zs) front = math::jsMax(front, z);
                double back = front - 1e-3;
                for (double z : zs) back = math::jsMin(back, z);
                const double pxScale =
                    (static_cast<double>(side) - 6.0) / (2.0 * wide);
                const double pyScale =
                    (static_cast<double>(side) - 6.0) / (high - low);
                for (int i = 0; i < count; i++) {
                    xs[static_cast<size_t>(i)] =
                        side / 2.0 + xs[static_cast<size_t>(i)] * pxScale;
                    ys[static_cast<size_t>(i)] =
                        3.0 + (ys[static_cast<size_t>(i)] - low) * pyScale;
                }
                JsRandom rand(seed + 311u * tile);
                std::fill(depth.begin(), depth.end(), -1e9f);
                math::Color hex;
                hex.fromArray(mean);
                hex.convertLinearToSRGB();
                const uint32_t left = tile * side;
                for (uint32_t y = 0; y < side; y++) {
                    for (uint32_t x = 0; x < side; x++) {
                        const size_t k =
                            (static_cast<size_t>(y + side) * n + x + left) * 4u;
                        out.albedo[k] = clamp8(255.0 * hex.r);
                        out.albedo[k + 1u] = clamp8(255.0 * hex.g);
                        out.albedo[k + 2u] = clamp8(255.0 * hex.b);
                        out.albedo[k + 3u] = 0;
                        out.orm[k] = 235;
                        out.orm[k + 1u] = 175;
                        out.orm[k + 2u] = 0;
                        out.orm[k + 3u] = 255;
                        out.height[k / 4u] = 0.0f;
                    }
                }
                math::Color tone;
                for (int t = 0; t < sketch.triangles; t++) {
                    const uint32_t a = sketch.idx[static_cast<size_t>(t) * 3u];
                    const uint32_t b = sketch.idx[static_cast<size_t>(t) * 3u + 1u];
                    const uint32_t d = sketch.idx[static_cast<size_t>(t) * 3u + 2u];
                    const double area =
                        (xs[b] - xs[a]) * (ys[d] - ys[a]) -
                        (xs[d] - xs[a]) * (ys[b] - ys[a]);
                    if (std::fabs(area) < 1e-6) continue;
                    const double steep =
                        std::hypot(zs[b] - zs[a], zs[d] - zs[a]) * pxScale;
                    const double light =
                        0.6 + 0.36 / (1.0 + 1.4 * steep / (std::sqrt(std::fabs(area)) + 1.0)) +
                        0.08 * rand();
                    const double minX = math::jsMin(xs[a], math::jsMin(xs[b], xs[d]));
                    const double maxX = math::jsMax(xs[a], math::jsMax(xs[b], xs[d]));
                    const double minY = math::jsMin(ys[a], math::jsMin(ys[b], ys[d]));
                    const double maxY = math::jsMax(ys[a], math::jsMax(ys[b], ys[d]));
                    const int x0 = static_cast<int>(
                        math::jsMax(2.0, std::floor(minX)));
                    const int x1 = static_cast<int>(
                        math::jsMin(side - 3.0, std::ceil(maxX)));
                    const int y0 = static_cast<int>(
                        math::jsMax(2.0, std::floor(minY)));
                    const int y1 = static_cast<int>(
                        math::jsMin(side - 3.0, std::ceil(maxY)));
                    for (int y = y0; y <= y1; y++) {
                        for (int x = x0; x <= x1; x++) {
                            const double e =
                                ((xs[b] - x) * (ys[d] - y) -
                                 (xs[d] - x) * (ys[b] - y)) /
                                area;
                            const double f =
                                ((xs[d] - x) * (ys[a] - y) -
                                 (xs[a] - x) * (ys[d] - y)) /
                                area;
                            const double g = 1.0 - e - f;
                            if (e < -0.02 || f < -0.02 || g < -0.02) continue;
                            const double z = e * zs[a] + f * zs[b] + g * zs[d];
                            const uint32_t q =
                                static_cast<uint32_t>(y) * side +
                                static_cast<uint32_t>(x);
                            if (z <= static_cast<double>(depth[q])) continue;
                            depth[q] = static_cast<float>(z);
                            const size_t k =
                                (static_cast<size_t>(y + side) * n +
                                 static_cast<uint32_t>(x) + left) *
                                4u;
                            for (int i2 = 0; i2 < 3; i2++) {
                                const double tintValue =
                                    e * sketch.tint[static_cast<size_t>(a) * 3u +
                                                    static_cast<size_t>(i2)] +
                                    f * sketch.tint[static_cast<size_t>(b) * 3u +
                                                    static_cast<size_t>(i2)] +
                                    g * sketch.tint[static_cast<size_t>(d) * 3u +
                                                    static_cast<size_t>(i2)];
                                const double value = math::jsMin(
                                    1.0, light *
                                             (0.62 + 0.42 * (z - back) / (front - back)) *
                                             tintValue);
                                if (i2 == 0) tone.r = value;
                                else if (i2 == 1) tone.g = value;
                                else tone.b = value;
                            }
                            tone.convertLinearToSRGB();
                            out.albedo[k] = clamp8(255.0 * tone.r);
                            out.albedo[k + 1u] = clamp8(255.0 * tone.g);
                            out.albedo[k + 2u] = clamp8(255.0 * tone.b);
                            out.albedo[k + 3u] = 255;
                            out.height[k / 4u] = f32(0.16 * z);
                        }
                    }
                }
            }
        }

    }  // namespace

    void paintLeaves(const Recipe& p,
                     const Profile& profile,
                     NoiseSource& noise,
                     uint32_t seed,
                     const double tint[3],
                     MapBuffers& out) {
        paintLeavesImpl(p, profile, noise, seed, tint, out);
    }

    void paintShrubBlooms(const Recipe& p,
                          const Profile& profile,
                          uint32_t seed,
                          MapBuffers& out) {
        paintShrubBloomsImpl(p, profile, seed, out);
    }

    void paintFlowers(const Recipe& p,
                      const Profile& profile,
                      uint32_t seed,
                      MapBuffers& out) {
        paintFlowersImpl(p, profile, seed, out);
    }

}  // namespace engine::proctree::detail

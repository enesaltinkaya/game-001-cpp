#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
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
                if (same(profile.form, "mixed")) {
                    outline = 0.61 * std::pow(arch, 0.56) +
                              0.38 * std::exp(-std::pow(f - 0.46, 2.0) * 98.0) -
                              0.22 * std::exp(-std::pow(f - 0.57, 2.0) * 111.0);
                } else {
                    const double count = profile.lobes.value_or(2.0);
                    const double dip = std::pow(
                        0.5 + 0.5 * std::cos((f - 0.175 * x - 0.031 * side) * math::kPi *
                                                 2.0 * count +
                                             0.54 + 0.25 * std::sin(18.0 * f + variant)),
                        2.65);
                    outline = 0.91 * std::pow(arch, 0.51) *
                              (1.0 - profile.depth.value_or(0.49) * dip);
                }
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

            /* plants/countries/new-zealand/giants-models.js giantForms. */
            auto saw = [](double v) { return v - std::floor(v); };
            if (same(form, "redBeech")) {
                const double body =
                    0.93 * std::pow(std::sin(math::kPi * sat(f)), 0.5) * (1.12 - 0.26 * f);
                const double tooth =
                    saw((f - 0.09 * x) * 6.6 + 0.21 * side + 0.13 * variant);
                outline = body *
                          (1.0 - (0.24 + 0.05 * std::sin(5.0 * f + variant)) * tooth *
                                     sat(6.0 * f) * (1.05 - 0.3 * f));
            } else if (same(form, "hardBeech")) {
                const double body =
                    0.92 * std::pow(std::sin(math::kPi * sat(0.02 + 0.93 * f)), 0.44) *
                    (0.95 + 0.12 * f);
                const double wave =
                    std::pow(std::sin(math::kPi * saw(f * 9.0 + 0.18 * side + 0.1 * variant)),
                             0.7);
                outline = body * (1.0 - 0.105 * (1.0 - wave) * sat(5.0 * f));
            } else if (same(form, "mountainBeech")) {
                outline = 0.94 * std::pow(std::min(1.0, f / 0.16), 0.5) *
                          std::pow(1.0 - std::pow(sat((f - 0.12) / 0.88), 1.45), 0.92);
            } else if (same(form, "blackBeech")) {
                outline = 0.93 * std::pow(std::sin(math::kPi * sat(f)), 0.37);
            } else if (same(form, "celery")) {
                const double wedge =
                    0.97 * std::pow(std::min(1.0, f / (0.66 + 0.04 * side)), 1.12);
                const double top = std::pow(sat((1.0 - f) / 0.3), 0.55);
                const double lobe = saw(f * 4.4 + 0.24 * side + 0.17 * variant);
                outline = std::min(wedge, 0.97 * top) *
                          (1.0 - 0.46 * std::pow(lobe, 1.3) * sat((f - 0.24) * 4.0));
            } else if (same(form, "toatoa")) {
                const double body =
                    0.95 * std::pow(std::min(1.0, f / 0.64), 0.95) *
                    std::pow(sat((1.0 - f) / 0.36), 0.42);
                const double lobe =
                    0.5 - 0.5 * std::cos(2.0 * math::kPi *
                                        (f * 4.2 + 0.2 * side + 0.21 * variant));
                outline = body * (1.0 - 0.24 * lobe * lobe * sat((f - 0.34) * 5.0));
            } else if (same(form, "rewarewa")) {
                const double body =
                    0.94 * std::pow(std::min(1.0, f / 0.2), 0.75) *
                    std::pow(sat((1.0 - f) / 0.17), 0.52);
                outline = body *
                          (1.0 - 0.25 * saw(f * 12.0 + 0.31 * side + 0.13 * variant) *
                                     sat((f - 0.08) * 7.0));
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

            const double teethRaw = profile.teeth.value_or(0.0);
            const double teeth = teethRaw != 0.0 ? teethRaw : 12.0;
            if (profile.acuminate && p.leafForm == LeafForm::Native) {
                const double tip = sat((1.0 - f) / *profile.acuminate);
                outline *= 0.27 + 0.73 * tip * tip * (3.0 - 2.0 * tip);
            }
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
                           double ribs, double speck, Venation venation) {
            const double x = std::fabs(signedVal);
            const double width = p.veinWidth != 0.0 ? p.veinWidth : 1.0;
            const double mid = std::exp(-x * 64.0 / width);
            double q = f - 0.27 * x - 0.11 * x * x + 9e-3 * speck;
            const char* ven = venationKey(venation);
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

        /* foliage.js broadleafSpray().  Fields absent from the dumped profile
           table default to the JS undefined values. */
        void broadleafSpray(const Profile& profile, double x, double v, double side,
                            double variant, LeafSample& out) {
            const double pairs = profile.pairs.value_or(0.0);
            const bool terminal = profile.terminal.value_or(true);
            const double pinnae = profile.pinnae.value_or(0.0);
            const double tooth = profile.tooth.value_or(0.0);
            const double stagger = profile.stagger.value_or(0.0);
            const bool butterfly = profile.butterfly.value_or(false);
            if (profile.bifoliate.value_or(false)) {
                const double y = v - 0.22;
                const double along = 0.62 * x + 0.95 * y;
                const double across = std::fabs(0.71 * x - 0.9 * y);
                const double width =
                    (0.12 + 0.23 * along) *
                    std::pow(std::sin(math::kPi * sat(along)), 0.55);
                out.alpha = (x < 0.03 && y < 0.03) ||
                            (along > 0.0 && along < 1.0 && across < width);
                out.vein = std::exp(-across * 65.0) +
                           0.34 * std::exp(-std::fabs(std::sin(23.0 * along -
                                                              9.0 * across)) *
                                           8.0);
                return;
            }
            if (profile.equalPairs.value_or(false)) {
                const double start = pairs == 1.0 ? 0.43 : 0.115;
                const double pitch = pairs == 1.0 ? 0.49 : 0.79 / pairs;
                const double row = (v - start - x * 0.048) / pitch - side * 0.046;
                const double distance = std::fabs(
                    row - math::jsMin(pairs - 1.0, math::jsMax(0.0, math::jsRound(row))));
                const double along =
                    x / (0.84 + 0.06 * std::sin(2.3 * math::jsRound(row) + side + variant));
                const bool blade =
                    along < 1.0 && distance < 0.39 * std::pow(std::sin(math::kPi * along), 0.48);
                const double apex = sat((v - 0.899) / 0.098);
                const bool tip = terminal &&
                                 x < 0.142 * std::pow(std::sin(math::kPi * apex), 0.5);
                const double stemEnd = terminal ? 0.928 : start + pitch * (pairs - 1.0 + 0.046);
                out.alpha = blade || tip || (x < 0.039 && v < stemEnd);
                out.vein = tip ? std::exp(-x * 43.0) : std::exp(-distance * 19.0);
                return;
            }
            const double start =
                pairs == 1.0 ? 0.334 : profile.firstPair.value_or(0.117);
            const double end =
                pairs == 1.0 ? start
                             : profile.lastPair.value_or(terminal ? 0.671 : 0.799);
            const double pitch = pairs == 1.0 ? 0.45 : (end - start) / (pairs - 1.0);
            const double rise = profile.rise.value_or(0.145);
            const double along =
                (v - start - rise * x - 0.023 * x * x -
                 0.011 * x * std::sin(12.0 * v + variant + 2.4 * side)) /
                    pitch -
                stagger * side * 0.5;
            const double i = math::jsMin(pairs - 1.0, math::jsMax(0.0, math::jsRound(along)));
            const double age = i / math::jsMax(1.0, pairs - 1.0);
            const double span = profile.largeUpperPair.value_or(false)
                                    ? 0.61 + 0.3 * age
                                    : 0.936 - 0.257 * age * age;
            const double reach = span * (0.976 + 0.024 * std::sin(4.8 * i + variant + side));
            const double t = x / reach;
            const double row = along - i - profile.curve.value_or(0.0) * t * (1.0 - t);
            const double d = std::fabs(row);
            const bool axis = x < 0.024 && v > 3e-3 &&
                              v < end + (terminal ? 0.15
                                                  : 0.023 + pitch * stagger * 0.5);
            const double tipBase = end + profile.petiolule.value_or(0.014);
            const double apex = sat((v - tipBase) / (0.975 - tipBase));
            const double edge =
                1.0 - tooth * (1.0 - std::fmod(8.0 * t + 0.22 * variant, 1.0));
            const double terminalWidthVal =
                profile.terminalWidth.value_or(pairs == 1.0 ? 0.309 : 0.176) *
                std::pow(std::sin(math::kPi * apex), 0.64) * (0.87 + 0.24 * apex);
            const bool tip = terminal &&
                             x < terminalWidthVal *
                                     (1.0 - tooth * (1.0 - std::fmod(8.0 * apex, 1.0)));
            bool lateral = false;
            double vein = 0.0;
            if (t < 1.0 && d < 0.69) {
                if (profile.lobedPinnae.value_or(false)) {
                    const double count = pinnae - math::jsRound(2.0 * age);
                    const double lobe =
                        (count + 0.72) * t - d * 1.77 +
                        0.09 * std::sin(7.0 * t + side + i);
                    const double center = std::fabs(lobe - math::jsRound(lobe));
                    const double length =
                        0.416 + 0.066 * std::sin(4.0 * math::jsRound(lobe) + variant + i);
                    const double width = 0.31 * (1.0 - std::pow(d / length, 3.0));
                    const double midrib = 0.095 * (1.0 - std::pow(t, 6.0));
                    lateral = d < midrib ||
                              (lobe > 0.5 && lobe < count - 0.5 && center < width);
                    vein = 0.81 * std::exp(-d * 21.0) +
                           0.5 * std::exp(-center * 17.0);
                } else if (pinnae != 0.0) {
                    const bool fine = profile.finePinnules.value_or(false);
                    const bool longPinnules = (pairs == 3.0 && pinnae >= 10.0) || fine;
                    const double sweep =
                        longPinnules ? 1.65 + 0.42 * std::sin(11.0 * t + i + side) : 0.72;
                    const bool alt = profile.alternatePinnules.value_or(false);
                    const double offset = alt && row > 0.0 ? 0.4 : 0.0;
                    const double cell =
                        t * (pinnae + 0.42) - sweep * d - 0.27 - offset;
                    const double distance = std::fabs(cell - math::jsRound(cell));
                    const double span2 =
                        fine
                            ? 0.33 + 0.053 * std::sin(7.0 * cell + side + variant)
                            : longPinnules
                                  ? 0.348 + 0.045 * std::sin(2.7 * math::jsRound(cell) + i +
                                                            variant)
                                  : pairs == 2.0 ? 0.21 : 0.451;
                    const double fraction = d / (span2 * (1.0 - 0.37 * t * t));
                    const double w =
                        (0.35 + 0.042 * std::sin(4.0 * cell + i + variant)) *
                        std::pow(std::sin(math::kPi * sat(fraction)), 0.53);
                    lateral = (d < (longPinnules ? 0.021 : 0.048) &&
                               t * pinnae < pinnae - (alt ? 0.43 : 0.65)) ||
                              (cell > -0.48 && cell < pinnae - 0.5 && fraction < 1.0 &&
                               distance < w);
                    vein = 0.71 * std::exp(-d * 26.0) +
                           0.52 * std::exp(-distance * 19.0);
                } else {
                    const double stalk = profile.petiolule.value_or(0.0);
                    const double blade =
                        math::jsMax(0.0, t - stalk) / (1.0 - stalk);
                    const double width =
                        profile.slender.value_or(butterfly ? 0.62 : 0.427) *
                        std::pow(std::sin(math::kPi * blade), butterfly ? 0.37 : 0.68);
                    lateral = d < width * edge || (t < stalk && d < 0.026);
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
            if ((profile.blade != nullptr || profile.slender ||
                 profile.divided.value_or(false)) &&
                profile.pairs.value_or(0.0) != 0.0) {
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
                (profile.bifoliate.value_or(false) ? 0.66
                                                   : pinnae != 0.0 ? 0.45 : 0.42) *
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
                               v < (profile.bifoliate.value_or(false)
                                        ? start + 0.02
                                        : terminal ? 0.82 : last + 0.026);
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
            if (profile.jointed.value_or(false)) {
                /* Jointed branchlets diverge at successive nodes along the central shoot. */
                const double phase =
                    profile.joints.value_or(11.0) * v * 2.0 * math::kPi;
                double distance = x;
                double node = phase;
                for (int twig = 0; twig < 6; twig++) {
                    const double seed =
                        4.83 * twig + side * 1.21 + variant;
                    const double start =
                        0.066 + 0.106 * twig + 0.031 * std::sin(seed);
                    const double t =
                        (v - start) / (0.664 - 0.062 * twig + 0.11 * std::sin(2.0 * seed));
                    if (t <= 0.0 || t >= 1.0) continue;
                    const double spread =
                        0.861 - 0.088 * twig + 0.085 * std::cos(seed);
                    const double axis =
                        t * (spread + 0.187 * (1.0 - t) +
                             0.047 * std::sin(4.0 * t + seed));
                    if (std::fabs(x - axis) < distance) {
                        distance = std::fabs(x - axis);
                        node = phase + seed;
                    }
                }
                const double joint =
                    std::pow(0.5 + 0.5 * std::cos(node), 7.0);
                out.alpha = v > 0.0 &&
                            distance < (0.023 + 0.014 * joint) * sat((1.0 - v) * 23.0);
                out.vein = 0.29 + 0.61 * joint;
                return;
            }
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
                const bool blunt = profile.blunt.value_or(false);
                const double length =
                    (0.792 + (blunt ? 0.2 : 0.158) * jitter) *
                    (0.66 + 0.34 * std::sin(math::kPi * (id + 0.5) / pairs));
                if (x > length) continue;
                const double d = std::fabs(local - id + 0.26 * jitter * x +
                                           0.105 * std::sin(5.7 * id + variant));
                const double endWidth =
                    profile.blunt.value_or(false)
                        ? std::sqrt(sat((length - x) * 26.0))
                        : sat((length - x) * 8.0 + 0.03);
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

        /* plants/countries/new-zealand/coast-models.js markLeaf() for the four
           mark kinds the catalog shrubs use. */
        struct LeafMark {
            double alpha = 1.0;
            double amount = 0.0;
            double light = 1.0;
            double tint[3] = {0.0, 0.0, 0.0};
        };

        inline double markCell(double i, double j, double k) {
            const double s = std::sin(i * 127.1 + j * 311.7 + k * 74.7) * 43758.5453;
            return s - std::floor(s);
        }

        inline double markBlotches(double x, double y, double k) {
            const double i = std::floor(x), j = std::floor(y);
            const double a = x - i, b = y - j;
            const double u = a * a * (3.0 - 2.0 * a), v = b * b * (3.0 - 2.0 * b);
            const double low = markCell(i, j, k) +
                               (markCell(i + 1.0, j, k) - markCell(i, j, k)) * u;
            const double high = markCell(i, j + 1.0, k) +
                                (markCell(i + 1.0, j + 1.0, k) - markCell(i, j + 1.0, k)) * u;
            return low + (high - low) * v;
        }

        inline LeafMark markLeaf(const char* kind, double x, double side, double f,
                                 double outline, int variant, double alpha) {
            LeafMark m;
            auto tinted = [&](double amount, double r, double g, double b) {
                m.amount = amount;
                m.tint[0] = r;
                m.tint[1] = g;
                m.tint[2] = b;
            };
            if (same(kind, "horopito")) {
                const double s = x * side;
                const double wave =
                    0.62 * markBlotches(s * 3.1 + 7.0, f * 5.2 + 3.0 * variant, 1.0) +
                    0.38 * markBlotches(s * 8.0, f * 13.0, 5.0 + variant);
                const double rim = sat((x / math::jsMax(0.05, outline) - 0.62) * 2.4);
                const double share = variant % 2 ? 0.11 : -0.12;
                tinted(0.92 * sat((wave + 0.36 * rim + share - 0.68) * 7.0), 0.72,
                       0.13, 0.17);
            } else if (same(kind, "kawakawa")) {
                static const double bites[2][9][3] = {
                    {{-0.5, 0.34, 0.085}, {0.42, 0.27, 0.06}, {0.58, 0.47, 0.1},
                     {-0.3, 0.6, 0.07}, {0.27, 0.68, 0.055}, {-0.62, 0.5, 0.05},
                     {0.2, 0.4, 0.04}, {-0.24, 0.24, 0.04}, {0.46, 0.62, 0.045}},
                    {{0.52, 0.31, 0.09}, {-0.38, 0.42, 0.075}, {-0.6, 0.29, 0.055},
                     {0.3, 0.56, 0.08}, {-0.21, 0.71, 0.05}, {0.6, 0.5, 0.05},
                     {-0.5, 0.56, 0.085}, {0.2, 0.28, 0.035}, {-0.2, 0.52, 0.035}},
                };
                const double s = x * side;
                for (const auto& bite : bites[variant % 2]) {
                    const double dx = (s - bite[0]) * 0.92;
                    const double dy = f - bite[1];
                    const double turn = std::atan2(dy, dx);
                    if (std::hypot(dx, dy) <
                        0.68 * bite[2] *
                            (1.0 + 0.3 * std::sin(2.0 * turn + 9.0 * bite[0]) +
                             0.17 * std::sin(5.0 * turn + 21.0 * bite[1]))) {
                        m.alpha = 0.0;
                    }
                }
                const double angle = std::atan2(x, f - 0.14);
                const double reach = std::hypot(x, f - 0.14);
                const double rib = math::jsMin(
                    math::jsMin(std::fabs(angle),
                                std::fabs(angle - 0.42 - 0.12 * reach)),
                    math::jsMin(std::fabs(angle - 0.92 - 0.2 * reach),
                                std::fabs(angle - 1.55)));
                tinted(0.55 * std::exp(-rib * reach * 46.0) * sat(1.3 - reach), 0.76,
                       0.82, 0.44);
            } else if (same(kind, "slim")) {
                const double edge =
                    0.5 * std::pow(std::sin(math::kPi * math::jsMin(1.0, 0.04 + 0.96 * f)),
                                   0.62) *
                    (0.8 + 0.36 * f);
                m.alpha = (f > 0.0 && f < 1.0 && x < math::jsMax(edge, 0.03)) ? 1.0 : 0.0;
                tinted(math::jsMax(0.5 * std::exp(-x * 60.0),
                                   variant == 3 ? 0.4 * sat(1.6 * f - 0.7) : 0.0),
                       0.78, 0.68, 0.34);
            } else if (same(kind, "rangiora")) {
                const double q =
                    f * 3.3 + 0.24 * side + 0.31 * variant - 0.35 * x;
                const double tooth = q - std::floor(q);
                const double lobe = tooth < 0.62 ? tooth / 0.62 : (1.0 - tooth) / 0.38;
                const double edge =
                    0.95 * std::pow(std::sin(math::kPi * math::jsMin(1.0, 0.05 + 0.95 * f)),
                                    0.52) *
                    (1.2 - 0.46 * f) * (0.84 + 0.16 * std::sin(1.57 * lobe));
                m.alpha =
                    ((f > 0.02 + 0.06 * std::exp(-x * 5.0) && f < 1.0 && x < edge) ||
                     (x < 0.026 && f < 0.4))
                        ? 1.0
                        : 0.0;
                tinted(0.5 * std::exp(-x * 34.0), 0.78, 0.82, 0.62);
            } else if (same(kind, "ferox")) {
                const double count = 9.0;
                const double along =
                    f * count + (side > 0.0 ? 0.42 : 0.0) + 0.13 * variant;
                const double step = along - std::floor(along);
                const double hook =
                    f > 0.07 && f < 0.95
                        ? std::max(0.0, 1.0 - step * 2.5) * (0.55 + 0.45 * f)
                        : 0.0;
                const double club = 0.2 * std::exp(-std::pow((f - 0.9) / 0.09, 2.0));
                const double body = (0.32 + 0.1 * f + club) *
                                    std::pow(sat(f * 14.0), 0.5) *
                                    std::pow(sat((1.0 - f) * 16.0), 0.6);
                m.alpha = x < body + std::min(0.36, 0.52 * hook) ? 1.0 : 0.0;
                const double rib = sat((0.135 - x) * 14.0);
                const double spot =
                    sat((0.36 - std::fabs(step - 0.72) * 6.0) * 4.0) *
                    sat((x - body * 0.45) * 9.0);
                if (rib > 0.0) tinted(0.9 * rib, 0.72, 0.42, 0.13);
                else tinted(0.75 * spot, 0.63, 0.6, 0.42);
            } else if (same(kind, "akiraho")) {
                const double wave =
                    std::sin(22.0 * f + 1.6 * variant + (side > 0.0 ? 0.0 : 1.9));
                m.alpha =
                    x < 0.95 * std::pow(std::sin(math::kPi * math::jsMin(1.0, 0.03 + 0.97 * f)),
                                        0.42) *
                            (1.0 + 0.02 * wave)
                        ? 1.0
                        : 0.0;
                m.light = 1.0 + 0.2 * wave * std::pow(x, 1.6);
                tinted(0.5 * std::exp(-x * 26.0), 0.8, 0.82, 0.5);
            } else if (same(kind, "holly")) {
                const double q =
                    9.0 * f + 0.45 * (side > 0.0 ? 1.0 : 0.0) + 0.2 * variant;
                const double cusp = std::fabs(2.0 * (q - std::floor(q)) - 1.0);
                const double body =
                    std::pow(std::sin(math::kPi * math::jsMin(1.0, 0.05 + 0.95 * f)),
                             0.55) *
                    (1.1 - 0.42 * f);
                m.alpha = x < 0.9 * body * (0.72 + 0.34 * std::pow(cusp, 2.6)) ? 1.0 : 0.0;
                m.light = 1.0 + 0.26 * (cusp - 0.45) * x;
                const double rib = q - x * 1.4;
                tinted(std::max(0.6 * std::exp(-x * 30.0),
                                0.2 * std::exp(-std::fabs(rib - math::jsRound(rib)) * 16.0)),
                       0.82, 0.86, 0.68);
            } else if (same(kind, "kaikomako")) {
                const double q = (f - 0.5) / 0.145 + (side > 0.0 ? 0.35 : 0.0);
                const double notch =
                    f > 0.52 && f < 0.95
                        ? std::pow(std::fabs(std::cos(math::kPi * q)), 7.0)
                        : 0.0;
                m.alpha =
                    x < 0.95 *
                            std::pow(std::sin(math::kPi * math::jsMin(1.0, 0.03 + 0.95 * std::pow(f, 1.35))),
                                     0.62) *
                            (1.0 - 0.2 * notch)
                        ? 1.0
                        : 0.0;
                tinted(0.6 * std::exp(-x * 30.0), 0.78, 0.84, 0.42);
            } else if (same(kind, "kowhai")) {
                const double pairs = 14.0, pitch = 0.062;
                const double q =
                    (f - 0.07 - 0.03 * x) / pitch - (side > 0.0 ? 0.3 : 0.0);
                const double row =
                    std::min(pairs - 1.0, std::max(0.0, math::jsRound(q)));
                const double reach =
                    0.96 - 0.34 * std::pow(std::fabs(row / (pairs - 1.0) - 0.42), 1.5) * 2.0 +
                    0.04 * std::sin(row * 5.0 + variant);
                const double t = (x - 0.05) / (reach - 0.05);
                const double d = std::fabs(q - row);
                const bool bladeShape =
                    t > 0.0 && t < 1.0 &&
                    d < 0.33 * std::pow(
                                  std::sin(math::kPi * math::jsMin(1.0, 0.04 + 0.96 * t)),
                                  0.42);
                const double apex = (f - 0.9) / 0.09;
                const bool tip =
                    apex > 0.0 && apex < 1.0 &&
                    x < 0.17 * std::pow(std::sin(math::kPi * apex), 0.6);
                const bool axis = x < 0.028 && f < 0.91;
                m.alpha = bladeShape || tip || axis ||
                                  (t > -1.0 && t <= 0.0 && d < 0.07)
                              ? 1.0
                              : 0.0;
                m.light = 1.04 - 0.16 * t;
                tinted(axis ? 0.6 : 0.4 * std::exp(-d * 26.0), 0.8, 0.78, 0.4);
            } else if (same(kind, "kanuka")) {
                const double u = x * side * 0.34;
                double a = 0.0;
                bool wood = false, white = false, eye = false;
                double tone = 1.0;
                for (int i = 0; i < 13; i++) {
                    double along = 0.0, across = 0.0, length = 0.0;
                    const double sign = i % 2 ? 1.0 : -1.0;
                    if (i == 0) {
                        along = f;
                        across = u;
                        length = 0.985;
                    } else {
                        const double y0 =
                            0.02 + 0.066 * i + 0.02 * markCell(i, variant, 3.0);
                        length =
                            (0.4 - 0.021 * i) * (0.86 + 0.24 * markCell(i, variant, 5.0));
                        const double s = u * sign, v = f - y0;
                        if (s < -0.04 || v < -0.05 || v > length + 0.03) continue;
                        const double bow = 0.74 * v - 0.62 * v * v / length;
                        along = v * 1.18;
                        across = (s - bow) * 0.85;
                        length *= 1.1;
                    }
                    if (along < 0.0 || along > length) continue;
                    const double near = std::fabs(across);
                    if (near < 0.0026) {
                        wood = true;
                        a = 1.0;
                    }
                    if (near < 0.03) {
                        const int hand = across > 0.0 ? 1 : 0;
                        const double c =
                            along / 0.0135 - near * 74.0 + 0.5 * hand;
                        const double k = math::jsRound(c);
                        const double h = markCell(k, i + 20 * hand, variant);
                        const double reach =
                            std::min(0.029 * (0.7 + 0.4 * h),
                                     0.006 + 0.6 * (length - along) + 0.012);
                        if (near < reach &&
                            std::fabs(c - k) <
                                0.3 * std::pow(
                                          std::sin(math::kPi *
                                                   math::jsMin(1.0,
                                                               0.12 + 0.88 * near / reach)),
                                          0.7)) {
                            if (!wood) tone = 0.82 + 0.4 * h;
                            a = 1.0;
                        }
                    }
                    if (near < 0.04 && along > 0.05) {
                        const double step = 0.03;
                        for (double j = std::floor(along / step);
                             j <= std::floor(along / step) + 1.0; j += 1.0) {
                            const double k = markCell(j, i, 11.0 + variant);
                            if (k > (variant % 2 ? 0.8 : 0.3)) continue;
                            const double dx =
                                across - 0.03 * (markCell(j, i, 7.0) - 0.5);
                            const double dy = along - (j + 0.4 * k) * step;
                            const double ang = std::atan2(dy, dx) + 9.0 * k;
                            const double r = std::hypot(dx, dy) / 0.0148;
                            if (r < 0.66 +
                                        0.34 * std::pow(std::fabs(std::cos(2.5 * ang)), 0.7)) {
                                white = true;
                                eye = r < 0.25;
                                tone = 1.14 - 0.2 * std::exp(-std::fabs(r - 0.42) * 9.0);
                                a = 1.0;
                            }
                        }
                    }
                }
                m.alpha = a;
                m.light = tone;
                if (eye) tinted(0.9, 0.5, 0.14, 0.16);
                else if (white) tinted(0.97, 1.0, 0.99, 0.95);
                else if (wood) tinted(0.8, 0.5, 0.42, 0.28);
                else tinted(0.0, 0.0, 0.0, 0.0);
            } else if (same(kind, "neinei")) {
                const double edge =
                    0.94 * std::pow(1.0 - f, 0.86) * (0.86 + 0.42 * f);
                m.alpha = x < std::max(edge, 0.035) && f > 0.0 ? 1.0 : 0.0;
                m.light =
                    1.12 - 0.2 * std::fabs(std::sin(x * 17.0)) * (1.0 - f);
                tinted(0.6 * sat((f - 0.62) * 2.2) + (variant == 1 ? 0.24 : 0.0), 0.52,
                       0.2, 0.13);
            }
            if (f <= 0.01 && !same(kind, "kanuka") && !same(kind, "ferox") &&
                !same(kind, "neinei") && !same(kind, "slim"))
                m.alpha = alpha;
            if (same(kind, "horopito") || same(kind, "kawakawa")) m.alpha *= alpha;
            return m;
        }

        /* plants/gum-spray.js sprayStamp() + paintGumSpray() twigs branch. */
        struct SprayStamp {
            MapBuffers& out;
            double width = 0.0, length = 1.0, light = 0.78, soft = 0.4;
            JsRandom& rand;
            uint32_t n = 0, side = 0, offset = 0;
            double span = 0.84;
            double bark[3] = {0.0, 0.0, 0.0};
            bool hasBark = false;
            double thickness = 1.0;

            SprayStamp(MapBuffers& o, double w, double len, JsRandom& r,
                       double li, double so, const double* barkColor = nullptr,
                       double thicknessVal = 1.0)
                : out(o), width(w), length(len), light(li), soft(so), rand(r),
                  n(o.n), side(o.n / 2u), offset(o.n / 2u),
                  span(2.0 * 0.42) {
                thickness = thicknessVal;
                if (barkColor != nullptr) {
                    hasBark = true;
                    for (int c = 0; c < 3; c++) bark[c] = barkColor[c];
                }
                for (uint32_t y = 0; y < side; y++) {
                    const uint32_t start = y * n + offset;
                    for (uint32_t i = start; i < start + side; i++) {
                        out.albedo[static_cast<size_t>(i) * 4u + 3u] = 0;
                        out.height[i] = 0.0f;
                    }
                }
            }

            void blend(uint32_t dst, double along, double across, double len,
                       double radius, double shade) {
                static const double taps[3] = {-0.33, 0.0, 0.33};
                double mixv[3] = {0.0, 0.0, 0.0};
                double surface[3] = {0.0, 0.0, 0.0};
                double cover = 0.0, rise = 0.0;
                for (double v : taps) {
                    const uint32_t row = std::min<uint32_t>(
                        side - 1u,
                        static_cast<uint32_t>(std::max(
                            0.0, std::floor((along + v / (len * side)) * side))));
                    for (double u : taps) {
                        const uint32_t col = std::min<uint32_t>(
                            side - 1u,
                            static_cast<uint32_t>(std::max(
                                0.0, std::floor((across + (u * span) /
                                                             (2.0 * radius * side)) *
                                                side))));
                        const uint32_t src = row * n + col;
                        const double alpha = out.albedo[static_cast<size_t>(src) * 4u + 3u];
                        if (!alpha) continue;
                        cover += alpha;
                        rise += static_cast<double>(out.height[src]) * alpha;
                        for (int c = 0; c < 3; c++) {
                            mixv[c] += out.albedo[static_cast<size_t>(src) * 4u + c] * alpha;
                            surface[c] += out.orm[static_cast<size_t>(src) * 4u + c] * alpha;
                        }
                    }
                }
                if (!cover) return;
                const double alpha = cover / 9.0;
                const double over = out.albedo[static_cast<size_t>(dst) * 4u + 3u]
                                        ? std::min(1.0, alpha / 255.0)
                                        : 1.0;
                for (int c = 0; c < 3; c++) {
                    const double cur = out.albedo[static_cast<size_t>(dst) * 4u + c];
                    out.albedo[static_cast<size_t>(dst) * 4u + c] =
                        clamp8(cur + ((mixv[c] / cover) * shade - cur) * over);
                    const double o = out.orm[static_cast<size_t>(dst) * 4u + c];
                    out.orm[static_cast<size_t>(dst) * 4u + c] =
                        clamp8(o + (surface[c] / cover - o) * over);
                }
                out.albedo[static_cast<size_t>(dst) * 4u + 3u] = clamp8(
                    std::max<double>(out.albedo[static_cast<size_t>(dst) * 4u + 3u],
                                     alpha));
                out.height[dst] = f32((rise / cover) * length);
            }

            void shadeAround(double x, double y, double dx, double dy, double bow,
                             double len, double radius) {
                const double rim = std::max(1.5 / side, radius * 0.42);
                const double reach = radius + rim + std::fabs(bow) * len;
                const int left = static_cast<int>(std::max(
                    1.0, std::floor((0.5 + (x + std::min(0.0, dx) - reach) / span) * side)));
                const int right = static_cast<int>(std::min(
                    side - 2.0,
                    std::floor((0.5 + (x + std::max(0.0, dx) + reach) / span) * side)));
                const int low = static_cast<int>(std::max(
                    1.0, std::floor((y + std::min(0.0, dy) - reach) * side)));
                const int high = static_cast<int>(std::min(
                    side - 2.0,
                    std::ceil((y + std::max(0.0, dy) + reach) * side)));
                for (int row = low; row <= high; row++) {
                    const double v = (row + 0.5) / side - y;
                    for (int col = left; col <= right; col++) {
                        const uint32_t dst = static_cast<uint32_t>(row) * n + offset +
                                             static_cast<uint32_t>(col);
                        if (!out.albedo[static_cast<size_t>(dst) * 4u + 3u]) continue;
                        const double u = ((col + 0.5) / side - 0.5) * span - x;
                        const double along = (u * dx + v * dy) / (len * len);
                        if (along < 0.12 || along > 1.04) continue;
                        const double t = std::min(1.0, along);
                        const double across =
                            std::fabs((u * dy - v * dx) / len - bow * len * 4.0 * t *
                                                               (1.0 - t));
                        const double edge =
                            radius * 0.92 *
                            std::pow(std::sin(math::kPi *
                                              std::min(1.0, 0.06 + 0.94 * t)),
                                     0.8);
                        const double dim =
                            1.0 - soft * std::max(0.0, 1.0 - std::max(0.0, across - edge) /
                                                             rim);
                        for (int c = 0; c < 3; c++) {
                            const size_t idx = static_cast<size_t>(dst) * 4u + c;
                            out.albedo[idx] = clamp8(static_cast<double>(out.albedo[idx]) *
                                                     dim);
                        }
                    }
                }
            }

            void operator()(double x, double y, double dx, double dy, double stemVal,
                            int tile, double bow) {
                const double len = std::hypot(dx, dy);
                if (!len) return;
                const bool stem = stemVal != 0.0;
                const double radius =
                    stem ? std::max(0.6 / side,
                                    length * 0.018 * thickness * stemVal)
                         : len * (tile ? 0.5 : width);
                const double shade = stem ? (hasBark ? 1.0 : 0.68)
                                          : light + 0.36 * rand();
                const double sag = std::fabs(bow) * len;
                const bool fine = soft != 0.0 && !stem && tile == 0;
                if (fine) shadeAround(x, y, dx, dy, bow, len, radius);
                auto column = [&](double u) {
                    return static_cast<int>(std::floor((0.5 + u / span) * side));
                };
                const int left = std::max(1, column(x + std::min(0.0, dx) - radius - sag));
                const int right = std::min(
                    static_cast<int>(side) - 2,
                    column(x + std::max(0.0, dx) + radius + sag));
                const int low = std::max(
                    (hasBark && stem) ? 0 : 1,
                    static_cast<int>(std::floor((y + std::min(0.0, dy) - radius - sag) *
                                                side)));
                const int high = std::min(
                    static_cast<int>(side) - 2,
                    static_cast<int>(std::ceil((y + std::max(0.0, dy) + radius + sag) *
                                               side)));
                for (int row = low; row <= high; row++) {
                    const double v = (row + 0.5) / side - y;
                    for (int col = left; col <= right; col++) {
                        const double u = ((col + 0.5) / side - 0.5) * span - x;
                        const double along = (u * dx + v * dy) / (len * len);
                        const double across =
                            0.5 + ((u * dy - v * dx) / len -
                                   bow * len * 4.0 * along * (1.0 - along)) /
                                      (2.0 * radius);
                        if (along < 0.0 || along >= 1.0 || across < 0.0 || across >= 1.0)
                            continue;
                        if (stem && hasBark &&
                            radius * (1.0 - 0.46 * along) > 0.6 / side &&
                            std::fabs(across - 0.5) > 0.5 - 0.23 * along)
                            continue;
                        if (fine) {
                            blend(static_cast<uint32_t>(row) * n + offset +
                                      static_cast<uint32_t>(col),
                                  along, across, len, radius, shade);
                            continue;
                        }
                        const uint32_t src =
                            (static_cast<uint32_t>(std::floor(along * side)) +
                             static_cast<uint32_t>(tile >> 1) * side) *
                                n +
                            static_cast<uint32_t>(std::floor(across * side)) +
                            ((tile & 1) ? side : 0u);
                        const double alpha =
                            stem ? 255.0 : out.albedo[static_cast<size_t>(src) * 4u + 3u];
                        if (!alpha) continue;
                        const uint32_t dst = static_cast<uint32_t>(row) * n + offset +
                                             static_cast<uint32_t>(col);
                        for (int c = 0; c < 3; c++) {
                            const double base =
                                stem && hasBark
                                    ? bark[c]
                                    : static_cast<double>(out.albedo[static_cast<size_t>(src) * 4u + c]);
                            out.albedo[static_cast<size_t>(dst) * 4u + c] = clamp8(base * shade);
                            out.orm[static_cast<size_t>(dst) * 4u + c] =
                                stem && hasBark
                                    ? (c == 0 ? 230.0 : c == 1 ? 190.0 : 0.0)
                                    : out.orm[static_cast<size_t>(src) * 4u + c];
                        }
                        out.albedo[static_cast<size_t>(dst) * 4u + 3u] =
                            static_cast<uint8_t>(alpha);
                        out.height[dst] =
                            stem ? 0.04f : f32(static_cast<double>(out.height[src]) * length);
                    }
                }
            }
        };

        struct GumSegment {
            double x, y, dx, dy;
        };
        struct GumLine {
            double x, y, dx, dy, kink, size;
            std::array<double, 2> at(double t) const {
                if (t < 0.5) {
                    return {x + 2.0 * t * (dx * 0.52 + kink), y + dy * t};
                }
                return {x + dx * 0.52 + kink +
                            (2.0 * t - 1.0) * (dx * 0.48 - kink),
                        y + dy * t};
            }
        };
        struct GumLeaf {
            double x, y, dx, dy, bow;
        };
        struct GumBranchlet {
            std::vector<GumSegment> stems;
            std::vector<GumLeaf> leaves;
        };

        GumBranchlet gumBranchlet(double width, double length, JsRandom& rand,
                                  int total, double fan = 1.0, double mirror = 1.0) {
            auto sign = [](double v) { return v > 0.0 ? 1.0 : v < 0.0 ? -1.0 : 0.0; };
            const double wide = std::max(0.1, width);
            GumBranchlet out;
            std::vector<GumLine> lines;
            auto twig = [&](double x, double y, double dx, double dy) {
                const double kink = (rand() - 0.5) * 0.16 * std::hypot(dx, dy);
                out.stems.push_back({x, y, dx * 0.52 + kink, dy * 0.5});
                out.stems.push_back({x + dx * 0.52 + kink, y + dy * 0.5,
                                     dx * 0.48 - kink, dy * 0.5});
                return GumLine{x, y, dx, dy, kink, std::hypot(dx, dy)};
            };
            const double top = 1.0 - length * 0.92;
            const double lean = (rand() - 0.5) * 0.16;
            GumLine leader = twig(0.0, 0.0, lean, top);
            leader.size = top;
            lines.push_back(leader);
            const int forks = static_cast<int>(
                std::max(2.0, math::jsRound(1.0 + 0.8 / length)));
            const double first = (rand() < 0.5 ? 1.0 : -1.0) * mirror;
            for (int i = 0; i < forks; i++) {
                const double t =
                    0.04 + 0.62 * (static_cast<double>(i) + 0.7 * rand()) / forks;
                const std::array<double, 2> at = lines[0].at(t);
                const double side = i % 2 ? -first : first;
                const double dx = side * std::min(1.0, fan) *
                                  (0.42 - length * 0.2) * (0.62 + 0.32 * rand()) *
                                  (1.0 - 0.3 * t);
                const double dy = std::min(top - at[1], std::fabs(dx) *
                                                                  (0.3 + 0.62 * rand()));
                GumLine line = twig(at[0], at[1], dx, dy);
                lines.push_back(line);
            }
            double span = 0.0;
            for (const GumLine& line : lines) span += line.size;
            struct Site {
                double x, y, side, drift;
            };
            std::vector<Site> sites;
            for (size_t k = 0; k < lines.size(); k++) {
                const GumLine& line = lines[k];
                const int count = static_cast<int>(std::max(
                    2.0, math::jsRound(total * line.size / span)));
                for (int i = 0; i < count; i++) {
                    const double t = i == 0
                                         ? 1.0
                                         : 1.0 - 0.9 *
                                                   (static_cast<double>(i) - 0.25 +
                                                    0.5 * rand()) /
                                                       count;
                    const std::array<double, 2> at = line.at(t);
                    sites.push_back({at[0], at[1],
                                     i == 0 ? 0.0 : (i % 2 ? 1.0 : -1.0),
                                     sign(line.dx) * (k != 0 ? 0.1 : 0.0)});
                }
            }
            std::vector<std::array<double, 2>> points;
            for (const Site& site : sites) {
                bool hasBest = false;
                GumLeaf best{};
                std::array<std::array<double, 2>, 4> bestOwn{};
                double least = std::numeric_limits<double>::infinity();
                for (int i = 0; i < 9; i++) {
                    const double angle =
                        site.drift +
                        (site.side != 0.0
                             ? site.side * (0.62 * rand() - 0.06)
                             : (rand() - 0.5) * 0.3);
                    const double size = length * (0.74 + 0.27 * rand());
                    const double dx = size * std::sin(angle);
                    const double dy = size * std::cos(angle);
                    const double reach = std::fabs(site.x + dx) + size * wide * 0.6;
                    if (reach > 0.42 || site.y + dy > 0.995) continue;
                    const double bow = -sign(angle == 0.0 ? 1.0 : angle) *
                                       (0.04 + 0.09 * rand());
                    std::array<std::array<double, 2>, 4> own{};
                    for (int q = 0; q < 4; q++) {
                        const double t = q == 0 ? 0.24 : q == 1 ? 0.45 : q == 2 ? 0.66 : 0.88;
                        const double b = bow * 4.0 * t * (1.0 - t);
                        own[q] = {site.x + dx * t + dy * b, site.y + dy * t - dx * b};
                    }
                    double cost = 0.0;
                    for (const auto& a : own) {
                        for (const auto& b : points) {
                            cost += std::pow(
                                std::max(0.0, 1.0 - std::hypot(a[0] - b[0], a[1] - b[1]) /
                                                               (size * wide * 1.9)),
                                2.0);
                        }
                    }
                    if (cost < least) {
                        least = cost;
                        hasBest = true;
                        best = {site.x, site.y, dx, dy, bow};
                        bestOwn = own;
                    }
                }
                if (!hasBest || least > 3.4) continue;
                out.leaves.push_back(best);
                points.insert(points.end(), bestOwn.begin(), bestOwn.end());
            }
            return out;
        }

        void drawGumBranchlet(SprayStamp& stamp, const GumBranchlet& branchlet) {
            for (const GumSegment& stem : branchlet.stems)
                stamp(stem.x, stem.y, stem.dx, stem.dy, 1.0, 0, 0.0);
            for (const GumLeaf& leaf : branchlet.leaves)
                stamp(leaf.x, leaf.y, leaf.dx * 0.17, leaf.dy * 0.17, 0.5, 0, 0.0);
            for (const GumLeaf& leaf : branchlet.leaves)
                stamp(leaf.x, leaf.y, leaf.dx, leaf.dy, 0.0, 0, leaf.bow);
        }

        void paintGumSprayAdult(const Profile& profile, uint32_t seed,
                                MapBuffers& out) {
            const double scale = profile.gumSprayScale;
            if (scale == 0.0) return;
            JsRandom rand(seed + 419u);
            const double length = 1.0 / scale;
            const double width = profile.width.value_or(0.0);
            SprayStamp stamp(out, width, length, rand, 0.84, 0.55);
            const double broad = sat((width - 0.11) * 14.0);
            const int total = static_cast<int>(math::jsRound(
                (0.27 - 0.09 * broad) /
                (length * length * std::max(0.1, width))));
            const int count = static_cast<int>(std::max(7, std::min(64, total)));
            const GumBranchlet branchlet =
                gumBranchlet(width, length, rand, count, 1.0 - 0.42 * broad);
            drawGumBranchlet(stamp, branchlet);
        }

        struct SpraySprigSpec {
            const char* style = "ranks";
            double forks = 7.0, angle = 0.95, gap = 0.62, turn = 0.95;
            bool opposite = false;
            double rise = 0.12, thick = 1.0, width = 0.0;
        };
        struct SprayLeaf {
            double x, y, dx, dy;
        };
        struct SprayStem {
            double x, y, dx, dy, w;
        };
        void spraySprigPlace(std::vector<SprayLeaf>& leaves, double x, double y,
                             double angle, double size, double width) {
            const double dx = size * std::sin(angle);
            const double dy = size * std::cos(angle);
            const double room = 0.415;
            const double over =
                std::fabs(x + dx) +
                0.6 * width * size * std::fabs(std::cos(angle)) - room;
            const double k =
                over > 0.0
                    ? std::max(0.35,
                               1.0 - over / std::max(0.001, std::fabs(dx)))
                    : 1.0;
            if (y + dy * k > 0.985 || y + dy * k < 0.005) return;
            leaves.push_back({x, y, dx * k, dy * k});
        }
        void paintSpraySprig(SprayStamp& stamp, const SpraySprigSpec& sp,
                             double length, JsRandom& rand, double foot) {
            const double width = sp.width;
            const double thick = sp.thick;
            auto j = [&]() { return 2.0 * rand() - 1.0; };
            std::vector<SprayLeaf> leaves;
            std::vector<SprayStem> stems;
            const double lean = 0.05 * j();
            const bool whorlStyle = same(sp.style, "whorl");
            const double tip = 1.0 - length * (whorlStyle ? 0.75 : 0.9);
            stems.push_back({0.0, foot, lean, tip - foot, 1.5 * thick});
            auto row = [&](double x, double y, double dx, double dy,
                           double from) {
                const double longLen = std::hypot(dx, dy);
                const double heading = std::atan2(dx, dy);
                const double sites = math::jsMax(
                    1.0, math::jsRound((longLen * (1.0 - from)) /
                                       (length * sp.gap *
                                        (sp.opposite ? 1.7 : 1.0))));
                for (int k = 0; k < static_cast<int>(sites); k++) {
                    const double t =
                        from + ((1.0 - from) *
                                (static_cast<double>(k) + 0.35)) /
                                   sites;
                    if (sp.opposite) {
                        for (double s : {-1.0, 1.0}) {
                            const double ang =
                                heading + s * (sp.turn + 0.2 * j()) *
                                              (1.0 - 0.25 * t);
                            const double sz =
                                length * (0.78 + 0.22 * rand()) *
                                (1.0 - 0.14 * t);
                            spraySprigPlace(leaves, x + dx * t, y + dy * t,
                                            ang, sz, width);
                        }
                    } else {
                        const double s = (k % 2) ? 1.0 : -1.0;
                        const double ang =
                            heading + s * (sp.turn + 0.2 * j()) *
                                          (1.0 - 0.25 * t);
                        const double sz =
                            length * (0.78 + 0.22 * rand()) *
                            (1.0 - 0.14 * t);
                        spraySprigPlace(leaves, x + dx * t, y + dy * t, ang, sz,
                                        width);
                    }
                }
                const double ang = heading + 0.12 * j();
                const double sz = length * (0.82 + 0.16 * rand());
                spraySprigPlace(leaves, x + dx, y + dy, ang, sz, width);
            };
            auto whorl = [&](double x, double y, double heading, int count,
                             double sizeVal) {
                for (int k = 0; k < count; k++) {
                    const double t = count > 1
                                         ? (2.0 * static_cast<double>(k)) /
                                               (static_cast<double>(count) - 1.0) -
                                               1.0
                                         : 0.0;
                    const double ang = heading + 1.25 * t + 0.16 * j();
                    const double sz = sizeVal * (1.0 - 0.2 * std::fabs(t)) *
                                      (0.88 + 0.2 * rand());
                    spraySprigPlace(leaves, x, y, ang, sz, width);
                }
            };
            if (whorlStyle) {
                for (int i = 0; i < static_cast<int>(sp.forks); i++) {
                    const double t =
                        0.1 + (0.72 * (static_cast<double>(i) + 0.4 * rand())) /
                                  sp.forks;
                    const double s = (i % 2) ? 1.0 : -1.0;
                    const double x = lean * t, y = tip * t;
                    const double reach =
                        (0.415 - length * 0.72) * (1.0 - 0.45 * t) *
                        (0.8 + 0.2 * rand());
                    const double dy =
                        std::min(tip - y, reach * (0.75 + 0.35 * rand()));
                    stems.push_back({x, y, s * reach, dy, thick});
                    whorl(x + s * reach, y + dy, s * 0.62, 5, length);
                    whorl(x + s * reach * 0.5, y + dy * 0.5, s * 0.5, 2,
                          length * 0.82);
                }
                whorl(lean, tip, 0.0, 6, length);
            } else {
                for (int i = 0; i < static_cast<int>(sp.forks); i++) {
                    const double t =
                        0.03 + (0.86 * (static_cast<double>(i) + 0.3 * rand())) /
                                   sp.forks;
                    const double s = (i % 2) ? 1.0 : -1.0;
                    const double x = lean * t, y = tip * t;
                    const double bend =
                        sp.angle * (1.0 - 0.28 * t) + 0.09 * j();
                    const double wide =
                        (0.415 - length * 0.5) *
                        std::min(1.0, 0.72 + 1.6 * t) *
                        std::pow(1.0 - std::pow(t, 1.7), 0.8);
                    const double reach =
                        std::max(length * 0.5,
                                 wide * (0.84 + 0.18 * rand()));
                    const double dx = s * reach * std::sin(bend) * 1.16;
                    const double dy = std::min(
                        std::max(0.0, tip - y),
                        reach * std::cos(bend) + reach * sp.rise);
                    if (sp.opposite) {
                        for (double f : {1.0, -1.0}) {
                            stems.push_back({x, y, f * dx, dy, thick});
                            row(x, y, f * dx, dy, 0.12);
                        }
                    } else {
                        stems.push_back({x, y, dx, dy, thick});
                        row(x, y, dx, dy, 0.12);
                    }
                }
                row(0.0, 0.0, lean, tip, 0.3);
            }
            for (const SprayStem& st : stems)
                stamp(st.x, st.y, st.dx, st.dy, st.w, 0, 0.0);
            std::stable_sort(
                leaves.begin(), leaves.end(),
                [](const SprayLeaf& a, const SprayLeaf& b) {
                    return a.y + a.dy < b.y + b.dy;
                });
            for (const SprayLeaf& lf : leaves) {
                stamp(lf.x, lf.y, lf.dx * 0.16, lf.dy * 0.16, 0.7 * thick,
                      0, 0.0);
                stamp(lf.x, lf.y, lf.dx, lf.dy, 0.0, 0, 0.0);
            }
        }

        void paintGumSprayTwigs(const Recipe& p, const Profile& profile, uint32_t seed,
                                MapBuffers& out) {
            if (!profile.twigs.has_value() || *profile.twigs <= 0.0) return;
            if (p.leafForm != LeafForm::Native) return;
            const double scale = *profile.twigs;
            const double width = profile.width.value_or(0.0);
            const double length = 1.0 / scale;
            const PlantRecord* rec = plantRecordFind("profileExtra", p.species);
            if (rec != nullptr && rec->has("sprig")) {
                SpraySprigSpec sp;
                const char* style = rec->str("sprig.style");
                sp.style = style != nullptr ? style : "ranks";
                sp.forks = rec->num("sprig.forks", 7.0);
                sp.angle = rec->num("sprig.angle", 0.95);
                sp.gap = rec->num("sprig.gap", 0.62);
                sp.turn = rec->num("sprig.turn", 0.95);
                sp.opposite = rec->num("sprig.opposite", 0.0) != 0.0;
                sp.rise = rec->num("sprig.rise", 0.12);
                sp.thick = rec->num("sprig.thick", 1.0);
                sp.width = width;
                JsRandom rand(seed + 419u);
                double bark[3] = {0.0, 0.0, 0.0};
                bool hasBark = false;
                const char* twig = rec->str("sprig.twig");
                if (twig != nullptr && twig[0] == '#' && std::strlen(twig) >= 7u) {
                    auto hex2 = [](const char* s) {
                        return static_cast<double>((s[0] >= '0' && s[0] <= '9' ? s[0] - '0' : s[0] >= 'a' && s[0] <= 'f' ? s[0] - 'a' + 10 : s[0] - 'A' + 10) * 16 +
                                                  (s[1] >= '0' && s[1] <= '9' ? s[1] - '0' : s[1] >= 'a' && s[1] <= 'f' ? s[1] - 'a' + 10 : s[1] - 'A' + 10));
                    };
                    bark[0] = hex2(twig + 1);
                    bark[1] = hex2(twig + 3);
                    bark[2] = hex2(twig + 5);
                    hasBark = true;
                }
                SprayStamp stamp(out, width, length, rand, 0.78, 0.4,
                                 hasBark ? bark : nullptr, 1.0);
                paintSpraySprig(stamp, sp, length, rand,
                                2.0 / static_cast<double>(out.n));
                return;
            }
            JsRandom rand(seed + 419u);
            SprayStamp stamp(out, width, length, rand, 0.78, 0.4);
            auto leaf = [&](double x, double y, double dx, double dy) {
                stamp(x, y, dx * 0.16, dy * 0.16, 0.7, 0, 0.0);
                stamp(x, y, dx, dy, 0.0, 0, 0.0);
            };
            if (rec != nullptr && rec->num("brush", 0.0) != 0.0) {
                // Linear leaves stand clear of every twig of a paperbark, with
                // daylight between them.
                struct BrushShoot { double x, y, dx, dy; };
                const double tipB = 1.0 - length * 0.9;
                const double leanB = (rand() - 0.5) * 0.12;
                std::vector<BrushShoot> shoots;
                shoots.push_back({0.0, 0.0, leanB, tipB});
                const double first = rand() < 0.5 ? 1.0 : -1.0;
                for (int i = 0; i < 3; i++) {
                    const double t = 0.06 + 0.2 * (i + 0.5 * rand());
                    const double dx = (i % 2 ? first : -first) *
                                      (0.42 - length * 0.62) *
                                      (0.72 + 0.28 * rand());
                    const double dy = std::min(
                        tipB * (1.0 - t),
                        std::fabs(dx) * (1.25 + 0.5 * rand()));
                    shoots.push_back({leanB * t, tipB * t, dx, dy});
                }
                for (const BrushShoot& sh : shoots)
                    stamp(sh.x, sh.y, sh.dx, sh.dy, 1.1, 0, 0.0);
                for (size_t k = 0; k < shoots.size(); k++) {
                    const BrushShoot& sh = shoots[k];
                    const double heading = std::atan2(sh.dx, sh.dy);
                    const double leavesN = math::jsRound(
                        std::hypot(sh.dx, sh.dy) / (length * 0.21));
                    for (int i = k ? 2 : 1; i <= static_cast<int>(leavesN); i++) {
                        const double t = static_cast<double>(i) / leavesN;
                        const double sideSign =
                            i == static_cast<int>(leavesN) ? 0.0 : (i % 2 ? 1.0 : -1.0);
                        const double angle =
                            heading +
                            sideSign * (0.86 - 0.34 * t + 0.34 * (rand() - 0.5));
                        const double sz = length * (0.74 + 0.26 * rand());
                        const double bx = sh.x + sh.dx * t;
                        const double by = sh.y + sh.dy * t;
                        const double ex = sz * std::sin(angle);
                        const double ey = sz * std::cos(angle);
                        if (std::fabs(bx + ex) > 0.42 - 0.01 || by + ey > 0.99) continue;
                        stamp(bx, by, ex * 0.16, ey * 0.16, 0.8, 0, 0.0);
                        stamp(bx, by, ex, ey, 0.0, 0, 0.05 * sideSign);
                    }
                }
                return;
            }
            const double tip = 1.0 - length;
            const double lean = (rand() - 0.5) * 0.12;
            stamp(0.0, 0.0, lean, tip, 1.0, 0, 0.0);
            leaf(lean, tip, -lean, length);
            const double slim = std::min(1.0, 0.3 / std::max(0.05, width));
            const int nodes = static_cast<int>(math::jsRound(
                (1.15 * std::pow(slim, 0.45)) / length));
            struct LeafT { double x, y, dx, dy; };
            std::vector<LeafT> leaves;
            for (int j = 0; j < nodes; j++) {
                const double t =
                    (j + 0.25 + 0.5 * rand()) / static_cast<double>(nodes);
                const double sign = j % 2 ? 1.0 : -1.0;
                const double x = lean * t, y = tip * t;
                const double reach =
                    std::max(length * 0.35,
                             (0.42 - length * 0.86) * (1.0 - 0.72 * t) *
                                 (0.72 + 0.28 * rand()));
                const double dx = sign * reach;
                const double dy =
                    std::min(tip - y, reach * (0.55 + 0.5 * rand()));
                stamp(x, y, dx, dy, 1.0, 0, 0.0);
                const double sites = std::max(
                    1.0, math::jsRound((std::hypot(dx, dy) * (1.5 + slim * 0.8)) /
                                       length));
                for (int k = 0; k <= static_cast<int>(sites); k++) {
                    const double a = (k + 0.35) / (sites + 0.35);
                    const bool last = k == static_cast<int>(sites);
                    const double turn =
                        std::atan2(dx, dy) +
                        (last ? 0.0
                              : (k % 2 ? 1.0 : -1.0) * (0.75 + 0.35 * rand()));
                    const double sz = length * (0.74 + 0.24 * rand());
                    leaves.push_back({x + dx * a, y + dy * a, sz * std::sin(turn),
                                      sz * std::cos(turn)});
                }
            }
            for (const LeafT& l : leaves) {
                const double room = 0.42 - 0.004 - length * width * 0.6;
                const double over = std::max(0.0, std::fabs(l.x + l.dx) - room);
                const double sgn = l.dx > 0.0 ? 1.0 : (l.dx < 0.0 ? -1.0 : 0.0);
                leaf(l.x, l.y, l.dx - sgn * over, std::min(l.dy, 0.985 - l.y));
            }
        }

        /* plants/countries/new-zealand/forest-leaves.js paintSprigs(). */
        struct SprigSpec {
            const char* form = nullptr;
            const char* twig = nullptr;
            bool hasLength = false;
            double width = 0.0, pairs = 0.0, count = 0.0, hub = 0.0;
            double first = 0.0, last = 0.0, length = 0.0, half = 0.0,
                   angle = 0.0;
            double belly = 1.0, round = 0.75, stalk = 0.08;
            double ribs = 9.0, teeth = 0.0, tooth = 0.1;
            double wave = 0.0, waves = 4.0, veins = 1.0, midrib = 1.0;
            double twigEnd = 0.7, twigWidth = 0.008;
        };
        struct SprigLeaf {
            double x, y, angle, length, half, roll;
        };
        double sprigHash(double i) {
            const double x = std::sin(i * 127.1 + 11.7) * 43758.5453;
            return x - std::floor(x);
        }
        std::vector<SprigLeaf> sprigLayout(const SprigSpec& sp, int tile) {
            std::vector<SprigLeaf> leaves;
            const char* form = sp.form;
            if (same(form, "single")) {
                const double len = sp.hasLength ? sp.length : 0.98;
                leaves.push_back({0.0, 0.0, 0.0, len, sp.half, 0.0});
            } else if (same(form, "pinnate")) {
                const int pairs = static_cast<int>(sp.pairs);
                for (int i = 0; i < pairs; i++) {
                    for (double sign : {-1.0, 1.0}) {
                        const double t =
                            sp.pairs > 1.0
                                ? static_cast<double>(i) / (sp.pairs - 1.0)
                                : 0.0;
                        const double size =
                            (0.86 + 0.14 * std::sin(math::kPi * (0.25 + 0.6 * t))) *
                            (0.95 + 0.1 * sprigHash(
                                              static_cast<double>(i) * 2.0 +
                                              sign + 9.0 * tile));
                        leaves.push_back(
                            {0.0,
                             sp.first + (sp.last - sp.first) * t + 0.012 * sign,
                             sign * (sp.angle - 0.2 * t), sp.length * size,
                             sp.half * size,
                             0.16 * (sprigHash(static_cast<double>(i) +
                                               sign * 3.0 + tile) -
                                    0.5)});
                    }
                }
                leaves.push_back({0.0, sp.last + 0.02,
                                  0.05 * (tile ? 1.0 : -1.0),
                                  std::min(0.965 - sp.last, sp.length * 1.12),
                                  sp.half * 1.1, 0.0});
            } else if (same(form, "tuft") || same(form, "twig")) {
                const int count = static_cast<int>(sp.count);
                const bool tuft = same(form, "tuft");
                for (int i = 0; i < count; i++) {
                    const double t =
                        static_cast<double>(i) / (count - 1.0);
                    const double sign = ((i + tile) % 2) ? 1.0 : -1.0;
                    if (tuft) {
                        const double size =
                            (1.0 - 0.3 * t) *
                            (0.92 + 0.16 * sprigHash(
                                              static_cast<double>(i) +
                                              17.0 * tile));
                        leaves.push_back(
                            {0.0, sp.first + (sp.last - sp.first) * t,
                             sign * sp.angle * (1.0 - 0.93 * t) +
                                 0.12 * (sprigHash(static_cast<double>(i) * 3.0 +
                                                   tile) -
                                         0.5),
                             sp.length * size,
                             sp.half * (0.5 + 0.5 * size),
                             2.2 * (sprigHash(static_cast<double>(i) * 5.0 +
                                              tile) -
                                    0.5)});
                    } else {
                        const double size =
                            (1.0 - 0.16 * t) *
                            (0.86 + 0.24 * sprigHash(
                                              static_cast<double>(i) * 7.0 +
                                              tile));
                        const double angle =
                            i == count - 1
                                ? 0.12 * sign
                                : sign * (sp.angle - 0.32 * t) *
                                      (0.86 + 0.3 * sprigHash(
                                                     static_cast<double>(i) +
                                                     5.0 * tile));
                        leaves.push_back(
                            {0.0, sp.first + (sp.last - sp.first) * t, angle,
                             sp.length * size, sp.half * size,
                             1.1 * (sprigHash(static_cast<double>(i) * 5.0 +
                                              3.0 * tile) -
                                    0.5)});
                    }
                }
            } else if (same(form, "palmate")) {
                const int count = static_cast<int>(sp.count);
                for (int i = 0; i < count; i++) {
                    const double f =
                        (2.0 * static_cast<double>(i)) / (count - 1.0) - 1.0 +
                        (0.05 * (tile ? 1.0 : -1.0));
                    const double size =
                        (1.0 - 0.36 * f * f) *
                        (0.95 + 0.1 * sprigHash(
                                          static_cast<double>(i) + 3.0 * tile));
                    leaves.push_back({0.0, sp.hub, f * sp.angle,
                                      sp.length * size,
                                      sp.half * (0.45 + 0.55 * size), 0.0});
                }
            }
            return leaves;
        }
        void paintSprigsMap(const Recipe& p, const SprigSpec& sp,
                            const double tint[3], MapBuffers& out) {
            const uint32_t n = out.n;
            const double size = static_cast<double>(n) * 0.5;
            const double pixel = 1.0 / size;
            const double ribs = sp.ribs, teeth = sp.teeth, tooth = sp.tooth;
            const double wave = sp.wave, waves = sp.waves, veins = sp.veins,
                         midrib = sp.midrib;
            const double twigEnd = sp.twigEnd, twigWidth = sp.twigWidth;
            double wood[3] = {0.0, 0.0, 0.0};
            const bool hasWood = sp.twig != nullptr;
            if (hasWood) math::rgbFromHex(sp.twig, wood);
            double tip[3] = {1.0, 1.0, 1.0};
            math::rgbFromHex(p.tips != nullptr ? p.tips : "#ffffff", tip);
            const double W = sp.width;
            for (uint32_t tile = 0; tile < 4; tile++) {
                const std::vector<SprigLeaf> leaves =
                    sprigLayout(sp, static_cast<int>(tile & 1u));
                const uint32_t ox =
                    (tile % 2u) * static_cast<uint32_t>(size);
                const uint32_t oy =
                    (tile >> 1u) * static_cast<uint32_t>(size);
                for (uint32_t j = 0; j < size; j++) {
                    for (uint32_t i = 0; i < size; i++) {
                        const double X =
                            (((static_cast<double>(i) + 0.5) / size - 0.5) /
                             0.495) *
                            W;
                        const double Y =
                            ((static_cast<double>(j) + 0.5) / size - 0.005) /
                            0.99;
                        double alpha = 0.0, light = 1.0, deep = 0.0, pale = 0.0,
                               woody = 0.0;
                        const double stem =
                            twigWidth * (1.0 - 0.45 * sat(Y / twigEnd));
                        if (Y < twigEnd && Y > 0.0) {
                            alpha = sat(0.5 + (stem - std::fabs(X)) / pixel);
                            woody = alpha;
                            pale = hasWood ? 0.0 : 0.35;
                            light =
                                1.0 - 0.35 * std::pow(std::fabs(X) / stem, 2.0);
                        }
                        for (size_t k = 0; k < leaves.size(); k++) {
                            const SprigLeaf& leaf = leaves[k];
                            const double dx = X - leaf.x, dy = Y - leaf.y;
                            const double s = std::sin(leaf.angle),
                                         c = std::cos(leaf.angle);
                            const double t =
                                (dx * s + dy * c) / leaf.length;
                            if (t < 0.0 || t > 1.0) continue;
                            const double bendVal =
                                leaf.length * 0.035 *
                                (sprigHash(static_cast<double>(k) * 11.0 +
                                           2.0) -
                                 0.5) *
                                2.0 * std::sin(math::kPi * t);
                            const double x = dx * c - dy * s - bendVal;
                            const double side = x < 0.0 ? -1.0 : 1.0;
                            const double a = std::fabs(x);
                            const double st =
                                (t - sp.stalk) / (1.0 - sp.stalk);
                            const double wv =
                                (st <= 0.0 || st >= 1.0)
                                    ? 0.0
                                    : std::pow(
                                          std::sin(math::kPi *
                                                   std::pow(st, sp.belly)),
                                          sp.round);
                            double edge = leaf.half * wv;
                            if (teeth != 0.0)
                                edge *= 1.0 - tooth *
                                                (1.0 - std::fmod(
                                                           teeth * t +
                                                               0.3 * side + 1.0,
                                                           1.0));
                            const double petiole =
                                t < sp.stalk + 0.03 ? 0.006 : 0.0;
                            const double cover = sat(
                                0.5 + (std::max(edge, petiole) - a) / pixel);
                            if (!cover) continue;
                            const double f = a / std::max(0.004, edge);
                            const double mainV = std::exp(
                                -a / (0.0045 * midrib * (1.15 - 0.7 * t)));
                            const double q =
                                (t - 0.24 * f * (leaf.half / leaf.length) *
                                         2.4) *
                                ribs;
                            const double vein =
                                std::exp(
                                    -std::fabs(q - math::jsRound(q)) * 15.0) *
                                (1.0 - 0.55 * f) * veins;
                            const double ripple =
                                wave * std::pow(f, 3.0) *
                                std::sin(2.0 * math::kPi * waves * t +
                                         side * 1.3 + static_cast<double>(k));
                            const double own =
                                0.95 +
                                0.13 * sprigHash(static_cast<double>(k) +
                                                 31.0 * tile) +
                                0.05 * std::sin(7.0 * t + 5.0 * x / leaf.half);
                            const double l =
                                own * (1.0 + 0.16 * ripple) *
                                (1.0 + 0.12 * vein) *
                                (0.8 + 0.2 * sat(cover * (edge - a) / pixel /
                                                 2.5));
                            if (cover > alpha * 0.5) {
                                light = l;
                                pale = std::min(
                                    1.0, 0.72 * mainV * midrib + 0.1 * vein);
                                deep = 0.09 * vein + 0.16 * mainV +
                                       0.03 * ripple;
                                woody *= 1.0 - cover;
                            }
                            alpha = std::max(alpha, cover);
                        }
                        if (i < 1 || j < 1 || i > size - 2 || j > size - 2)
                            alpha = 0.0;
                        const size_t at =
                            (static_cast<size_t>(oy) + j) * n + ox + i;
                        const size_t b = 4u * at;
                        const double grain =
                            0.02 * (sprigHash(static_cast<double>(i) * 1.37 +
                                              static_cast<double>(j) * 57.31) -
                                    0.5);
                        for (int qc = 0; qc < 3; qc++) {
                            const double green =
                                tint[qc] +
                                (tip[qc] - tint[qc]) * (0.16 + 0.75 * pale);
                            const double col =
                                hasWood && woody > 0.5 ? wood[qc] : green;
                            out.albedo[b + static_cast<size_t>(qc)] =
                                clamp8(255.0 * (light + grain) * col);
                        }
                        out.albedo[b + 3u] = clamp8(255.0 * alpha);
                        out.orm[b] = 255;
                        out.orm[b + 3u] = 255;
                        out.orm[b + 1u] = clamp8(
                            255.0 * sat((woody > 0.5 ? 0.7 : p.leafRoughness) +
                                        grain + 0.1 * pale));
                        out.orm[b + 2u] = 0;
                        out.height[at] = f32(deep + 0.2 * grain);
                    }
                }
            }
        }

        /* maps.js paintLeaves(). */
        void paintLeavesImpl(const Recipe& p, const Profile& profileIn,
                             NoiseSource& noise, uint32_t seed,
                             const double tint[3], MapBuffers& out) {
            Profile profile = profileIn;
            const PlantRecord* extraRec = plantRecordFind("profileExtra", p.species);
            if (extraRec != nullptr) {
                auto optNum = [&](const char* key) { return extraRec->opt(key); };
                auto optFlag = [&](const char* key) -> OptBool {
                    const Opt v = extraRec->opt(key);
                    if (!v) return std::nullopt;
                    return *v != 0.0;
                };
                profile.compound = optFlag("compound");
                profile.divided = optFlag("divided");
                profile.finePinnules = optFlag("finePinnules");
                profile.lobedPinnae = optFlag("lobedPinnae");
                profile.arcuate = optFlag("arcuate").value_or(false);
                profile.slender = optNum("slender");
                profile.petiolule = optNum("petiolule");
                profile.firstPair = optNum("firstPair");
                profile.lastPair = optNum("lastPair");
                profile.terminalWidth = optNum("terminalWidth");
                profile.bracts = optNum("bracts");
                profile.gumWax = optNum("gumWax");
                profile.spread = optNum("spread");
                profile.acuminate = optNum("acuminate");
                profile.marks = extraRec->str("marks");
                profile.stagger = optNum("stagger");
                profile.curve = optNum("curve");
                profile.leafletWidth = optNum("leafletWidth");
                profile.butterfly = optFlag("butterfly");
                profile.largeUpperPair = optFlag("largeUpperPair");
                profile.equalPairs = optFlag("equalPairs");
                profile.bifoliate = optFlag("bifoliate");
                profile.alternatePinnules = optFlag("alternatePinnules");
                profile.fingerWidth = optNum("fingerWidth");
                profile.bloom = optNum("bloom");
                profile.bloomScale = optNum("bloomScale");
                profile.terminalTeeth = optNum("terminalTeeth");
                profile.secondary = optNum("secondary");
                profile.sweep = optNum("sweep");
                profile.gumJuvenile = optNum("gumJuvenile");
                profile.wedge = optFlag("wedge");
                profile.pointedHeart = optFlag("pointedHeart");
                profile.gumBlade = optFlag("gumBlade");
                profile.waist = optFlag("waist");
                profile.deepSinus = optFlag("deepSinus");
                profile.lobed = optFlag("lobed");
                profile.pointed = optFlag("pointed");
                profile.axillary = extraRec->str("axillary");
                profile.dry = extraRec->str("dry");
                profile.twigs = optNum("twigs");
                profile.marble = optNum("marble");
                profile.cleft = optNum("cleft");
                profile.youth = optNum("youth");
                if (extraRec->has("flush")) {
                    profile.hasFlush = true;
                    profile.flush[0] = optNum("flush.0").value_or(0.0);
                    profile.flush[1] = optNum("flush.1").value_or(0.0);
                    profile.flush[2] = optNum("flush.2").value_or(0.0);
                }
                profile.basalRibs = optFlag("basalRibs");
                profile.threeLobed = optFlag("threeLobed");
                profile.angled = optFlag("angled");
                profile.serrated = optFlag("serrated");
                profile.obovate = optFlag("obovate");
                profile.circular = optFlag("circular");
                profile.blunt = optFlag("blunt");
                profile.tipSpray = optFlag("tipSpray");
                profile.jointed = optFlag("jointed");
                profile.joints = optNum("joints");
                profile.hasPinnule = extraRec->has("pinnule");
                profile.pinnuleHalf = optNum("pinnule.half");
                profile.pinnuleDepth = optNum("pinnule.depth");
                profile.pinnuleLobes = optNum("pinnule.lobes");
                profile.pinnuleTip = optNum("pinnule.tip");
                profile.pinnuleRound = optNum("pinnule.round");
            }
            if (const PlantRecord* br = plantRecordFind("branchletExtra", p.species)) {
                if (br->has("plan")) profile.branchlet.plan = br->str("plan");
                profile.branchlet.angle = br->num("angle", profile.branchlet.angle);
                profile.branchlet.fingers =
                    br->num("fingers", profile.branchlet.fingers);
                profile.branchlet.tilt = br->num("tilt", profile.branchlet.tilt);
                profile.branchlet.gap = br->num("gap", profile.branchlet.gap);
                profile.branchlet.square =
                    br->has("square") && br->num("square", 0.0) != 0.0;
            }
            const PlantRecord* shrubRec = plantRecordFind("shrubProfile", p.species);
            const bool berryFlag =
                !profile.customOrgan && profile.organShape == Shape::Bloom &&
                shrubRec != nullptr && shrubRec->num("berries", 0.0) != 0.0;
            const bool headFlag =
                !profile.customOrgan && profile.organShape == Shape::Bloom &&
                (same(p.species, "Serviceberry") ||
                 same(p.species, "Common Ninebark") ||
                 same(p.species, "American Elderberry") ||
                 same(p.species, "Staghorn Sumac"));
            const bool funnelFlag =
                shrubRec != nullptr && shrubRec->num("funnel", 0.0) != 0.0;
            const char* shrubBloom = profile.shrubs.bloom;
            const uint32_t n = out.n;
            const Shape organShape = profile.organShape;
            const bool fruitShape = profile.fruitShape;
            const bool floweringShape = profile.floweringShape;
            const bool extra = profile.customOrgan;
            const bool mixed = fruitShape || floweringShape || organShape == Shape::Cone;
            const bool ulmo = !extra && organShape == Shape::Bloom &&
                              same(profile.axillary, "ulmo");
            const bool longstalk = !extra && organShape == Shape::Bloom &&
                                   same(profile.axillary, "longstalk");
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
            double organTint[3] = {0.0, 0.0, 0.0};
            if (extra) {
                math::rgbFromHex(p.organColour ? p.organColour : "#ffffff", organTint);
            }
            const bool autumnShape =
                p.shape != Shape::Pine && p.shape != Shape::Needle &&
                p.shape != Shape::Scale && p.shape != Shape::Frond &&
                p.shape != Shape::Pleated && p.shape != Shape::Sword &&
                p.shape != Shape::Paddle && p.shape != Shape::Succulent &&
                p.shape != Shape::Fern;
            const bool supportsAutumn =
                p.asset == Asset::None && p.planes == PlaneLayout::None &&
                !same(p.species, "Kerda") && autumnShape;
            double season = 0.0;
            double autumnLate[3] = {0.94, 0.88, 0.69};
            if (p.autumn != 0.0 && supportsAutumn) {
                const double t0 = sat(p.autumn / 0.32);
                season = t0 * t0 * (3.0 - 2.0 * t0);
                math::rgbFromHex(p.autumnColour ? p.autumnColour : "#e8b82e",
                                 autumnLate);
            }
            double dryCol[3] = {0.0, 0.0, 0.0};
            const bool hasDry = profile.dry != nullptr;
            if (hasDry) math::rgbFromHex(profile.dry, dryCol);
            const double parchment[3] = {0.94, 0.88, 0.69};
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
                             bend * (variant % 2 ? 1.0 : -1.0) *
                                 (profile.gumBlade.value_or(false) && !(variant % 2)
                                      ? 0.39
                                      : 1.0));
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
                    if (p.shape == Shape::Oak && profile.oak == nullptr) {
                        const double lobesN =
                            profile.lobes.has_value() ? 2.0 * *profile.lobes : 9.4;
                        const double scallop = std::cos(
                            (f - 0.115 * x) * math::kPi * (lobesN + variant * 0.59) +
                            0.53 * side + 0.18 * std::sin(23.0 * f));
                        outline =
                            (0.75 + profile.depth.value_or(0.288) * 0.5 * scallop -
                             0.037 * std::cos(2.0 * std::acos(scallop))) *
                                std::pow(lobes, 0.49) * (0.72 + 0.53 * f) +
                            serration * 0.3;
                        if (profile.waist.value_or(false))
                            outline *= 0.82 + 0.27 * f -
                                       0.54 * std::exp(-std::pow(f - 0.49, 2.0) * 155.0);
                        lateral = f - 0.147 * x + 0.017 * side;
                        if (profile.deepSinus.value_or(false)) {
                            const double axis =
                                f - (profile.sweep.value_or(0.0) + 0.185 * (f - 0.28)) * x -
                                (0.31 - 0.56 * f + 0.072 * side +
                                 0.055 * std::sin(13.0 * f + variant + side)) /
                                    ribs;
                            const double phase = 2.0 * math::kPi * axis * ribs;
                            const double sinus = 0.5 - 0.5 * std::cos(phase);
                            const double teethO =
                                0.184 *
                                std::pow(0.5 + 0.5 * std::cos(4.0 * phase + side * 0.3), 4.0) *
                                (1.0 - sinus);
                            const double edge =
                                0.88 - profile.depth.value_or(0.0) *
                                           std::pow(sinus, 1.28) * 0.87 +
                                teethO;
                            outline = edge * std::pow(lobes, 0.53) * (0.89 + 0.24 * f);
                            if (f > 0.69) {
                                const double tip =
                                    (1.0 - f) * 3.9 +
                                    0.125 * std::exp(-std::pow(f - 0.939, 2.0) * 3100.0);
                                outline = std::min(
                                    tip, std::max(outline,
                                                  0.33 * std::sin((math::kPi * (f - 0.69)) /
                                                                 0.31)));
                            }
                            lateral = axis;
                        } else if (profile.lobed.value_or(false)) {
                            const double axis =
                                f - (0.045 + 0.036 * f) * x +
                                (0.11 * side +
                                 0.081 * std::sin(17.0 * f + variant + side)) /
                                    ribs;
                            const double phase = axis * ribs * 2.0 * math::kPi;
                            const double depth2 =
                                profile.depth.value_or(0.0) *
                                (0.91 + 0.14 * std::sin(13.0 * f + variant + side));
                            const double sinus =
                                std::pow(0.5 - 0.5 * std::cos(phase), 2.7);
                            const double scallops =
                                profile.secondary.value_or(0.0) * (1.0 - sinus) *
                                std::cos(2.6 * phase + side + variant + 9.0 * x);
                            outline = (0.94 - depth2 * sinus + scallops) *
                                      std::pow(lobes, 0.39) * (0.65 + 0.56 * f);
                            lateral = axis;
                        } else if (profile.pointed.value_or(false)) {
                            const double wave =
                                (f - 0.19 * x) * math::kPi *
                                    (profile.lobes.has_value() ? 2.0 * *profile.lobes
                                                               : 8.6) +
                                0.43 * side + 0.2 * variant;
                            outline =
                                (0.58 + profile.depth.value_or(0.64) * 0.5 *
                                            std::pow(0.5 + 0.5 * std::cos(wave), 1.7) +
                                 0.084 * std::cos(3.0 * wave)) *
                                std::pow(lobes, 0.44);
                        }
                    }
                    if (form == nullptr &&
                        (p.shape == Shape::Wattle || p.shape == Shape::Lance ||
                         p.shape == Shape::Frond)) {
                        outline = 0.9 * std::pow(lobes, 0.63) *
                                      (0.99 + 0.18 * std::sin(f * math::kPi * 2.0)) +
                                  serration * 0.26;
                    }
                    if (profile.gumBlade.value_or(false)) {
                        const bool sickle = variant % 2;
                        const double adult =
                            (sickle ? 0.84 : 0.91) *
                            std::pow(lobes, 0.62 + 0.34 * f) * (1.13 - 0.32 * f);
                        const double juvenile =
                            0.91 * std::pow(lobes, 0.46) * (1.03 - 0.16 * f);
                        outline = mix(adult, juvenile,
                                      profile.gumJuvenile.value_or(0.0)) +
                                  0.11 * serration;
                        lateral = f - 0.24 * x - 0.074 * x * x + 0.017 * side;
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
                    if (profile.wedge.value_or(false)) {
                        const double tip =
                            0.855 + 0.097 * signedVal +
                            0.028 * std::sin(29.0 * signedVal + variant) +
                            0.024 * std::sin(53.0 * signedVal + 2.0 * variant);
                        alpha = stem || (f > 0.0 && f < tip && x < 0.15 + 0.86 * f)
                                    ? 1.0
                                    : 0.0;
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
                    if (profile.gumBlade.value_or(false)) {
                        const double margin = std::exp(-std::fabs(x - 0.89 * outline) * 76.0);
                        vein = 0.83 * rib +
                               0.39 * std::exp(-dist * 20.0) * (1.0 - 0.61 * x) +
                               0.18 * margin + 0.17 * std::exp(-network * 9.0);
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
                    if (p.shape == Shape::Seagrape) {
                        const double a = std::atan2(signedVal, (f - 0.209) * 1.68);
                        const double rad = std::hypot(signedVal, (f - 0.209) * 1.68);
                        const double rim = 0.737 + 0.524 * std::cos(a) -
                                           0.054 * std::cos(3.0 * a);
                        alpha = stem || (f > 0.0 && f < 1.0 && rad < rim) ? 1.0 : 0.0;
                        vein = rib + 0.78 * std::exp(-std::fabs(std::sin(a * 6.0)) * rad * 19.0);
                        t = 0.69 * vein;
                    }
                    if (p.shape == Shape::Paddle) {
                        const double cut =
                            (f - 0.069 * x) * 27.0 + variant * 0.7 +
                            0.018 * std::sin(35.0 * x);
                        const double edge =
                            profile.blade != nullptr
                                ? 0.862 * std::pow(lobes, 0.24) *
                                      (1.05 - 0.16 * f + side * 0.055)
                                : 0.94 * std::pow(lobes, 0.38) * (0.83 + 0.27 * f);
                        const double line = math::jsRound(cut);
                        const double gap =
                            std::cos(line * 14.9 + variant + side * 1.87);
                        const bool bladePaddle = profile.blade != nullptr;
                        const double start = bladePaddle ? 0.18 : 0.19;
                        const double slope = bladePaddle ? 0.46 : 0.52;
                        const double narrow = bladePaddle ? 0.053 : 0.048;
                        const double spread = bladePaddle ? 0.28 : 0.34;
                        const double across = static_cast<double>(n) * 0.24;
                        const double along = static_cast<double>(n) * 0.017;
                        const double tear =
                            gap > (bladePaddle ? 0.14 : 0.12)
                                ? std::min((x - start - slope * (1.0 - gap)) * across,
                                           ((narrow + spread * x * x) * gap -
                                            std::fabs(cut - line)) *
                                               along)
                                : -9.0;
                        const double lamina =
                            f > 0.0
                                ? std::min((edge - x) * across,
                                           std::max(-tear, (0.17 - x) * across))
                                : -9.0;
                        alpha = sat(0.45 + std::max(
                                              lamina,
                                              v < 0.83
                                                  ? (0.058 - x) * across
                                                  : -9.0));
                        vein = 1.45 * rib +
                               0.47 * std::exp(-std::fabs(std::sin(cut * math::kPi)) * 8.0);
                    }
                    if (p.shape == Shape::Succulent) {
                        const double margin =
                            profile.blade != nullptr
                                ? 0.88 * (1.0 - std::pow(f, 1.6)) *
                                      (0.96 + 0.31 * f) + serration * 0.72
                                : 0.83 * (1.0 - f * f) * (0.69 + 0.74 * f) +
                                      serration * 0.3;
                        alpha = v > 0.0 && v < 1.0 && x < margin ? 1.0 : 0.0;
                        vein = 0.4 * x +
                               0.48 * std::exp(-std::fabs(margin - x) * 31.0);
                    }
                    if (p.shape == Shape::Fern) {
                        const double pairsF = profile.pairs.value_or(14.0);
                        const double q =
                            (f - 0.16 * x) * pairsF + 0.15 * side +
                            0.09 * std::sin(14.0 * x + variant);
                        const double extent =
                            std::pow(lobes, 0.57) * (1.25 - 0.67 * f);
                        const double d = std::fabs(q - math::jsRound(q));
                        alpha =
                            stem || (v > 0.0 && v < 1.0 &&
                                     (x < 0.036 ||
                                      (q > 0.32 && x < extent &&
                                       d < 0.405 - 0.16 * x +
                                               0.058 * std::sin(56.0 * x + q))))
                                ? 1.0
                                : 0.0;
                        vein = 0.73 * rib + 0.43 * std::exp(-d * 24.0);
                        if (profile.blade != nullptr) {
                            const bool silver = same(profile.blade, "Silver Tree Fern");
                            const bool cut = profile.hasPinnule;
                            const double y =
                                (f - x * (silver ? 0.104 : 0.16)) * pairsF +
                                side * 0.22 +
                                0.064 * std::sin(10.0 * x + variant);
                            const double dist = std::fabs(y - math::jsRound(y));
                            const double cutRound =
                                cut ? profile.pinnuleRound.value_or(0.0) : 0.0;
                            const double len =
                                std::pow(lobes, cut ? cutRound
                                              : silver ? 0.5 : 0.41) *
                                (1.2 - 0.73 * f);
                            const double tip = x / std::max(0.001, len);
                            const double groove = std::pow(
                                0.5 + 0.5 *
                                          std::cos((x - dist * 0.074) *
                                                       (silver ? 61.0 : 79.0) +
                                                   side + y),
                                3.0);
                            const double cutHalf =
                                cut ? profile.pinnuleHalf.value_or(0.0) : 0.0;
                            const double cutTip =
                                cut ? profile.pinnuleTip.value_or(0.0) : 0.0;
                            const double cutDepth =
                                cut ? profile.pinnuleDepth.value_or(0.0) : 0.0;
                            const double cutLobes =
                                cut ? profile.pinnuleLobes.value_or(0.0) : 0.0;
                            const double edge =
                                cut ? cutHalf * (1.0 - std::pow(tip, cutTip)) -
                                          cutDepth *
                                              std::pow(0.5 + 0.5 *
                                                                   std::cos((x - dist * 0.09) *
                                                                                cutLobes + y),
                                                       2.0)
                                    : (silver ? 0.413 : 0.46) *
                                              (1.0 - std::pow(tip, 3.0)) -
                                          (silver ? 0.13 : 0.22) * groove;
                            alpha = v > 0.0 && v < 1.0 &&
                                            (x < 0.037 ||
                                             (y > 0.43 && x < len && dist < edge))
                                        ? 1.0
                                        : 0.0;
                            vein = 0.91 * rib + 0.68 * std::exp(-dist * 16.0) +
                                   0.18 * groove;
                        }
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
                        const bool circular = profile.circular.value_or(false);
                        const double vertical =
                            circular ? (v - 0.436) * 1.77 : (v - 0.16) * 1.3;
                        const double a = std::atan2(signedVal, vertical);
                        const double radius = std::hypot(signedVal, vertical);
                        const double folds = profile.fingers.value_or(21.0) + variant;
                        const double phase =
                            a * (circular ? folds * 0.62 : folds) +
                            0.08 * std::sin(27.0 * radius);
                        const double split3 = std::fabs(std::sin(phase));
                        const double rim =
                            0.941 + 0.024 * std::sin(13.0 * a + variant) -
                            profile.split.value_or(0.3) * std::pow(split3, 13.0) -
                            0.065 * split3;
                        alpha = stem ||
                                        (std::fabs(a) < (circular ? 2.42 : 1.47) &&
                                         radius < rim)
                                    ? 1.0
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
                    if (p.shape == Shape::Fan) {
                        const double angle = std::atan2(x * 0.88, f - 0.16);
                        const double radius = std::hypot(x * 0.88, f - 0.16);
                        const bool fan = same(profile.blade, "Ginkgo");
                        const double notch =
                            fan ? (0.114 + 0.09 * variant) * std::exp(-x * 12.0) +
                                      0.014 * std::sin(angle * 13.0 + side * variant)
                                : (0.11 + 0.042 * variant) * std::exp(-x * 12.0);
                        const double rim =
                            0.805 + 0.013 * std::sin(angle * 39.0 + variant) - notch +
                            serration * 0.32;
                        alpha = stem ||
                                        (angle <
                                             (fan ? 1.36 - 0.054 * variant : 1.19) +
                                                 0.06 * side &&
                                         radius < rim)
                                    ? 1.0
                                    : 0.0;
                        if (fan) {
                            const double branch = std::fabs(std::sin(angle * 17.0));
                            const double split4 = sat((radius - 0.16) * 3.6);
                            vein =
                                0.75 * std::exp(-std::fabs(branch - 0.69 * split4) * 9.0) +
                                0.41 *
                                    std::exp(-std::fabs(std::fabs(std::cos(angle * 34.0)) -
                                                        0.7 * sat((radius - 0.45) * 3.7)) *
                                             9.0) *
                                    split4;
                        } else {
                            vein = 0.56 * std::exp(-std::fabs(std::sin(angle * 29.0)) * 7.0) +
                                   0.32 * std::exp(-std::fabs(std::sin(angle * 58.0)) * 6.0);
                        }
                        t = 0.19 * radius;
                    }
                    if (p.shape == Shape::Palmate ||
                        ((p.shape == Shape::Floss ||
                          (profile.fingers.has_value() && *profile.fingers != 0.0 &&
                           (p.shape == Shape::Bloom || profile.petiolule.has_value()))) &&
                         variant < 2)) {
                        const double angle = std::atan2(signedVal, (f - 0.19) * 1.54);
                        const double fingers = profile.fingers.value_or(5.0);
                        const double half = (fingers - 1.0) / 2.0;
                        const double interval = 1.26 / half;
                        const double finger =
                            math::jsMax(0.0, math::jsMin(2.0 * half,
                                                        math::jsRound(angle / interval + half))) -
                            half;
                        const double delta = angle - finger * interval;
                        const double length =
                            1.18 - (0.288 * std::fabs(finger)) / half;
                        const double radius = std::hypot(signedVal, (f - 0.19) * 1.54);
                        const double along = (radius * std::cos(delta)) / length;
                        const double across = radius * std::fabs(std::sin(delta));
                        double maxWidth =
                            0.18 * profile.fingerWidth.value_or(1.0) *
                            std::pow(2.0 / half, 0.65) *
                            std::pow(std::sin(math::kPi * sat(along)), 0.89) *
                            (0.86 + along * 0.22);
                        if (profile.serrated.value_or(false)) {
                            maxWidth *= 1.0 + edgeOffset(
                                "serrate", 15.0 * along + 0.24 * finger,
                                profile.tooth.value_or(0.0));
                        }
                        if (profile.obovate.value_or(false)) {
                            const double phase =
                                14.0 * along + 0.16 * side + 0.19 * finger;
                            const double tooth =
                                edgeOffset("double", phase,
                                           profile.tooth.value_or(0.0));
                            maxWidth *= (0.42 + 1.26 * along) * (1.0 + tooth);
                        }
                        const double halfWidth =
                            profile.petiolule.has_value() && *profile.petiolule != 0.0
                                ? std::min(maxWidth,
                                           0.012 + 0.39 * interval * radius *
                                                       sat((along - profile.petiolule.value_or(0.0)) *
                                                           8.0))
                                : maxWidth;
                        alpha = stem || (along > 0.0 && along < 1.0 &&
                                         across < halfWidth)
                                    ? 1.0
                                    : 0.0;
                        vein = std::exp(-across * 94.0) +
                               0.36 * std::exp(-std::fabs(
                                                   std::sin(26.0 * along - across * 15.0)) *
                                               8.0);
                    }
                    if (p.shape == Shape::Sword || p.shape == Shape::Scale) {
                        const bool swordShape = p.shape == Shape::Sword;
                        outline = swordShape
                                      ? 0.82 * std::pow(1.0 - f,
                                                        same(form, "strap") ? 0.34
                                                                             : 0.63)
                                      : 0.91 * (1.0 - f) * (1.0 + f * 0.54);
                        if (!swordShape && !profile.scales.value_or(false))
                            outline *= 0.67 + 0.038 * ribs +
                                       0.18 * std::sin(math::kPi * f);
                        if (same(blade, "Monkey Puzzle"))
                            outline = 0.92 * std::pow(1.0 - f, 0.81) * (1.0 + 0.39 * f);
                        if (same(blade, "Dragon's Blood Tree"))
                            outline = 0.831 * std::pow(1.0 - std::pow(f, 2.6), 0.64);
                        if (same(blade, "Joshua Tree"))
                            outline = 0.899 * std::pow(1.0 - f, 0.71) * (0.98 + 0.66 * f);
                        if (same(blade, "Cabbage Tree"))
                            outline = 0.87 * std::pow(1.0 - std::pow(f, 2.2), 0.51) *
                                      (0.67 + 0.37 * std::sin(math::kPi * f));
                        if (teeth != 0.0) outline += serration * 0.54;
                        alpha = v > 0.0 && v < 1.0 && x < outline ? 1.0 : 0.0;
                        vein = 0.54 * rib +
                               0.27 * std::exp(-std::fabs(std::sin(x * 39.0 + 0.9 * f)) * 5.0);
                        t = 0.18 * f;
                    }
                    if (same(form, "cordate") ||
                        (!(mixed && variant >= 2) && p.shape == Shape::Redbud)) {
                        const bool pointedHeart =
                            same(blade, "Eastern Redbud") ||
                            same(blade, "Small-leaved Lime") ||
                            profile.pointedHeart.value_or(false);
                        const double vertical = (f - 0.24) * (pointedHeart ? 1.46 : 1.27);
                        const double a = std::atan2(signedVal, vertical);
                        const double rad = std::hypot(signedVal, vertical);
                        const double margin =
                            same(form, "cordate")
                                ? (blade != nullptr && p.margin != Margin::Native
                                       ? edgeOffset(marginKey(p.margin), (a * teeth) / math::kPi,
                                                    marginDepth)
                                       : 0.024 * std::sin(a * teeth * 2.0))
                                : 0.0;
                        double rim = pointedHeart
                                         ? 0.68 + 0.32 * std::cos(a) -
                                               0.121 * std::cos(3.0 * a) +
                                               0.214 * std::exp(-x * 5.0) +
                                               margin * (1.0 - std::exp(-x * 8.0))
                                         : 0.68 + 0.38 * std::cos(a) -
                                               0.19 * std::cos(3.0 * a) +
                                               0.077 * std::exp(-x * 16.0) + margin;
                        if (profile.threeLobed.value_or(false)) {
                            const double lateralTip =
                                0.195 * std::exp(-std::fabs(std::fabs(a) - 1.1) * 4.3);
                            rim = 0.69 + 0.13 * std::cos(a) + 0.25 * std::exp(-x * 7.0) +
                                  lateralTip + margin;
                        }
                        if (profile.angled.value_or(false))
                            rim += 0.085 * std::exp(-std::fabs(std::fabs(a) - 0.95) * 7.0);
                        const double sinus = 0.035 + 0.203 * std::exp(-x * 6.0);
                        alpha = stem || (f > sinus && f < 1.0 && rad < rim) ? 1.0 : 0.0;
                        vein = rib + 0.68 * std::exp(-std::fabs(std::sin(5.0 * a)) * rad *
                                                     30.0) +
                               0.2 * std::exp(-network * 9.0);
                    }
                    const bool flower3 = mixed && variant >= 2;
                    if (!flower3 && p.shape == Shape::Raceme &&
                        !profile.petiolule.has_value() && form == nullptr) {
                        const double a = std::atan2(signedVal, (f - 0.21) * 1.64);
                        const double finger =
                            std::max(-1.0, std::min(1.0, math::jsRound(a / 1.17)));
                        const double d = a - finger * 1.17;
                        const double radius = std::hypot(signedVal, (f - 0.21) * 1.64);
                        const double along =
                            (radius * std::cos(d)) / (1.24 - 0.27 * std::fabs(finger));
                        const double across = radius * std::fabs(std::sin(d));
                        alpha = stem ||
                                        (across <
                                             (same(profile.blade, "Golden Chain Tree")
                                                  ? 0.244
                                                  : 0.31) *
                                                 std::pow(std::sin(math::kPi * sat(along)),
                                                          0.71) &&
                                         along > 0.0 && along < 1.0)
                                    ? 1.0
                                    : 0.0;
                        vein = std::exp(-across * 82.0) +
                               0.49 * std::exp(
                                          -std::fabs(std::sin(21.0 * along - 9.0 * across)) *
                                          8.0);
                    }
                    const bool plume = p.shape == Shape::Brush || p.shape == Shape::Silk;
                    const bool flameShape =
                        p.shape == Shape::Flame || p.shape == Shape::Silk;
                    double pollen = 0.0;
                    const bool fruitOrgan =
                        fruitShape || organShape == Shape::Apple ||
                        organShape == Shape::Citrus;
                    const bool gumFlowers =
                        p.organ == Organ::Flower && extraRec != nullptr &&
                        extraRec->has("adultLength");
                    auto genericFlower = [&]() {
                        const bool hasBracts =
                            profile.bracts.has_value() && *profile.bracts != 0.0;
                        double count = 5.0;
                        if (profile.bracts.has_value()) {
                            count = *profile.bracts;
                        } else if (same(p.species, "Brittlebush")) {
                            count = 14.0;
                        } else if (organShape == Shape::Magnolia) {
                            count = 8.0;
                        } else if (same(p.species, "Jungle Geranium")) {
                            count = 4.0;
                        }
                        const double dy = (f - 0.5) * 1.74;
                        const double angle = std::atan2(signedVal, dy);
                        const double wave =
                            angle * count + 0.105 * std::sin(angle * 5.0 + variant);
                        const double rad = std::hypot(signedVal, dy);
                        const double rim =
                            hasBracts
                                ? 0.638 + 0.25 * std::cos(wave) -
                                      (same(p.species, "Flowering Dogwood")
                                           ? 0.091 * std::cos(2.0 * wave)
                                           : 0.0)
                                : 0.693 + 0.132 * std::cos(wave) -
                                      0.038 * std::cos(2.0 * wave);
                        alpha = stem || (f > 0.0 && f < 1.0 && rad < rim) ? 1.0 : 0.0;
                        vein =
                            0.48 * std::exp(-std::fabs(std::sin(wave * 0.5)) * rad * 39.0) +
                            0.23 * std::exp(-std::fabs(std::sin(angle * count * 4.0)) *
                                            rad * 8.0);
                        t = 0.31 * sat(rad * 1.45);
                    };
                    if (flower3) {
                        if (headFlag) {
                            const bool flat = same(p.species, "American Elderberry");
                            const bool cone = same(p.species, "Staghorn Sumac");
                            const bool chain = same(p.species, "Serviceberry");
                            const double edge =
                                cone
                                    ? 0.8 * (1.0 - f * f)
                                    : chain
                                          ? 0.48 + 0.25 * std::sin(f * 31.0)
                                          : 0.94 * std::sqrt(math::jsMax(
                                                        0.0,
                                                        1.0 - std::pow((f - 0.71) /
                                                                           (flat ? 0.155 : 0.29),
                                                                       2.0)));
                            alpha =
                                ((x < 0.03 && f < 0.77) ||
                                 (f > 0.13 && x < edge + 0.15 * (speck - 0.5) && edge > 0.0))
                                    ? 1.0
                                    : 0.0;
                            vein = 0.4 * speck;
                        } else if (organShape == Shape::Cone) {
                            const double phase =
                                math::kPi * (f * 9.0 + 0.22 * std::cos(signedVal * 14.0));
                            const double radius =
                                0.73 * std::pow(lobes, 0.53) * (1.26 - 0.74 * f) +
                                0.055 * std::cos(phase * 2.0);
                            alpha = stem || (f > 0.0 && f < 1.0 && x < radius) ? 1.0 : 0.0;
                            vein = 0.36 + 0.26 * std::cos(phase * 2.0) +
                                   0.16 * std::cos(signedVal * 23.0 + phase);
                        } else if (fruitOrgan || berryFlag) {
                            const double dy = (f - 0.54) * 2.19;
                            const double rad = std::hypot(signedVal, dy);
                            const double rim =
                                same(p.species, "Indian Gooseberry")
                                    ? 0.52 + 0.014 * std::cos(f * 22.0)
                                    : same(p.species, "Surinam Cherry")
                                          ? 0.86 + 0.046 * std::cos(f * 36.0)
                                          : (!extra && p.shape == Shape::Apple)
                                                ? 0.955 - 0.16 * std::exp(-x * 8.0) +
                                                      0.075 * std::sin(f * 6.0)
                                                : 0.932;
                            alpha = stem || (v > 0.0 && v < 1.0 && rad < rim) ? 1.0 : 0.0;
                            vein = 1.32 * sat(1.0 - rad * rad) + 0.22 * grain;
                            const bool fruitGroup =
                                !extra &&
                                (same(p.species, "Brazilian Pepper Tree") ||
                                 same(p.species, "Rio Grande Cherry") ||
                                 same(p.species, "Sweet Cherry Tree"));
                            if (fruitGroup) {
                                const double across =
                                    same(p.species, "Brazilian Pepper Tree") ? 7.0 : 3.0;
                                const double down =
                                    same(p.species, "Brazilian Pepper Tree") ? 8.0 : 3.0;
                                const double row = std::floor(f * down);
                                const double odd = std::fmod(row, 2.0) * 0.5;
                                const double cx =
                                    (signedVal * 0.5 + 0.5) * across + odd +
                                    (across > 3.0 ? 0.3 * std::sin(row * 5.0 + variant)
                                                  : 0.0);
                                const double d =
                                    std::hypot((std::fmod(cx, 1.0) - 0.5) / across,
                                               (std::fmod(f * down, 1.0) - 0.5) / down) *
                                    std::max(across, down);
                                const double inside =
                                    std::fabs(x * 0.5 * across) <
                                    across * (across > 3.0 ? 0.3 : 0.4) *
                                        sat(1.3 - 0.8 * f);
                                alpha = stem ||
                                                (v > 0.0 && v < 1.0 && f > 0.2 &&
                                                 inside && d < 0.47)
                                            ? 1.0
                                            : 0.0;
                            }
                        } else if (gumFlowers) {
                            const double y = (f - 0.27) * 1.92;
                            const double angle = std::atan2(signedVal, y);
                            const double radius = std::hypot(signedVal, y);
                            const double ray = math::jsRound(angle * 8.0);
                            const double length =
                                1.14 - 0.21 * std::fabs(angle) +
                                0.107 * std::sin(13.0 * ray + 1.43 * variant);
                            const double offset = std::fabs(angle * 8.0 - ray);
                            const bool cup = f > 0.055 && f < 0.31 && x < f * 0.9;
                            pollen = std::fabs(length - radius) < 0.048 && offset < 0.41
                                         ? 0.69
                                         : 0.0;
                            const bool fan2 =
                                std::fabs(angle) < 1.49 &&
                                (pollen != 0.0 ||
                                 (radius < length && offset < 0.5 - 0.29 * radius));
                            alpha = stem || cup || fan2 ? 1.0 : 0.0;
                            vein = 0.39 + 0.32 * std::cos(50.0 * angle) + 0.18 * grain;
                        } else if (organShape == Shape::Wattle &&
                                   same(p.species, "Babul")) {
                            const double radius =
                                std::hypot(signedVal, (f - 0.64) * 2.92);
                            alpha = stem ||
                                            (f > 0.0 && f < 1.0 &&
                                             (x < 0.041 || radius < 0.79 + 0.2 * speck))
                                        ? 1.0
                                        : 0.0;
                            vein = 0.76 * (1.0 - sat(radius)) + 0.34 * grain;
                        } else if (organShape == Shape::Wattle) {
                            const double row = std::floor(f * 5.0);
                            const double d = std::hypot(
                                (signedVal -
                                 (std::fmod(row, 2.0) != 0.0 ? 0.27 : -0.27)) *
                                    2.35,
                                (f * 5.0 - row - 0.5) * 1.47);
                            alpha = stem ||
                                            (f > 0.0 && f < 1.0 &&
                                             (x < 0.033 || d < 0.77 + 0.18 * speck))
                                        ? 1.0
                                        : 0.0;
                            vein = 0.6 * (1.0 - sat(d)) + 0.28 * grain;
                        } else if (organShape == Shape::Firebush) {
                            const double a =
                                std::atan2(signedVal, (f - 0.07) * 1.7);
                            const double radius =
                                std::hypot(signedVal, (f - 0.07) * 1.7);
                            const double delta =
                                a - 0.37 * math::jsRound(a / 0.37);
                            const double len =
                                1.28 - 0.57 * std::fabs(a) +
                                0.11 * std::sin(17.0 * a + variant);
                            alpha = stem ||
                                            (std::fabs(a) < 1.23 && radius < len &&
                                             std::fabs(delta * radius) <
                                                 0.074 + 0.055 * std::pow(radius / len, 4.0))
                                        ? 1.0
                                        : 0.0;
                            vein = 0.67 * std::exp(-std::fabs(delta) * 16.0);
                        } else if (!extra && plume &&
                                   (same(p.species, "Coast Banksia") ||
                                    same(p.species, "Firewood Banksia"))) {
                            const double edge =
                                (same(p.species, "Firewood Banksia")
                                     ? 0.93 - 0.34 * f * f
                                     : 0.77) +
                                0.09 * std::sin(f * 139.0 + variant) + 0.054 * grain;
                            alpha = stem ||
                                            (f > 0.1 && f < 1.0 &&
                                             x < edge *
                                                     std::pow(sat(std::sin(
                                                                     ((f - 0.1) * math::kPi) /
                                                                     0.9)),
                                                              0.16))
                                        ? 1.0
                                        : 0.0;
                            vein = 0.4 + 0.23 * std::cos(f * 163.0 + 3.0 * x) +
                                   0.26 * (1.0 - x);
                        } else if (!extra && plume) {
                            const double dy = (f - 0.1) * 1.23;
                            const double radius = std::hypot(signedVal, dy);
                            const double a = std::atan2(signedVal, dy);
                            const double phase =
                                a * (organShape == Shape::Silk ? 33.0 : 25.0) +
                                0.18 * std::sin(15.0 * radius + variant);
                            const double rim =
                                0.86 + 0.093 *
                                           std::sin(math::jsRound(phase) * 18.13 + variant);
                            const double strand =
                                std::fabs(phase - math::jsRound(phase));
                            const bool tip = std::fabs(radius - rim) < 0.022;
                            alpha = stem ||
                                            (std::fabs(a) < 1.38 && radius < rim + 0.014 &&
                                             strand < (tip ? 0.47 : 0.46 - 0.15 * radius))
                                        ? 1.0
                                        : 0.0;
                            vein = 0.5 * (1.0 - strand);
                        } else if (organShape == Shape::Bloom) {
                            if (variant == 3 &&
                                   (same(shrubBloom, "bells") ||
                                    same(shrubBloom, "lacecap") ||
                                    same(p.species, "Brittlebush"))) {
                            alpha = v > 0.0 && v < 1.0 && x < 0.47 - 0.21 * f ? 1.0
                                                                                : 0.0;
                            vein = rib;
                        } else if (same(shrubBloom, "bells") ||
                                   same(shrubBloom, "trumpets")) {
                            const bool bells = same(shrubBloom, "bells");
                            const double neck =
                                bells ? 0.38 + 0.51 * std::pow(lobes, 0.67)
                                      : 0.26 + 0.62 * f * f;
                            const double lip =
                                0.048 * std::cos(signedVal * math::kPi * 2.6 + variant);
                            alpha = v > 0.0 && v < 0.955 + lip && x < neck ? 1.0 : 0.0;
                            vein = 0.39 * rib + 0.17 * std::cos(signedVal * 11.0);
                        } else if (same(shrubBloom, "pincushion")) {
                            const double rim =
                                variant == 3 ? std::pow(lobes, 0.61)
                                             : 0.63 + 0.21 * lobes;
                            alpha = v > 0.0 && v < 1.0 && x < rim ? 1.0 : 0.0;
                            vein = rib * 0.6;
                        } else if (same(shrubBloom, "forsythia")) {
                            alpha = v > 0.0 && v < 1.0 &&
                                            x < 0.82 * std::pow(lobes, 0.69)
                                        ? 1.0
                                        : 0.0;
                            vein = rib;
                        } else if (same(p.species, "Sickle Bush")) {
                            alpha = v > 0.0 && v < 1.0 &&
                                            x < 0.68 * std::pow(lobes, 0.54) +
                                                    0.12 * speck
                                        ? 1.0
                                        : 0.0;
                            vein = 0.43 * rib;
                        } else if (same(shrubBloom, "pendant")) {
                            const double rim =
                                funnelFlag
                                    ? 0.179 + 0.274 * f + 0.512 * std::pow(f, 4.0)
                                    : variant == 2
                                          ? 0.9 * std::pow(std::sin(math::kPi * f), 0.78)
                                          : 0.92 * std::pow(std::sin(math::kPi * f), 0.46);
                            alpha = v > 0.0 && v < 1.0 && x < rim ? 1.0 : 0.0;
                            vein = 0.33 * rib;
                        } else if (same(p.species, "Buttonbush")) {
                            alpha =
                                (v > 0.0 && v < 1.0 &&
                                 (x < 0.12 ||
                                  std::hypot(signedVal, (f - 0.93) * 7.0) < 0.33 ||
                                  (f < 0.55 && x < 0.87)))
                                    ? 1.0
                                    : 0.0;
                            vein = 0.6 * rib;
                        } else if (!extra && same(p.species, "Poinsettia")) {
                            const double breadth =
                                std::pow(lobes, 0.761) * (1.15 - 0.41 * f) *
                                (1.0 + 0.094 * std::sin(f * math::kPi * 6.0));
                            alpha = stem || (v > 0.0 && v < 1.0 && x < breadth)
                                        ? 1.0
                                        : 0.0;
                            vein = std::exp(-x * 41.0) +
                                   0.41 * std::exp(
                                             -std::fabs(std::sin(f * 18.0 - x * 4.0)) *
                                             8.0);
                        } else if (same(p.species, "King Protea")) {
                            const bool core = variant == 3;
                            const double rim =
                                core ? 0.91 - 0.16 * f
                                     : 0.94 * std::pow(std::sin(math::kPi * f), 0.7) *
                                           (1.3 - 0.72 * f);
                            alpha = v > 0.0 && v < 1.0 && x < rim ? 1.0 : 0.0;
                            vein = core
                                       ? 0.39 * std::pow(std::fabs(std::cos(18.0 * x)), 4.0)
                                       : 0.35 * rib + 0.2 * (1.0 - x);
                        } else if (longstalk) {
                            const double radius =
                                std::hypot(signedVal * 0.5, v - 0.86) / 0.097;
                            alpha = ((v >= 0.0 && v < 0.86 && x < 0.027) ||
                                     radius < 1.0)
                                        ? 1.0
                                        : 0.0;
                            vein = std::sqrt(sat(1.0 - radius * radius));
                        } else if (ulmo) {
                            const double dy = (f - 0.5) * 1.86;
                            const double angle =
                                std::atan2(signedVal, dy) + variant * 0.51;
                            const double r = std::hypot(signedVal, dy);
                            const double lobe = std::max(std::fabs(std::cos(angle)),
                                                         std::fabs(std::sin(angle)));
                            const double u2 = (r * lobe) / 0.91;
                            const double v2 =
                                r * std::sqrt(std::max(0.0, 1.0 - lobe * lobe));
                            const double rim =
                                0.348 * std::pow(std::sin(math::kPi * sat(u2)), 0.54) *
                                (0.55 + 0.93 * u2);
                            alpha = stem || r < 0.21 || v2 < rim ? 1.0 : 0.0;
                            vein = 0.23 * std::exp(
                                             -std::fabs(std::sin(angle * 12.0)) * r * 8.0);
                            pollen = r < 0.29 + 0.026 * std::sin(angle * 31.0) ? 1.0
                                                                               : 0.0;
                        } else {
                            genericFlower();
                        }
                        } else {
                            genericFlower();
                        }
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
                        const double spread =
                            profile.spread.value_or(trident ? 3.52 : red ? 0.64 : 0.0);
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
                         flameShape || pinnae || profile.compound.value_or(false))) {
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
                        const bool cleftOn = profile.cleft.has_value() &&
                                             *profile.cleft != 0.0;
                        if (cleftOn && same(form, "bilobed")) {
                            // A single blade with two rounded lobes and ribs radiating
                            // from the petiole.
                            const double lobe = (x - 0.43) / 0.53;
                            const double lobeRoot =
                                std::sqrt(math::jsMax(0.0, 1.0 - lobe * lobe));
                            const double top = 0.51 + 0.48 * lobeRoot;
                            const double notch =
                                1.0 - *profile.cleft * std::exp(-x * 6.0);
                            const double base = 0.51 - 0.5 * lobeRoot;
                            alpha = (stem && f < 0.3) ||
                                            (f > base && f < math::jsMin(top, notch))
                                        ? 1.0
                                        : 0.0;
                            vein = std::exp(
                                -std::fabs(std::sin(
                                    10.0 * std::atan2(x, (f - 0.16) * 1.8))) *
                                14.0);
                        }
                        const double splitTip =
                            p.splitTip != 0.0
                                ? p.splitTip
                                : (same(form, "bilobed") && !cleftOn ? 0.27 : 0.0);
                        if (splitTip != 0.0 &&
                            f > 1.0 - splitTip * std::exp(-x * 5.0)) {
                            alpha = 0.0;
                        }
                        const Venation veinsVen =
                            profile.arcuate && p.venation == Venation::Native
                                ? Venation::Arcuate
                                : p.venation;
                        if (veinsVen != Venation::Native) {
                            vein = veinPattern(p, signedVal, f, outline, ribs, speck, veinsVen);
                        } else if (profile.basalRibs.value_or(false)) {
                            // Strong lateral ribs run from the base to the tip.
                            const double arch = std::pow(std::sin(math::kPi * f), 0.78);
                            const double inner =
                                std::exp(-std::fabs(x - 0.39 * arch) * 69.0);
                            const double outer =
                                std::exp(-std::fabs(x - 0.73 * arch) * 54.0);
                            vein = (0.36 * vein + rib + inner + 0.81 * outer) *
                                   (p.veinWidth != 0.0 ? p.veinWidth : 1.0);
                        } else if (veinWidth != 1.0) {
                            vein = std::pow(math::jsMax(0.0, vein), 1.0 / veinWidth);
                        }
                    }
                    LeafMark markResult;
                    const bool hasMark =
                        !flower3 && profile.marks != nullptr && *profile.marks != '\0';
                    if (hasMark) {
                        markResult =
                            markLeaf(profile.marks, x, side, f, outline, variant, alpha);
                        alpha = markResult.alpha;
                    }
                    const double foot =
                        p.shape == Shape::Paddle
                            ? (2.0 / static_cast<double>(n) - 0.021) / 0.958
                            : 0.0;
                    if (u < 2.0 / n || u > 1.0 - 2.0 / n || v <= foot || v >= 1.0) {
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
                    if ((mixed || profile.axillary != nullptr) && !extra) {
                        t = flower3 ? 0.96 + 0.04 * t : 0.055 * t;
                    }
                    const double ao = 0.81 + 0.18 * f - 0.19 * freckles;
                    double rough =
                        leafRoughness - 0.12 * vein + 0.12 * grain + 0.15 * freckles;
                    const double wax =
                        !flower3 && profile.gumWax.has_value() && *profile.gumWax != 0.0
                            ? *profile.gumWax * (0.57 + 0.37 * mottled + 0.11 * variant)
                            : 0.0;
                    rough += 0.17 * wax;
                    const double marble =
                        !flower3 && profile.marble.has_value() && *profile.marble != 0.0
                            ? *profile.marble *
                                  smooth(sat((0.55 * mottled + 0.45 * mottling - 0.43) * 7.0)) *
                                  sat(1.0 - 1.2 * vein)
                            : 0.0;
                    double value =
                        0.82 + 0.18 * f + mottle + 0.226 * vein - 0.25 * freckles;
                    if ((fruitOrgan || berryFlag) && flower3) {
                        const double d =
                            sat(std::hypot(signedVal, (f - 0.54) * 2.19));
                        const double bulge = std::sqrt(1.0 - d * d);
                        value *= 0.42 + 0.58 * bulge;
                        out.height[i2] = f32(static_cast<double>(out.height[i2]) +
                                             0.5 * bulge);
                        rough = 0.44 + 0.07 * grain;
                    }
                    if (same(p.species, "Black Chokeberry") ||
                        same(p.species, "Black Cherry")) {
                        rough *= 0.63;
                    }
                    const double rust = freckles * 0.84;
                    const double age =
                        season != 0.0 && !flower3
                            ? smooth(sat(0.61 + mottle * 9.0 + (f - 0.65) * 0.67 +
                                         0.38 * x - 1.65 * vein))
                            : 0.0;
                    const size_t idx = static_cast<size_t>(i2) * 4u;
                    const bool bractsTruthy =
                        profile.bracts.has_value() && *profile.bracts != 0.0;
                    const bool pendantBloom = same(shrubBloom, "pendant");
                    const bool bellsBloom = same(shrubBloom, "bells");
                    const bool trumpetsBloom = same(shrubBloom, "trumpets");
                    for (int c = 0; c < 3; c++) {
                        double colour = mix(tint[c], tipTint[c], t);
                        if (p.shape == Shape::Paddle && !flower3) {
                            const double from =
                                c == 0 ? 0.56 : c == 1 ? 0.58 : 0.29;
                            colour = mix(colour, from,
                                         sat((0.075 - x) * 40.0) *
                                             sat(1.35 - 5.0 * v));
                        }
                        if (marble != 0.0) {
                            colour = mix(colour, tipTint[c] * 1.12, marble);
                        }
                        if (wax != 0.0) {
                            colour = mix(colour, c == 0 ? 0.53 : c == 1 ? 0.64 : 0.68,
                                         wax);
                        }
                        if (p.shape == Shape::Bloom && flower3) {
                            colour = mix(colour, 1.0,
                                         0.06 + 0.26 * sat(0.5 + std::sin(v * 8.0) * 0.5));
                            if (longstalk) {
                                colour = v < 0.763 ? tint[c]
                                                   : tipTint[c] * (0.67 + 0.33 * vein);
                            }
                            if (ulmo && pollen != 0.0) {
                                colour = (c == 0 ? 0.98 : c == 1 ? 0.59 : 0.12) *
                                         (0.78 + 0.36 * speck);
                            }
                            if (headFlag) {
                                colour = tipTint[c] * (0.84 + 0.31 * speck);
                            }
                            if (berryFlag) {
                                colour = tipTint[c] * (variant == 2 ? 0.85 : 1.12);
                            }
                            if (bractsTruthy &&
                                std::hypot(signedVal, (f - 0.5) * 1.74) < 0.166) {
                                colour = c == 0 ? 0.76 : c == 1 ? 0.72 : 0.18;
                            }
                            if (same(shrubBloom, "bracts") ||
                                same(shrubBloom, "forsythia")) {
                                colour = tipTint[c] * (0.85 + 0.28 * f);
                            }
                            if (same(p.species, "Sickle Bush")) {
                                colour = variant == 3
                                             ? (c == 0 ? 1.0 : c == 1 ? 0.73 : 0.096)
                                             : tipTint[c];
                            }
                            if (same(p.species, "Kerda")) {
                                colour = tipTint[c] * (0.88 + 0.42 * f);
                            }
                            if (same(p.species, "Aak")) {
                                const double radius =
                                    std::hypot(signedVal, (f - 0.5) * 1.74);
                                const double from =
                                    c == 0 ? 1.0 : c == 1 ? 0.95 : 0.84;
                                colour = mix(from, tipTint[c],
                                             sat((radius - 0.38) * 3.4 +
                                                 0.87 * std::exp(-radius * 10.0)));
                            }
                            if ((bellsBloom || same(shrubBloom, "lacecap")) &&
                                variant == 3) {
                                colour = tint[c];
                            }
                            if (same(p.species, "Brittlebush")) {
                                if (variant == 3) {
                                    colour = tint[c];
                                } else if (std::hypot(signedVal, (f - 0.5) * 1.74) <
                                           0.235) {
                                    colour = c == 0 ? 0.66 : c == 1 ? 0.32 : 0.042;
                                } else {
                                    colour = tipTint[c];
                                }
                            }
                            if (same(p.species, "Sage-leaved Rockrose") &&
                                std::hypot(signedVal, (f - 0.5) * 1.74) < 0.22) {
                                colour = c == 0 ? 0.98 : c == 1 ? 0.68 : 0.075;
                            }
                            if (trumpetsBloom) {
                                colour = tipTint[c] * (0.75 + 0.39 * f);
                            }
                            if (same(p.species, "Andean Fuchsia")) {
                                colour = tipTint[c] * (variant == 3 ? 0.67 : 1.1);
                            } else if (!berryFlag && funnelFlag && pendantBloom) {
                                const double from =
                                    same(p.species, "Red Angel\u2019s Trumpet")
                                        ? (c == 0 ? 0.98 : c == 1 ? 0.745 : 0.092)
                                        : tipTint[c] * 0.65;
                                colour = mix(from, tipTint[c], smooth(sat(f * 1.65)));
                            } else if (pendantBloom && variant == 3) {
                                colour = mix(colour,
                                             c == 0 ? 0.38 : c == 1 ? 0.045 : 0.69, 0.91);
                            }
                            if (same(shrubBloom, "pincushion")) {
                                colour = variant == 3
                                             ? (c == 0 ? 1.0 : c == 1 ? 0.74 : 0.14)
                                             : tipTint[c] * (0.76 + 0.35 * f);
                            }
                            if (same(p.species, "Blushing Bride")) {
                                colour = variant == 3
                                             ? (c == 0 ? 0.65 : c == 1 ? 0.24 : 0.28)
                                             : tipTint[c];
                            }
                            if (same(p.species, "King Protea") && variant == 3) {
                                colour = mix(colour,
                                             c == 0 ? 0.91 : c == 1 ? 0.89 : 1.0, 0.86);
                            }
                            if (same(p.species, "M\u0101nuka")) {
                                colour *= 0.44 + 0.56 * smooth(sat(
                                    (std::hypot(signedVal, (f - 0.5) * 1.74) - 0.11) *
                                    5.0));
                            }
                        }
                        if (plume && flower3) {
                            colour = mix(colour, 1.0,
                                         (p.shape == Shape::Silk ? 0.75 : 0.27) *
                                             sat(1.0 - 1.53 * f));
                        }
                        if (extra && flower3) {
                            colour = pollen != 0.0
                                         ? mix(organTint[c],
                                               c == 0 ? 1.0 : c == 1 ? 0.78 : 0.35,
                                               pollen)
                                         : organTint[c];
                        }
                        if (!flower3 && profile.youth.has_value() &&
                            *profile.youth != 0.0) {
                            const double youth = *profile.youth;
                            if (profile.hasFlush) {
                                colour = mix(colour, profile.flush[c], youth);
                            } else {
                                colour = mix(colour,
                                             c == 2 ? 0.13 : c == 1 ? 0.71 : 0.67,
                                             youth * 0.56);
                            }
                        }
                        if (season != 0.0 && !flower3) {
                            const double fade =
                                c == 0 ? 0.91 + 0.12 * age
                                       : 1.19 - (c == 1 ? 0.46 : 0.61) * age;
                            colour = mix(colour,
                                         parchment[c] * (0.93 + 0.17 * t + mottle) * fade,
                                         season);
                        }
                        if (hasMark) {
                            colour = mix(colour, markResult.tint[c], markResult.amount) *
                                     markResult.light;
                        }
                        colour = mix(colour,
                                     c == 0 ? 0.47 : c == 1 ? 0.25 : 0.106, rust);
                        if (hasDry && variant == 2) {
                            colour = dryCol[c] * (0.8 + 0.4 * t);
                        }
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
            if (!profile.usesBranchCards && !profile.twigs &&
                profile.gumSprayScale != 0.0) {
                paintGumSprayAdult(profile, seed, out);
            }
            paintGumSprayTwigs(p, profile, seed, out);
            if (extraRec != nullptr && extraRec->has("leafSpray")) {
                SprigSpec sp;
                sp.form = extraRec->str("leafSpray.form");
                sp.twig = extraRec->str("leafSpray.twig");
                sp.hasLength = extraRec->has("leafSpray.length");
                sp.width = extraRec->num("leafSpray.width", 0.0);
                sp.pairs = extraRec->num("leafSpray.pairs", 0.0);
                sp.count = extraRec->num("leafSpray.count", 0.0);
                sp.hub = extraRec->num("leafSpray.hub", 0.0);
                sp.first = extraRec->num("leafSpray.first", 0.0);
                sp.last = extraRec->num("leafSpray.last", 0.0);
                sp.length = extraRec->num("leafSpray.length", 0.0);
                sp.half = extraRec->num("leafSpray.half", 0.0);
                sp.angle = extraRec->num("leafSpray.angle", 0.0);
                sp.belly = extraRec->num("leafSpray.belly", 1.0);
                sp.round = extraRec->num("leafSpray.round", 0.75);
                sp.stalk = extraRec->num("leafSpray.stalk", 0.08);
                sp.ribs = extraRec->num("leafSpray.ribs", 9.0);
                sp.teeth = extraRec->num("leafSpray.teeth", 0.0);
                sp.tooth = extraRec->num("leafSpray.tooth", 0.1);
                sp.wave = extraRec->num("leafSpray.wave", 0.0);
                sp.waves = extraRec->num("leafSpray.waves", 4.0);
                sp.veins = extraRec->num("leafSpray.veins", 1.0);
                sp.midrib = extraRec->num("leafSpray.midrib", 1.0);
                sp.twigEnd = extraRec->num("leafSpray.twigEnd", 0.7);
                sp.twigWidth = extraRec->num("leafSpray.twigWidth", 0.008);
                paintSprigsMap(p, sp, tint, out);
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

        /* A generated shrubStyle record read with an optional key prefix, so
           one style record serves its flower (prefix ""), fruit ("fruit.") and
           second ("second.") halves, the way JS splits the style object. */
        struct StyleView {
            const PlantRecord* rec = nullptr;
            const char* prefix = "";
            std::string full(const char* key) const {
                std::string s(prefix != nullptr ? prefix : "");
                s += key;
                return s;
            }
            double num(const char* key, double fallback = 0.0) const {
                if (rec == nullptr) return fallback;
                return rec->num(full(key).c_str(), fallback);
            }
            Opt opt(const char* key) const {
                if (rec == nullptr) return std::nullopt;
                return rec->opt(full(key).c_str());
            }
            const char* str(const char* key) const {
                if (rec == nullptr) return nullptr;
                return rec->str(full(key).c_str());
            }
            bool has(const char* key) const {
                if (rec == nullptr) return false;
                return rec->has(full(key).c_str());
            }
            bool flag(const char* key) const {
                if (rec == nullptr) return false;
                const std::string k = full(key);
                if (!rec->has(k.c_str())) return false;
                const Opt v = rec->opt(k.c_str());
                if (v) return *v != 0.0;
                const char* s = rec->str(k.c_str());
                return s != nullptr && *s != '\0';
            }
            const char* text(const char* key, const char* fallback = nullptr) const {
                const char* s = str(key);
                return s != nullptr && *s != '\0' ? s : fallback;
            }
        };

        double cardWidth(const StyleView& s) {
            const Opt w = s.opt("w");
            if (w) return *w;
            const char* form = s.str("form");
            if (same(form, "spike")) return 0.17;
            if (same(form, "tube")) return 0.24;
            if (same(form, "bracts")) return 0.4;
            if (same(form, "brush")) return 1.0;
            if (same(form, "panicle")) return 0.36;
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
                     const StyleView& s, const Rgb& colour, double shade = 1.0,
                     double squash = 1.0, double lean = 0.0) {
            const double petals = s.num("petals", 5.0);
            const char* throat = s.str("throat");
            const double pale = s.num("pale", 0.0);
            const Rgb base = throat != nullptr && *throat != '\0'
                                 ? rgb4(throat)
                                 : pale != 0.0
                                       ? mix9(colour, Rgb{1.0, 1.0, 1.0}, pale)
                                       : lit2(colour, 0.9);
            const double layers = s.num("layers", 1.0);
            const double widthF = s.num("width", 0.46);
            const char* tip = s.str("tip");
            const char* blotch = s.text("blotch");
            for (double l = 0.0; l < layers; l += 1.0) {
                const double reach = r * (1.0 - 0.24 * l);
                const double m =
                    l != 0.0 ? math::jsMax(4.0, petals - 2.0 * l) : petals;
                for (double i = 0.0; i < m; i += 1.0) {
                    const int ii = static_cast<int>(i);
                    const double j = (ii % 2) ? m - static_cast<double>(ii >> 1) - 1.0
                                               : static_cast<double>(ii >> 1);
                    const double a =
                        spin + l * 0.55 + (j * 2.0 * math::kPi) / m;
                    const double c2 = std::cos(a - lean) * squash;
                    const double q = std::sin(a - lean);
                    const double angle = std::atan2(q, c2) + lean;
                    const double k = std::hypot(c2, q);
                    petal(art, x, y, angle,
                          reach * k * (1.0 + 0.05 * std::sin(i * 7.0 + spin)),
                          reach * widthF * (0.55 + 0.45 * squash), colour,
                          base, tip,
                          shade * (1.0 - 0.07 * l) *
                              (0.95 + 0.06 * std::sin(i * 5.3 + spin * 3.0)));
                    if (blotch != nullptr) {
                        const Rgb b = rgb4(blotch);
                        petal(art, x, y, angle, reach * k * 0.46, reach * 0.17,
                              b, b, "round", shade);
                    }
                }
            }
        }

        void centre(Canvas& art, double x, double y, double r, double spin,
                    const StyleView& s, const Rgb& colour, JsRandom& rng) {
            (void)colour;
            const char* eyeS = s.str("eye");
            const bool hasEye = eyeS != nullptr && *eyeS != '\0';
            const Rgb eye = hasEye ? rgb4(eyeS) : Rgb{0.0, 0.0, 0.0};
            const double stamens = s.num("stamens", 0.0);
            const double turn = math::kPi * (3.0 - std::sqrt(5.0));
            if (stamens != 0.0) {
                const double longReach = r * s.num("stamenLength", 0.4);
                const Rgb thread = rgb4(s.text("thread", "#f2efc8"));
                const Rgb dot = rgb4(s.text("anther", "#e8b93a"));
                const double antherSize = s.num("antherSize", 0.045);
                for (double i = 0.0; i < stamens; i += 1.0) {
                    const double a = spin + i * turn;
                    const double reach =
                        longReach * (0.45 + 0.6 * std::sqrt((i + 1.0) / stamens)) *
                        (0.88 + 0.2 * rng());
                    const double u = x + std::cos(a) * reach;
                    const double v = y + std::sin(a) * reach;
                    line(art, x, y, u, v, r * 0.014 + 3e-3, thread, thread, 0.8);
                    disc(art, u, v, r * antherSize, dot, 0.35, 1.0, 0.01);
                }
            }
            if (!hasEye) return;
            const double size = r * s.num("eyeSize", 0.13);
            disc(art, x, y, size, eye, 0.42, 1.0, 0.03);
            if (size > 0.05) {
                const double florets = s.num("florets", 26.0);
                for (double i = 0.0; i < florets; i += 1.0) {
                    const double a = i * turn;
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

        void paintShrubArt(Canvas& art, const StyleView& s, const Rgb& colour,
                           const Rgb& green, JsRandom& rng) {
            const char* form = s.str("form");
            const double turn = math::kPi * (3.0 - std::sqrt(5.0));

            // An open flower, seen face on.
            if (same(form, "face")) {
                const double sepals = s.num("sepals", 0.0);
                if (sepals != 0.0) {
                    for (double i = 0.0; i < sepals; i += 1.0) {
                        petal(art, 0.0, 0.0,
                              0.6 + (i * 2.0 * math::kPi) / sepals, 0.95, 0.13,
                              green, green, "point");
                    }
                }
                corolla(art, 0.0, 0.0, 0.95, 0.3, s, colour);
                centre(art, 0.0, 0.0, 0.95, 0.3, s, colour, rng);
                return;
            }

            // Part of a dense head. Ragged outer florets hide the edge of the card.
            if (same(form, "patch")) {
                const double n = s.num("n", 14.0);
                const double r =
                    s.num("floret", 1.0) * 0.92 / std::sqrt(n) * 1.15;
                if (s.flag("loose")) {
                    for (double i = 0.0; i < n; i += 1.0) {
                        const double a = i * turn;
                        const double d = (0.98 - r) * std::sqrt((i + 0.3) / n);
                        line(art, 0.0, 0.0, std::cos(a) * d, std::sin(a) * d,
                             0.022, green, green, 0.8);
                    }
                } else {
                    const char* gap = s.text("gap");
                    disc(art, 0.0, 0.0, 0.6,
                         gap != nullptr ? lit2(rgb4(gap), 0.8)
                                        : lit2(colour, 0.62),
                         0.1, 1.0, 0.0);
                }
                const int count = static_cast<int>(std::floor(n));
                for (int idx = 0; idx < count; idx++) {
                    const double i = n - 1.0 - static_cast<double>(idx);
                    const double a = i * turn;
                    const double d = (0.98 - r) * std::sqrt((i + 0.3) / n);
                    const double x = std::cos(a) * d;
                    const double y = std::sin(a) * d;
                    const double spin = rng() * 6.0;
                    const double tone = 0.88 + 0.17 * rng();
                    if (s.flag("bud")) {
                        disc(art, x, y, r * 0.8, lit2(colour, tone), 0.4, 1.0,
                             0.04);
                    } else {
                        corolla(art, x, y, r, spin, s, colour, tone);
                    }
                    centre(art, x, y, r, spin, s, colour, rng);
                }
                return;
            }

            // Fine stamens leave a common point on a ball, or a stem on a bottlebrush.
            if (same(form, "puff")) {
                const char* innerS = s.text("inner");
                const Rgb inner =
                    innerS != nullptr ? rgb4(innerS) : lit2(colour, 0.82);
                const Rgb dot = rgb4(s.text("anther", "#f3d36a"));
                const double count = s.num("hairs", 90.0);
                const char* coreS = s.text("core");
                const Rgb core = coreS != nullptr ? rgb4(coreS) : inner;
                const double coreSize = s.num("coreSize", 0.42);
                disc(art, 0.0, 0.0, coreSize, core, 0.35, 1.0, 0.0);
                if (s.flag("beaded")) {
                    const double csRaw = s.num("coreSize", 0.0);
                    for (double i = 0.0; i < 60.0; i += 1.0) {
                        const double a = i * turn;
                        const double d = csRaw * std::sqrt((i + 0.3) / 60.0);
                        disc(art, std::cos(a) * d, std::sin(a) * d, 0.055,
                             lit2(core, 0.86 + 0.16 * rng()), 0.3, 1.0, 0.02);
                    }
                }
                const bool ring = s.flag("ring");
                const double hairR = s.num("hair", 0.02);
                const double pin = s.num("pin", 0.0);
                for (double i = 0.0; i < count; i += 1.0) {
                    double a;
                    if (ring) {
                        a = (i + 0.4 * rng()) * 2.0 * math::kPi / count;
                    } else {
                        a = i * turn + 0.1 * rng();
                    }
                    const double reach = ring ? 0.86 + 0.08 * rng()
                                              : 0.72 + 0.25 * rng();
                    const double bend =
                        (rng() - 0.5) * (ring ? 0.08 : 0.25);
                    const double x = std::cos(a) * reach * 0.55;
                    const double y = std::sin(a) * reach * 0.55;
                    const double u = std::cos(a + bend) * reach;
                    const double v = std::sin(a + bend) * reach;
                    if (!ring) {
                        line(art, 0.0, 0.0, x, y, hairR, inner, colour, 0.9);
                    }
                    line(art, x, y, u, v, hairR, colour, lit2(colour, 1.04),
                         0.75);
                    if (pin != 0.0) {
                        disc(art, u, v, pin, dot, 0.3, 1.0, 0.0);
                    }
                }
                return;
            }

            // A shaving brush: stamens spread from one point at the foot of the card.
            if (same(form, "brush")) {
                const double n = s.num("hairs", 30.0);
                const char* innerS = s.text("inner");
                const Rgb inner =
                    innerS != nullptr ? rgb4(innerS) : lit2(colour, 0.82);
                const Rgb dot = rgb4(s.text("anther", "#f3d36a"));
                const double R = art.aspect * 0.95;
                const double w = s.num("hair", 0.03);
                const double pin = s.num("pin", 0.0);
                const double fan = s.num("fan", 1.45);
                const bool feather = s.flag("feather");
                const Rgb mixed = mix9(inner, colour, 0.75);
                disc(art, 0.0, -0.95, 0.17, green, 0.4, 1.0, 0.0);
                for (double i = 0.0; i < n; i += 1.0) {
                    const double a =
                        ((i + 0.2 + 0.6 * rng()) / n * 2.0 - 1.0) * fan;
                    const int ii = static_cast<int>(i);
                    const double longR =
                        ((ii % 3) ? 0.86 : 0.62) + 0.14 * rng();
                    const double x = std::sin(a) * longR * R;
                    const double y = -0.95 + std::cos(a) * longR * 1.9;
                    const double bow = (rng() - 0.5) * 0.24;
                    const double u = x * 0.5 + bow * std::cos(a);
                    const double v = -0.95 + (y + 0.95) * 0.5 - bow * std::sin(a);
                    line(art, 0.0, -0.95, u, v, w, inner, mixed, 1.0);
                    line(art, u, v, x, y, w, mixed, colour,
                         feather ? 0.45 : 0.85);
                    if (pin != 0.0) {
                        disc(art, x, y, pin, dot, 0.3, 1.0, 0.0);
                    }
                }
                return;
            }

            // Forking stalks with a separate floret at each end and daylight between.
            if (same(form, "panicle")) {
                const double n = s.num("branches", 9.0);
                const double R = art.aspect * 0.95;
                const double size = s.num("floret", 0.1);
                const char* stemS = s.text("stem");
                const Rgb stem = stemS != nullptr ? rgb4(stemS) : green;
                const double wood = s.num("stalk", 0.02);
                const double foot = s.num("foot", 0.2);
                const bool roundTaper = same(s.str("taper"), "round");
                const double climb = s.num("climb", 0.55);
                const double forksBase = s.num("forks", 3.0);
                std::vector<std::pair<double, double>> flowers;
                line(art, 0.0, -1.0, 0.0, 0.8, wood * 1.4, stem, stem, 0.6);
                for (double i = 0.0; i < n; i += 1.0) {
                    const double t = (i + 0.5) / n;
                    const double side = (static_cast<int>(i) % 2) ? 1.0 : -1.0;
                    const double y = -1.0 + 2.0 * (foot + (0.9 - foot) * t);
                    const double wide =
                        roundTaper
                            ? std::sqrt(math::jsMax(
                                  0.12,
                                  1.0 - std::pow(1.9 * t - 0.85, 2.0)))
                            : 1.0 - 0.82 * std::pow(t, 0.85);
                    const double reach =
                        (R - size) * wide * (0.8 + 0.2 * rng());
                    const double rise = reach * climb * (0.75 + 0.5 * rng());
                    const double x = side * reach;
                    const double top = math::jsMin(0.97 - size, y + rise);
                    line(art, 0.0, y, x, top, wood, stem, stem, 0.7);
                    flowers.emplace_back(x, top);
                    const double forks =
                        math::jsMax(1.0, math::jsRound(forksBase * wide));
                    for (double k = 0.0; k < forks; k += 1.0) {
                        const int kk = static_cast<int>(k);
                        const double q = (k + 0.55) / (forks + 0.25);
                        const double up = (kk % 2) ? 1.0 : -1.0;
                        const double px = x * q;
                        const double py = y + (top - y) * q;
                        const double d = size * (1.25 + 0.5 * rng());
                        const double u = px + side * d * 0.45;
                        const double v =
                            math::jsMin(0.97 - size, py + up * d);
                        line(art, px, py, u, v, wood * 0.8, stem, stem, 0.8);
                        flowers.emplace_back(u, v);
                    }
                }
                flowers.emplace_back(0.0, 0.95 - size);
                for (const auto& f : flowers) {
                    const double tone = 0.88 + 0.16 * rng();
                    const double spin = 6.0 * rng();
                    corolla(art, f.first, f.second, size, spin, s, colour, tone);
                    centre(art, f.first, f.second, size, spin, s, colour, rng);
                }
                return;
            }

            // One smooth berry, wrapped over a bead.
            if (same(form, "bead")) {
                disc(art, 0.0, 0.0, 0.97, colour, s.num("dome", 0.4), 1.0, 0.0,
                     s.num("gloss", 0.4));
                return;
            }

            // Upright, arching or hanging axis covered in florets, back rows first.
            if (same(form, "spike")) {
                const double n = s.num("n", 60.0);
                const double R = art.aspect * 0.97;
                const double foot = s.num("foot", 0.12);
                const char* stemS = s.text("stem");
                const Rgb stem = stemS != nullptr ? rgb4(stemS) : green;
                line(art, 0.0, -1.0, 0.0, 0.86, s.num("axis", 0.022), stem,
                     stem, 0.4);
                const char* taper = s.str("taper");
                auto outline = [&](double t) {
                    if (same(taper, "cone")) {
                        return 0.32 + 0.68 * std::sqrt(sat((1.0 - t) * 1.12)) *
                                          math::jsMin(1.0, 0.72 + 3.0 * t);
                    }
                    if (same(taper, "blunt")) {
                        return std::sqrt(math::jsMax(
                            0.015,
                            1.0 - std::pow(math::jsMax(
                                      0.0,
                                      math::jsMax((t - 0.97) / 0.05,
                                                  (0.08 - t) / 0.12)),
                                  2.0)));
                    }
                    if (same(taper, "round")) {
                        return std::sqrt(
                            math::jsMax(0.1, 1.0 - std::pow(2.0 * t - 1.0, 2.0)));
                    }
                    return math::jsMin(1.0, (1.0 - t) * 3.2 + 0.32);
                };
                const bool taperBlunt = same(taper, "blunt");
                if (taperBlunt) {
                    art.draw(0.0, 0.0, 1.1, 0.0,
                             [&](double u, double v, Ink& ink) {
                                 const double w = R * 0.62 * outline((v + 1.0) / 2.0);
                                 for (int c = 0; c < 3; c++) {
                                     ink.c[c] = colour[static_cast<size_t>(c)] *
                                                (0.46 - 0.08 * std::pow(u / w, 2.0));
                                 }
                                 ink.h = 0.1;
                                 return math::jsMin(w - std::fabs(u),
                                                    0.94 - std::fabs(v));
                             },
                             0.0);
                }
                const int countArr = static_cast<int>(std::floor(n));
                std::vector<SpikeEntry> all(static_cast<size_t>(countArr));
                for (int idx = 0; idx < countArr; idx++) {
                    const double i = static_cast<double>(idx);
                    const double t = (i + 0.5) / n;
                    const double phi = i * turn + 0.3 * rng();
                    all[static_cast<size_t>(idx)] = {t, std::sin(phi),
                                                     std::cos(phi), rng()};
                }
                std::stable_sort(all.begin(), all.end(),
                                 [](const SpikeEntry& a, const SpikeEntry& b) {
                                     return a.z < b.z;
                                 });
                const double r = s.num("floret", 0.2) * s.num("size", 1.0);
                const Rgb mouth = s.text("mouth") != nullptr ? rgb4(s.text("mouth"))
                                                              : colour;
                const char* kindS = s.str("kind");
                const bool hairKind = same(kindS, "hair");
                const bool bellKind = same(kindS, "bell") || same(kindS, "tube");
                const bool berryKind = same(kindS, "berry");
                const bool peaKind = same(kindS, "pea");
                const bool bractKind = same(kindS, "bract");
                const bool fluffKind = same(kindS, "fluff");
                const double gapEvery = s.num("gapEvery", 0.0);
                const Opt nodOpt = s.opt("nod");
                const double nodV = nodOpt ? *nodOpt : 1.0;
                const double splay = s.num("splay", 0.7);
                const bool sided = s.flag("sided");
                const double hook = s.num("hook", 0.03);
                const double hairFallback = s.num("hair", 0.011);
                const double pin = s.num("pin", 0.0);
                const char* antherS = s.text("anther");
                const Rgb anther = antherS != nullptr ? rgb4(antherS) : Rgb{0, 0, 0};
                const char* topS = s.text("top");
                for (const SpikeEntry& e : all) {
                    if (gapEvery != 0.0 &&
                        std::fmod(e.t * gapEvery, 1.0) > 0.62) {
                        continue;
                    }
                    const double y = -1.0 + 2.0 * (foot + (0.97 - foot) * e.t);
                    const double young =
                        1.0 - s.num("young", 0.45) * e.t * e.t;
                    const double size2 = r * young;
                    const double edge = math::jsMax(
                        0.0, R * outline(e.t) - size2 * (hairKind ? 0.0 : 0.8));
                    const double X = e.x * edge;
                    const double tone =
                        s.num("shade", 0.78) + 0.18 * (e.z + 1.0) / 2.0 +
                        0.1 * e.k;
                    const Rgb tint =
                        topS != nullptr
                            ? mix9(colour, rgb4(topS), sat((e.t - 0.55) * 3.0))
                            : colour;
                    if (hairKind) {
                        const double longR = R * outline(e.t) * (0.8 + 0.2 * e.k);
                        if (taperBlunt) {
                            const double Y = y + 0.05 * (e.k - 0.5);
                            if (std::fabs(e.x) < 0.8) {
                                line(art, e.x * longR * 0.86, Y - 0.012,
                                     e.x * longR * 0.95, Y + 0.022,
                                     hairFallback * 2.4, lit2(tint, 0.62 * tone),
                                     lit2(tint, tone * 1.12), 0.8, 0.01);
                            } else {
                                line(art, e.x * longR * 0.5, Y,
                                     e.x * longR * (0.8 + 0.24 * e.k),
                                     Y + hook, hairFallback * 1.5,
                                     lit2(tint, 0.8 * tone),
                                     lit2(tint, tone * 1.08), 0.7);
                            }
                            continue;
                        }
                        if (e.z > 0.75) {
                            disc(art, e.x * longR, y, hairFallback * 1.5,
                                 lit2(tint, tone * 1.1), 0.4, 1.0, 0.012);
                            continue;
                        }
                        line(art, e.z > 0.0 ? 0.0 : e.x * R * 0.18, y,
                             e.x * longR, y + hook, hairFallback,
                             lit2(tint, 0.72 * tone),
                             lit2(tint, tone * 1.08), 0.8);
                        if (pin != 0.0) {
                            disc(art, e.x * longR, y + hook, pin,
                                 antherS != nullptr ? anther
                                                    : lit2(tint, 1.1),
                                 0.3, 1.0, 0.0);
                        }
                        continue;
                    }
                    if (bellKind) {
                        const double angle =
                            math::kPi / 2.0 * nodV +
                            (nodOpt && *nodOpt == 0.0
                                 ? (e.x < 0.0 ? math::kPi : 0.0)
                                 : -e.x * splay);
                        const double len = size2 * 1.7;
                        const double X0 =
                            (sided ? 1.1 * std::fabs(e.x) - 0.35 : e.x) * edge * 0.55;
                        line(art, 0.0, y - 0.07, X0, y, 0.011, stem, stem, 0.8);
                        bell(art, X0, y, angle, len,
                             size2 * (same(kindS, "tube") ? 0.42 : 0.66),
                             lit2(tint, 1.0), mouth, same(kindS, "bell"), 5.0,
                             tone + 0.06);
                        continue;
                    }
                    if (berryKind) {
                        line(art, 0.0, y - 0.05, X, y, 0.012, stem, stem, 0.8);
                        disc(art, X, y, size2, lit2(tint, tone + 0.08), 0.5,
                             1.0, 0.03, s.num("gloss", 0.35));
                        continue;
                    }
                    if (peaKind) {
                        const double side = e.x < 0.0 ? -1.0 : 1.0;
                        const double X0 = side * edge * 0.3;
                        line(art, 0.0, y - size2 * 0.35, X0, y, 0.016, stem,
                             stem, 0.8);
                        petal(art, X0, y, side < 0.0 ? math::kPi - 1.15 : 1.15,
                              size2 * 1.15, size2 * 0.56,
                              lit2(tint, tone + 0.08), lit2(tint, 0.9), "notch");
                        petal(art, X0, y, side < 0.0 ? math::kPi + 0.1 : -0.1,
                              size2 * 1.25, size2 * 0.3,
                              lit2(tint, tone * 0.9), lit2(tint, 0.8), "round");
                        continue;
                    }
                    if (bractKind) {
                        const char* tipS = s.str("tip");
                        petal(art, X * 0.7, y - size2 * 0.4,
                              math::kPi / 2.0 - e.x * 0.75, size2 * 1.5,
                              size2 * 0.62, lit2(tint, tone),
                              lit2(tint, 0.7),
                              tipS != nullptr ? tipS : "round");
                        continue;
                    }
                    if (fluffKind) {
                        disc(art, X, y, size2, lit2(tint, tone + 0.05), 0.35,
                             1.0, 0.03);
                        for (double q = 0.0; q < 9.0; q += 1.0) {
                            const double a = q * turn + e.k * 6.0;
                            line(art, X, y,
                                 X + std::cos(a) * size2 * 1.35,
                                 y + std::sin(a) * size2 * 1.35, 0.008,
                                 lit2(tint, tone), lit2(tint, 1.05), 0.7);
                        }
                        continue;
                    }
                    const double Y = math::jsMin(y, 0.96 - size2);
                    corolla(art, X, Y, size2, e.k * 6.0, s, tint, tone + 0.06,
                            0.5 + 0.5 * std::fabs(e.z), 0.0);
                    centre(art, X, Y, size2, e.k * 6.0, s, colour, rng);
                }
                return;
            }

            // A fan of overlapping bracts or petals for goblet-shaped heads.
            if (same(form, "bracts")) {
                const double n = s.num("n", 5.0);
                const double pale = s.num("pale", 0.0);
                const Rgb base = pale != 0.0
                                     ? mix9(colour, Rgb{1.0, 1.0, 1.0}, pale)
                                     : lit2(colour, 0.72);
                const double width = s.num("width", 0.2);
                const char* tipS = s.str("tip");
                for (double i = 0.0; i < n; i += 1.0) {
                    const int ii = static_cast<int>(i);
                    const double j =
                        (ii % 2) ? n - 1.0 - static_cast<double>(ii >> 1)
                                 : static_cast<double>(ii >> 1);
                    const double x = n > 1.0 ? (2.0 * j) / (n - 1.0) - 1.0 : 0.0;
                    petal(art, x * art.aspect * 0.42, -0.98,
                          math::kPi / 2.0 - x * 0.3,
                          1.94 - 0.16 * std::fabs(x), width, colour, base,
                          tipS != nullptr ? tipS : "point",
                          0.94 + 0.08 * (ii % 3) / 2.0);
                }
                return;
            }

            // One pendent or upright tubular flower with exserted stamens.
            if (same(form, "tube")) {
                const double R = art.aspect;
                const double neck = s.num("neck", 0.42);
                const char* mouthS = s.text("mouth");
                const Rgb mouth = mouthS != nullptr ? rgb4(mouthS) : colour;
                const char* stemS = s.text("stem");
                const Rgb stem = stemS != nullptr ? rgb4(stemS) : green;
                line(art, 0.0, -1.0, 0.0, -0.62, 0.03, stem, stem, 1.0);
                const double stamens = s.num("stamens", 0.0);
                if (stamens != 0.0) {
                    const Rgb thread =
                        rgb4(s.text("thread", "#f4e6b0"));
                    const Rgb dot = rgb4(s.text("anther", "#dcae3c"));
                    for (double i = 0.0; i < stamens; i += 1.0) {
                        const double x =
                            ((i + 0.5) / stamens - 0.5) * R * 0.5;
                        line(art, x * 0.3, 0.3, x, 0.95, 0.018, thread,
                             thread, 0.8);
                        disc(art, x, 0.93, 0.035, dot, 0.3, 1.5, 0.0);
                    }
                }
                const bool urn = s.flag("urn");
                const double flare = s.num("flare", 4.0);
                const double lipV = s.num("lip", 0.09);
                const double band = s.num("band", 0.74);
                art.draw(0.0, 0.0, 1.4, math::kPi / 2.0,
                         [&](double u, double v, Ink& ink) {
                             const double t = (u + 0.76) / 1.5;
                             const double q = std::fabs(v);
                             if (t < 0.0 || t > 1.15) return -0.02;
                             const double w =
                                 R * 0.94 *
                                 (urn ? 0.62 * std::pow(
                                            std::sin(math::kPi *
                                                     math::jsMin(0.93,
                                                                 0.08 + 0.85 * t)),
                                            0.5)
                                      : neck * (0.6 + 0.4 * math::jsMin(1.0, t * 3.0)) +
                                            (1.0 - neck) * std::pow(t, flare));
                             const double across = q / w;
                             const double lip =
                                 1.0 - lipV * (0.5 - 0.5 * std::cos(
                                                   (v / (R * 0.94)) * math::kPi * 2.5));
                             const double value =
                                 (1.05 - 0.34 * across * across) *
                                 (0.93 + 0.07 * std::cos(v * 24.0 / R));
                             const double m = sat((t - band) * 7.0);
                             for (int c = 0; c < 3; c++) {
                                 ink.c[c] = (colour[static_cast<size_t>(c)] +
                                             (mouth[static_cast<size_t>(c)] -
                                              colour[static_cast<size_t>(c)]) *
                                                 m) *
                                            value;
                             }
                             ink.h = 0.1 + 0.3 * (1.0 - across * across);
                             return math::jsMin(w - q, (lip - t) * 1.5);
                         });
                const char* calyxS = s.text("calyx");
                if (calyxS != nullptr) {
                    const Rgb calyx = rgb4(calyxS);
                    const double calyxLen = s.num("calyxLength", 0.5);
                    const double xs[3] = {-0.4, 0.4, 0.0};
                    for (double x : xs) {
                        petal(art, 0.0, -0.74, math::kPi / 2.0 - x, calyxLen,
                              0.11, calyx, calyx, "point");
                    }
                }
                return;
            }

            if (same(form, "berry")) {
                const double n = s.num("n", 1.0);
                if (n == 1.0) {
                    line(art, 0.0, -1.0, 0.0, -0.5, 0.05, green, green, 0.8);
                    disc(art, 0.0, 0.05, 0.78, colour, 0.5, 1.08, 0.0,
                         s.num("gloss", 0.4));
                    if (s.flag("speckle")) {
                        const Rgb speck =
                            mix9(colour, Rgb{1.0, 0.95, 0.8}, 0.6);
                        for (double i = 0.0; i < 40.0; i += 1.0) {
                            const double a = i * turn;
                            const double d = 0.66 * std::sqrt(i / 40.0);
                            disc(art, std::cos(a) * d, 0.05 + std::sin(a) * d,
                                 0.026, speck, 0.1, 1.0, 0.0);
                        }
                    }
                    disc(art, 0.0, 0.84, 0.1, lit2(colour, 0.35), 0.2, 0.5, 0.0);
                    return;
                }
                const double r = s.num("floret", 1.0) * 0.95 / std::sqrt(n);
                const char* stemS = s.text("stem");
                const Rgb stem = stemS != nullptr ? rgb4(stemS) : green;
                const double gloss = s.num("gloss", 0.35);
                for (double i = n - 1.0; i >= 0.0; i -= 1.0) {
                    const double a = i * turn;
                    const double d = (0.97 - r) * std::sqrt((i + 0.25) / n);
                    const double x = std::cos(a) * d;
                    const double y = std::sin(a) * d;
                    line(art, 0.0, -0.6, x, y, 0.02, stem, stem, 0.8);
                    disc(art, x, y, r, lit2(colour, 0.9 + 0.18 * rng()), 0.5,
                         1.0, 0.04, gloss);
                }
                return;
            }

            // Silky styles converging on the point of a dome.
            if (same(form, "silk")) {
                const char* baseS = s.str("base");
                const Rgb base = rgb4(baseS != nullptr ? baseS : "#000000");
                for (double i = 0.0; i < 46.0; i += 1.0) {
                    const double x = std::fmod(i * 0.618, 1.0) * 2.0 - 1.0;
                    const double k = rng();
                    const double end = 0.8 + 0.16 * k - 0.35 * x * x;
                    line(art, x * 0.92, -0.96, x * 0.16, end, 0.05,
                         lit2(base, 0.8 + 0.2 * k),
                         lit2(colour, 0.9 + 0.12 * k), 0.55, 0.02);
                }
                return;
            }

            // Four pink lobes of a spindle capsule, parting around orange seeds.
            if (same(form, "capsule")) {
                line(art, 0.0, -1.0, 0.0, -0.4, 0.05, green, green, 0.8);
                const double px[4] = {-0.3, 0.3, -0.22, 0.22};
                const double py[4] = {0.02, 0.02, 0.42, 0.42};
                for (int i = 0; i < 4; i++) {
                    disc(art, px[i], py[i], 0.42, colour, 0.45, 1.0, 0.05);
                }
                const double sx[3] = {-0.24, 0.22, 0.0};
                const double sy[3] = {0.8, 0.82, 0.72};
                const Rgb seed = rgb4("#ff7a12");
                for (int i = 0; i < 3; i++) {
                    disc(art, sx[i], sy[i], 0.15, seed, 0.4, 1.0, 0.03, 0.3);
                }
                return;
            }
        }

        void paintShrubBloomsImpl(const Recipe& p, const Profile& profile,
                                  uint32_t seed, MapBuffers& out) {
            if (!profile.shrubs.present) return;
            if (p.shape != Shape::Bloom || p.organ != Organ::Native) return;
            const PlantRecord* styleRec =
                plantRecordFind("shrubStyle", p.species);
            if (styleRec == nullptr) return;
            const StyleView flower{styleRec, ""};
            const StyleView fruit{styleRec, "fruit."};
            const PlantRecord* profileRec =
                plantRecordFind("shrubProfile", p.species);
            const bool profileBerries =
                profileRec != nullptr && profileRec->num("berries", 0.0) != 0.0;
            const bool hasFruit = fruit.has("form");
            const bool ripe =
                hasFruit && (fruit.flag("show") || profileBerries);
            const bool open =
                flower.has("form") && (!ripe || fruit.flag("both"));
            if (!ripe && !open) return;
            const bool both = ripe && open;
            const Rgb green =
                lit2(mix9(rgb4(p.leaf), rgb4("#8d9a4e"), 0.35), 1.05);
            auto petalCol = [](const char* hex) {
                const Rgb c = rgb4(hex);
                const double mn = math::jsMin(c[0], math::jsMin(c[1], c[2]));
                if (mn > 0.78 && c[1] >= c[2]) {
                    return mix9(c, Rgb{1.0, 1.0, 1.0}, 0.7);
                }
                return c;
            };
            auto paint = [&](uint32_t tile, const StyleView& s, const char* hex) {
                const Rgb ground = petalCol(hex);
                Canvas art(out, tile, 2.0 * cardWidth(s), ground);
                const char* fresh = s.text("fresh");
                const Rgb colour =
                    fresh != nullptr ? mix9(ground, rgb4(fresh), 0.75) : ground;
                JsRandom rng(seed + 811u + tile);
                paintShrubArt(art, s, colour, green, rng);
            };
            if (ripe) {
                const char* fcol = fruit.str("colour");
                paint(2u, fruit,
                      fruit.flag("show") && fcol != nullptr && *fcol != '\0'
                          ? fcol
                          : p.tips);
            }
            if (open) {
                if (both) {
                    const char* fcol = flower.str("colour");
                    paint(3u, flower,
                          fcol != nullptr && *fcol != '\0' ? fcol : p.tips);
                } else {
                    paint(2u, flower, p.tips);
                }
            }
            if (both) return;
            const StyleView organ = ripe ? fruit : flower;
            const StyleView second{styleRec,
                                   ripe ? "fruit.second." : "second."};
            if (second.has("form")) {
                const char* scol = second.str("colour");
                paint(3u, second,
                      scol != nullptr && *scol != '\0' ? scol : p.tips);
            } else {
                const char* stemS = organ.text("stem");
                const Rgb stalk =
                    stemS != nullptr ? rgb4(stemS) : green;
                Canvas art(out, 3u, 1.0, stalk);
                art.draw(0.0, 0.0, 2.0, 0.0,
                         [&](double u, double v, Ink& ink) {
                             for (int c = 0; c < 3; c++) {
                                 ink.c[c] = stalk[static_cast<size_t>(c)] *
                                            (1.0 - 0.3 * u * u);
                             }
                             return 0.97 -
                                    math::jsMax(std::fabs(u), std::fabs(v));
                         },
                         0.0);
            }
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
            static const std::vector<LatheRow> drop = {
                {-1.0, 0.0}, {-0.75, 0.3}, {0.1, 0.72}, {0.6, 1.0}, {1.0, 0.0}};
            static const std::vector<LatheRow> sausage = {
                {-1.0, 0.0}, {-0.88, 0.62}, {-0.3, 0.92}, {0.55, 1.0},
                {0.92, 0.62}, {1.0, 0.0}};
            static const std::vector<LatheRow> pod = {
                {-1.0, 0.0}, {-0.8, 0.9}, {0.8, 1.0}, {1.0, 0.0}};
            static const std::vector<LatheRow> cylinder = {
                {-1.0, 0.0}, {-0.93, 0.78}, {-0.2, 1.0}, {0.7, 0.93}, {1.0, 0.0}};
            static const std::vector<LatheRow> star = {
                {-1.0, 0.0}, {-0.35, 0.94}, {0.45, 0.9}, {1.0, 0.0}};
            static const std::vector<LatheRow> acorn = {
                {-1.0, 0.0}, {-0.86, 0.94}, {-0.35, 1.0}, {0.4, 0.74}, {1.0, 0.0}};
            if (same(kind, "nut")) return nut;
            if (same(kind, "sphere")) return sphere;
            if (same(kind, "bead")) return bead;
            if (same(kind, "drop")) return drop;
            if (same(kind, "sausage")) return sausage;
            if (same(kind, "pod")) return pod;
            if (same(kind, "cylinder")) return cylinder;
            if (same(kind, "star")) return star;
            if (same(kind, "acorn")) return acorn;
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

        /* tree-flower-geometry.js outlines table: (t, width) stations per style. */
        struct OutlineStation {
            double t;
            double width;
        };
        const std::vector<OutlineStation>& outlineStations(const char* style, bool fine) {
            static const std::vector<OutlineStation> roundC = {
                {0.5, 0.94}, {0.87, 0.82}, {1.0, 0.36}};
            static const std::vector<OutlineStation> roundF = {
                {0.2, 0.44}, {0.45, 0.88}, {0.7, 1.0}, {0.9, 0.78}, {1.0, 0.36}};
            static const std::vector<OutlineStation> notchC = {
                {0.56, 0.92}, {0.92, 0.9}, {1.0, 0.62}};
            static const std::vector<OutlineStation> notchF = {
                {0.2, 0.42}, {0.45, 0.84}, {0.72, 1.0}, {0.93, 0.86}, {1.0, 0.58}};
            static const std::vector<OutlineStation> clawC = {
                {0.3, 0.16}, {0.68, 1.0}, {1.0, 0.5}};
            static const std::vector<OutlineStation> clawF = {
                {0.18, 0.13}, {0.36, 0.2}, {0.58, 0.88}, {0.8, 1.0}, {1.0, 0.46}};
            static const std::vector<OutlineStation> strapC = {
                {0.55, 1.0}, {1.0, 0.42}};
            static const std::vector<OutlineStation> strapF = {
                {0.24, 0.72}, {0.6, 1.0}, {0.88, 0.8}, {1.0, 0.36}};
            static const std::vector<OutlineStation> pointC = {
                {0.48, 1.0}, {1.0, 0.05}};
            static const std::vector<OutlineStation> pointF = {
                {0.22, 0.72}, {0.45, 1.0}, {0.76, 0.62}, {1.0, 0.05}};
            static const std::vector<OutlineStation> lobeC = {
                {0.12, 0.9}, {0.6, 1.0}, {1.0, 0.36}};
            static const std::vector<OutlineStation> lobeF = {
                {0.06, 0.86}, {0.35, 1.0}, {0.7, 0.92}, {0.9, 0.66}, {1.0, 0.28}};
            static const std::vector<OutlineStation> veilC = {
                {0.3, 0.86}, {0.66, 0.9}, {1.0, 0.12}};
            static const std::vector<OutlineStation> veilF = {
                {0.14, 0.6}, {0.34, 0.96}, {0.6, 1.0}, {0.82, 0.6}, {1.0, 0.06}};
            const char* sname =
                (style != nullptr && *style != '\0') ? style : "round";
            if (same(sname, "round")) return fine ? roundF : roundC;
            if (same(sname, "notch")) return fine ? notchF : notchC;
            if (same(sname, "claw")) return fine ? clawF : clawC;
            if (same(sname, "strap")) return fine ? strapF : strapC;
            if (same(sname, "point")) return fine ? pointF : pointC;
            if (same(sname, "lobe")) return fine ? lobeF : lobeC;
            if (same(sname, "veil")) return fine ? veilF : veilC;
            return fine ? roundF : roundC;
        }

        /* tree-flower-geometry.js buildFlower(). */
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
            math::Color petal = math::Color::fromHex(own != nullptr ? own : "#ffffff");
            if (spec.pale != 0.0) {
                const math::Color white = math::Color::fromHex("#ffffff");
                petal.lerp(white, spec.pale);
            }
            std::vector<math::Color> shades;
            if (spec.shadeCount > 0 && spec.colour != nullptr && same(own, spec.colour)) {
                for (int i = 0; i < spec.shadeCount; i++) {
                    shades.push_back(math::Color::fromHex(spec.shades[i]));
                }
            }
            const math::Color stalk = spec.stalk != nullptr
                                          ? math::Color::fromHex(spec.stalk)
                                          : item.green;
            math::Vec3 out;
            math::Color shade;
            const bool fine = full && (spec.nArray ? spec.n[1] : 1.0) <= 36.0;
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
                                       (o.ribs != 0.0 && rows[j].r > 0.3 ? 1.0 : 0.0));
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
                                          last + static_cast<uint32_t>(i) + 1u, first);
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

            auto stemFull = [&](const math::Vec3& from, const math::Vec3& to,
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
            auto stem = [&](const math::Vec3& from, const math::Vec3& to, double r2) {
                stemFull(from, to, r2, stalk, 3);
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

            auto pedicel = [&](const math::Vec3& from, const math::Vec3& to, int i2) {
                if (full) stemFull(from, to, 7e-3, stalk, 3);
                else filament(from, to, 8e-3, stalk, stalk, i2);
            };

            struct LaminaOpt {
                double glow = 1.0;
                const char* style = "round";
                double wide = 0.42;
                double cup = 0.3;
                double curl = 0.0;
                double fold = 0.18;
                const math::Color* claw = nullptr;
                double clawAt = 0.35;
                const math::Color* colour = nullptr;
                const math::Color* tip = nullptr;
            };

            auto lamina = [&](const math::Vec3& at, const math::Vec3& axis,
                              const math::Vec3& rayVec, double reach,
                              const LaminaOpt& opts) {
                const std::vector<OutlineStation>& rows =
                    outlineStations(opts.style, fine);
                math::Vec3 side;
                side.crossVectors(axis, rayVec);
                math::Color c;
                math::Vec3 pos = at.clone();
                const int cols = fine ? 2 : 1;
                auto paint = [&](double t) -> math::Color {
                    if (opts.colour != nullptr) c.copy(*opts.colour);
                    else c.copy(petal);
                    if (opts.tip != nullptr)
                        c.lerp(*opts.tip, math::jsMax(0.0, (t - 0.5) * 2.0));
                    if (opts.claw != nullptr)
                        c.lerp(*opts.claw,
                               std::pow(math::jsMax(0.0, 1.0 - t / opts.clawAt), 0.7));
                    return c;
                };
                uint32_t last = put(pos, 1, 0.5, 0.0, paint(0.0), 0.86);
                double from = 0.0;
                for (size_t j = 0; j < rows.size(); j++) {
                    const double t = rows[j].t;
                    const double width = rows[j].width;
                    const double angle = opts.cup + opts.curl * (t + from) * 0.5;
                    pos.addScaledVector(rayVec, std::cos(angle) * (t - from) * reach);
                    pos.addScaledVector(axis, std::sin(angle) * (t - from) * reach);
                    const double half = width * opts.wide * reach;
                    const uint32_t first = static_cast<uint32_t>(batch.count);
                    for (int i = 0; i <= cols; i++) {
                        const double x = (2.0 * i) / cols - 1.0;
                        math::Vec3 edge = pos.clone();
                        edge.addScaledVector(side, x * half);
                        const double lift = std::fabs(x) * opts.fold * half;
                        edge.addScaledVector(axis, lift * std::cos(angle));
                        edge.addScaledVector(rayVec, -lift * std::sin(angle));
                        if (same(opts.style, "notch") && j == rows.size() - 1u &&
                            x == 0.0)
                            edge.addScaledVector(rayVec, -0.13 * reach);
                        put(edge, 1, static_cast<double>(i) / cols, t, paint(t),
                            opts.glow * (0.92 + 0.1 * t - (x != 0.0 ? 0.0 : 0.05)));
                    }
                    for (int i = 0; i < cols; i++) {
                        if (j)
                            batch.quad(last + static_cast<uint32_t>(i),
                                       first + static_cast<uint32_t>(i),
                                       first + static_cast<uint32_t>(i) + 1u,
                                       last + static_cast<uint32_t>(i) + 1u);
                        else
                            batch.tri(last, first + static_cast<uint32_t>(i) + 1u,
                                      first + static_cast<uint32_t>(i));
                    }
                    last = first;
                    from = t;
                }
            };

            const char* head = spec.head != nullptr ? spec.head : "one";
            const bool hasEye = spec.eye != nullptr && *spec.eye != '\0';
            math::Color eyeCol;
            if (hasEye) eyeCol = math::Color::fromHex(spec.eye);
            const bool hasBoss = spec.boss != nullptr && *spec.boss != '\0';
            math::Color bossCol;
            if (hasBoss) bossCol = math::Color::fromHex(spec.boss);
            const math::Color antherCol =
                math::Color::fromHex(spec.anther != nullptr ? spec.anther : "#ffc94a");
            const math::Color filaments =
                spec.filament != nullptr ? math::Color::fromHex(spec.filament) : petal;
            const bool antherSet = spec.anther != nullptr && *spec.anther != '\0';

            auto stamens = [&](const math::Vec3& at, const math::Vec3& axis,
                               double reach, int count, double length,
                               double spread) {
                const AcrossFn ray = acrossFn(axis);
                for (int i = 0; i < count; i++) {
                    const double t = std::sqrt((i + 0.5) / static_cast<double>(count));
                    const double a = static_cast<double>(i) * turn;
                    math::Vec3 to = at.clone();
                    to.addScaledVector(axis, reach * length * (1.0 - 0.32 * t * t));
                    to.addScaledVector(ray(a), reach * spread * t);
                    filament(at, to,
                             reach * spec.stamenWidth * (full ? 0.6 : 1.0),
                             filaments, antherCol, i);
                }
            };

            auto pickVal = [&](const double* pair, bool has, double fallback) {
                if (!has) return fallback;
                return full ? pair[1] : pair[0];
            };

            auto rosette = [&](const math::Vec3& at, const math::Vec3& axis,
                               double r, int n, double spin, double cup) {
                const AcrossFn ray = acrossFn(axis);
                const math::Color hubCol = hasEye ? eyeCol : petal;
                const uint32_t hub = put(at, 1, 0.5, 0.0, hubCol, 0.88);
                const double pn = pickVal(spec.n, spec.hasN, 1.0);
                const int step = pn > 9.0 ? 2 : 3;
                const int total = step * n;
                double notch = 0.68;
                if (spec.style != nullptr) {
                    if (same(spec.style, "claw")) notch = 0.34;
                    else if (same(spec.style, "strap")) notch = 0.5;
                }
                const bool marked = spec.marked != nullptr && *spec.marked != '\0';
                math::Color markedCol;
                if (marked) markedCol = math::Color::fromHex(spec.marked);
                static const double steps3[3] = {0.0, 0.24, 0.76};
                for (int i = 0; i < total; i++) {
                    const int k = i % step;
                    const double reach = r * (k ? 1.0 : notch);
                    const double frac = step == 2 ? static_cast<double>(k) / 2.0
                                                  : steps3[k];
                    const double a = spin +
                        (2.0 * math::kPi *
                         (std::floor(static_cast<double>(i) / step) + frac)) /
                            static_cast<double>(n);
                    const math::Color& mark =
                        (marked && k && i < step) ? markedCol : petal;
                    math::Vec3 p = at.clone();
                    p.addScaledVector(ray(a), reach * std::cos(cup));
                    p.addScaledVector(axis, reach * std::sin(cup) * (k ? 1.0 : 0.8));
                    put(p, 1, 0.5, k ? 1.0 : 0.0, mark, k ? 1.0 : 0.92);
                }
                for (int i = 0; i < total; i++) {
                    batch.tri(hub, hub + 1u + static_cast<uint32_t>((i + 1) % total),
                              hub + 1u + static_cast<uint32_t>(i));
                }
            };

            auto flower = [&](const math::Vec3& at, const math::Vec3& axis,
                              double reach, double spin, int i2) {
                if (!shades.empty()) {
                    petal = shades[static_cast<size_t>(i2) % shades.size()];
                }
                const char* kind = spec.kind != nullptr ? spec.kind : "";
                if (same(kind, "open")) {
                    const int petals = static_cast<int>(spec.petals);
                    const bool crowded =
                        !full && !same(head, "one") &&
                        pickVal(spec.n, spec.hasN, 1.0) > 9.0;
                    math::Vec3 at2 = at;
                    if (spec.tube != 0.0 && crowded) {
                        at2.addScaledVector(axis, reach * spec.tube);
                    } else if (spec.tube != 0.0) {
                        const math::Vec3 mouth =
                            at2.clone().addScaledVector(axis, reach * spec.tube);
                        const math::Color tubeCol =
                            spec.tubeColour != nullptr
                                ? math::Color::fromHex(spec.tubeColour)
                                : petal;
                        LatheOpt o;
                        o.radius = reach * (spec.hasBore ? spec.bore : 0.09);
                        o.half = reach * spec.tube;
                        o.panel = 1;
                        const std::vector<LatheRow> rows{{0.0, 0.4}, {1.0, 1.0}};
                        lathe(at2, axis, rows, full ? 7 : 3, tubeCol, petal, o);
                        at2 = mouth;
                    }
                    const AcrossFn ray = acrossFn(axis);
                    const bool rounded = spec.style == nullptr ||
                                         same(spec.style, "round") ||
                                         same(spec.style, "notch") ||
                                         same(spec.style, "claw");
                    const bool simple =
                        !full && !same(head, "one") && (crowded || rounded);
                    const int whorls =
                        spec.hasWhorls ? static_cast<int>(spec.whorls) : 1;
                    if (simple) {
                        for (int k = 0; k < whorls; k++) {
                            rosette(at2, axis, reach * (1.0 - 0.35 * k),
                                    std::min(petals, 6), spin + k,
                                    spec.cup + 0.5 * k);
                        }
                    } else {
                        for (int k = 0; k < whorls; k++) {
                            const double s = 1.0 - 0.17 * k;
                            for (int i = 0; i < petals; i++) {
                                const double a = spin +
                                    ((static_cast<double>(i) +
                                      0.5 * static_cast<double>(k)) *
                                     2.0 * math::kPi) /
                                        static_cast<double>(petals);
                                const math::Vec3 dirVec = ray(a);
                                LaminaOpt opts;
                                opts.style = spec.style != nullptr ? spec.style : "round";
                                opts.wide = spec.hasWide ? spec.wide : 0.42;
                                opts.cup = spec.cup + 0.42 * k +
                                           0.07 * std::sin(i * 5.0 + spin);
                                opts.curl = spec.curl;
                                opts.fold = spec.fold;
                                opts.clawAt = spec.hasClawAt ? spec.clawAt : 0.35;
                                opts.claw = hasEye ? &eyeCol : nullptr;
                                math::Color markedCol;
                                const bool marked =
                                    i == 0 && spec.marked != nullptr &&
                                    *spec.marked != '\0';
                                if (marked) {
                                    markedCol = math::Color::fromHex(spec.marked);
                                    opts.colour = &markedCol;
                                }
                                lamina(at2, axis, dirVec,
                                       reach * s *
                                           (1.0 + 0.05 * std::sin(i * 7.0 + spin)),
                                       opts);
                            }
                        }
                    }
                    if (hasBoss) {
                        LatheOpt o;
                        o.radius = reach * spec.bossSize;
                        o.half = reach *
                                 (spec.hasBossHeight ? spec.bossHeight : spec.bossSize);
                        math::Vec3 bAt = at2.clone();
                        bAt.addScaledVector(axis, reach * spec.bossAt);
                        lathe(bAt, axis, latheRows("ball"), full ? 7 : 4, bossCol,
                              bossCol, o);
                    }
                    if (spec.hasStamens) {
                        const int count = static_cast<int>(
                            pickVal(spec.stamens, true, 0.0));
                        stamens(at2, axis, reach, count, spec.stamen,
                                spec.stamenSpread);
                    }
                    return;
                }
                if (same(kind, "bell")) {
                    if (!full && spec.frill != 0.0) {
                        rosette(at, axis, reach * spec.frill, 5, spin, 0.35);
                        return;
                    }
                    int sides = 15;
                    if (!full) {
                        if (spec.hasSides)
                            sides = static_cast<int>(full ? spec.sides[1]
                                                          : spec.sides[0]);
                        else if (spec.hasAround) sides = static_cast<int>(spec.around);
                        else sides = 5;
                    }
                    const double longVal = spec.hasLong ? spec.bellLong : 2.0;
                    const double lip = spec.hasLip ? spec.lip : 1.0;
                    const double throat = spec.hasThroat ? spec.throat : 0.6;
                    const double waist = spec.hasWaist ? spec.waist : 0.4;
                    std::vector<LatheRow> rows;
                    if (full) {
                        rows = {{0.0, 0.24},
                                {0.3, waist},
                                {0.72, throat},
                                {0.93, math::mix(throat, lip, 0.8)},
                                {spec.reflex ? 0.9 : 1.0, lip}};
                    } else if (spec.hasSides) {
                        rows = {{0.0, 0.3}, {1.0, lip}};
                    } else {
                        rows = {{0.0, 0.3}, {0.62, throat}, {1.0, lip}};
                    }
                    LatheOpt o;
                    o.radius = reach;
                    o.half = reach * longVal;
                    o.ribs = 5.0;
                    o.rib = full ? 0.12 : 0.0;
                    o.panel = 1;
                    o.spin = spin;
                    if (spec.hasEyeReach) o.blend = spec.eyeReach;
                    lathe(at, axis, rows, sides, hasEye ? eyeCol : petal, petal, o);
                    if (full && (!spec.hasLobes || spec.lobes != 0.0)) {
                        const AcrossFn ray = acrossFn(axis);
                        for (int i = 0; i < 5; i++) {
                            const double a = spin + (i * 2.0 * math::kPi) / 5.0;
                            math::Vec3 lobeAt = at.clone();
                            lobeAt.addScaledVector(axis, reach * longVal * 0.96);
                            lobeAt.addScaledVector(ray(a), reach * lip * 0.84);
                            LaminaOpt opts;
                            opts.style = "lobe";
                            opts.wide = 0.72;
                            opts.cup = spec.hasLobeCup ? spec.lobeCup : 0.15;
                            opts.curl = -0.5;
                            opts.fold = 0.3;
                            opts.glow = 1.2;
                            lamina(lobeAt, axis, ray(a),
                                   reach * (spec.hasLobe ? spec.lobe : 0.75), opts);
                        }
                    }
                    if (hasBoss) {
                        LatheOpt bo;
                        bo.radius = reach * 0.24;
                        bo.half = reach * 0.5;
                        math::Vec3 bAt = at.clone();
                        bAt.addScaledVector(axis, reach * longVal * 0.86);
                        lathe(bAt, axis, latheRows("ball"), 4, bossCol, bossCol, bo);
                    }
                    return;
                }
                if (same(kind, "sabre")) {
                    const AcrossFn ray = acrossFn(axis);
                    const math::Color brown = math::Color::fromHex("#6d4a30");
                    math::Color c = brown;
                    c.lerp(petal, spec.hasCalyx ? spec.calyx : 0.35);
                    LatheOpt o;
                    o.radius = reach * 0.085;
                    o.half = reach * 0.24;
                    o.panel = 0;
                    const std::vector<LatheRow> rows{{0.0, 0.5}, {1.0, 1.0}};
                    lathe(at, axis, rows, full ? 6 : 3, c, c, o);
                    math::Vec3 lAt = at.clone();
                    lAt.addScaledVector(axis, reach * 0.18);
                    LaminaOpt opts;
                    opts.style = "strap";
                    opts.wide = spec.hasWide ? spec.wide : 0.17;
                    opts.cup = 0.12;
                    opts.curl = -(spec.hasArch ? spec.arch : 0.55);
                    opts.fold = 0.95;
                    lamina(lAt, ray(spin), axis, reach * 0.86, opts);
                    if (full && spec.show) {
                        for (int i = 0; i < 4; i++) {
                            math::Vec3 from = at.clone();
                            from.addScaledVector(axis, reach * 0.2);
                            math::Vec3 to = at.clone();
                            to.addScaledVector(axis, reach * (0.86 + 0.05 * i));
                            to.addScaledVector(ray(spin), -reach * 0.05 * i);
                            filament(from, to, reach * 0.013, petal, antherCol, i);
                        }
                    }
                    return;
                }
                if (same(kind, "pea")) {
                    const AcrossFn ray = acrossFn(axis);
                    const math::Vec3 upward = ray(spin);
                    if (full) {
                        LatheOpt o;
                        o.radius = reach * 0.17;
                        o.half = reach * 0.22;
                        o.panel = 0;
                        lathe(at, axis, latheRows("drop"), 5, stalk, stalk, o);
                    }
                    const double wide = spec.hasWide ? spec.wide : 0.52;
                    LaminaOpt banner;
                    banner.style = "notch";
                    banner.wide = wide;
                    banner.cup = 0.75;
                    banner.curl = -0.35;
                    banner.fold = 0.24;
                    banner.claw = hasEye ? &eyeCol : nullptr;
                    banner.clawAt = 0.45;
                    lamina(at, axis, upward, reach * 0.86, banner);
                    const math::Color keel = petal;
                    LaminaOpt keelOpt;
                    keelOpt.style = "point";
                    keelOpt.wide = 0.3;
                    keelOpt.cup = -0.2;
                    keelOpt.curl = 0.45;
                    keelOpt.fold = 1.05;
                    keelOpt.colour = &keel;
                    lamina(at, upward, axis, reach * 0.74, keelOpt);
                    if (full) {
                        for (double s : {-1.0, 1.0}) {
                            LaminaOpt wing;
                            wing.style = "round";
                            wing.wide = 0.34;
                            wing.cup = 0.95;
                            wing.fold = 0.3;
                            wing.colour = &keel;
                            lamina(at, axis, ray(spin + s * 1.9), reach * 0.66, wing);
                        }
                    }
                    return;
                }
                if (same(kind, "lipped")) {
                    const AcrossFn ray = acrossFn(axis);
                    const math::Vec3 mouth =
                        at.clone().addScaledVector(axis, reach * 0.42);
                    LatheOpt o;
                    o.radius = reach * 0.13;
                    o.half = reach * 0.42;
                    o.panel = 1;
                    const std::vector<LatheRow> rows{{0.0, 0.5}, {1.0, 1.0}};
                    lathe(at, axis, rows, full ? 7 : 3, stalk, petal, o);
                    LaminaOpt hood;
                    hood.style = "strap";
                    hood.wide = 0.24;
                    hood.cup = 0.35;
                    hood.curl = -1.1;
                    hood.fold = 0.6;
                    lamina(mouth, ray(spin), axis, reach * 0.62, hood);
                    const int shiftCount = full ? 3 : 1;
                    static const double fullShifts[3] = {-0.62, 0.0, 0.62};
                    for (int si = 0; si < shiftCount; si++) {
                        const double s = full ? fullShifts[si] : 0.0;
                        LaminaOpt lips;
                        lips.style = "lobe";
                        lips.wide = full ? 0.26 : 0.46;
                        lips.cup = 0.35;
                        lips.curl = -0.9;
                        lips.fold = -0.2;
                        lips.claw = hasEye ? &eyeCol : nullptr;
                        lips.clawAt = 0.6;
                        lamina(mouth, axis, ray(spin + math::kPi + s),
                               reach * (s != 0.0 ? 0.55 : 0.68), lips);
                    }
                    return;
                }
                if (same(kind, "floret")) {
                    const int petals = static_cast<int>(spec.petals);
                    const AcrossFn ray = acrossFn(axis);
                    if (full) {
                        for (int i = 0; i < petals; i++) {
                            LaminaOpt opts;
                            opts.style = spec.style != nullptr ? spec.style : "round";
                            opts.wide = spec.hasWide ? spec.wide : 0.42;
                            opts.cup = spec.cup;
                            opts.curl = spec.curl;
                            opts.fold = spec.fold;
                            opts.clawAt =
                                spec.hasClawAt ? spec.clawAt : 0.35;
                            opts.claw = hasEye ? &eyeCol : nullptr;
                            lamina(at, axis,
                                   ray(spin + (2.0 * math::kPi * i) / petals),
                                   reach, opts);
                        }
                        if (hasBoss) {
                            LatheOpt bo;
                            bo.radius = reach * 0.24;
                            bo.half = reach * 0.24;
                            lathe(at, axis, latheRows("ball"), 4, bossCol, bossCol, bo);
                        }
                        return;
                    }
                    const uint32_t hub = put(at, 1, 0.5, 0.0,
                                             hasEye ? eyeCol : petal, 0.9);
                    if (spec.hasRays && spec.rays != 0.0) {
                        for (int i = 0; i < petals; i++) {
                            const double a = spin + (2.0 * math::kPi * i) / petals;
                            for (double s : {-1.0, 1.0}) {
                                math::Vec3 p = at.clone();
                                p.addScaledVector(ray(a + s * spec.rays), reach);
                                p.addScaledVector(
                                    axis, reach * (0.2 + 0.1 * std::sin(i * 4.0)));
                                put(p, 1, 0.5 + 0.4 * s, 0.9, petal);
                            }
                            batch.tri(hub, hub + 1u + 2u * static_cast<uint32_t>(i),
                                      hub + 2u + 2u * static_cast<uint32_t>(i));
                        }
                        if (hasBoss) {
                            const uint32_t q = static_cast<uint32_t>(batch.count);
                            const double bossSize =
                                spec.hasBossSize ? spec.bossSize : 0.3;
                            for (int i = 0; i < 4; i++) {
                                math::Vec3 p = at.clone();
                                p.addScaledVector(
                                    ray(spin + (math::kPi * i) / 2.0),
                                    reach * bossSize);
                                p.addScaledVector(axis, reach * 0.17);
                                put(p, 3, i / 4.0, 0.5, bossCol);
                            }
                            batch.quad(q, q + 1u, q + 2u, q + 3u);
                        }
                        return;
                    }
                    const int m = std::min(petals, 5);
                    for (int i = 0; i < m; i++) {
                        math::Vec3 p = at.clone();
                        p.addScaledVector(
                            ray(spin + (2.0 * math::kPi * i) / m),
                            reach * (1.0 + 0.12 * std::cos(i * 9.0)));
                        p.addScaledVector(
                            axis, reach * 0.24 * (1.0 + std::sin(i * 4.0)));
                        put(p, 1, i / static_cast<double>(m), 0.8, petal);
                    }
                    for (int i = 0; i < m; i++) {
                        batch.tri(hub, hub + 1u + static_cast<uint32_t>(i),
                                  hub + 1u +
                                      static_cast<uint32_t>((i + 1) % m));
                    }
                    return;
                }
                if (same(kind, "puff")) {
                    const AcrossFn ray = acrossFn(axis);
                    const int count = static_cast<int>(
                        pickVal(spec.hairs, spec.hasHairs, 24.0));
                    const double cover = spec.hasHairCover ? spec.hairCover : 1.0;
                    const math::Color tipCol = antherSet ? antherCol : petal;
                    for (int i = 0; i < count; i++) {
                        const double z =
                            1.0 - ((2.0 * i + 1.0) / static_cast<double>(count)) *
                                      cover;
                        const double a = spin + static_cast<double>(i) * turn;
                        math::Vec3 way = ray(a);
                        way.multiplyScalar(std::sqrt(math::jsMax(0.0, 1.0 - z * z)));
                        way.addScaledVector(axis, z);
                        const double core = spec.core != 0.0 ? spec.core : 0.1;
                        math::Vec3 foot = at.clone();
                        foot.addScaledVector(way, reach * core * 0.8);
                        math::Vec3 tipPos = at.clone();
                        tipPos.addScaledVector(
                            way, reach * (0.93 + 0.09 * std::sin(i * 13.0)));
                        filament(foot, tipPos,
                                 reach * (spec.hair != 0.0 ? spec.hair : 0.05) *
                                     (full ? 0.62 : 1.0),
                                 filaments, tipCol, i);
                    }
                    if (spec.core != 0.0 && (full || !spec.airy)) {
                        LatheOpt o;
                        o.radius = reach * spec.core;
                        o.half = reach * spec.core;
                        o.panel = spec.round ? 1 : 3;
                        const math::Color& coreCol = hasBoss ? bossCol : petal;
                        const char* shape = (spec.round || full) ? "sphere" : "ball";
                        lathe(at, axis, latheRows(shape),
                              full ? 10 : (spec.round ? 8 : 5), coreCol, coreCol, o);
                    }
                    return;
                }
                if (same(kind, "fruit")) {
                    const char* profileName =
                        spec.profile != nullptr ? spec.profile : "ball";
                    math::Color deep = petal;
                    deep.multiplyScalar(spec.shade != 0.0 ? spec.shade : 0.82);
                    const double ribs = spec.hasRibs ? spec.ribs : 0.0;
                    const bool bead =
                        !full && same(profileName, "ball") &&
                        pickVal(spec.n, spec.hasN, 1.0) > 9.0;
                    int sides = full ? 12 : 5;
                    if (spec.hasSides) {
                        sides = static_cast<int>(full ? spec.sides[1]
                                                      : spec.sides[0]);
                    }
                    LatheOpt o;
                    o.radius = reach * (spec.girth != 0.0 ? spec.girth : 1.0);
                    o.half = reach;
                    o.ribs = ribs;
                    o.rib = ribs != 0.0
                                ? (spec.hasRib ? spec.rib : 0.12)
                                : 0.0;
                    o.spin = spin;
                    o.panel = 3;
                    lathe(at, axis, latheRows(bead ? "bead" : profileName), sides,
                          deep, petal, o);
                    if (hasBoss) {
                        LatheOpt bo;
                        const double bossSize =
                            spec.hasBossSize ? spec.bossSize : 0.2;
                        bo.radius = reach * bossSize;
                        bo.half = reach * bossSize;
                        math::Vec3 bAt = at.clone();
                        bAt.addScaledVector(axis, reach);
                        lathe(bAt, axis, latheRows("ball"), full ? 6 : 3, bossCol,
                              bossCol, bo);
                    }
                    return;
                }
                if (same(kind, "veil")) {
                    const AcrossFn ray = acrossFn(axis);
                    for (int i = 0; i < 2; i++) {
                        const double s = i == 0 ? 1.0 : 0.72;
                        LaminaOpt opts;
                        opts.style = "veil";
                        opts.wide = 0.44;
                        opts.cup = 0.45;
                        opts.curl = 1.25;
                        opts.fold = -0.3;
                        opts.tip = &petal;
                        lamina(at, axis, ray(spin + i * math::kPi), reach * s, opts);
                    }
                    const math::Color& bcol = hasBoss ? bossCol : petal;
                    LatheOpt bo;
                    bo.radius = reach * 0.13;
                    bo.half = reach * 0.14;
                    math::Vec3 bAt = at.clone();
                    bAt.addScaledVector(axis, reach * 0.16);
                    lathe(bAt, axis, latheRows("ball"), full ? 9 : 5, bcol, bcol, bo);
                    return;
                }
            };

            const double nVal = pickVal(spec.n, spec.hasN, 1.0);
            const int n = static_cast<int>(std::ceil(nVal));
            const double r = spec.hasF ? spec.f : 0.4;
            const bool twigs = full || nVal < 8.0;
            if (same(head, "one")) {
                const double stemZ = spec.hasStem ? spec.stem : 0.2;
                const math::Vec3 at{0.0, 0.0, stemZ};
                if (!spec.hasStem || spec.stem != 0.0) {
                    stem(math::Vec3{0.0, 0.0, 0.0}, at,
                         spec.hasStemWidth ? spec.stemWidth : 0.016);
                }
                flower(at, math::Vec3{0.0, 0.0, 1.0}, r, item.phase, 0);
                return;
            }
            if (same(head, "ball") || same(head, "flat")) {
                const bool flat = same(head, "flat");
                const double stemZ = spec.hasStem ? spec.stem : 0.3;
                const math::Vec3 hub{0.0, 0.0, stemZ};
                const double reach = spec.hasR ? spec.r : 0.3;
                stem(math::Vec3{0.0, 0.0, 0.0}, hub,
                     spec.hasStemWidth ? spec.stemWidth : 0.014);
                if (spec.sepals != nullptr && *spec.sepals != '\0') {
                    const AcrossFn ray = acrossFn(math::Vec3{0.0, 0.0, 1.0});
                    const math::Color sepalsCol = math::Color::fromHex(spec.sepals);
                    for (int i = 0; i < 5; i++) {
                        LaminaOpt opts;
                        opts.style = "round";
                        opts.wide = 0.42;
                        opts.cup = 0.25;
                        opts.colour = &sepalsCol;
                        math::Vec3 sAt = hub.clone();
                        sAt.addScaledVector(math::Vec3{0.0, 0.0, 1.0}, -0.02);
                        lamina(sAt, math::Vec3{0.0, 0.0, 1.0}, ray(i * 1.2566),
                               reach * 1.7, opts);
                    }
                }
                for (int i = 0; i < n; i++) {
                    const double t = (i + 0.5) / static_cast<double>(n);
                    const double a = static_cast<double>(i) * turn + item.phase;
                    math::Vec3 at;
                    math::Vec3 axis;
                    if (flat) {
                        const double q = std::sqrt(t);
                        const double rise = spec.hasRise ? spec.rise : 0.3;
                        at = {reach * q * std::cos(a), reach * q * std::sin(a),
                              hub.z + rise * (1.0 - 0.42 * q * q) +
                                  0.02 * std::sin(i * 11.0)};
                        axis = {0.5 * q * std::cos(a), 0.5 * q * std::sin(a), 1.0};
                        axis.normalize();
                    } else {
                        const double cover = spec.hasCover ? spec.cover : 0.8;
                        const double z = 1.0 - 2.0 * t * cover;
                        const double q = std::sqrt(math::jsMax(0.0, 1.0 - z * z));
                        axis = {q * std::cos(a), q * std::sin(a), z};
                        at = hub.clone().addScaledVector(
                            axis, reach * (1.0 + 0.1 * std::sin(i * 17.0)));
                    }
                    if (twigs) pedicel(hub, at, i);
                    flower(at, axis,
                           r * (0.94 + 0.1 * std::cos(i * 5.0)), i * 1.9, i);
                }
                return;
            }
            if (same(head, "mop")) {
                const double stemZ = spec.hasStem ? spec.stem : 0.2;
                const math::Vec3 hub{0.0, 0.0, stemZ};
                stem(math::Vec3{0.0, 0.0, 0.0}, hub,
                     spec.hasStemWidth ? spec.stemWidth : 0.03);
                const math::Vec3 fall{-u.y, -w.y, -dir.y};
                const double steps = full ? (spec.hasSteps ? spec.steps : 12.0)
                                          : (spec.hasCoarse ? spec.coarse : 4.0);
                const int sides = spec.berries != 0.0 ? 3 : (full ? 6 : 4);
                const double thick = spec.hasF ? spec.f : 0.03;
                for (int i = 0; i < n; i++) {
                    const double a = static_cast<double>(i) * turn + item.phase;
                    const double q =
                        std::sqrt((i + 0.5) / static_cast<double>(n));
                    math::Vec3 way{q * std::cos(a), q * std::sin(a), 1.15 - q};
                    way.normalize();
                    const double longFinger =
                        (spec.hasR ? spec.r : 0.7) *
                        (0.78 + 0.22 * std::sin(i * 5.0 + item.phase));
                    math::Vec3 at = hub.clone();
                    const math::Color armBase =
                        !shades.empty()
                            ? shades[static_cast<size_t>(i) % shades.size()]
                            : petal;
                    const double sag = spec.hasSag ? spec.sag : 1.0;
                    uint32_t last = 0;
                    bool hasLast = false;
                    math::Color armCol;
                    for (int j = 0; j <= static_cast<int>(steps); j++) {
                        const double t = j / steps;
                        if (j) {
                            way.addScaledVector(fall, sag / steps);
                            way.normalize();
                            at.addScaledVector(way, longFinger / steps);
                        }
                        const AcrossFn ray = acrossFn(way);
                        const double rr =
                            thick *
                            (j == static_cast<int>(steps)
                                 ? 0.2
                                 : (j ? 1.0 : 0.55) *
                                       ((j % 2 || spec.berries != 0.0)
                                            ? 1.0
                                            : (full ? 0.6 : 0.9)) *
                                       (1.0 - 0.3 * t));
                        armCol.copy(armBase);
                        armCol.lerp(stalk, spec.berries != 0.0
                                              ? 1.0
                                              : (j ? 0.0 : 0.8));
                        if (spec.berries != 0.0 && j) {
                            const double size =
                                spec.berries *
                                (0.8 + 0.4 * std::fabs(std::sin(i * 7.0 + j * 3.0)));
                            math::Vec3 berryAt = at.clone();
                            berryAt.addScaledVector(ray(j * 2.4 + i),
                                                    thick + size * 0.8);
                            const math::Color berryCol =
                                !shades.empty()
                                    ? shades[(static_cast<size_t>(i) * 3u +
                                              static_cast<size_t>(j) *
                                                  static_cast<size_t>(j)) %
                                             shades.size()]
                                    : petal;
                            LatheOpt bo;
                            bo.radius = size;
                            bo.half = size;
                            lathe(berryAt, way.clone(),
                                  latheRows(full ? "star" : "bead"),
                                  full ? 6 : 3, berryCol, berryCol, bo);
                        }
                        const uint32_t first = static_cast<uint32_t>(batch.count);
                        for (int k = 0; k <= sides; k++) {
                            math::Vec3 p = at.clone();
                            p.addScaledVector(
                                ray((2.0 * math::kPi * k) / sides + j), rr);
                            put(p, 3, static_cast<double>(k) / sides, t, armCol,
                                (j + k) % 2 ? 1.08 : 0.82);
                        }
                        if (j && hasLast) {
                            for (int k = 0; k < sides; k++) {
                                batch.quad(last + static_cast<uint32_t>(k),
                                           last + static_cast<uint32_t>(k) + 1u,
                                           first + static_cast<uint32_t>(k) + 1u,
                                           first + static_cast<uint32_t>(k));
                            }
                        }
                        last = first;
                        hasLast = true;
                    }
                }
                return;
            }
            const double z0 = spec.hasFrom ? spec.from : 0.2;
            const bool cone = same(head, "cone");
            const double reach = spec.hasR ? spec.r : 0.1;
            stem(math::Vec3{0.0, 0.0, 0.0},
                 math::Vec3{0.0, 0.0, spec.hasEnd ? spec.end : 0.96},
                 spec.hasStemWidth ? spec.stemWidth : 0.014);
            if (spec.solid != nullptr && *spec.solid != '\0') {
                const math::Vec3 mid{0.0, 0.0, (z0 + 1.0) / 2.0};
                const math::Vec3 upAxis{0.0, 0.0, 1.0};
                const char* c0 = spec.core0 != nullptr ? spec.core0 : own;
                const char* c1 = spec.core1 != nullptr ? spec.core1 : own;
                const math::Color low = math::Color::fromHex(c0);
                const math::Color high = math::Color::fromHex(c1);
                LatheOpt o;
                o.radius = reach;
                o.half = (1.0 - z0) / 2.0;
                lathe(mid, upAxis, latheRows(spec.solid), full ? 14 : 7, low, high, o);
            }
            const double leanBase = spec.hasLean ? spec.lean : 0.4;
            const double leanTip = spec.hasLeanTip
                                       ? spec.leanTip
                                       : (spec.hasLean ? spec.lean : 0.4);
            for (int i = 0; i < n; i++) {
                const double t = (i + 0.5) / static_cast<double>(n);
                const double a = static_cast<double>(i) * turn + item.phase;
                const double z =
                    math::mix(z0, 1.0, cone ? 1.0 - std::sqrt(1.0 - t) * 0.98 : t);
                const double near =
                    cone
                        ? (1.0 - (z - z0) / (1.0 - z0)) *
                              (0.45 +
                               0.55 * std::sqrt(std::fmod(i * 0.618, 1.0)))
                        : 1.0 - (spec.hasTaper ? spec.taper : 0.35) * t;
                const double q = reach * near;
                const double lean = math::mix(leanBase, leanTip, t);
                const math::Vec3 at{q * std::cos(a), q * std::sin(a), z};
                const math::Vec3 axis{std::cos(lean) * std::cos(a),
                                      std::cos(lean) * std::sin(a),
                                      std::sin(lean)};
                if (twigs && q > 0.03 &&
                    (spec.solid == nullptr || *spec.solid == '\0')) {
                    pedicel(math::Vec3{0.0, 0.0, math::jsMax(0.0, z - q * 0.5)}, at, i);
                }
                const double rr =
                    r * (cone ? 1.0
                              : 1.0 - (spec.hasShrink ? spec.shrink : 0.35) * t);
                const double spinVal = spec.hasSpin ? spec.spin
                                                    : static_cast<double>(i) * 1.9;
                flower(at, axis, rr, spinVal, i);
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
            FlowerSpec spec = profile.flower;
            fillFlowerExtra(p.species, spec);
            const uint32_t n = out.n;
            const uint32_t side = n / 2u;
            const FlowerSpan span = flowerSpan(spec, p);
            std::vector<float> depth(static_cast<size_t>(side) * side);
            const double tilt =
                spec.hasTilt
                    ? spec.tilt
                    : ((spec.head == nullptr || same(spec.head, "one")) ? 0.95
                                                                         : 0.35);
            for (uint32_t tile = 0; tile < 2u; tile++) {
                FlowerSketch sketch;
                FlowerItem item;
                item.base = math::Vec3{0.0, 0.0, 0.0};
                item.dir = math::Vec3{0.0, 0.0, 1.0};
                item.len = span.unit;
                item.green =
                    math::Color::fromHex(p.leaf != nullptr ? p.leaf : "#ffffff");
                item.tint = math::Color::fromHex("#ffffff");
                item.phase = spec.face + static_cast<double>(tile) * 1.3;
                buildFlower(sketch, spec, p, item, true);
                const double s = std::sin(tilt);
                const double c = std::cos(tilt);
                const int count = sketch.count;
                std::vector<float> xs(static_cast<size_t>(count));
                std::vector<float> ys(static_cast<size_t>(count));
                std::vector<float> zs(static_cast<size_t>(count));
                double low = 0.0, high = 0.01, wide = 0.01;
                double mean[3] = {0.0, 0.0, 0.0};
                for (int i = 0; i < count; i++) {
                    const double px = sketch.pos[static_cast<size_t>(i) * 3u];
                    const double py = sketch.pos[static_cast<size_t>(i) * 3u + 1u];
                    const double pz = sketch.pos[static_cast<size_t>(i) * 3u + 2u];
                    xs[static_cast<size_t>(i)] = static_cast<float>(px);
                    ys[static_cast<size_t>(i)] = static_cast<float>(pz * c - py * s);
                    zs[static_cast<size_t>(i)] = static_cast<float>(pz * s + py * c);
                    low = math::jsMin(low, static_cast<double>(ys[static_cast<size_t>(i)]));
                    high = math::jsMax(high, static_cast<double>(ys[static_cast<size_t>(i)]));
                    wide = math::jsMax(wide, std::fabs(px));
                    for (int k = 0; k < 3; k++) {
                        mean[k] += sketch.tint[static_cast<size_t>(i) * 3u +
                                               static_cast<size_t>(k)] /
                                   static_cast<double>(count);
                    }
                }
                wide = math::jsMax(wide, span.width * 0.98);
                double front = -1e9;
                for (float zf : zs) front = math::jsMax(front, static_cast<double>(zf));
                double back = front - 1e-3;
                for (float zf : zs)
                    back = math::jsMin(back, static_cast<double>(zf));
                const double pxScale =
                    (static_cast<double>(side) - 6.0) / (2.0 * wide);
                const double pyScale =
                    (static_cast<double>(side) - 6.0) / (high - low);
                for (int i = 0; i < count; i++) {
                    xs[static_cast<size_t>(i)] = static_cast<float>(
                        side / 2.0 + static_cast<double>(xs[static_cast<size_t>(i)]) * pxScale);
                    ys[static_cast<size_t>(i)] = static_cast<float>(
                        3.0 + (static_cast<double>(ys[static_cast<size_t>(i)]) - low) * pyScale);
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
                    const double xa = xs[a], xb = xs[b], xd = xs[d];
                    const double ya = ys[a], yb = ys[b], yd = ys[d];
                    const double za = zs[a], zb = zs[b], zd = zs[d];
                    const double area =
                        (xb - xa) * (yd - ya) - (xd - xa) * (yb - ya);
                    if (std::fabs(area) < 1e-6) continue;
                    const double steep =
                        std::hypot(zb - za, zd - za) * pxScale;
                    const double light =
                        0.6 + 0.36 / (1.0 + 1.4 * steep / (std::sqrt(std::fabs(area)) + 1.0)) +
                        0.08 * rand();
                    const double minX = math::jsMin(xa, math::jsMin(xb, xd));
                    const double maxX = math::jsMax(xa, math::jsMax(xb, xd));
                    const double minY = math::jsMin(ya, math::jsMin(yb, yd));
                    const double maxY = math::jsMax(ya, math::jsMax(yb, yd));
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
                                ((xb - x) * (yd - y) - (xd - x) * (yb - y)) / area;
                            const double f =
                                ((xd - x) * (ya - y) - (xa - x) * (yd - y)) / area;
                            const double g = 1.0 - e - f;
                            if (e < -0.02 || f < -0.02 || g < -0.02) continue;
                            const double z = e * za + f * zb + g * zd;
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
                            if (std::getenv("FL_DBG") != nullptr &&
                                same(p.species, "Cherry Bloom") && tile == 0 &&
                                x == 15 && y == 10) {
                                std::printf("CDBG t=%d z=%.17g light=%.17g tone=%.17g %.17g %.17g e=%.17g f=%.17g g=%.17g\n",
                                            t, z, light, tone.r, tone.g, tone.b, e, f, g);
                            }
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

    FlowerMeasure measureFlower(const Recipe& p, const Profile& profile) {
        FlowerSpec spec = profile.flower;
        fillFlowerExtra(p.species, spec);
        const FlowerSpan span = flowerSpan(spec, p);
        FlowerMeasure out;
        out.unit = span.unit;
        out.high = span.high;
        out.width = span.width;
        return out;
    }

    void debugFlowerSketch(const Recipe& p, const Profile& profile, int tile,
                           std::vector<double>& pos, std::vector<uint32_t>& idx,
                           std::vector<double>& tint) {
        FlowerSpec spec = profile.flower;
        fillFlowerExtra(p.species, spec);
        const FlowerSpan span = flowerSpan(spec, p);
        FlowerSketch sketch;
        FlowerItem item;
        item.base = math::Vec3{0.0, 0.0, 0.0};
        item.dir = math::Vec3{0.0, 0.0, 1.0};
        item.len = span.unit;
        item.green = math::Color::fromHex(p.leaf != nullptr ? p.leaf : "#ffffff");
        item.tint = math::Color::fromHex("#ffffff");
        item.phase = spec.face + static_cast<double>(tile) * 1.3;
        buildFlower(sketch, spec, p, item, true);
        pos = sketch.pos;
        idx = sketch.idx;
        tint = sketch.tint;
    }

}  // namespace engine::proctree::detail

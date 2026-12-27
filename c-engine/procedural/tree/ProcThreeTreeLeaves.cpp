#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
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
            if (same(kind, "horopito")) {
                const double s = x * side;
                const double wave =
                    0.62 * markBlotches(s * 3.1 + 7.0, f * 5.2 + 3.0 * variant, 1.0) +
                    0.38 * markBlotches(s * 8.0, f * 13.0, 5.0 + variant);
                const double rim = sat((x / math::jsMax(0.05, outline) - 0.62) * 2.4);
                const double share = variant % 2 ? 0.11 : -0.12;
                m.amount = 0.92 * sat((wave + 0.36 * rim + share - 0.68) * 7.0);
                m.tint[0] = 0.72;
                m.tint[1] = 0.13;
                m.tint[2] = 0.17;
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
                m.amount = 0.55 * std::exp(-rib * reach * 46.0) * sat(1.3 - reach);
                m.tint[0] = 0.76;
                m.tint[1] = 0.82;
                m.tint[2] = 0.44;
            } else if (same(kind, "slim")) {
                const double edge =
                    0.5 * std::pow(std::sin(math::kPi * math::jsMin(1.0, 0.04 + 0.96 * f)),
                                   0.62) *
                    (0.8 + 0.36 * f);
                m.alpha = (f > 0.0 && f < 1.0 && x < math::jsMax(edge, 0.03)) ? 1.0 : 0.0;
                m.amount = math::jsMax(0.5 * std::exp(-x * 60.0),
                                       variant == 3 ? 0.4 * sat(1.6 * f - 0.7) : 0.0);
                m.tint[0] = 0.78;
                m.tint[1] = 0.68;
                m.tint[2] = 0.34;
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
                m.amount = 0.5 * std::exp(-x * 34.0);
                m.tint[0] = 0.78;
                m.tint[1] = 0.82;
                m.tint[2] = 0.62;
            }
            if (f <= 0.01 && !same(kind, "slim")) m.alpha = alpha;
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

            SprayStamp(MapBuffers& o, double w, double len, JsRandom& r,
                       double li, double so)
                : out(o), width(w), length(len), light(li), soft(so), rand(r),
                  n(o.n), side(o.n / 2u), offset(o.n / 2u),
                  span(2.0 * 0.42) {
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
                    stem ? std::max(0.6 / side, length * 0.018 * 1.0 * stemVal)
                         : len * (tile ? 0.5 : width);
                const double shade = stem ? 0.68 : light + 0.36 * rand();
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
                    1, static_cast<int>(std::floor((y + std::min(0.0, dy) - radius - sag) *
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
                                stem ? static_cast<double>(out.albedo[static_cast<size_t>(src) * 4u + c])
                                     : static_cast<double>(out.albedo[static_cast<size_t>(src) * 4u + c]);
                            out.albedo[static_cast<size_t>(dst) * 4u + c] = clamp8(base * shade);
                            out.orm[static_cast<size_t>(dst) * 4u + c] =
                                out.orm[static_cast<size_t>(src) * 4u + c];
                        }
                        out.albedo[static_cast<size_t>(dst) * 4u + 3u] =
                            static_cast<uint8_t>(alpha);
                        out.height[dst] =
                            stem ? 0.04f : f32(static_cast<double>(out.height[src]) * length);
                    }
                }
            }
        };

        void paintGumSprayTwigs(const Recipe& p, const Profile& profile, uint32_t seed,
                                MapBuffers& out) {
            if (!profile.twigs.has_value() || *profile.twigs <= 0.0) return;
            if (p.leafForm != LeafForm::Native) return;
            const double scale = *profile.twigs;
            const double width = profile.width.value_or(0.0);
            const double length = 1.0 / scale;
            JsRandom rand(seed + 419u);
            SprayStamp stamp(out, width, length, rand, 0.78, 0.4);
            auto leaf = [&](double x, double y, double dx, double dy) {
                stamp(x, y, dx * 0.16, dy * 0.16, 0.7, 0, 0.0);
                stamp(x, y, dx, dy, 0.0, 0, 0.0);
            };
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

        /* maps.js paintLeaves(). */
        void paintLeavesImpl(const Recipe& p, const Profile& profileIn,
                             NoiseSource& noise, uint32_t seed,
                             const double tint[3], MapBuffers& out) {
            Profile profile = profileIn;
            if (const PlantRecord* extraRec = plantRecordFind("profileExtra", p.species)) {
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
                        const double maxWidth =
                            0.18 * profile.fingerWidth.value_or(1.0) *
                            std::pow(2.0 / half, 0.65) *
                            std::pow(std::sin(math::kPi * sat(along)), 0.89) *
                            (0.86 + along * 0.22);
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
                    if (same(form, "cordate") ||
                        (!(mixed && variant >= 2) && p.shape == Shape::Redbud)) {
                        const bool pointedHeart =
                            same(blade, "Eastern Redbud") ||
                            same(blade, "Small-leaved Lime");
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
                        const double sinus = 0.035 + 0.203 * std::exp(-x * 6.0);
                        alpha = stem || (f > sinus && f < 1.0 && rad < rim) ? 1.0 : 0.0;
                        vein = rib + 0.68 * std::exp(-std::fabs(std::sin(5.0 * a)) * rad *
                                                     30.0) +
                               0.2 * std::exp(-network * 9.0);
                    }
                    const bool flower3 = mixed && variant >= 2;
                    const bool plume = p.shape == Shape::Brush || p.shape == Shape::Silk;
                    const bool flameShape =
                        p.shape == Shape::Flame || p.shape == Shape::Silk;
                    if (organShape == Shape::Bloom && flower3) {
                        const bool hasBracts =
                            profile.bracts.has_value() && *profile.bracts != 0.0;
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
                        } else if (berryFlag) {
                            const double dy = (f - 0.54) * 2.19;
                            const double rad = std::hypot(signedVal, dy);
                            double rim = 0.932;
                            if (same(p.species, "Indian Gooseberry")) {
                                rim = 0.52 + 0.014 * std::cos(f * 22.0);
                            } else if (same(p.species, "Surinam Cherry")) {
                                rim = 0.86 + 0.046 * std::cos(f * 36.0);
                            } else if (!extra && p.shape == Shape::Apple) {
                                rim = 0.955 - 0.16 * std::exp(-x * 8.0) +
                                      0.075 * std::sin(f * 6.0);
                            }
                            alpha = stem || (v > 0.0 && v < 1.0 && rad < rim) ? 1.0
                                                                               : 0.0;
                            vein = 1.32 * sat(1.0 - rad * rad) + 0.22 * grain;
                        } else if (variant == 3 &&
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
                        } else {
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
                            alpha = stem || (f > 0.0 && f < 1.0 && rad < rim) ? 1.0
                                                                                   : 0.0;
                            vein =
                                0.48 * std::exp(-std::fabs(std::sin(wave * 0.5)) * rad *
                                               39.0) +
                                0.23 * std::exp(-std::fabs(std::sin(angle * count * 4.0)) *
                                               rad * 8.0);
                            t = 0.31 * sat(rad * 1.45);
                        }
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
                        const double splitTip = p.splitTip;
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
                    double value =
                        0.82 + 0.18 * f + mottle + 0.226 * vein - 0.25 * freckles;
                    if (berryFlag && flower3) {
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
                    const size_t idx = static_cast<size_t>(i2) * 4u;
                    const bool bractsTruthy =
                        profile.bracts.has_value() && *profile.bracts != 0.0;
                    const bool pendantBloom = same(shrubBloom, "pendant");
                    const bool bellsBloom = same(shrubBloom, "bells");
                    const bool trumpetsBloom = same(shrubBloom, "trumpets");
                    for (int c = 0; c < 3; c++) {
                        double colour = mix(tint[c], tipTint[c], t);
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
                            if (ulmo) {
                                /* pollen colour is handled by the organ tile path */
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
                        if (hasMark) {
                            colour = mix(colour, markResult.tint[c], markResult.amount) *
                                     markResult.light;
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
            paintGumSprayTwigs(p, profile, seed, out);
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

            auto lamina = [&](const math::Vec3& at, const math::Vec3& axis,
                              const math::Vec3& rayVec, double reach,
                              double styleWide, double cupVal, double foldVal,
                              double curlVal, double glowVal,
                              const math::Color* ownPtr, const math::Color* clawPtr,
                              double clawAtVal, bool notchRef) {
                /* outlines.round[fine] (full specs measure/paint fine petals) */
                static const std::vector<LatheRow> roundFine = {
                    {0.2, 0.44}, {0.45, 0.88}, {0.7, 1.0}, {0.9, 0.78}, {1.0, 0.36}};
                const std::vector<LatheRow>& rows = roundFine;
                math::Vec3 side;
                side.crossVectors(axis, rayVec);
                math::Color c;
                math::Vec3 pos = at.clone();
                const int cols = 2;
                auto paint = [&](double t) -> math::Color {
                    if (ownPtr != nullptr) c.copy(*ownPtr);
                    else c.copy(petal2);
                    if (clawPtr != nullptr) {
                        c.lerp(*clawPtr,
                               std::pow(math::jsMax(0.0, 1.0 - t / clawAtVal), 0.7));
                    }
                    return c;
                };
                uint32_t last = put(pos, 1, 0.5, 0.0, paint(0.0), 0.86);
                double from = 0.0;
                for (size_t j = 0; j < rows.size(); j++) {
                    const double t = rows[j].z;
                    const double width = rows[j].r;
                    const double angle = cupVal + curlVal * (t + from) * 0.5;
                    pos.addScaledVector(rayVec,
                                        std::cos(angle) * (t - from) * reach);
                    pos.addScaledVector(axis,
                                        std::sin(angle) * (t - from) * reach);
                    const double half = width * styleWide * reach;
                    const uint32_t first = static_cast<uint32_t>(batch.count);
                    for (int i = 0; i <= cols; i++) {
                        const double x = (2.0 * i) / cols - 1.0;
                        math::Vec3 edge = pos.clone();
                        edge.addScaledVector(side, x * half);
                        const double lift = std::fabs(x) * foldVal * half;
                        edge.addScaledVector(axis, lift * std::cos(angle));
                        edge.addScaledVector(rayVec, -lift * std::sin(angle));
                        if (notchRef && j == rows.size() - 1u && x == 0.0)
                            edge.addScaledVector(rayVec, -0.13 * reach);
                        put(edge, 1, static_cast<double>(i) / cols, t, paint(t),
                            glowVal * (0.92 + 0.1 * t - (x != 0.0 ? 0.0 : 0.05)));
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

            auto stamens = [&](const math::Vec3& at, const math::Vec3& axis,
                               double reach, int count, double length,
                               double spread) {
                const AcrossFn ray = acrossFn(axis);
                const math::Color antherCol =
                    math::Color::fromHex(spec.anther != nullptr ? spec.anther : "#ffc94a");
                const math::Color filCol =
                    spec.filament != nullptr ? math::Color::fromHex(spec.filament) : petal2;
                for (int i = 0; i < count; i++) {
                    const double t = std::sqrt((i + 0.5) / static_cast<double>(count));
                    const double a = static_cast<double>(i) * turn;
                    math::Vec3 to = at.clone();
                    to.addScaledVector(axis, reach * length * (1.0 - 0.32 * t * t));
                    to.addScaledVector(ray(a), reach * spread * t);
                    filament(at, to,
                             reach * spec.stamenWidth * (full ? 0.6 : 1.0),
                             filCol, antherCol, i);
                }
            };

            auto flower3 = [&](const math::Vec3& at, const math::Vec3& axis,
                               double reach, double spin, int i2) {
                if (!shades2.empty()) {
                    petal2 = shades2[static_cast<size_t>(i2) % shades2.size()];
                }
                if (same(spec.kind, "open")) {
                    const int petals = static_cast<int>(spec.petals);
                    const AcrossFn ray = acrossFn(axis);
                    const double cupBase = spec.cup;
                    const double wide = spec.wide;
                    const double fold = spec.fold;
                    const int whorls = spec.hasWhorls ? static_cast<int>(spec.whorls) : 1;
                    const bool hasEye = spec.eye != nullptr;
                    math::Color eyeCol =
                        math::Color::fromHex(spec.eye != nullptr ? spec.eye : "#ffffff");
                    for (int k = 0; k < whorls; k++) {
                        const double s = 1.0 - 0.17 * k;
                        for (int i = 0; i < petals; i++) {
                            const double a = spin +
                                ((static_cast<double>(i) + 0.5 * static_cast<double>(k)) *
                                 2.0 * math::kPi) /
                                    static_cast<double>(petals);
                            const math::Vec3 dirVec = ray(a);
                            const double cupVal =
                                cupBase + 0.42 * k + 0.07 * std::sin(i * 5.0 + spin);
                            const math::Color* ownPtr = nullptr;
                            math::Color markedCol;
                            if (i == 0 && spec.marked != nullptr) {
                                markedCol = math::Color::fromHex(spec.marked);
                                ownPtr = &markedCol;
                            }
                            lamina(at, axis, dirVec,
                                   reach * s * (1.0 + 0.05 * std::sin(i * 7.0 + spin)),
                                   wide, cupVal, fold, 0.0, 1.0, ownPtr,
                                   hasEye ? &eyeCol : nullptr, 0.35, false);
                        }
                    }
                    if (spec.boss != nullptr) {
                        const math::Color bossCol = math::Color::fromHex(spec.boss);
                        math::Vec3 bAt = at.clone();
                        bAt.addScaledVector(axis, reach * spec.bossAt);
                        const double bSize = spec.bossSize;
                        LatheOpt o;
                        o.radius = reach * bSize;
                        o.half = reach * (spec.hasBossHeight ? spec.bossHeight : bSize);
                        lathe(bAt, axis, latheRows("ball"), full ? 7 : 4, bossCol,
                              bossCol, o);
                    }
                    if (spec.hasStamens) {
                        const int count = static_cast<int>(
                            spec.stamens[full ? 1 : 0]);
                        stamens(at, axis, reach, count, spec.stamen,
                                spec.stamenSpread);
                    }
                    return;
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
            if (same(head, "flat")) {
                const double stemZ = spec.stem != 0.0 ? spec.stem : 0.3;
                const math::Vec3 hub{0.0, 0.0, stemZ};
                const double reach = spec.r != 0.0 ? spec.r : 0.3;
                stem(math::Vec3{0.0, 0.0, 0.0}, hub,
                     spec.stemWidth != 0.0 ? spec.stemWidth : 0.014, stalk2, 3);
                const int n = spec.hasN ? static_cast<int>(spec.n[1]) : 1;
                const double f = spec.f != 0.0 ? spec.f : 0.4;
                const double rise = spec.hasRise ? spec.rise : 0.3;
                for (int i = 0; i < n; i++) {
                    const double t = (i + 0.5) / static_cast<double>(n);
                    const double a = static_cast<double>(i) * turn + item.phase;
                    const double q = std::sqrt(t);
                    const math::Vec3 at{reach * q * std::cos(a),
                                        reach * q * std::sin(a),
                                        hub.z + rise * (1.0 - 0.42 * q * q) +
                                            0.02 * std::sin(i * 11.0)};
                    math::Vec3 axis{0.5 * q * std::cos(a), 0.5 * q * std::sin(a), 1.0};
                    axis.normalize();
                    const bool twigs = full || n < 8;
                    if (twigs) pedicel(hub, at, i);
                    flower3(at, axis, f * (0.94 + 0.1 * std::cos(i * 5.0)),
                            static_cast<double>(i) * 1.9, i);
                }
                return;
            }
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
            FlowerSpec spec = profile.flower;
            fillFlowerExtra(p.species, spec);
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

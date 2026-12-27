#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace engine::proctree::detail {
    namespace {
        inline bool strIs(const char* s, const char* name) {
            return s && std::strcmp(s, name) == 0;
        }
        inline double sat(double x) { return math::jsMax(0.0, math::jsMin(1.0, x)); }
        inline double clamp(double x) { return math::jsMax(0.0, math::jsMin(1.0, x)); }
        inline double edge(double x, double k) {
            const double t = clamp(1.0 - std::fabs(x) * k);
            return t * t;
        }

        /* maps.js normal pass (wood/leaf factor) and bakeCavities(). */
        void normalPass(MapBuffers& m, double factor) {
            const uint32_t n = m.n;
            for (uint32_t j = 0, i = 0; j < n; j++) {
                for (uint32_t x = 0; x < n; x++, i++) {
                    const double dx =
                        (static_cast<double>(m.height[j * n + ((x + n - 1u) % n)]) -
                         static_cast<double>(m.height[j * n + ((x + 1u) % n)])) *
                        static_cast<double>(n) * factor;
                    const double dy =
                        (static_cast<double>(m.height[((j + n - 1u) % n) * n + x]) -
                         static_cast<double>(m.height[((j + 1u) % n) * n + x])) *
                        static_cast<double>(n) * factor;
                    const double f = 127.0 / math::hypot3(dx, dy, 1.0);
                    const size_t l = static_cast<size_t>(i) * 4u;
                    m.normal[l] = clamp8(128.0 + dx * f);
                    m.normal[l + 1u] = clamp8(128.0 + dy * f);
                    m.normal[l + 2u] = clamp8(128.0 + f);
                    m.normal[l + 3u] = 255;
                }
            }
        }

        void bakeCavities(MapBuffers& m) {
            const uint32_t n = m.n;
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
                        occlusion += sat(((near - h) * static_cast<double>(n) * 0.013) /
                                         static_cast<double>(d)) *
                                     0.22;
                    }
                    const size_t l = static_cast<size_t>(i) * 4u;
                    m.orm[l] = clamp8(static_cast<double>(m.orm[l]) * (1.0 - occlusion));
                }
            }
        }

        struct ToneTable {
            double cobbles[8][3];
            double stops[5][3];
            double chert[3][5];
        };

        const ToneTable& toneTable() {
            static const ToneTable table = [] {
                ToneTable t{};
                const char* cobbleHex[8] = {"#7b7a78", "#b5a68e", "#8d5a45", "#d9d0bd",
                                            "#55504d", "#a98a66", "#9a9c98", "#c2a58c"};
                const char* stopHex[5] = {"#4a3630", "#8a4a37", "#b5825c", "#8d8480", "#e6d6bd"};
                for (int i = 0; i < 8; i++) math::rgbFromHex(cobbleHex[i], t.cobbles[i]);
                for (int i = 0; i < 5; i++) math::rgbFromHex(stopHex[i], t.stops[i]);
                for (int c = 0; c < 3; c++)
                    for (int i = 0; i < 5; i++) t.chert[c][i] = t.stops[i][c];
                return t;
            }();
            return table;
        }

        double ramp(const double* stops, int count, double t) {
            const double q = clamp(t) * static_cast<double>(count - 1);
            const int i = static_cast<int>(
                math::jsMin(static_cast<double>(count - 2), std::floor(q)));
            return math::mix(stops[i], stops[i + 1], q - i);
        }

        /* Jittered, variable-radius inclusions. */
        double stoneCells(const StoneField& field, double x, double y, double z, double f) {
            x *= f;
            y *= f;
            z *= f;
            double best = 0.0;
            const double fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
            for (int i = 0; i < 8; i++) {
                const double a = fx + static_cast<double>(i & 1);
                const double b = fy + static_cast<double>((i >> 1) & 1);
                const double c = fz + static_cast<double>(i >> 2);
                const double dx = x - a - 0.29 * field.lattice(a, b, c);
                const double dy = y - b - 0.29 * field.lattice(a + 31.0, b, c);
                const double dz = z - c - 0.29 * field.lattice(a, b - 11.0, c);
                const double r = 0.35 + 0.15 * field.lattice(a, b, c + 71.0);
                best = math::jsMax(best, 1.0 - (dx * dx + dy * dy + dz * dz) / (r * r));
            }
            return best;
        }

        struct PebbleHit {
            double dome = 0.0;
            double id = 0.0;
            double hue = 0.0;
        };

        /* Rounded pebbles packed against each other. */
        void stonePebbles(const StoneField& field,
                          double x,
                          double y,
                          double z,
                          double f,
                          PebbleHit& out) {
            x *= f;
            y *= f;
            z *= f;
            double best = -1.0;
            const double fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
            for (int i = 0; i < 27; i++) {
                const double a = fx - 1.0 + static_cast<double>(i % 3);
                const double b = fy - 1.0 + static_cast<double>((i / 3) % 3);
                const double c = fz - 1.0 + static_cast<double>(i / 9);
                const double dx = x - a - 0.5 - 0.42 * field.lattice(a, b, c);
                const double dy = y - b - 0.5 - 0.42 * field.lattice(a + 31.0, b, c);
                const double dz = z - c - 0.5 - 0.42 * field.lattice(a, b - 11.0, c);
                const double r = 0.54 + 0.24 * field.lattice(a, b, c + 71.0);
                const double dome = 1.0 - (dx * dx + dy * dy + dz * dz) / (r * r);
                if (dome > best) {
                    best = dome;
                    out.id = field.lattice(a + 7.0, b + 3.0, c);
                    out.hue = field.lattice(a, b + 17.0, c + 5.0);
                }
            }
            out.dome = best;
        }

    }  // namespace

    // rocks/material.js paintStone()
    void paintStone(const Recipe& p, uint32_t seed, const double tint[3], MapBuffers& out) {
        StoneField field(p, seed);
        const uint32_t n = out.n;
        double mineral[3] = {0.0, 0.0, 0.0};
        math::rgbFromHex(p.mineral ? p.mineral : "#ffffff", mineral);
        const bool polished = strIs(p.variant, "polished");
        const double gritIn = p.grain.value_or(1.0);
        const double freq = math::jsMin(158.0, static_cast<double>(n) * 0.103) * gritIn;
        const double smoothness = std::pow(p.roundness.value_or(0.0), 3.0);
        /* Shipped rock recipes are fragments, never formations: shaped=false. */
        const double wear = strIs(p.variant, "worn") ? 0.64 : polished ? 0.19 : 1.0;
        const double level = static_cast<double>(seed % 311u) * 0.37;
        (void)level;
        math::Vec3 d;
        StoneSample s;
        PebbleHit stone;
        const ToneTable& tones = toneTable();
        double tone[3] = {0.0, 0.0, 0.0};

        for (uint32_t j = 0, i = 0; j < n; j++) {
            for (uint32_t k = 0; k < n; k++, i++) {
                const double u = (3.0 * (static_cast<double>(k) + 0.5)) / static_cast<double>(n);
                const double v = (2.0 * (static_cast<double>(j) + 0.5)) / static_cast<double>(n);
                const double fu = std::floor(u), fv = std::floor(v);
                stoneProject(static_cast<int>(fu) + 3 * static_cast<int>(fv),
                             (u - fu - 0.5) / (0.5 - kStoneInset),
                             (v - fv - 0.5) / (0.5 - kStoneInset),
                             d);
                field.sample(d, s);

                const double x = s.x, y = s.y, z = s.z;
                const double warp = s.warp, band = s.band, bed = s.bed, macro = s.macro;
                const double lip = s.lip, cut = s.cut, crack = s.crack, pit = s.pit;
                const double grain = field.noise(x, y, z, freq);
                const double chips = field.noise(x, y, z, 32.0 * gritIn);
                const double wash = field.noise(x + warp, y, z, 7.0);
                const double fine = field.noise(x, y, z, freq * 2.16);
                const double vein = x * 0.87 - y * 0.49 + z * 0.38 + warp * 1.46 +
                                    wash * 0.046 + chips * 0.014;
                const double dust =
                    field.noise(x + 5.6, y + warp, z, 2.98) + 0.44 * wash + 0.21 * chips +
                    0.14 * grain;
                double inclusion = 0.0;
                double shade = 0.96 + 0.115 * macro + 0.11 * wash + 0.078 * chips +
                               0.1 * grain + 0.075 * fine;
                double cavity = pit * 0.47 + p.pores.value_or(0.0) * clamp((-chips - 0.36) * 3.2);
                double texture = 0.0;
                double gloss = 0.0;
                bool hasTone = false;

                const char* pattern = p.pattern ? p.pattern : "";
                if (strIs(pattern, "granite") || strIs(pattern, "diorite")) {
                    const double fleck = 0.27 * chips + 0.88 * grain + 0.56 * fine;
                    const double feldspar = clamp((fleck - 0.13 + 0.24 * wash) * 3.1);
                    const double mica = clamp((-fleck - 0.41 - 0.16 * macro) * 4.8);
                    inclusion = 0.49 * feldspar + 0.19 * clamp(dust + 0.1);
                    shade *= 1.0 - mica * (strIs(pattern, "diorite") ? 0.48 : 0.4);
                    gloss = 0.18 * feldspar + 0.23 * mica;
                    texture = 0.019 * feldspar - 0.021 * mica;
                } else if (strIs(pattern, "column")) {
                    inclusion = edge(vein, 43.0) * 0.55 + 0.18 * clamp(dust);
                    texture = 0.026 * field.noise(x, y * 0.12, z, 27.0);
                } else if (strIs(pattern, "strata") || strIs(pattern, "iron") ||
                           strIs(pattern, "slate") || strIs(pattern, "folds") ||
                           strIs(pattern, "schist")) {
                    const bool slate = strIs(pattern, "slate");
                    const bool folded = strIs(pattern, "folds");
                    const bool scree = strIs(p.species, "Alpine Scree");
                    const double layers =
                        p.layers.value_or(0.0) * (scree ? 0.22 : 1.0);
                    const double line =
                        bed + 0.011 * wash + 0.004 * chips + 0.002 * grain;
                    const double lamina =
                        field.noise(0.73, line, 2.72, slate ? 68.0 : folded ? 17.0 : 32.0);
                    const double thin = field.noise(0.4, line, 3.57, 92.0);
                    const double ribbon = 0.6 * band + 0.39 * lamina + 0.21 * thin;
                    inclusion = layers * clamp(0.23 + ribbon + 0.11 * dust) *
                                (slate ? 0.36 : folded ? 0.9 : 0.56);
                    if (strIs(pattern, "schist")) {
                        inclusion = math::jsMax(inclusion, clamp(1.37 - std::fabs(vein) * 19.0));
                    }
                    shade += layers * (0.11 * ribbon + 0.085 * thin - 0.09 * lip);
                    if (scree) {
                        shade *= 1.3;
                        const double mineralMix = 0.5 * clamp(inclusion);
                        tone[0] = math::mix(tint[0] * 0.95, mineral[0], mineralMix);
                        tone[1] = math::mix(tint[1], mineral[1], mineralMix);
                        tone[2] = math::mix(tint[2] * 1.06, mineral[2], mineralMix);
                        hasTone = true;
                    }
                    texture = layers * (0.045 * ribbon + 0.027 * thin - 0.083 * lip);
                    gloss = strIs(pattern, "schist") ? clamp(grain * 2.0) * 0.32
                                                     : 0.075 * inclusion;
                } else if (strIs(pattern, "chert")) {
                    const double line =
                        0.62 * x + 0.7 * y + 0.34 * z + 0.5 * warp + 0.012 * wash;
                    const double q = line * 9.0 + 0.8 * field.noise(0.3, line, 1.1, 3.0);
                    const double iFloor = std::floor(q);
                    const double f = clamp((q - iFloor) * 9.0);
                    const auto pick = [&field](double k) {
                        return 0.5 + 0.5 * field.lattice(k, 3.0, 7.0);
                    };
                    const double from = pick(iFloor - 1.0);
                    const double to = pick(iFloor);
                    const double t = from + (to - from) * f;
                    tone[0] = ramp(tones.chert[0], 5, t);
                    tone[1] = ramp(tones.chert[1], 5, t);
                    tone[2] = ramp(tones.chert[2], 5, t);
                    hasTone = true;
                    shade = 0.97 + 0.05 * wash + 0.03 * field.noise(0.4, line, 3.57, 62.0) +
                            0.02 * grain;
                    cavity = 0.0;
                    texture = 0.012 * wash;
                    gloss = 0.08;
                } else if (strIs(pattern, "lava") || strIs(pattern, "pumice")) {
                    const double hole = stoneCells(field, x + warp * 0.17, y, z,
                                                   strIs(pattern, "lava") ? 8.1 : 14.0);
                    const double rim = clamp(1.0 - std::fabs(hole - 0.2) * 5.0);
                    cavity = p.pores.value_or(0.0) *
                             (hole * 0.92 + clamp((grain - 0.29) * 3.7) * 0.56 +
                              0.36 * pit + 0.32 * cavity);
                    texture = 0.058 * rim - 0.12 * hole;
                    shade += 0.095 * rim;
                    inclusion = clamp((wash + 0.6 * macro) * 0.52);
                } else if (strIs(pattern, "karst")) {
                    inclusion = clamp(macro + wash * 0.66 + 0.14) * 0.58;
                    shade -= 0.18 * edge(vein + wash * 0.16, 13.0);
                    texture = -0.054 * edge(dust, 4.0);
                } else if (strIs(pattern, "clasts")) {
                    const double wx = x + 0.05 * warp;
                    const double wz = z + 0.004 * chips;
                    stonePebbles(field, wx, y * 1.25, wz, 4.1, stone);
                    const bool big = stone.dome > 0.05;
                    if (!big) stonePebbles(field, wx + 3.0, y * 1.2, wz, 10.5, stone);
                    const double dome = stone.dome;
                    const double pebble = clamp((dome - 0.04) * 11.0);
                    const int cobble = static_cast<int>(
                        math::jsMin(7.0, std::floor((0.5 + 0.4999 * stone.id) * 8.0)));
                    for (int c = 0; c < 3; c++) {
                        tone[c] = math::mix(
                            tint[c] * 0.86,
                            tones.cobbles[cobble][c] *
                                (0.92 + 0.2 * stone.hue + 0.1 * wash + 0.12 * grain),
                            pebble);
                    }
                    hasTone = true;
                    shade = 0.99 + 0.05 * grain + 0.07 * chips * (1.0 - pebble);
                    texture = (big ? 0.5 : 0.24) * std::sqrt(math::jsMax(0.0, dome)) - 0.06 +
                              0.05 * chips * (1.0 - pebble);
                    cavity = 0.3 * clamp(1.0 - std::fabs(dome - 0.03) * 16.0);
                    gloss = 0.14 * pebble;
                } else if (strIs(pattern, "marble") || strIs(pattern, "serpentine")) {
                    const double seams = field.noise(x + warp, y, z, 2.06) + warp * 0.89 +
                                         wash * 0.17 + chips * 0.047;
                    inclusion = 0.33 * edge(seams, 3.0) + 0.49 * edge(seams, 22.0) +
                                0.4 * edge(seams + wash * 0.29, 34.0);
                    shade = 0.95 + 0.073 * wash + 0.035 * chips + 0.038 * grain +
                            0.065 * macro;
                    texture = -0.047 * inclusion;
                } else if (strIs(pattern, "river")) {
                    inclusion = clamp(1.5 -
                                      std::fabs(bed + 0.23 * x - 0.07 + wash * 0.019 +
                                                chips * 0.005) *
                                          63.0) *
                                (0.6 + 0.27 * macro);
                } else if (strIs(pattern, "glass")) {
                    inclusion = 0.12 * clamp(band + 0.4) + 0.14 * clamp(s.ripple);
                    shade = 1.0 + 0.09 * wash + 0.07 * macro + 0.16 * s.ripple +
                            0.7 * clamp(1.0 - s.dish * 26.0);
                    texture = 0.5 * s.ripple;
                    gloss = 0.14;
                } else if (strIs(pattern, "quartz")) {
                    inclusion = clamp(0.23 + wash * 0.39 + grain * 0.18) +
                                0.42 * edge(vein, 6.0);
                } else if (strIs(pattern, "flint")) {
                    inclusion = clamp((macro + wash * 0.28 - 0.16) * 8.0);
                    gloss = -0.28 * inclusion;
                }

                const double colony = field.noise(x + 4.0, y, z, 4.9) + 0.29 * chips +
                                      0.24 * grain + 0.16 * fine + 0.23 * d.y;
                const double bloom = clamp((colony - 0.28) * 7.0) * p.lichen;
                const double rim = clamp(1.0 - std::fabs(colony - 0.38) * 11.0) * bloom;
                const double stain = clamp(dust + 0.05 + 0.39 * cut - 0.19 * y);
                const double occlusion =
                    clamp(wear * (0.29 * cut + 0.63 * crack + 0.19 * lip + 0.52 * cavity));
                const double rough =
                    (1.0 - 0.72 * smoothness) * (strIs(pattern, "glass") ? 0.14 : 1.0);
                const double h = clamp(
                    0.55 + wear * p.relief.value_or(0.0) * rough *
                               (texture + grain * 0.031 + fine * 0.017 + chips * 0.042 +
                                wash * 0.044 - 0.14 * cut - 0.16 * crack - 0.23 * cavity +
                                0.075 * bloom + 0.04 * rim));
                out.height[i] = f32(h);
                const size_t l = static_cast<size_t>(i) * 4u;
                const double herb[3] = {0.53, 0.55, 0.35};
                for (int c = 0; c < 3; c++) {
                    const double matrix =
                        hasTone ? tone[c] : math::mix(tint[c], mineral[c], clamp(inclusion));
                    const double oxide =
                        matrix * (1.0 - (hasTone ? 0.3 : 1.0) * stain * (0.057 + 0.056 * c));
                    const double colour =
                        math::mix(oxide,
                                  herb[c] * (0.99 + 0.38 * chips + 0.21 * fine + 0.5 * rim),
                                  bloom);
                    out.albedo[l + c] = clamp8(255.0 * colour * shade * (1.0 - occlusion * 0.73));
                }
                out.albedo[l + 3] = 255;
                out.orm[l] = clamp8(255.0 * (1.0 - occlusion));
                out.orm[l + 1] = clamp8(
                    255.0 * clamp((polished ? 0.42 : 1.0) *
                                  math::jsMax(0.12, p.roughness - gloss + grain * 0.095 +
                                                        0.18 * bloom + 0.22 * cavity)));
                out.orm[l + 2] = 0;
                out.orm[l + 3] = clamp8(255.0 * h);
            }
        }
    }

    // maps.js bakeCavities() + generateMaps() (rock branch)
    void generateRockMaps(const Recipe& p, uint32_t seed, Variant& out) {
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
        paintStone(p, seed, tint, m);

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
                    occlusion += sat(((near - h) * static_cast<double>(n) * 0.013) /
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
        /* generateMaps(recipe, 'leaf') early-returns the 1×1 white map for rock */
        out.leafWidth = 1;
        out.leafHeight = 1;
        out.leafRgba = {255, 255, 255, 255};
    }

    /* maps.js generateMaps() for tree/shrub recipes. */
    void generateTreeMaps(const Recipe& p,
                          const Profile& profile,
                          uint32_t seed,
                          Variant& out) {
        const uint32_t barkN = static_cast<uint32_t>(
            p.barkResolution != 0.0 ? p.barkResolution
                                    : (p.resolution != 0.0 ? p.resolution : 128.0));
        const uint32_t leafN = static_cast<uint32_t>(
            p.resolution != 0.0 ? p.resolution : 128.0);
        NoiseSource field(seed + 13u);

        MapBuffers bark;
        bark.n = barkN;
        bark.height.assign(static_cast<size_t>(barkN) * barkN, 0.0f);
        bark.albedo.assign(static_cast<size_t>(barkN) * barkN * 4u, 0);
        bark.normal.assign(static_cast<size_t>(barkN) * barkN * 4u, 0);
        bark.orm.assign(static_cast<size_t>(barkN) * barkN * 4u, 0);
        double tintBark[3] = {1.0, 1.0, 1.0};
        math::rgbFromHex(p.matrix ? p.matrix : p.bark, tintBark);
        paintBark(p, field, seed, tintBark, bark);
        normalPass(bark, 0.008);
        bakeCavities(bark);
        out.barkWidth = barkN;
        out.barkHeight = barkN;
        out.barkRgba = std::move(bark.albedo);

        MapBuffers leaf;
        leaf.n = leafN;
        leaf.height.assign(static_cast<size_t>(leafN) * leafN, 0.0f);
        leaf.albedo.assign(static_cast<size_t>(leafN) * leafN * 4u, 0);
        leaf.normal.assign(static_cast<size_t>(leafN) * leafN * 4u, 0);
        leaf.orm.assign(static_cast<size_t>(leafN) * leafN * 4u, 0);
        double tintLeaf[3] = {1.0, 1.0, 1.0};
        math::rgbFromHex(p.matrix ? p.matrix : p.leaf, tintLeaf);
        paintLeaves(p, profile, field, seed, tintLeaf, leaf);
        paintFlowers(p, profile, seed, leaf);
        normalPass(leaf, 0.009);
        for (size_t i = 0; i < leaf.height.size(); i++) {
            leaf.orm[i * 4u + 3u] = clamp8(255.0 * sat(static_cast<double>(leaf.height[i])));
        }
        if (fruitPatch(p, profile)) paintFruitPatch(leaf);
        out.leafWidth = leafN;
        out.leafHeight = leafN;
        out.leafRgba = std::move(leaf.albedo);
    }

}  // namespace engine::proctree::detail

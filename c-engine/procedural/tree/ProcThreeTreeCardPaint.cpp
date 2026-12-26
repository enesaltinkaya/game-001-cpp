#include "procedural/tree/ProcThreeTreeInternal.h"

#include "procedural/tree/ProcThreeTreeNoise.h"
#include "procedural/tree/ProcThreeTreeRandom.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        using Rgb = std::array<double, 3>;

        inline bool strIs(const char* a, const char* b) {
            return a && b && std::strcmp(a, b) == 0;
        }
        inline double sat(double x) { return math::jsMax(0.0, math::jsMin(1.0, x)); }
        inline double clamp(double x) { return math::jsMax(0.0, math::jsMin(1.0, x)); }

        /* plants/paint.js rgb(): byte triple parsed from a '#rrggbb' string. */
        Rgb rgbHex(const char* hex) {
            Rgb out{0.0, 0.0, 0.0};
            if (!hex) return out;
            const char* s = hex;
            if (*s == '#') s++;
            for (int c = 0; c < 3; c++) {
                int v = 0;
                for (int k = 0; k < 2; k++) {
                    const char ch = s[c * 2 + k];
                    if (ch == '\0') break;
                    int d = 0;
                    if (ch >= '0' && ch <= '9') d = ch - '0';
                    else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
                    else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
                    v = v * 16 + d;
                }
                out[c] = static_cast<double>(v);
            }
            return out;
        }
        Rgb mixRgb(const Rgb& a, const Rgb& b, double t) {
            return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t,
                    a[2] + (b[2] - a[2]) * t};
        }
        Rgb litRgb(const Rgb& a, double t) { return {a[0] * t, a[1] * t, a[2] * t}; }

        // ── plants/paint.js painter() ────────────────────────────────────────

        struct Brush {
            MapBuffers& out;
            uint32_t cell;
            uint32_t x0;
            uint32_t y0;
            double roughness;

            Brush(MapBuffers& out_, uint32_t id, double roughness_)
                : out(out_),
                  cell(out_.n / 2u),
                  x0((id % 2u) * cell),
                  y0((id >> 1u) * cell),
                  roughness(roughness_) {}

            void stroke(double x,
                        double y,
                        double u,
                        double v,
                        double r,
                        double s,
                        const Rgb& c,
                        const Rgb& tip) {
                const double cellD = static_cast<double>(cell);
                x *= cellD;
                y *= cellD;
                u *= cellD;
                v *= cellD;
                r *= cellD;
                s *= cellD;
                const double dx = u - x, dy = v - y;
                const double len0 = dx * dx + dy * dy;
                const double len = len0 != 0.0 ? len0 : 1.0;
                const double margin = math::jsMax(r, s) + 1.0;
                const double xa = math::jsMax(
                    1.0, std::floor(math::jsMin(x, u) - margin));
                const double xb = math::jsMin(
                    cellD - 2.0, std::ceil(math::jsMax(x, u) + margin));
                const double ya = math::jsMax(
                    1.0, std::floor(math::jsMin(y, v) - margin));
                const double yb = math::jsMin(
                    cellD - 2.0, std::ceil(math::jsMax(y, v) + margin));
                const int xStart = static_cast<int>(xa), xEnd = static_cast<int>(xb);
                const int yStart = static_cast<int>(ya), yEnd = static_cast<int>(yb);
                for (int j = yStart; j <= yEnd; j++) {
                    for (int i = xStart; i <= xEnd; i++) {
                        const double a = i + 0.5 - x, b = j + 0.5 - y;
                        const double t = clamp((a * dx + b * dy) / len);
                        const double w = math::jsMax(0.48, r + (s - r) * t);
                        const double dist = std::hypot(a - dx * t, b - dy * t);
                        const double alpha = clamp(w + 0.5 - dist);
                        if (!(alpha > 0.0)) continue;
                        const size_t pixel =
                            static_cast<size_t>(y0 + static_cast<uint32_t>(j)) * out.n +
                            x0 + static_cast<uint32_t>(i);
                        const size_t k = 4u * pixel;
                        const double ridge = clamp(1.0 - dist / w);
                        const double light =
                            0.85 + 0.19 * ridge + 0.07 * t +
                            0.043 * std::sin(75.0 * i + 123.0 * j);
                        const double total =
                            alpha + ((1.0 - alpha) * out.albedo[k + 3]) / 255.0;
                        for (int l = 0; l < 3; l++) {
                            const double value =
                                light * (c[l] + (tip[l] - c[l]) * t);
                            const double old = out.albedo[k + l];
                            out.albedo[k + l] =
                                clamp8(old + ((value - old) * alpha) / total);
                        }
                        out.albedo[k + 3] = clamp8(255.0 * total);
                        out.height[pixel] = f32(0.013 + 0.029 * ridge);
                        out.orm[k] = clamp8(196.0 + (57.0 * j) / cellD);
                        out.orm[k + 1] =
                            clamp8(255.0 * (0.38 + 0.5 * roughness - 0.12 * ridge));
                        out.orm[k + 3] = 255;
                    }
                }
            }
            void stroke(double x, double y, double u, double v, double r, double s,
                        const Rgb& c) {
                stroke(x, y, u, v, r, s, c, c);
            }
            void dot(double x, double y, double r, const Rgb& c) {
                stroke(x, y, x, y, r, r, c, c);
            }
        };

        /* plants/paint.js blade(): curved midrib, tapering to a point. */
        void blade(Brush& brush,
                   double x,
                   double y,
                   double dx,
                   double dy,
                   double bow,
                   double width,
                   const Rgb& c) {
            double a = x, b = y, w = 0.001;
            for (int k = 1; k <= 7; k++) {
                const double t = static_cast<double>(k) / 7.0;
                const double u = x + t * dx;
                const double v = y + t * dy + 4.0 * t * (1.0 - t) * bow;
                const double next = width * std::pow(std::sin(math::kPi * t), 0.7);
                brush.stroke(a, b, u, v, w, next,
                             litRgb(c, 0.71 + 0.33 * t), c);
                a = u;
                b = v;
                w = next;
            }
        }

        // ── plants/paint.js flowers() / flowerHead() ─────────────────────────

        void flowerHead(Brush& brush,
                        const CoverSpec& s,
                        JsRandom& rng,
                        double x,
                        double y,
                        double size,
                        double angle,
                        const Rgb& stem,
                        const Rgb& petals,
                        const Rgb& core) {
            const bool isLip = strIs(s.form, "lip") || strIs(s.form, "orchid") ||
                               strIs(s.form, "lilyStar");
            if (isLip) {
                const int count = strIs(s.form, "lip")        ? static_cast<int>(s.count)
                                  : strIs(s.form, "orchid")   ? 5
                                                              : 7;
                brush.stroke(x, y, x, y + 0.297, 0.003, 0.001, stem);
                for (int i = 0; i < count; i++) {
                    const double v = y + (0.29 * (i + 1)) / count;
                    const double a = i * 2.4 + angle;
                    const double u = x + size * std::cos(a) * 1.34;
                    brush.stroke(x, v, u, v + 0.014, 0.003, size * 0.18, stem, petals);
                    for (int j = 0; j < 5; j++)
                        blade(brush, u, v + 0.014, std::cos(j * 1.26) * size * 0.57,
                              std::sin(j * 1.26) * size * 0.59, 0.007, size * 0.151,
                              petals);
                    brush.dot(u, v + 0.014, 0.006, core);
                }
                return;
            }
            const bool sphere = strIs(s.form, "lilyGlobe") || strIs(s.form, "starGlobe") ||
                                strIs(s.form, "ball") || strIs(s.form, "whorlTube");
            if (sphere) {
                for (int i = 0; i < static_cast<int>(s.count); i++) {
                    const double t = std::sqrt((i + 1) / s.count);
                    const double a = i * 2.4 + angle;
                    const double u = x + size * t * std::cos(a);
                    const double v = y + size * t * std::sin(a) *
                                             (strIs(s.form, "ball") ? 1.0 : 0.71);
                    brush.stroke(x, y, u, v, 0.002, size * 0.093, stem, petals);
                    for (int k = 0; k < 5; k++)
                        brush.stroke(u, v, u + size * 0.31 * std::cos(1.26 * k),
                                     v + size * 0.31 * std::sin(1.26 * k),
                                     size * 0.05, size * 0.107, petals);
                    brush.dot(u, v, size * 0.041, core);
                }
                return;
            }
            const bool hanging = strIs(s.form, "snowdrop") || strIs(s.form, "spur") ||
                                 strIs(s.form, "reflex");
            if (hanging) {
                const double h = strIs(s.form, "reflex") ? 1.0 : -1.0;
                const double u = x + size * 0.64 * std::cos(angle);
                brush.stroke(x, y, u, y - size * 0.22, 0.003, 0.003, stem);
                for (int k = 0; k < static_cast<int>(s.count); k++) {
                    const double dx =
                        size * std::cos((k * 2.0 * math::kPi) / s.count + angle) * 0.55;
                    blade(brush, u, y - size * 0.22, dx, h * size, 0.021, size * 0.184,
                          petals);
                    if (strIs(s.form, "spur"))
                        brush.stroke(u, y, u + dx * 0.54, y + size * 0.73, size * 0.128,
                                     0.001, petals);
                }
                brush.dot(u, y - size * 0.22 + size * h * 0.62, size * 0.15, core);
                return;
            }
            if (strIs(s.form, "torch")) {
                const double h = size * 4.0;
                brush.stroke(x, y, x, y + h, 0.007, 0.003, stem);
                for (int i = 0; i < static_cast<int>(s.count); i++) {
                    const double t = i / s.count;
                    const double dy = y + t * h;
                    const double dx = std::cos(i * 2.4) * size *
                                      (1.0 - std::pow(t, 6.0) * 0.69);
                    brush.stroke(x, dy, x + dx, dy + size * (1.28 * t * t - 0.7),
                                 size * 0.1, size * 0.16, litRgb(petals, 0.54),
                                 mixRgb(core, petals, clamp(2.1 * t - 0.38)));
                }
                return;
            }
            if (strIs(s.form, "bells")) {
                const double sign = x > 0.5 ? -1.0 : 1.0;
                double a = x, b = y;
                for (int i = 1; i <= static_cast<int>(s.count); i++) {
                    const double t = i / s.count;
                    const double u = x + sign * 0.19 * t * t;
                    const double v = y + 0.59 * t - 0.39 * t * t;
                    brush.stroke(a, b, u, v, 0.003, 0.002, stem);
                    brush.stroke(u, v, u + sign * 0.029, v - 0.014, 0.0019, 0.002, stem);
                    brush.stroke(u + sign * 0.029, v - 0.014, u + sign * 0.045,
                                 v - 0.014 - size, 0.008, 0.018,
                                 litRgb(petals, 0.63), litRgb(petals, 1.25));
                    a = u;
                    b = v;
                }
                return;
            }
            if (strIs(s.form, "trout")) {
                const double sign = x > 0.5 ? -1.0 : 1.0;
                const double u = x + sign * 0.082;
                brush.stroke(x, y, u, y + 0.04, 0.003, 0.002, stem);
                brush.stroke(u, y + 0.04, u, y - 0.01, 0.002, 0.003, stem);
                for (int j = 0; j < 6; j++) {
                    const double dx = size * std::cos((j * math::kPi) / 3.0 + angle);
                    const Rgb light = litRgb(petals, 0.77 + rng() * 0.5);
                    blade(brush, u, y - 0.01, dx * 0.77, size * 0.51, -size * 0.5,
                          size * 0.137, light);
                    brush.stroke(u, y - 0.01, u + dx * 0.14, y - size * 0.69, 0.001,
                                 0.004, core);
                }
                return;
            }
            if (strIs(s.form, "bract")) {
                for (int k = 0; k < 5; k++) {
                    const double dx = (k % 2 ? -1.0 : 1.0) * size * (1.0 - 0.12 * k);
                    const double b = y + k * 0.039;
                    brush.stroke(x, b, x, b + 0.04, 0.006, 0.005, petals);
                    blade(brush, x, b, dx, 0.112, -0.022, 0.021,
                          litRgb(petals, 0.74 + 0.13 * k));
                    brush.stroke(x, b, x + dx * 0.41, b + 0.13, 0.006, 0.003, core);
                    brush.dot(x + dx * 0.41, b + 0.13, 0.004, Rgb{60.0, 25.0, 12.0});
                }
            } else if (strIs(s.form, "raceme")) {
                for (int k = 0; k < 23; k++) {
                    const double t = k / 23.0;
                    const double dx = 0.058 * (1.0 - 0.81 * t) * std::sin(k * 2.4);
                    const double u = x + dx;
                    const double v = y + t * 0.29;
                    brush.stroke(x, y, x, v, 0.003, 0.001, stem, petals);
                    brush.stroke(x, v - 0.01, u, v, 0.001, 0.002, stem, petals);
                    if (t > 0.73) brush.dot(u, v, 0.006, petals);
                    else
                        for (int j = 0; j < 4; j++) {
                            const double theta =
                                (j * math::kPi) / 2.0 + angle + k;
                            const double r = size * (0.78 - 0.53 * t);
                            brush.stroke(u, v, u + r * std::cos(theta),
                                         v + r * std::sin(theta), 0.003, r * 0.39,
                                         litRgb(petals, 0.7), petals);
                            brush.dot(u, v, 0.0035, core);
                        }
                }
            } else if (strIs(s.form, "iris")) {
                for (const double side : {-1.0, 0.0, 1.0}) {
                    blade(brush, x, y, side * size * 0.63,
                          size * (side != 0.0 ? 0.86 : 1.11), 0.0, 0.016, petals);
                    blade(brush, x, y, side * size,
                          size * (side != 0.0 ? -0.44 : -0.95), 0.038, 0.023,
                          litRgb(petals, 0.92));
                    brush.stroke(x, y, x + side * size * 0.54, y + 0.004, 0.004,
                                 0.001, core);
                }
            } else if (strIs(s.form, "spire")) {
                for (int k = 0; k < 36; k++) {
                    const double t = k / 36.0;
                    const double dx = 0.047 * (1.0 - 0.81 * t) * std::sin(k * 2.4);
                    brush.stroke(x, y + t * 0.24, x + dx, y + t * 0.24 + 0.013, 0.009,
                                 0.014 * (1.0 - 0.65 * t), litRgb(petals, 0.55),
                                 litRgb(petals, 0.76 + 0.59 * rng()));
                    brush.dot(x + dx * 0.78, y + t * 0.24 + 0.012, 0.004, core);
                }
            } else if (strIs(s.form, "umbel")) {
                for (int k = 0; k < 23; k++) {
                    const double dx = size * (rng() * 2.0 - 1.0);
                    const double h =
                        y + 0.06 + 0.025 * rng() - 0.03 * (dx / size) * (dx / size);
                    brush.stroke(x, y, x + dx, h, 0.0015, 0.0009, stem);
                    brush.dot(x + dx, h, 0.009 + 0.007 * rng(),
                              litRgb(petals, 0.81 + 0.26 * rng()));
                }
            } else {
                const bool cup = strIs(s.form, "goblet") || strIs(s.form, "chalice") ||
                                 strIs(s.form, "cup") || strIs(s.form, "lily") ||
                                 strIs(s.form, "fiveSpot") || strIs(s.form, "woodPoppy");
                const bool cone = strIs(s.form, "cone") || strIs(s.form, "hat");
                const double tilt = 0.44 + 0.53 * rng();
                const double r =
                    size * (cup ? 0.19 : cone ? 0.34 : 0.255);
                for (int k = 0; k < static_cast<int>(s.count); k++) {
                    const double theta =
                        (k * 2.0 * math::kPi) / s.count + angle;
                    const double dx = size * std::cos(theta) * (0.85 + 0.2 * rng());
                    const double dy = size * (tilt * std::sin(theta) *
                                                  (cup ? 0.39 : 1.0) +
                                              (cup ? 0.49 : cone ? -0.42 : 0.0));
                    const double w =
                        size * (cup ? 0.45
                                    : strIs(s.form, "star") || strIs(s.form, "wool")
                                          ? 0.27
                                          : strIs(s.form, "fringe")
                                                ? 0.15
                                                : 2.2 / s.count);
                    const Rgb lum = litRgb(petals, 0.63 + 0.56 * rng());
                    brush.stroke(x, y, x + dx * 0.74, y + dy * 0.74, size * 0.074,
                                 w, litRgb(petals, 0.57), lum);
                    brush.stroke(x + dx * 0.74, y + dy * 0.74, x + dx, y + dy, w,
                                 strIs(s.form, "star") ? 0.0 : w * 0.45, lum,
                                 s.whiteTips ? Rgb{255.0, 255.0, 242.0}
                                             : litRgb(lum, 1.17));
                    brush.stroke(x, y, x + dx * 0.87, y + dy * 0.87, 0.0016, 0.0004,
                                 litRgb(lum, 0.52), litRgb(lum, 1.02));
                    if (strIs(s.form, "rayBand"))
                        brush.stroke(x, y, x + dx * 0.63, y + dy * 0.63, 0.008, w,
                                     Rgb{95.0, 26.0, 18.0}, core);
                    if (strIs(s.form, "flannel"))
                        brush.dot(x + dx, y + dy, w * 0.45, stem);
                    if (strIs(s.form, "ice"))
                        brush.stroke(x, y, x + dx * 0.46, y + dy * 0.46, size * 0.06,
                                     w * 1.4, Rgb{255.0, 240.0, 226.0}, lum);
                    if (strIs(s.form, "fiveSpot"))
                        brush.dot(x + dx * 0.5, y + dy * 0.5, size * 0.106,
                                  Rgb{88.0, 12.0, 55.0});
                    if (strIs(s.form, "eye"))
                        brush.stroke(x, y, x + dx * 0.44, y + dy * 0.44, 0.003, 0.009,
                                     core);
                    if (strIs(s.form, "lily"))
                        for (int m = 1; m < 4; m++)
                            brush.dot(x + dx * m * 0.16, y + dy * m * 0.16, 0.0025,
                                      core);
                    if (strIs(s.form, "fringe"))
                        for (int z = -1; z <= 1; z++)
                            brush.stroke(x + dx * 0.82, y + dy * 0.82,
                                         x + dx + dy * z * 0.19,
                                         y + dy - dx * z * 0.19, 0.004, 0.001, lum);
                }
                if (strIs(s.form, "hat"))
                    brush.stroke(x, y, x, y + size * 1.09, size * 0.21, size * 0.117,
                                 core);
                if (strIs(s.form, "corona"))
                    brush.stroke(x, y, x + size * 0.57, y + 0.012, size * 0.17,
                                 size * 0.32, core);
                if (strIs(s.form, "wool"))
                    for (int j = 0; j < 6; j++)
                        brush.dot(x + r * std::cos((j * math::kPi) / 3.0),
                                  y + r * 0.78 * std::sin((j * math::kPi) / 3.0),
                                  0.01, core);
                brush.dot(x, y, r, strIs(s.form, "eye") ? Rgb{222.0, 140.0, 34.0}
                                                        : core);
                for (int k = 0; k < 24; k++) {
                    const double px = x + r * 0.82 * std::cos(k * 2.4) * rng();
                    const double py = y + r * 0.72 * std::sin(k * 2.4) * rng();
                    const Rgb shade = litRgb(core, 0.77 + 0.94 * rng());
                    brush.dot(px, py, r * 0.19, shade);
                }
            }
        }

        /* plants/field-flowers.js basalLeaves() */
        bool basalLeaves(const char* form) {
            static const char* kBasal[] = {
                "smoke", "candelabra", "primrose", "pasque", "snowdrop", "corona",
                "goblet", "reflex", "orchid", "ball", "lilyStar", "lilyGlobe",
                "starGlobe", "chalice", "cup"};
            for (const char* b : kBasal) {
                if (strIs(form, b)) return true;
            }
            return false;
        }

        void flowers(Brush& brush,
                     const Recipe& p,
                     const CoverSpec& s,
                     JsRandom& rng,
                     const Rgb& base,
                     const Rgb& tip) {
            const bool bells = strIs(s.form, "bells");
            const bool torch = strIs(s.form, "torch");
            const bool trout = strIs(s.form, "trout");
            const bool iris = strIs(s.form, "iris") || bells || torch;
            const bool fireweed = strIs(s.form, "raceme");
            const bool heliconia = strIs(s.form, "bract");
            const bool rosette =
                strIs(s.form, "eye") || strIs(s.form, "wool") ||
                strIs(s.form, "gerbera") || strIs(s.form, "ice") ||
                strIs(s.form, "primrose") || strIs(s.form, "woodPoppy") || trout;
            const bool spire = strIs(s.form, "spire");
            const double stems =
                s.stems.value_or((spire || iris || fireweed || heliconia || trout)
                                     ? 4.0
                                     : 7.0);
            const double variantMul = strIs(p.variant, "peak")      ? 1.66
                                      : strIs(p.variant, "sparse")  ? 0.5
                                                                    : 1.0;
            const double count = std::max(
                1.0, math::jsRound(p.density * stems * variantMul));
            const Rgb core = rgbHex(s.core);
            const double lean = strIs(p.variant, "windswept") ? 0.19 : 0.0;
            const bool hasStature = s.stature.has_value() && *s.stature != 0.0;
            const bool hasStems = s.stems.has_value() && *s.stems != 0.0;
            const bool fine =
                strIs(s.form, "fringe") || strIs(s.form, "umbel") ||
                strIs(s.form, "cup") || strIs(s.form, "anemone") ||
                strIs(s.form, "tickseed") || strIs(p.species, "Garden Cosmos");
            for (int i = 0; i < static_cast<int>(count); i++) {
                const double d =
                    ((i + 0.18 + 0.64 * rng()) / count) * 2.0 - 1.0;
                const double x = 0.5 + d * 0.35 + lean * (1.0 - 0.78 * std::fabs(d));
                double y;
                if (hasStature) {
                    y = *s.stature * (0.77 + 0.25 * rng()) -
                        0.05 * std::fabs(d);
                } else {
                    y = (fireweed || heliconia || spire || torch || bells ? 0.39 : 0.51) +
                        (fireweed || heliconia || torch || bells || trout ? 0.23 : 0.34) *
                            rng() -
                        0.12 * std::fabs(d);
                }
                const double root = 0.5 + 0.16 * d;
                const Rgb stem = litRgb(base, 0.8 + 0.45 * rng());
                const Rgb petals = litRgb(tip, 1.0 + (rng() - 0.5) * 0.4 * p.variation);
                const double size = s.size.value_or(0.0) * (0.75 + 0.45 * rng());
                const double angle = rng() * math::kPi;
                if (trout) {
                    for (const double sign : {-1.0, 1.0}) {
                        const double reach = sign * (0.14 + rng() * 0.103);
                        blade(brush, root, 0.01, reach, 0.19, 0.085, 0.054, stem);
                    }
                } else if (iris || rosette) {
                    for (int j = 0; j < 6; j++) {
                        const double dx = (rng() - 0.5) * 0.41;
                        const double rise =
                            (torch || bells ? 0.18 : iris ? 0.46 : 0.15) +
                            rng() * (iris ? 0.34 : 0.24);
                        const Rgb light = litRgb(stem, 0.75 + rng() * 0.56);
                        blade(brush, root, 0.012, dx, rise, 0.04,
                              iris ? 0.014 : 0.025, light);
                    }
                }
                double a = root, b = 0.012;
                for (int k = 1; k <= 15; k++) {
                    const double t = k / 15.0;
                    const double u = root + (x - root) * t +
                                     0.022 * std::sin(math::kPi * t * 2.0) * d;
                    const double v = 0.012 + t * (y - 0.012);
                    brush.stroke(a, b, u, v, 0.0037 - 0.0017 * t,
                                 0.0035 - 0.0017 * t, stem);
                    if (hasStems) {
                        const bool basal = basalLeaves(s.form);
                        if (strIs(s.form, "whorl") ? k == 10 : basal ? k == 1
                                                             : k % 3 == 1 && k < 12) {
                            const double length = s.bladeLength.value_or(0.0);
                            for (const double side : {-1.0, 1.0}) {
                                const double dx =
                                    side * length * (basal ? 0.2 + 0.3 * rng() : 0.76);
                                const double dy =
                                    length * (basal ? 0.51 + 0.44 * rng() : 0.14);
                                blade(brush, u, v, dx, dy, length * 0.19,
                                      s.bladeWidth.value_or(0.0) * 0.76, stem);
                            }
                        }
                    } else if (heliconia || strIs(s.form, "marsh") ||
                               strIs(s.form, "fiveSpot")) {
                        if (k % 4 == 1 && k < 11) {
                            const double dx = (k == 5 ? -1.0 : 1.0) *
                                              (0.09 + 0.1 * rng());
                            const double dy = heliconia ? 0.31 : 0.084;
                            const Rgb light = litRgb(stem, 0.7 + rng() * 0.62);
                            blade(brush, u, v, dx, dy, 0.05,
                                  heliconia ? 0.055
                                            : strIs(s.form, "fiveSpot") ? 0.044
                                                                        : 0.076,
                                  light);
                        }
                    } else if (!iris && !rosette && k < 12 && rng() > 0.19) {
                        const double side = k % 2 ? 1.0 : -1.0;
                        const double len =
                            (0.066 + 0.145 * rng()) * (1.0 - 0.77 * t);
                        const double width = fine ? 0.006 : 0.011 + 0.012 * rng();
                        const Rgb leaf = litRgb(stem, 0.8 + 0.48 * rng());
                        brush.stroke(u, v, u + side * len * 0.53, v + len * 0.48,
                                     0.001, width, stem, leaf);
                        brush.stroke(u + side * len * 0.53, v + len * 0.48,
                                     u + side * len, v + len * 0.64, width, 0.0001,
                                     leaf);
                        if (fine || spire)
                            for (int m = 0; m < 6; m++) {
                                const double q = m / 7.0;
                                brush.stroke(u + side * len * q, v + q * len * 0.78,
                                             u + side * (q + 0.24) * len,
                                             v + len * (0.55 * q +
                                                        (m % 2 ? 0.54 : 0.0)),
                                             0.004, 0.0005, leaf);
                            }
                    }
                    a = u;
                    b = v;
                }
                if (strIs(p.variant, "buds") && i % 4 != 0) {
                    brush.stroke(x, y, x + 0.008, y + 0.045, 0.01, 0.014, base, petals);
                    continue;
                }
                flowerHead(brush, s, rng, x, y, size, angle, stem, petals, core);
            }
        }

        /* plants/paint.js padCutouts(): bleed quadrant colours into empty pixels. */
        void padCutouts(MapBuffers& out, bool fineStems) {
            const uint32_t n = out.n;
            const uint32_t cell = n / 2u;
            const bool fringe = fineStems && n <= 128u;
            std::vector<size_t> fringeIdx;
            for (uint32_t y = 0; y < n; y++) {
                for (uint32_t x = 0; x < n; x++) {
                    const size_t i = (static_cast<size_t>(y) * n + x) * 4u;
                    if (out.albedo[i + 3]) continue;
                    const uint32_t u = x % cell, v = y % cell;
                    size_t source = 0;
                    bool found = false;
                    if (u && out.albedo[i - 1]) {
                        source = i - 4u;
                        found = true;
                    } else if (u < cell - 1u && out.albedo[i + 7]) {
                        source = i + 4u;
                        found = true;
                    } else if (v && out.albedo[i - 4u * n + 3]) {
                        source = i - 4u * n;
                        found = true;
                    } else if (v < cell - 1u && out.albedo[i + 4u * n + 3]) {
                        source = i + 4u * n;
                        found = true;
                    }
                    if (!found) continue;
                    if (fringe && u > 0 && v > 0 && u < cell - 1u && v < cell - 1u)
                        fringeIdx.push_back(i);
                    for (int c = 0; c < 3; c++) {
                        out.albedo[i + c] = out.albedo[source + c];
                        out.orm[i + c] = out.orm[source + c];
                    }
                }
            }
            if (fringe) {
                for (size_t i : fringeIdx) out.albedo[i + 3] = out.orm[i + 3] = 160;
            }
        }

        // ── plants/fern-surfaces.js ──────────────────────────────────────────

        struct FernSurface {
            std::vector<uint8_t> tempAlbedo;
            std::vector<uint8_t> tempOrm;
            uint8_t* albedo = nullptr;
            uint8_t* orm = nullptr;
            uint32_t stride = 0;
            double origin = 0.0;
            double scale = 0.0;
        };

        double ridge(double phase, double power) {
            return std::pow(std::fabs(std::cos(phase * math::kPi)), power);
        }

        FernSurface fernSurfaces(MapBuffers& out,
                                 const Recipe& p,
                                 const CoverSpec& s,
                                 NoiseSource& field,
                                 bool mesh) {
            const double n = static_cast<double>(out.n);
            const double size = mesh ? n / 4.0 : math::jsMin(64.0, n / 4.0);
            const uint32_t stride =
                mesh ? out.n : static_cast<uint32_t>(2.0 * size);
            const double origin = mesh ? n / 2.0 : 0.0;
            FernSurface fs;
            fs.stride = stride;
            fs.origin = origin;
            fs.scale = size * 4.0;
            if (mesh) {
                fs.albedo = out.albedo.data();
                fs.orm = out.orm.data();
            } else {
                fs.tempAlbedo.assign(static_cast<size_t>(stride) * stride * 4u, 0);
                fs.tempOrm.assign(static_cast<size_t>(stride) * stride * 4u, 0);
                fs.albedo = fs.tempAlbedo.data();
                fs.orm = fs.tempOrm.data();
            }
            const bool fan = strIs(s.form, "delta") || strIs(s.form, "pedatum");
            const bool strap = strIs(s.form, "nest") || strIs(s.form, "tongue");
            const bool broad =
                strap || strIs(s.form, "blue") || strIs(s.form, "paw");
            const bool wax = strap || strIs(s.form, "paw") ||
                             strIs(s.form, "leather");
            const bool dry = strIs(p.variant, "dry");
            const double roughness =
                0.23 + 0.68 * p.roughness +
                (dry ? 0.12 : wax ? -0.074 : fan ? 0.05 : 0.0);
            const double pairs =
                strap ? 39.0 : broad ? 24.0 : strIs(s.form, "sword") ? 12.0 : 7.0;
            for (uint32_t panel = 0; panel < 4u; panel++) {
                const bool stem = panel == 2u;
                const double ox = origin + static_cast<double>(panel % 2u) * size;
                const double oy = origin + static_cast<double>(panel >> 1u) * size;
                for (uint32_t j = 0; j < static_cast<uint32_t>(size); j++) {
                    const bool longBlade = broad && !stem;
                    const double y = (j + 0.5) / size;
                    const double t =
                        longBlade
                            ? ((panel == 3u ? 2.0 : static_cast<double>(panel)) +
                               (y - 0.05) / 0.9) /
                                  3.0
                            : y;
                    for (uint32_t i = 0; i < static_cast<uint32_t>(size); i++) {
                        const double u = (i + 0.5) / size;
                        const double x = std::fabs(2.0 * u - 1.0);
                        const double index = longBlade ? 0.0 : static_cast<double>(panel);
                        const double a = u + 0.317 * index;
                        const double b = longBlade ? 2.7 * t : t + 0.271 * index;
                        const double pigment = field.noise(a, b, 5.0, 8.0) - 0.5;
                        const double patches = field.noise(a, b, 14.0, 25.0) - 0.5;
                        const double grain = field.noise(a, b, 73.0, 119.0) - 0.5;
                        const double warp = 0.29 * pigment + 0.105 * patches;
                        const double rib =
                            stem || fan
                                ? 0.0
                                : std::exp(-x * (broad ? 49.0 : 21.0)) *
                                      (1.0 - 0.68 * t);
                        const double branch =
                            stem ? 11.0 * u
                            : fan  ? 9.0 * u +
                                       0.41 * std::sin(7.0 * u + static_cast<double>(panel)) * t
                                   : t * (pairs + index * 0.63) -
                                         x * (broad ? 4.55 : 1.7) *
                                             (1.22 - 0.52 * x) +
                                         0.34 * std::sin(17.0 * t + index);
                        const double fork = fan ? t : x;
                        const double vein =
                            p.veins *
                            (ridge(branch + warp, 14.0) * (0.87 - 0.36 * fork) +
                             0.48 * ridge(2.0 * (branch + warp) + 0.42 * fork, 11.0) *
                                 fork);
                        const double edge =
                            stem ? 0.0
                                 : clamp((x - 0.73) * 4.0 + patches) *
                                       (0.6 +
                                        0.37 * std::sin(18.0 * t + index));
                        const double speckle = field.noise(a, b, 37.0, 64.0);
                        const double fleck =
                            clamp((speckle + 0.34 * patches + 0.19 * pigment - 0.88) *
                                  9.0);
                        const double wear =
                            stem ? 0.0
                                 : p.spots * (fleck + edge * (0.54 + patches) +
                                              (dry ? 0.29 : 0.0));
                        const double lift = p.veins * rib;
                        const double shade =
                            0.87 + 0.18 * pigment + 0.12 * patches +
                            0.056 * grain + (broad ? 0.21 : 0.14) * vein +
                            (strIs(s.form, "nest") ? -0.53 : 0.26) * lift -
                            0.046 * edge;
                        const double warmth =
                            0.074 * pigment + 0.056 * patches + 0.05 * vein;
                        const size_t pixel =
                            static_cast<size_t>(oy + j) * stride +
                            static_cast<size_t>(ox + i);
                        const size_t k = 4u * pixel;
                        fs.albedo[k] = clamp8(255.0 * (shade + warmth + 0.12 * wear));
                        fs.albedo[k + 1] = clamp8(255.0 * (shade - 0.34 * wear));
                        fs.albedo[k + 2] =
                            clamp8(255.0 * (shade - warmth - 0.37 * wear));
                        fs.albedo[k + 3] = 255;
                        fs.orm[k] =
                            clamp8(255.0 * (0.96 + 0.04 * patches - 0.07 * wear));
                        fs.orm[k + 1] = clamp8(
                            255.0 * (roughness + 0.14 * pigment + 0.11 * patches +
                                     0.09 * grain + 0.12 * wear - 0.042 * vein));
                        fs.orm[k + 3] = 255;
                        if (mesh)
                            out.height[pixel] = f32(
                                0.009 * grain + (broad ? 0.04 : 0.023) * vein +
                                0.11 * lift + 0.027 * patches + 0.035 * pigment -
                                0.021 * wear);
                    }
                }
            }
            return fs;
        }

        // ── plants/crop-atlas.js projectedAtlas() ─────────────────────────────

        struct ProjectedAtlas {
            struct Plane {
                double x = 0.0, y = 0.0, c = 1.0, s = 0.0;
                std::vector<float> points;
            };
            MapBuffers& out;
            uint32_t views;
            double cell;
            uint32_t stride;
            double scale;
            double h;
            double roughness;
            std::vector<float> depth;
            Plane planes[4];
            FernSurface* surface;
            uint64_t count = 0;

            ProjectedAtlas(MapBuffers& out_,
                           const Recipe& p,
                           double spread,
                           uint32_t viewCount,
                           FernSurface* surface_,
                           double heightScale = 1.0)
                : out(out_),
                  views(viewCount),
                  cell(static_cast<double>(out_.n) / 2.0),
                  stride(surface_ ? 8u : 6u),
                  roughness(p.roughness),
                  surface(surface_) {
                depth.assign(static_cast<size_t>(out_.n) * out_.n,
                             -std::numeric_limits<float>::infinity());
                for (uint32_t i = 0; i < views; i++) {
                    const double angle =
                        i == 3u ? math::kPi / 2.0
                                : (static_cast<double>(i) * math::kPi) / 3.0;
                    planes[i].x = static_cast<double>(i % 2u) * cell;
                    planes[i].y = static_cast<double>(i >> 1u) * cell;
                    planes[i].c = std::cos(angle);
                    planes[i].s = std::sin(angle);
                    planes[i].points.assign(256u * stride, 0.0f);
                }
                scale = ((cell - 4.0) * 0.49) / spread;
                h = (cell - 4.0) * 0.95 * heightScale;
            }

            void vertex(const math::Vec3& pos,
                        const math::Vec3& normal,
                        double u,
                        double v,
                        math::Color col) {
                (void)normal;
                const size_t base = static_cast<size_t>(count % 256u) * stride;
                count++;
                col.convertLinearToSRGB();
                for (uint32_t i = 0; i < views; i++) {
                    Plane& pl = planes[i];
                    float* a = pl.points.data() + base;
                    a[0] = f32(cell * 0.5 + scale * (pos.x * pl.c + pos.z * pl.s));
                    a[1] = f32(2.0 + h * pos.y);
                    a[2] = f32(pos.z * pl.c - pos.x * pl.s);
                    a[3] = f32(col.r * 255.0);
                    a[4] = f32(col.g * 255.0);
                    a[5] = f32(col.b * 255.0);
                    if (surface) {
                        a[6] = f32(surface->origin + (u - 0.5) * surface->scale);
                        a[7] = f32(surface->origin + (v - 0.5) * surface->scale);
                    }
                }
            }

            void quad(uint64_t i, uint64_t j, uint64_t k, uint64_t l) {
                if (l - i >= 256u)
                    throw std::runtime_error(
                        "Plant surface exceeded the projection buffer");
                for (uint32_t v = 0; v < views; v++) {
                    triangle(planes[v], i, j, k);
                    triangle(planes[v], i, k, l);
                }
            }

            void triangle(Plane& pl, uint64_t ia, uint64_t ib, uint64_t ic) {
                const float* v = pl.points.data();
                const size_t a = static_cast<size_t>(ia % 256u) * stride;
                const size_t b = static_cast<size_t>(ib % 256u) * stride;
                const size_t c = static_cast<size_t>(ic % 256u) * stride;
                const double ax = v[a], ay = v[a + 1];
                const double ux = v[b] - ax, uy = v[b + 1] - ay;
                const double vx = v[c] - ax, vy = v[c + 1] - ay;
                const double det = ux * vy - uy * vx;
                if (std::fabs(det) < 1e-7) return;
                const double xb = math::jsMin(ax, math::jsMin(v[b], v[c]));
                const double xbig = math::jsMax(ax, math::jsMax(v[b], v[c]));
                const double yb = math::jsMin(ay, math::jsMin(v[b + 1], v[c + 1]));
                const double ybig = math::jsMax(ay, math::jsMax(v[b + 1], v[c + 1]));
                const double x0 = math::jsMax(1.0, std::floor(xb));
                const double x1 = math::jsMin(cell - 2.0, std::floor(xbig));
                const double y0 = math::jsMax(1.0, std::floor(yb));
                const double y1 = math::jsMin(cell - 2.0, std::floor(ybig));
                const double dz = v[b + 2] - v[a + 2];
                const double ez = v[c + 2] - v[a + 2];
                const double nx = (uy * ez - vy * dz) * scale;
                const double ny = (vx * dz - ux * ez) * h;
                const double light =
                    0.81 + (0.21 *
                            std::fabs(det + 0.32 * ny - 0.47 * nx)) /
                               std::sqrt(nx * nx + ny * ny + det * det);
                const int xStart = static_cast<int>(x0), xEnd = static_cast<int>(x1);
                const int yStart = static_cast<int>(y0), yEnd = static_cast<int>(y1);
                for (int j = yStart; j <= yEnd; j++) {
                    for (int i = xStart; i <= xEnd; i++) {
                        const double dx = i + 0.5 - ax,
                                     dy = j + 0.5 - ay;
                        const double s = (dx * vy - dy * vx) / det;
                        const double t = (dy * ux - dx * uy) / det;
                        const double w = 1.0 - s - t;
                        if (s < 0 || t < 0 || w < 0) continue;
                        const double z = v[a + 2] + dz * s + ez * t;
                        const size_t pixel =
                            static_cast<size_t>(pl.y + j) * out.n +
                            static_cast<size_t>(pl.x + i);
                        const size_t k = 4u * pixel;
                        if (static_cast<double>(depth[pixel]) >= z) continue;
                        depth[pixel] = f32(z);
                        for (int m = 0; m < 3; m++)
                            out.albedo[k + m] = clamp8(
                                light * (w * v[a + 3 + m] + s * v[b + 3 + m] +
                                         t * v[c + 3 + m]));
                        out.albedo[k + 3] = 255;
                        out.orm[k] = clamp8(196.0 + (56.0 * j) / cell);
                        out.orm[k + 1] =
                            clamp8(255.0 * (0.33 + 0.51 * roughness));
                        out.orm[k + 3] = 255;
                        out.height[pixel] = f32(0.026 + 0.02 * z);
                        if (surface) {
                            const double uu = std::floor(
                                w * v[a + 6] + s * v[b + 6] + t * v[c + 6]);
                            const double vt = std::floor(
                                w * v[a + 7] + s * v[b + 7] + t * v[c + 7]);
                            const size_t texel =
                                4u * static_cast<size_t>(vt * surface->stride + uu);
                            for (int m = 0; m < 3; m++) {
                                const double sa =
                                    texel + m < surface->tempAlbedo.size() ||
                                            surface->tempAlbedo.empty()
                                        ? (surface->tempAlbedo.empty()
                                               ? static_cast<double>(
                                                     surface->albedo[texel + m])
                                               : static_cast<double>(
                                                     surface->tempAlbedo[texel + m]))
                                        : std::numeric_limits<double>::quiet_NaN();
                                const double old = out.albedo[k + m];
                                out.albedo[k + m] = clamp8(old * sa / 255.0);
                            }
                            const size_t ormIndex = texel + 1u;
                            const double so =
                                surface->tempOrm.empty()
                                    ? static_cast<double>(surface->orm[ormIndex])
                                    : (ormIndex < surface->tempOrm.size()
                                           ? static_cast<double>(
                                                 surface->tempOrm[ormIndex])
                                           : 0.0);
                            out.orm[k + 1] = clamp8(so);
                        }
                    }
                }
            }
        };

        // ── plants/fern-geometry.js drawFern() ───────────────────────────────

        struct FernDraw {
            const Recipe& p;
            const CoverSpec& s;
            JsRandom& rng;
            ProjectedAtlas& batch;
            const char* f;
            bool fresh = false;
            bool dry = false;
            bool maiden = false;
            bool strap = false;
            bool lobed = false;
            bool fine = false;
            math::Vec3 up{0.0, 1.0, 0.0};
            double turn = math::kPi * (3.0 - std::sqrt(5.0));
            math::Color green;
            math::Color tip;
            math::Color straw = math::Color::fromHex("#b98e4b");
            math::Color bronze = math::Color::fromHex("#926133");
            math::Color charcoal = math::Color::fromHex("#382720");
            math::Color purple = math::Color::fromHex("#6b2942");
            double pWidth = 0.0;
            int64_t surface = 0;

            FernDraw(const Recipe& p_, const CoverSpec& s_, uint32_t seed,
                     JsRandom& rng_, ProjectedAtlas& batch_)
                : p(p_), s(s_), rng(rng_), batch(batch_), surface(seed) {
                f = s.form;
                fresh = strIs(p.variant, "unfurling");
                dry = strIs(p.variant, "dry");
                green = math::Color::fromHex(p.leaf);
                green.lerp(straw, dry ? 0.81 : 0.0);
                tip = math::Color::fromHex(p.tips);
                tip.lerp(straw, dry ? 0.91 : 0.0);
                maiden = strIs(f, "delta") || strIs(f, "pedatum");
                strap = strIs(f, "nest") || strIs(f, "tongue");
                lobed = strIs(f, "blue") || strIs(f, "paw");
                fine = strIs(f, "lady") || strIs(f, "copper") ||
                       strIs(f, "painted") || strIs(f, "leather") ||
                       strIs(f, "bracken") || strIs(f, "royal");
                pWidth = p.frondWidth.value_or(1.0);
            }

            static math::Vec3 offset(const math::Vec3& a, const math::Vec3& d, double r) {
                math::Vec3 o = a;
                o.addScaledVector(d, r);
                return o;
            }
            static math::Color mixColor(const math::Color& a, const math::Color& b,
                                        double t) {
                math::Color c = a;
                c.lerp(b, t);
                return c;
            }
            double jitter() { return (rng() - 0.5) * p.variation * 2.0; }

            int bladeTile() {
                const int64_t tile = (surface + static_cast<int64_t>(
                                                  std::floor(surface * 0.618))) %
                                     3;
                surface++;
                return tile == 2 ? 3 : static_cast<int>(tile);
            }

            void vertex(const math::Vec3& pos, math::Color col, int panel,
                        double u, double v, int i, int j, int n) {
                batch.vertex(pos, up,
                             0.5 + 0.25 * (static_cast<double>(panel % 2) + 0.05 +
                                           0.9 * u),
                             0.5 + 0.25 * (static_cast<double>(panel >> 1) + 0.05 +
                                           0.9 * v),
                             col);
                if (i && j) {
                    const uint64_t k = batch.count - 1u;
                    batch.quad(k - static_cast<uint64_t>(n) - 2u,
                               k - static_cast<uint64_t>(n) - 1u, k, k - 1u);
                }
            }

            void stem(const std::function<math::Vec3(double)>& path,
                      const math::Vec3& side,
                      double r0,
                      double r1,
                      const math::Color& col,
                      int rows,
                      int sides = 5) {
                for (int j = 0; j <= rows; j++) {
                    const double t = static_cast<double>(j) / rows;
                    const math::Vec3 base = path(t);
                    math::Vec3 tangent = path(math::jsMin(t + 0.002, 1.0));
                    tangent.sub(path(math::jsMax(t - 0.002, 0.0)));
                    tangent.normalize();
                    math::Vec3 normal = tangent;
                    normal.cross(side);
                    normal.normalize();
                    math::Vec3 across = normal;
                    across.cross(tangent);
                    const double r = r0 + (r1 - r0) * t;
                    for (int i = 0; i <= sides; i++) {
                        const double a =
                            (2.0 * math::kPi * i) / static_cast<double>(sides);
                        math::Vec3 point = offset(base, across, r * std::cos(a));
                        point.addScaledVector(normal, r * std::sin(a));
                        math::Color c = col;
                        c.multiplyScalar(0.69 + 0.32 * t + 0.12 * std::cos(a));
                        vertex(point, c, 2, static_cast<double>(i) / sides, t,
                               i, j, sides);
                    }
                }
            }

            void segment(const math::Vec3& root,
                         const math::Vec3& axis,
                         const math::Vec3& normal,
                         double len,
                         double width,
                         const math::Color& col,
                         const char* style,
                         double roll) {
                math::Vec3 across = axis;
                across.cross(normal);
                across.normalize();
                const bool fan = strIs(style, "fan");
                const bool round = strIs(style, "round");
                const bool serrated = strIs(style, "saw");
                const int panel = bladeTile();
                const double phase = 57.0 * root.y + 31.0 * root.x - 23.0 * root.z;
                const double twist = p.variation * std::sin(phase);
                const bool winged = strIs(f, "sensitive") && round && len > 0.03;
                const int rows = fan ? 5 : winged ? 12 : serrated ? 10 : round ? 6 : 5;
                const int cols = fan ? 12 : winged ? 4 : 2;
                for (int j = 0; j <= rows; j++) {
                    const double t =
                        round ? 0.5 - 0.5 * std::cos((math::kPi * j) / rows)
                              : static_cast<double>(j) / rows;
                    double span;
                    if (fan)
                        span = 0.05 + 0.88 * std::sin(1.77 * t);
                    else if (winged)
                        span = std::pow(math::jsMax(0.0004, 1.0 - std::pow(t, 2.6)),
                                        0.5) *
                               (0.78 + 0.5 * std::pow(1.0 - t, 7.0) +
                                0.16 * std::sin(math::kPi * t));
                    else
                        span = 0.025 +
                               std::pow(math::jsMax(0.0, std::sin(math::kPi * t)),
                                        round ? 0.37 : serrated ? 0.54 : 0.62) *
                                   (1.19 - 0.46 * t) *
                                   ((serrated && (j % 2)) ? 0.81 : 1.0);
                    for (int i = 0; i <= cols; i++) {
                        const double x = (2.0 * i) / cols - 1.0;
                        const double notch =
                            fan ? 0.31 * x * x * t +
                                      0.108 *
                                          std::pow(0.5 + 0.5 * std::cos(x * 4.0 *
                                                                        math::kPi),
                                                   3.0) *
                                          std::pow(t, 4.0)
                                : 0.0;
                        const double lobule =
                            winged ? 1.0 + .1 * std::sin(9.0 * math::kPi * t + 1.0) *
                                                 std::fabs(x)
                            : strIs(style, "small")
                                  ? 1.0 + 0.12 *
                                              std::sin(j * math::kPi * 0.92 +
                                                       x * 1.74 + roll * 4.0)
                                  : 1.0;
                        const double ear =
                            strIs(p.species, "Christmas Fern")
                                ? ((x > 0 && j == 2) ? 1.85 : 1.0) *
                                      ((j > 0 && j < rows)
                                           ? 1.0 / std::sqrt(span)
                                           : 1.0)
                                : 1.0;
                        const double edge =
                            ear * width * x * span * lobule *
                            (1.0 + 0.078 * twist * std::sin(9.0 * t + x));
                        math::Vec3 point = offset(
                            root, axis,
                            len * (t - notch) +
                                edge * ((fan ? -0.04 : 0.14) * x + 0.09 * roll));
                        point.addScaledVector(
                            across, len * 0.069 * std::sin(t * math::kPi) *
                                        std::sin(roll * 8.0));
                        point.addScaledVector(across, edge);
                        point.addScaledVector(
                            normal,
                            len * (0.061 * std::sin(math::kPi * t) -
                                   0.072 * t * t) +
                                edge * (roll + 0.15 * x +
                                        twist * (0.54 * t - 0.11)));
                        math::Color c = col;
                        c.multiplyScalar(
                            (0.74 + 0.37 * t) *
                            (0.96 - 0.084 * x * x +
                             0.04 * std::sin(13.0 * t + roll)));
                        if (strIs(p.species, "Christmas Fern") && !i)
                            c.multiplyScalar(1.13);
                        c.r *= 1.0 + 0.16 * twist;
                        c.b *= 1.0 - 0.18 * twist;
                        if (strIs(f, "painted") && !dry) {
                            c.lerp(green, 0.48 * std::pow(t, 2.0));
                            c.lerp(purple, 0.43 * std::pow(1.0 - t, 3.0));
                        }
                        vertex(point, c, panel, static_cast<double>(i) / cols,
                               t * (0.93 + 0.07 * std::cos(phase)), i, j, cols);
                    }
                }
            }

            void simpleBlade(const std::function<math::Vec3(double)>& path,
                             const math::Vec3& side,
                             const std::function<math::Vec3(double)>& normal,
                             double begin,
                             const math::Color& col,
                             double phase,
                             double scale) {
                const bool juvenilePaw =
                    strIs(f, "paw") && std::sin(phase * 2.6) > 0.24;
                const double pairs =
                    strIs(f, "paw")
                        ? math::jsMax(
                              1.0,
                              2.0 + math::jsRound(1.54 * jitter()))
                        : s.pairs.value_or(0.0);
                const int rows = lobed ? static_cast<int>(pairs * 6.0 + 6.0) : 24;
                const int cols = 12;
                const double handedness = std::sin(phase) < 0.0 ? -1.0 : 1.0;
                for (int section = 0; section < 3; section++) {
                    const int panel = section == 2 ? 3 : section;
                    for (int j = 0; j <= rows; j++) {
                        const double t =
                            (section + static_cast<double>(j) / rows) / 3.0;
                        const double u = begin + (1.0 - begin) * t;
                        const math::Vec3 mid = path(u);
                        const math::Vec3 nrm = normal(u);
                        const double angle = phase + u * 4.0;
                        math::Vec3 along = path(math::jsMin(1.0, u + 0.006));
                        along.sub(path(math::jsMax(0.0, u - 0.006)));
                        along.normalize();
                        for (int i = 0; i <= cols; i++) {
                            const double across = (2.0 * i) / cols - 1.0;
                            const double sgn = across < 0.0 ? -1.0
                                                : across > 0.0 ? 1.0
                                                                : 0.0;
                            const double x =
                                sgn * std::pow(std::fabs(across), 1.62);
                            const double a = std::fabs(x);
                            const double lobe = std::pow(
                                0.5 + 0.5 * std::cos(
                                          2.0 * math::kPi *
                                          (pairs * t + 0.058 * std::sin(7.0 * t) +
                                           0.138 * sgn)),
                                0.82);
                            const double finger =
                                juvenilePaw
                                    ? 0.0
                                    : lobe * clamp((0.84 - t) * 7.0) *
                                          clamp(t * 12.0);
                            const double cut =
                                lobed ? (0.224 + 0.91 * finger) *
                                            (0.95 +
                                             0.24 * std::sin(phase + t * 14.0 +
                                                             3.0 * x))
                                      : 1.0;
                            const double heart =
                                strIs(f, "tongue")   ? 1.34 - 0.6 * t
                                : strIs(f, "nest")   ? 0.59 + 0.85 * t
                                                     : 1.0;
                            const double span =
                                s.width.value_or(0.0) * scale * cut * heart *
                                (0.012 +
                                 std::pow(math::jsMax(0.0, std::sin(math::kPi * t)),
                                          strIs(f, "tongue") ? 0.33 : 0.53));
                            const double wave =
                                (33.0 + 4.0 * std::sin(phase)) * t + phase +
                                2.3 * x + 0.9 * std::sin(14.0 * t + phase);
                            const double ripple =
                                std::sin(wave) +
                                0.27 * std::sin(1.84 * wave + 6.0 * x);
                            const double edge =
                                span * x *
                                (1.0 + 0.046 * ripple +
                                 0.055 * std::sin(11.0 * t + 2.0 * phase + x));
                            const double drift =
                                lobed ? (0.58 + 0.85 * t) * std::fabs(edge)
                                : strIs(f, "tongue")
                                      ? -0.57 * span * a * std::pow(1.0 - t, 8.0)
                                      : 0.0;
                            math::Vec3 pos = offset(mid, side, edge);
                            pos.addScaledVector(
                                nrm,
                                edge * (0.24 * x + 0.32 * std::sin(angle) +
                                        0.065 * std::cos(wave)) +
                                    span * (0.14 * a * a * ripple +
                                            (i == cols / 2
                                                 ? 0.023 * (1.0 - t)
                                                 : 0.0)));
                            pos.addScaledVector(along, drift);
                            math::Color color = col;
                            color.multiplyScalar(
                                (0.63 + 0.52 * std::sqrt(t)) *
                                (1.0 + 0.04 * ripple - 0.07 * a));
                            const double flush =
                                std::sin(8.0 * t + phase + 1.7 * x) *
                                (lobed ? 0.38 : 0.58);
                            color.r *= 1.0 + 0.22 * flush;
                            color.b *= 1.0 - 0.18 * flush;
                            if (i == cols / 2) {
                                if (strIs(f, "nest"))
                                    color.lerp(charcoal,
                                               0.9 * std::pow(1.0 - t, 0.75));
                                else
                                    color.lerp(tip, 0.22 * (1.0 - t));
                            }
                            vertex(pos, color, panel,
                                   0.5 + handedness * x * 0.5,
                                   static_cast<double>(j) / rows, i, j, cols);
                        }
                    }
                }
            }

            void feather(const math::Vec3& root,
                         const math::Vec3& d,
                         const math::Vec3& n,
                         double len,
                         const math::Color& color,
                         const char* style,
                         int segments,
                         double halfWidth) {
                math::Vec3 along = n;
                along.cross(d);
                along.normalize();
                std::function<math::Vec3(double)> path = [&](double t) {
                    math::Vec3 o = offset(root, d, t * len);
                    o.addScaledVector(n, 0.062 * len * std::sin(t * math::kPi));
                    return o;
                };
                const math::Color stemCol = strIs(f, "painted") ? purple : color;
                stem(path, along, 0.0024, 0.00058, stemCol, 5, 3);
                for (int k = 0; k < segments; k++) {
                    for (const double sign : {-1.0, 1.0}) {
                        const double t =
                            (k + 0.44 + 0.15 * sign +
                             0.105 * std::sin(k * turn + root.x * 41.0)) /
                            segments;
                        const math::Vec3 v = path(t);
                        const double phase =
                            k * turn + sign * 1.18 + root.y * 11.0;
                        math::Vec3 dir = along;
                        dir.multiplyScalar(sign);
                        dir.addScaledVector(
                            d, 0.32 + 0.54 * t + 0.08 * std::sin(phase));
                        dir.normalize();
                        const double w =
                            math::jsMin(0.47 * len, halfWidth) *
                            (1.0 - 0.43 * t) *
                            (0.67 + 0.33 * std::sin(math::kPi * std::sqrt(t))) *
                            (1.0 + 0.091 * std::sin(phase));
                        math::Color tint = color;
                        tint.multiplyScalar(
                            0.88 + 0.23 * t + 0.07 * std::cos(phase));
                        if (strIs(f, "painted"))
                            tint.lerp(purple, 0.25 * std::pow(1.0 - t, 3.0));
                        segment(v, dir, n, w,
                                (len / segments) *
                                    (strIs(style, "round") ? 0.49 : 0.5),
                                tint, style, 0.17 * sign + 0.18 * std::sin(phase));
                    }
                }
                segment(path(0.9), d, n, len * 0.21, len * 0.079, color, "small",
                        0.0);
            }

            void maidenhair(const std::function<math::Vec3(double)>& path,
                            const math::Vec3& side,
                            const math::Vec3& d,
                            const math::Color& col,
                            double open) {
                const bool northern = strIs(f, "pedatum");
                const int arms = northern ? 8 : 6;
                for (int k = 0; k < arms; k++) {
                    const double sign = k % 2 ? 1.0 : -1.0;
                    const double t = (k + 0.5) / arms;
                    const math::Vec3 root =
                        path(northern ? 0.96 : 0.31 + 0.62 * t);
                    math::Vec3 direction;
                    if (northern) {
                        direction = d;
                        direction.multiplyScalar(
                            std::cos(sign * t * 1.82));
                        direction.addScaledVector(
                            side, std::sin(sign * t * 1.82));
                    } else {
                        direction = side;
                        direction.multiplyScalar(sign);
                        direction.addScaledVector(d, 0.36 + t * 0.65);
                        direction.normalize();
                    }
                    const double length =
                        (northern ? 0.44 : 0.34) * (1.0 - 0.33 * t) * open;
                    math::Vec3 across = up;
                    across.cross(direction);
                    across.normalize();
                    std::function<math::Vec3(double)> pinna = [&](double u) {
                        math::Vec3 o = offset(root, direction, length * u);
                        o.addScaledVector(
                            up, length * (0.132 * std::sin(math::kPi * u) +
                                          (northern ? -0.08 : 0.17) * u));
                        o.addScaledVector(across, 0.14 * sign * length * u * u);
                        return o;
                    };
                    stem(pinna, across, 0.0023, 0.0006, charcoal, 9, 4);
                    const int pairs = northern ? 10 : 5;
                    for (int j = 0; j < pairs; j++) {
                        for (const double flank : {-1.0, 1.0}) {
                            const double u =
                                (j + 0.71 + 0.18 * flank) / pairs;
                            const math::Vec3 point = pinna(u);
                            math::Vec3 axis = across;
                            axis.multiplyScalar(flank);
                            axis.addScaledVector(direction, 0.48 + 0.61 * u);
                            axis.normalize();
                            const double size =
                                length * (northern ? 0.115 : 0.208) *
                                (1.14 - 0.39 * u) *
                                (1.0 + 0.11 * std::cos(j * turn + k));
                            const math::Vec3 base = offset(point, axis, size * 0.54);
                            std::function<math::Vec3(double)> line =
                                [&](double tt) {
                                    math::Vec3 o = point;
                                    o.lerp(base, tt);
                                    return o;
                                };
                            stem(line, direction, 0.0013, 0.00052, charcoal, 1, 3);
                            segment(base, axis, up, size,
                                    size * (northern ? 0.57 : 0.77) * pWidth, col,
                                    "fan", 0.3 * std::sin(j * turn + k));
                        }
                    }
                }
            }

            math::Color shadePinna(const math::Color& col, double t, int k,
                                   double sign) const {
                math::Color c = col;
                c.multiplyScalar((0.83 + 0.25 * t) *
                                 (1.0 + 0.076 * std::sin(k * turn + sign)));
                if (strIs(f, "painted"))
                    c.lerp(green, 0.28 * std::pow(std::sin(math::kPi * t), 2.0));
                return c;
            }

            void run(int count) {
                const double start = rng() * 2.0 * math::kPi;
                const double frondArch = p.frondArch.value_or(1.0);
                const double unfurl = p.unfurl.value_or(1.0);
                const double pWidthVal = p.frondWidth.value_or(1.0);
                for (int idx = 0; idx < count; idx++) {
                    const double i = idx;
                    const double age = (i + 0.28) / count;
                    const bool fertile = strIs(f, "sensitive")
                                             ? idx == 0 && rng() < .45
                                             : (strIs(f, "deer") || strIs(f, "royal") ||
                                                strIs(f, "ostrich")) &&
                                                   i < std::floor(
                                                           count *
                                                           (strIs(p.species,
                                                                  "Cinnamon Fern")
                                                                ? .24
                                                                : .19));
                    const double az =
                        start + i * turn + jitter() * 0.25;
                    const math::Vec3 d{std::sin(az), 0.0, std::cos(az)};
                    const math::Vec3 side{std::cos(az), 0.0, -std::sin(az)};
                    const bool juvenile =
                        !strIs(p.species, "Cinnamon Fern") && count > 5 &&
                        idx == static_cast<int>(std::floor(count * 0.25)) && !dry;
                    const double open = clamp(
                        unfurl *
                        (juvenile ? 0.25 : fresh ? 0.35 + 0.59 * age : 1.0));
                    const double vigor = 1.0 + 0.115 * jitter();
                    math::Vec3 base = d;
                    base.multiplyScalar(
                        (strIs(f, "sensitive")   ? .23
                         : strIs(f, "bracken")   ? 0.244
                         : strIs(f, "nest")      ? 0.099
                                                 : 0.055) *
                        std::sqrt(age));
                    const bool vase = strIs(f, "ostrich") || strIs(f, "royal");
                    const bool wide = strIs(f, "boston") || strIs(f, "deer") ||
                                      strIs(f, "tongue");
                    const double reach =
                        s.spread *
                        (strIs(f, "sensitive") ? .43
                         : maiden              ? 0.54
                         : fine                ? 0.75
                                               : 0.86) *
                        (fertile
                             ? 0.19
                             : strIs(p.species, "Christmas Fern")
                                   ? .42 + .64 * age
                                   : 0.14 + 0.86 * std::pow(age, 0.68)) *
                        (0.25 + 0.75 * open) * vigor;
                    const double slope =
                        strIs(f, "sensitive") ? .37
                        : fertile            ? 0.15
                        : maiden             ? 0.38
                        : vase               ? 0.51
                        : strIs(f, "sword")  ? 0.825
                        : wide               ? 0.89
                                             : 0.765;
                    const double end =
                        ((strIs(p.species, "Christmas Fern") ? .72 : .899) -
                         slope * age *
                             math::jsMin(1.04, frondArch) * open) *
                        vigor * (0.69 + 0.31 * open);
                    const double lift =
                        (fertile        ? 0.041
                         : maiden       ? 0.108
                         : strIs(f, "boston") ? 0.16 + 0.198 * age
                         : strIs(f, "deer")   ? 0.08 + 0.108 * age
                                              : 0.084 + 0.166 * age) *
                        frondArch * open;
                    const double skew = 0.124 * jitter();
                    std::function<math::Vec3(double)> path = [&](double t) {
                        math::Vec3 o = offset(base, d,
                                              reach * t * (0.64 + 0.36 * t));
                        o.addScaledVector(
                            up, math::jsMax(0.018 * t,
                                            end * t + lift * std::sin(math::kPi * t)));
                        o.addScaledVector(side, skew * std::sin(math::kPi * t));
                        return o;
                    };
                    std::function<math::Vec3(double)> tangent = [&](double t) {
                        math::Vec3 o = path(math::jsMin(1.0, t + 0.002));
                        o.sub(path(math::jsMax(0.0, t - 0.002)));
                        o.normalize();
                        return o;
                    };
                    std::function<math::Vec3(double)> normalFn = [&](double t) {
                        math::Vec3 nrm = tangent(t);
                        nrm.cross(side);
                        nrm.normalize();
                        return nrm;
                    };
                    const double freshMix =
                        strIs(f, "copper")
                            ? clamp(1.2 - 3.4 * age)
                            : strIs(f, "painted")
                                  ? 0.74
                                  : 0.025 + 0.29 * std::pow(1.0 - age, 1.4);
                    math::Color color = mixColor(green, tip, freshMix);
                    color.multiplyScalar(
                        1.06 - 0.21 * age + 0.32 * jitter());
                    const double hue =
                        std::sin(az * 3.1) * p.variation * (lobed ? 0.51 : 1.0);
                    color.r *= 0.89 + 0.24 * hue;
                    color.b *= 1.13 - 0.27 * hue;
                    const math::Color stemColor =
                        maiden ? charcoal
                        : strIs(f, "painted") ? purple
                        : (fertile && !strIs(f, "deer"))
                            ? bronze
                            : mixColor(green, tip, 0.44);
                    const double thick =
                        maiden ? 0.0025 : strap ? 0.008 : 0.0048;
                    const bool bare = (strap || lobed) && open > 0.064;
                    if (bare)
                        stem([&](double t) { return path(t * s.stipe.value_or(0.0)); },
                             side, thick, thick * 0.68, stemColor,
                             static_cast<int>(
                                 math::jsMax(3.0,
                                             std::ceil(28.0 *
                                                       s.stipe.value_or(0.0)))),
                             5);
                    else
                        stem(path, side, thick, thick * 0.19, stemColor, 28);
                    const double scale =
                        (0.25 + 0.75 * open) * pWidthVal * vigor;
                    if (open < 0.99) {
                        const math::Vec3 top = path(1.0);
                        const math::Vec3 axis = tangent(1.0);
                        const math::Vec3 nrm = normalFn(1.0);
                        const double radius =
                            (0.012 + 0.048 * (1.0 - open)) *
                            (maiden ? 0.68 : 1.0);
                        std::function<math::Vec3(double)> curl = [&](double t) {
                            const double a = t * math::kPi * 3.39;
                            const double r = radius * (1.0 - 0.89 * t);
                            math::Vec3 o = top;
                            o.addScaledVector(nrm, radius - r * std::cos(a));
                            o.addScaledVector(axis, r * std::sin(a));
                            return o;
                        };
                        stem(curl, side, radius * 0.157, radius * 0.094, tip, 38,
                             6);
                    }
                    if (open > 0.064) {
                        if (strap || lobed) {
                            simpleBlade(path, side, normalFn,
                                        s.stipe.value_or(0.0), color, az, scale);
                        } else if (maiden) {
                            maidenhair(path, side, d, color, open);
                        } else {
                            const double pairs = math::jsMax(
                                3.0,
                                math::jsRound(s.pairs.value_or(0.0) *
                                              (0.69 + 0.31 * open)));
                            const int pairCount = static_cast<int>(pairs);
                            const double stipe = s.stipe.value_or(0.0);
                            for (int k = 0; k < pairCount; k++) {
                                for (const double sign : {-1.0, 1.0}) {
                                    const double stagger =
                                        0.12 * std::sin(k * turn + sign + az);
                                    const double shapeF =
                                        (k + 0.47 + 0.135 * sign + stagger) / pairs;
                                    const double v =
                                        1.0 - std::pow(1.0 - shapeF,
                                                       fine ? 1.08 : 1.25);
                                    const double u = stipe + (1.0 - stipe) * v;
                                    const math::Vec3 root = path(u);
                                    const math::Vec3 axis = tangent(u);
                                    const math::Vec3 nrm = normalFn(u);
                                    const double pitch =
                                        (strIs(f, "sword") ? 0.41
                                         : strIs(f, "royal") ? 0.48
                                                            : 0.21) +
                                        0.7 * stagger;
                                    math::Vec3 dir = side;
                                    dir.multiplyScalar(sign);
                                    dir.addScaledVector(axis,
                                                        pitch + 0.45 * v * v);
                                    dir.addScaledVector(
                                        nrm, 0.16 * std::sin(az + v * 6.0) +
                                                 0.55 * stagger);
                                    dir.normalize();
                                    double shape;
                                    if (strIs(f, "ostrich"))
                                        shape = std::pow(
                                                    std::sin(math::kPi * v),
                                                    0.58) *
                                                (0.48 + 0.94 * v);
                                    else if (strIs(f, "bracken") ||
                                             strIs(f, "leather") ||
                                             (strIs(f, "sensitive") && !fertile))
                                        shape = 1.32 - 1.19 * v;
                                    else if (strIs(f, "deer"))
                                        shape = std::pow(
                                            std::sin(math::kPi * v), 0.43);
                                    else
                                        shape =
                                            (0.55 +
                                             0.48 *
                                                 std::pow(std::sin(math::kPi * v),
                                                          0.67)) *
                                            (1.0 - 0.86 * std::pow(v, 4.0));
                                    const bool contracted =
                                        strIs(p.species, "Christmas Fern") &&
                                        v > .69 && age < .48;
                                    const double length = math::jsMax(
                                        0.006,
                                        (contracted ? .53 : 1.0) *
                                            s.width.value_or(0.0) * scale *
                                            shape * (1.0 + 0.14 * jitter()));
                                    math::Color col = shadePinna(color, v, k, sign);
                                    if (fertile &&
                                        (!strIs(f, "royal") || v > 0.58)) {
                                        const math::Color spores =
                                            strIs(f, "deer") ? col : bronze;
                                        if (strIs(f, "sensitive")) {
                                            const math::Color brown =
                                                math::Color::fromHex("#56361e");
                                            for (int b = 0; b < 5; b++)
                                                segment(
                                                    offset(root, dir, b * .014),
                                                    dir, nrm, .019, .011, brown,
                                                    "round", .2);
                                        } else if (strIs(f, "royal")) {
                                            feather(root, dir, nrm,
                                                    length * 0.57, spores,
                                                    "round", 5, 0.026);
                                        } else {
                                            segment(
                                                root, dir, nrm,
                                                length *
                                                    (strIs(f, "deer") ? 0.58
                                                                      : 0.31),
                                                strIs(f, "ostrich") ? 0.014
                                                                    : 0.008,
                                                spores, "small", 0.0);
                                        }
                                    } else if (fine) {
                                        const double divisions =
                                            strIs(f, "royal")     ? 5.0
                                            : strIs(f, "bracken") ? 10.0
                                            : strIs(f, "lady")    ? 6.0
                                                                  : 7.0;
                                        const double halfWidth =
                                            (strIs(f, "royal")     ? 0.056
                                             : strIs(f, "lady")    ? 0.036
                                             : strIs(f, "bracken") ? 0.056
                                                                   : 0.045) *
                                            scale * (0.56 + 0.44 * shape);
                                        feather(
                                            root, dir, nrm, length, col,
                                            (strIs(f, "copper") ||
                                                     strIs(f, "royal") ||
                                                     strIs(f, "leather"))
                                                ? "round"
                                                : "small",
                                            static_cast<int>(divisions),
                                            halfWidth);
                                    } else {
                                        const double width =
                                            (strIs(f, "sensitive") ? 0.034
                                             : strIs(p.species, "Christmas Fern")
                                                   ? .023
                                             : strIs(f, "sword")   ? 0.013
                                             : strIs(f, "deer")    ? 0.018
                                             : strIs(f, "boston")  ? 0.016
                                                                   : 0.015) *
                                            scale * (0.56 + 0.44 * shape);
                                        segment(
                                            root, dir, nrm, length, width, col,
                                            strIs(f, "sword") ||
                                                    strIs(f, "ostrich")
                                                ? "saw"
                                                : "round",
                                            0.33 * std::sin(u * 7.0 + az +
                                                            0.65 * sign));
                                    }
                                }
                            }
                        }
                    }
                }
            }
        };

        void paintFern(MapBuffers& out,
                       const Recipe& p,
                       const Profile& profile,
                       uint32_t seed,
                       NoiseSource& field,
                       bool mesh) {
            FernSurface surface = fernSurfaces(out, p, profile.cover, field, mesh);
            ProjectedAtlas atlas(out, p, profile.cover.spread, mesh ? 3u : 4u,
                                 &surface);
            JsRandom rng(seed);
            FernDraw draw(p, profile.cover, seed, rng, atlas);
            const double variantMul = strIs(p.variant, "sparse")  ? 0.55
                                      : strIs(p.variant, "lush")  ? 1.32
                                                                  : 1.0;
            const double count =
                p.density != 0.0
                    ? math::jsMax(
                          1.0, math::jsRound(p.density * profile.cover.count *
                                             variantMul))
                    : 0.0;
            if (count > 0.0) draw.run(static_cast<int>(count));
        }

        // ── plants/wild-organs.js + plants/surfaces.js frame() ────────────────

        const double kGoldenTurn = math::kPi * (3.0 - std::sqrt(5.0));

        inline math::Vec3 rayOf(double a) {
            return math::Vec3{std::cos(a), 0.0, std::sin(a)};
        }
        inline math::Vec3 shiftOf(const math::Vec3& p, const math::Vec3& d, double l) {
            math::Vec3 o = p;
            o.addScaledVector(d, l);
            return o;
        }
        inline math::Color paintCol(const char* hex) { return math::Color::fromHex(hex); }

        /* plants/surfaces.js frame(): orthonormal basis around an axis. */
        struct Frame {
            math::Vec3 u, v;
            explicit Frame(const math::Vec3& axis) {
                const math::Vec3 other =
                    std::fabs(axis.x) < 0.9 ? math::Vec3{1.0, 0.0, 0.0}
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

        /* plants/wild-organs.js profiles[]: half-width along a blade. */
        double bladeProfile(const char* shape, double t) {
            if (strIs(shape, "lance"))
                return std::pow(std::sin(math::kPi * std::pow(t, 0.78)), 0.95);
            if (strIs(shape, "oval"))
                return std::pow(std::sin(math::kPi * std::pow(t, 0.9)), 0.62);
            if (strIs(shape, "strap"))
                return math::jsMin(1.0, 0.45 + 3.0 * t) * std::sqrt(1.0 - std::pow(t, 4.0));
            if (strIs(shape, "linear"))
                return math::jsMin(1.0, 0.6 + 4.0 * t) * std::pow(1.0 - t * t, 0.8);
            if (strIs(shape, "spoon"))
                return t < 0.72
                           ? 0.2 + 0.8 * std::pow(
                                           std::sin(math::kPi * 0.5 *
                                                    math::jsMax(0.0, (t - 0.25) / 0.47)),
                                           1.6)
                           : std::sqrt(math::jsMax(
                                 0.0, 1.0 - std::pow((t - 0.72) / 0.28, 2.4)));
            if (strIs(shape, "wedge"))
                return (0.1 + 0.9 * std::pow(t, 0.8)) *
                       std::sqrt(math::jsMax(0.0, 1.0 - std::pow(t, 9.0)));
            if (strIs(shape, "fan")) return 0.1 + 0.9 * std::pow(t, 0.8);
            if (strIs(shape, "heart"))
                return (0.1 + 0.9 * std::pow(t, 0.7)) *
                       std::pow(math::jsMax(0.0, 1.0 - std::pow(t, 12.0)), 0.4);
            if (strIs(shape, "round"))
                return std::pow(
                    std::sqrt(math::jsMax(0.0, 1.0 - std::pow(2.0 * t - 1.0, 2.0))),
                    0.8);
            if (strIs(shape, "obovate"))
                return (0.13 + 0.87 *
                                    std::sin(math::kPi * 0.5 *
                                             math::jsMin(1.0, t / 0.68))) *
                       (t < 0.68
                            ? 1.0
                            : std::sqrt(math::jsMax(
                                  0.0, 1.0 - std::pow((t - 0.68) / 0.32, 2.2))));
            if (strIs(shape, "tepal"))
                return (0.35 + 0.65 *
                                    std::sin(math::kPi * 0.5 *
                                             math::jsMin(1.0, t / 0.45))) *
                       (t < 0.45
                            ? 1.0
                            : std::pow(std::cos(((t - 0.45) / 0.55) * math::kPi * 0.5),
                                       0.7));
            if (strIs(shape, "ray"))
                return math::jsMin(1.0, 0.35 + 2.4 * t) *
                       std::sqrt(math::jsMax(0.0, 1.0 - std::pow(t, 7.0)));
            return 0.0;
        }

        /* three.js CatmullRomCurve3.getPoint (open, centripetal, tension 0.5). */
        math::Vec3 lerpPoint(const std::vector<math::Vec3>& points, double t) {
            math::Vec3 o = points[0];
            o.lerp(points[1], t);
            return o;
        }

        math::Vec3 catmullRomPoint(const std::vector<math::Vec3>& points, double t) {
            const int64_t l = static_cast<int64_t>(points.size());
            const double p = static_cast<double>(l - 1) * t;
            int64_t intPoint = static_cast<int64_t>(std::floor(p));
            double weight = p - static_cast<double>(intPoint);
            if (weight == 0.0 && intPoint == l - 1) {
                intPoint = l - 2;
                weight = 1.0;
            }
            math::Vec3 p0, p1, p2, p3;
            if (intPoint > 0) {
                p0 = points[static_cast<size_t>((intPoint - 1) % l)];
            } else {
                p0 = points[0];
                p0.sub(points[1]);
                p0.add(points[0]);
            }
            p1 = points[static_cast<size_t>(intPoint % l)];
            p2 = points[static_cast<size_t>((intPoint + 1) % l)];
            if (intPoint + 2 < l) {
                p3 = points[static_cast<size_t>((intPoint + 2) % l)];
            } else {
                p3 = points[static_cast<size_t>(l - 1)];
                p3.sub(points[static_cast<size_t>(l - 2)]);
                p3.add(points[static_cast<size_t>(l - 1)]);
            }
            auto dist2 = [](const math::Vec3& a, const math::Vec3& b) {
                const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
                return dx * dx + dy * dy + dz * dz;
            };
            double dt0 = std::pow(dist2(p0, p1), 0.25);
            double dt1 = std::pow(dist2(p1, p2), 0.25);
            double dt2 = std::pow(dist2(p2, p3), 0.25);
            if (dt1 < 1e-4) dt1 = 1.0;
            if (dt0 < 1e-4) dt0 = dt1;
            if (dt2 < 1e-4) dt2 = dt1;
            auto comp = [&](double x0, double x1, double x2, double x3) {
                double tang1 =
                    (x1 - x0) / dt0 - (x2 - x0) / (dt0 + dt1) + (x2 - x1) / dt1;
                double tang2 =
                    (x2 - x1) / dt1 - (x3 - x1) / (dt1 + dt2) + (x3 - x2) / dt2;
                tang1 *= dt1;
                tang2 *= dt1;
                const double c0 = x1;
                const double c1 = tang1;
                const double c2 = -3.0 * x1 + 3.0 * x2 - 2.0 * tang1 - tang2;
                const double c3 = 2.0 * x1 - 2.0 * x2 + tang1 + tang2;
                const double tt2 = weight * weight;
                const double tt3 = tt2 * weight;
                return c0 + c1 * weight + c2 * tt2 + c3 * tt3;
            };
            return {comp(p0.x, p1.x, p2.x, p3.x), comp(p0.y, p1.y, p2.y, p3.y),
                    comp(p0.z, p1.z, p2.z, p3.z)};
        }

        struct CurveOpts {
            int sides = 5;
            int steps = -1;  /* <0: JS default (points.length > 2 ? 7 : 1) */
        };

        struct Organs {
            ProjectedAtlas& batch;
            double scale;
            double line;
            double squash = 1.0;  /* nativeLeaf(p)?.herb is null for shipped recipes */
            math::Vec3 up{0.0, 1.0, 0.0};

            struct Vert {
                math::Vec3 pos;
                math::Color col;
                double u = 0.0;
                double v = 0.0;
            };

            Organs(ProjectedAtlas& b, double scale_, double line_)
                : batch(b), scale(scale_), line(line_) {}

            void vertex(math::Vec3 pos, int panel, double u, double v, math::Color col) {
                if (pos.y < 0.0) pos.y *= 0.04;
                pos.multiplyScalar(scale);
                batch.vertex(pos, up,
                             0.5 + 0.25 * (static_cast<double>(panel % 2) + 0.055 + 0.89 * u),
                             0.5 + 0.25 * (static_cast<double>(panel >> 1) + 0.055 +
                                           0.89 * v * (panel ? 1.0 : squash)),
                             col);
            }

            template <typename Fn>
            void grid(int rows, int cols, int panel, Fn sample) {
                for (int j = 0; j <= rows; j++) {
                    for (int i = 0; i <= cols; i++) {
                        const Vert vert = sample(static_cast<double>(j) / rows,
                                                 static_cast<double>(i) / cols, j, i);
                        vertex(vert.pos, panel, vert.u, vert.v, vert.col);
                        if (i && j) {
                            const uint64_t k = batch.count - 1u;
                            batch.quad(k - static_cast<uint64_t>(cols) - 2u,
                                       k - static_cast<uint64_t>(cols) - 1u, k, k - 1u);
                        }
                    }
                }
            }

            struct Plane {
                math::Vec3 base, dir, axis, across;
                double pitch = 0.0, droop = 0.0, roll = 0.0, k = 0.0;

                Plane(const math::Vec3& base_,
                      const math::Vec3& dir_,
                      const math::Vec3& axis_,
                      double length,
                      double pitch_,
                      double droop_,
                      double roll_)
                    : base(base_), dir(dir_), axis(axis_), pitch(pitch_), droop(droop_),
                      roll(roll_), k(droop_ / length) {
                    across = dir;
                    across.cross(axis);
                    across.normalize();
                }
                math::Vec3 operator()(double x, double y, double lift = 0.0) const {
                    const double e = pitch - k * y;
                    const bool flat = std::fabs(droop) < 1e-3;
                    const double out = flat ? y * std::cos(pitch)
                                            : (std::sin(pitch) - std::sin(e)) / k;
                    const double rise = flat ? y * std::sin(pitch)
                                             : (std::cos(e) - std::cos(pitch)) / k;
                    math::Vec3 normal = dir;
                    normal.multiplyScalar(-std::sin(e));
                    normal.addScaledVector(axis, std::cos(e));
                    math::Vec3 p = base;
                    p.addScaledVector(dir, out);
                    p.addScaledVector(axis, rise);
                    p.addScaledVector(across, x * std::cos(roll) - lift * std::sin(roll));
                    p.addScaledVector(normal, lift * std::cos(roll) + x * std::sin(roll));
                    return p;
                }
            };

            static Plane plane(const math::Vec3& base,
                               const math::Vec3& dir,
                               const math::Vec3& axis,
                               double length,
                               double pitch,
                               double droop,
                               double roll = 0.0) {
                return Plane(base, dir, axis, length, pitch, droop, roll);
            }

            math::Vec3 curve(const std::vector<math::Vec3>& points,
                             double r0,
                             double r1,
                             const math::Color& colour,
                             const CurveOpts& o = CurveOpts{}) {
                const bool hasPath = points.size() > 2u;
                const int steps = o.steps >= 0 ? o.steps : (hasPath ? 7 : 1);
                auto at = [&](double t) -> math::Vec3 {
                    if (hasPath) return catmullRomPoint(points, t);
                    return lerpPoint(points, t);
                };
                struct Ring {
                    math::Vec3 centre, a, b;
                };
                std::vector<Ring> rings;
                rings.reserve(static_cast<size_t>(steps) + 1u);
                math::Vec3 u;
                bool uSet = false;
                for (int j = 0; j <= steps; j++) {
                    const double t = static_cast<double>(j) / steps;
                    math::Vec3 dir = at(math::jsMin(1.0, t + 0.02));
                    dir.sub(at(math::jsMax(0.0, t - 0.02)));
                    dir.normalize();
                    if (!uSet) {
                        Frame f(dir);
                        u = f.u;  /* frame(dir)(0) is the u basis exactly */
                        uSet = true;
                    }
                    math::Vec3 nu = u;
                    nu.addScaledVector(dir, -u.dot(dir));
                    nu.normalize();
                    u = nu;
                    math::Vec3 b = dir;
                    b.cross(u);
                    rings.push_back({at(t), u, b});
                }
                grid(steps, o.sides, 0, [&](double t, double x, int j, int) -> Vert {
                    const Ring& ring = rings[static_cast<size_t>(j)];
                    const double r = math::jsMax(line, r0 + (r1 - r0) * t);
                    math::Vec3 pos = ring.centre;
                    pos.addScaledVector(ring.a, r * std::cos(x * 2.0 * math::kPi));
                    pos.addScaledVector(ring.b, r * std::sin(x * 2.0 * math::kPi));
                    math::Color c = colour;
                    c.lerp(colour, t);
                    return {pos, c, x, 0.01 + 0.02 * t};
                });
                return at(1.0);
            }

            struct StripOpts {
                math::Vec3 axis{0.0, 1.0, 0.0};
                double pitch = 0.5, droop = 0.6, roll = 0.0;
                const char* shape = "lance";
                int rows = 7, cols = 2;
                double fold = 0.16, lobes = 0.0, depth = 0.6, sweep = 0.6, teeth = 0.0;
                int panel = 0;
                double ripple = 0.0;
                const math::Color* edge = nullptr;
                double thick = 0.0, notch = 0.0, fringe = 0.0;
                std::function<void(math::Color&, double, double)> shade;
            };

            /* plants/wild-organs.js strip(): strap, lance, spoon, lobed blades. */
            void strip(const math::Vec3& base,
                       const math::Vec3& dir,
                       double length,
                       double width,
                       math::Color colour,
                       const StripOpts& o) {
                const Plane at = plane(base, dir, o.axis, length, o.pitch, o.droop, o.roll);
                int rows = o.rows;
                if (o.lobes != 0.0) rows = static_cast<int>(o.lobes * 4.0);
                if (o.thick != 0.0) {
                    static const double kThick[7][2] = {{-1.0, 0.0},   {0.0, 0.12},
                                                       {1.0, 0.0},     {0.55, -0.62},
                                                       {0.0, -1.15},   {-0.55, -0.62},
                                                       {-1.0, 0.0}};
                    grid(rows, 6, o.panel, [&](double t, double u, int j, int) -> Vert {
                        const double w =
                            width * (j == rows ? 0.12 : math::jsMax(0.1, bladeProfile(o.shape, t)));
                        const int idx = static_cast<int>(math::jsRound(u * 6.0));
                        const double px = kThick[idx][0], pz = kThick[idx][1];
                        math::Color c = colour;
                        c.multiplyScalar(0.82 + 0.24 * t + (pz != 0.0 ? 0.0 : 0.08));
                        if (o.edge) c.lerp(*o.edge, 0.8 * math::jsMax(0.0, 3.4 * t - 2.4));
                        return {at(px * w, length * t, pz * w * o.thick), c,
                                0.15 + 0.1 * u, 0.06 * t};
                    });
                    return;
                }
                grid(rows, o.cols, o.panel, [&](double t, double u, int j, int i) -> Vert {
                    const double x = 2.0 * u - 1.0;
                    double w = width *
                               math::jsMax(j == rows ? 0.02 : 0.06, bladeProfile(o.shape, t));
                    if (strIs(o.shape, "fan") && j == rows) w *= 0.94;
                    if (o.lobes != 0.0)
                        w *= 1.0 - o.depth *
                                     (0.5 + 0.5 * std::cos((static_cast<double>(j) * math::kPi) / 2.0)) *
                                     math::jsMin(1.0, 6.0 * t);
                    else if (o.teeth != 0.0 && (j % 2))
                        w *= 1.0 - o.teeth;
                    double y = length * t +
                               (o.lobes != 0.0 ? o.sweep * std::fabs(x) * w * (t < 0.98 ? 1.0 : 0.0)
                                               : 0.0);
                    if (o.notch != 0.0)
                        y -= length * o.notch * std::pow(t, 5.0) *
                             std::pow(1.0 - std::fabs(x), 1.4);
                    if (strIs(o.shape, "fan")) y -= length * 0.13 * t * x * x;
                    if (o.fringe != 0.0 && (i % 2)) y -= length * o.fringe * std::pow(t, 8.0);
                    const double lift =
                        w * (o.fold * x * x * 2.0 + o.ripple * std::sin(9.0 * t + 5.0 * x));
                    math::Color c = colour;
                    c.multiplyScalar(0.8 + 0.24 * t +
                                     (std::fabs(x) < 0.05 && !o.panel ? 0.1 : 0.0));
                    if (o.shade) o.shade(c, t, x);
                    return {at(x * w, y, lift), c, u, 0.04 + 0.92 * t};
                });
            }

            struct OutlinePt {
                double x = 0.0, y = 0.0, n = 0.0;
            };

            struct PlateOpts {
                math::Vec3 axis{0.0, 1.0, 0.0};
                double pitch = 0.2, droop = 0.5, roll = 0.0;
                int rings = 3;
                double cup = 0.12, nerve = 0.0;
                bool palmate = false;
                double width = 1.0;
                double teeth = 0.0;
                int panel = 0;
                double wave = 0.0;
                std::function<void(math::Color&, double, double, double)> shade;
            };

            /* plants/wild-organs.js plate(): outline visible from the petiole. */
            void plate(const math::Vec3& base,
                       const math::Vec3& dir,
                       double length,
                       const std::vector<OutlinePt>& points,
                       math::Color colour,
                       const PlateOpts& o) {
                const Plane at = plane(base, dir, o.axis, length, o.pitch, o.droop, o.roll);
                std::vector<OutlinePt> line;
                line.reserve(points.size() * 2u);
                for (const OutlinePt& q : points) line.push_back(q);
                for (int i = static_cast<int>(points.size()) - 2; i >= 0; i--) {
                    const OutlinePt& q = points[static_cast<size_t>(i)];
                    line.push_back({-q.x, q.y, q.n});
                }
                double wide = points[0].x, low = points[0].y, highish = points[0].y;
                for (const OutlinePt& q : points) {
                    wide = math::jsMax(wide, q.x);
                    low = math::jsMin(low, q.y);
                    highish = math::jsMax(highish, q.y);
                }
                const double high = highish - low;
                grid(o.rings, static_cast<int>(line.size()) - 1, o.panel,
                     [&](double t, double u, int j, int i) -> Vert {
                         const OutlinePt& q = line[static_cast<size_t>(i)];
                         const double px = q.x, py = q.y;
                         const double s =
                             t * (o.teeth != 0.0 && j == o.rings && (i % 2) ? 1.0 - o.teeth
                                                                          : 1.0);
                         const double x = px * s * o.width, y = py * s;
                         math::Color c = colour;
                         c.multiplyScalar(0.88 + 0.16 * t + o.nerve * q.n);
                         if (o.shade) o.shade(c, t, x, y);
                         const double lift =
                             o.cup * (x * x) * 1.6 + o.wave * t * t * std::sin(i * 1.7);
                         return {at(x * length, y * length, lift * length), c,
                                 o.palmate ? u : 0.5 + (0.46 * px * s) / wide,
                                 o.palmate ? 0.45 + 0.02 * t : (py * s - low) / high};
                     });
            }

            struct LatheOpts {
                int sides = 8;
                double lobes = 0.0, flute = 0.0;
                int panel = 1;
                std::function<void(math::Color&, double, double, int)> shade;
            };

            /* plants/wild-organs.js lathe(): body of revolution, rows = [y, r]. */
            math::Vec3 lathe(const math::Vec3& base,
                             const math::Vec3& axis,
                             const std::vector<std::pair<double, double>>& rows,
                             math::Color colour,
                             const LatheOpts& o) {
                const Frame around(axis);
                grid(static_cast<int>(rows.size()) - 1, o.sides, o.panel,
                     [&](double t, double u, int j, int i) -> Vert {
                         const double y = rows[static_cast<size_t>(j)].first;
                         const double r = rows[static_cast<size_t>(j)].second;
                         const double f =
                             o.lobes != 0.0
                                 ? 1.0 + o.flute *
                                             std::cos(o.lobes * u * 2.0 * math::kPi) * t
                                 : 1.0;
                         math::Color c = colour;
                         if (o.shade) o.shade(c, t, u, i);
                         math::Vec3 pos = base;
                         pos.addScaledVector(axis, y);
                         pos.addScaledVector(around(u * 2.0 * math::kPi), r * f);
                         return {pos, c, u, 0.1 + 0.8 * t};
                     });
                math::Vec3 end = base;
                end.addScaledVector(axis, rows.back().first);
                return end;
            }

            /* plants/wild-organs.js ball(): lathe over a half sine. */
            void ball(const math::Vec3& centre,
                      const math::Vec3& axis,
                      double w,
                      double h,
                      math::Color colour,
                      int sides = 6,
                      int rows = 4,
                      int panel = 1) {
                std::vector<std::pair<double, double>> profile;
                profile.reserve(static_cast<size_t>(rows) + 1u);
                for (int j = 0; j <= rows; j++) {
                    const double a = math::kPi * (static_cast<double>(j) / rows - 0.5);
                    profile.emplace_back(h * std::sin(a),
                                         math::jsMax(w * 0.02, w * std::cos(a)));
                }
                LatheOpts o;
                o.sides = sides;
                o.panel = panel;
                o.shade = [](math::Color& c, double t, double, int) {
                    c.multiplyScalar(0.8 + 0.3 * t);
                };
                (void)lathe(centre, axis, profile, colour, o);
            }
        };

        // ── plants/wild-plans.js + plants/wild-plan.js (data-driven plan) ────

        /* wild-organs.js outlines[] (named outlines; inline palm() arrays are not
           represented because no shipped wildflower card plan uses them). */
        bool outlinePoints(const char* name, std::vector<Organs::OutlinePt>& out) {
            out.clear();
            if (strIs(name, "heart")) {
                out = {{0.0, -0.02, 0.0}, {0.1, -0.16, 0.0}, {0.24, -0.2, 0.0}, {0.38, -0.13, 0.0},
                       {0.47, 0.03, 0.0}, {0.47, 0.22, 0.0}, {0.4, 0.42, 0.0},  {0.27, 0.62, 0.0},
                       {0.12, 0.83, 0.0}, {0.0, 1.0, 0.0}};
            } else if (strIs(name, "kidney")) {
                out = {{0.0, -0.02, 0.0}, {0.12, -0.27, 0.0}, {0.32, -0.33, 0.0},
                       {0.5, -0.2, 0.0},  {0.58, 0.04, 0.0},  {0.54, 0.28, 0.0},
                       {0.39, 0.48, 0.0}, {0.2, 0.59, 0.0},   {0.0, 0.62, 0.0}};
            } else if (strIs(name, "arrow")) {
                out = {{0.0, 0.05, 0.0}, {0.05, -0.02, 0.0}, {0.16, -0.28, 0.0},
                       {0.25, -0.62, 0.0}, {0.27, -0.3, 0.0},  {0.25, -0.02, 0.0},
                       {0.23, 0.16, 0.0},  {0.18, 0.38, 0.0},  {0.1, 0.65, 0.0},
                       {0.0, 1.0, 0.0}};
            } else if (strIs(name, "sorrel")) {
                out = {{0.0, 0.02, 0.0},  {0.03, -0.02, 0.0}, {0.1, -0.13, 0.0},
                       {0.15, -0.21, 0.0}, {0.13, -0.05, 0.0}, {0.13, 0.12, 0.0},
                       {0.13, 0.4, 0.0},   {0.09, 0.72, 0.0},  {0.0, 1.0, 0.0}};
            } else if (strIs(name, "hepatica")) {
                out = {{0.0, -0.02, 0.0}, {0.12, -0.24, 0.0}, {0.3, -0.26, 0.0},
                       {0.5, -0.1, 0.0},  {0.58, 0.14, 0.0},  {0.53, 0.35, 0.0},
                       {0.36, 0.36, 0.0}, {0.24, 0.34, 0.0},  {0.26, 0.5, 0.0},
                       {0.2, 0.7, 0.0},   {0.1, 0.81, 0.0},   {0.0, 0.85, 0.0}};
            } else if (strIs(name, "hepaticaSharp")) {
                out = {{0.0, -0.02, 0.0}, {0.12, -0.22, 0.0}, {0.3, -0.2, 0.0},
                       {0.52, 0.02, 0.0}, {0.69, 0.34, 0.0},  {0.46, 0.34, 0.0},
                       {0.23, 0.28, 0.0}, {0.25, 0.5, 0.0},   {0.16, 0.76, 0.0},
                       {0.0, 1.0, 0.0}};
            }
            return !out.empty();
        }

        struct LeafSpec {
            /* strip / blade fields (the JS spec object is spread into options) */
            Opt len, w, pitch, droop, roll, stir, fold, lobes, depth, sweep, teeth;
            Opt ripple, notch, fringe, thick, rows, cols, panel;
            /* plate fields */
            Opt nerve, cup, width, wave, rings;
            const char* shape = nullptr;
            const char* colour = nullptr;
            const char* edge = nullptr;
            const char* outline = nullptr;
            const char* stalkColour = nullptr;
            bool palmate = false;
            /* petiole */
            Opt petiole, stand, scatter, arch, uneven, fan, stalk;
            /* compound leaf */
            Opt pairs, start, rank, angle, branch, inner, girth;
            bool even = false, ternate = false;
            const LeafSpec* leaflet = nullptr;
            std::function<void(math::Color&, double, double)> shade;
            std::function<void(math::Color&, double, double, double)> plateShade;
        };

        struct BasalSet {
            double n = 0.0;
            int crowns = 1;
            Opt fan;   /* JS set.fan ?? 0.35 / 0.5 */
            double ring = 0.004;
            Opt lift;  /* absent: 0.001 * H */
            LeafSpec leaf;
        };

        struct StemLeaf {
            Opt at;
            Opt from;
            double to = 0.0;
            double n = 0.0;
            int whorl = 1;
            double taper = 0.45;
            double ranked = 0.0;
            double twist = 0.0;
            double jitter = 0.0;
            LeafSpec leaf;
        };

        struct PetalRing {
            int n = 0;
            double w = 0.0;
            double e0 = 0.35, e1 = 0.1;
            double from = 0.05, len = 1.0, ragged = 0.1, stir = 0.12, shift = 0.0, roll = 0.0;
            const char* shape = "obovate";
            int rows = 6, cols = 4;
            double fold = 0.1, lobes = 0.0, depth = 0.6, sweep = 0.6, teeth = 0.0;
            double ripple = 0.0, thick = 0.0, notch = 0.0, fringe = 0.0;
            int panel = 1;
            const char* colour = nullptr;
            std::function<void(math::Color&, double, double)> shade;
        };

        struct PlanFlower {
            double r = 0.0;
            std::vector<PetalRing> petals;
            bool hasDisc = false;
            double discW = 0.0, discH = 0.0;
            const char* discHex = nullptr;
            int discN = 26;
            double discPile = 0.13;
            bool hasStamens = false;
            int stamenN = 0;
            double stamenLen = 0.0, stamenSpread = 0.35;
            const char* stamenColour = "#e9e7b0";
            const char* stamenAnther = "#f1c232";
            double stamenFat = 0.035, stamenThin = 0.012, stamenLong = 1.5;
            bool stamenRing = false;
        };

        struct PlanHead {
            const char* type = "single";
            double lean = 0.45;
            double nod = 0.0, crook = 0.03, face = 0.3, zoom = 1.3;
            const char* stalk = nullptr;
            const char* colour = nullptr;
        };

        struct WildPlan {
            double stems = 5.0;
            double stature = 0.9;
            double uneven = 0.32;
            double girth = 0.002;
            double fine = 0.5;
            int sides = 6;
            int steps = 8;
            Opt root, splay, bow, curl, arch, creep, wave;
            const char* stemColour = nullptr;
            std::vector<BasalSet> basal;
            std::vector<StemLeaf> leaves;
            PlanHead head;
            PlanFlower flower;
            int sterile = 0;
        };

        const LeafSpec& crownAnemoneLeaflet() {
            static const LeafSpec leaf = [] {
                LeafSpec l;
                l.len = 0.024;
                l.w = 0.0036;
                l.shape = "lance";
                l.rows = 3.0;
                l.cols = 1.0;
                l.fold = 0.0;
                return l;
            }();
            return leaf;
        }

        /* wild-plans.js: Crown Anemone. */
        const WildPlan& crownAnemonePlan() {
            static const WildPlan plan = [] {
                WildPlan w;
                w.stems = 5.0;
                w.stature = 0.93;
                w.uneven = 0.3;
                w.girth = 0.0026;
                w.fine = 0.8;
                w.root = 0.12;
                w.splay = 0.45;
                w.bow = 0.12;

                BasalSet basal;
                basal.n = 11.0;
                basal.fan = 0.7;
                basal.leaf.petiole = 0.05;
                basal.leaf.stand = 1.0;
                basal.leaf.len = 0.09;
                basal.leaf.pairs = 3.0;
                basal.leaf.rank = 2.0;
                basal.leaf.inner = 4.0;
                basal.leaf.branch = 0.5;
                basal.leaf.girth = 0.0012;
                basal.leaf.start = 0.3;
                basal.leaf.leaflet = &crownAnemoneLeaflet();
                w.basal.push_back(basal);

                StemLeaf leaf;
                leaf.at = 0.74;
                leaf.n = 1.0;
                leaf.whorl = 5;
                leaf.leaf.len = 0.032;
                leaf.leaf.w = 0.009;
                leaf.leaf.pitch = 0.5;
                leaf.leaf.droop = 0.3;
                leaf.leaf.lobes = 3.0;
                leaf.leaf.depth = 0.75;
                leaf.leaf.sweep = 1.1;
                leaf.leaf.fold = 0.1;
                w.leaves.push_back(leaf);

                w.head.type = "single";
                w.head.lean = 0.4;

                w.flower.r = 0.036;
                PetalRing ring;
                ring.n = 7;
                ring.w = 0.38;
                ring.shape = "round";
                ring.e0 = 0.85;
                ring.e1 = 0.1;
                ring.ragged = 0.14;
                const math::Color eyeCol = math::Color::fromHex("#fbe3df");
                ring.shade = [eyeCol](math::Color& col, double t, double) {
                    col.lerp(eyeCol,
                             math::jsMin(1.0, math::jsMax(0.0, (0.13 + 0.12 - t) / 0.12)));
                };
                w.flower.petals.push_back(ring);
                w.flower.hasDisc = true;
                w.flower.discW = 0.13;
                w.flower.discH = 0.17;
                w.flower.discHex = "#221730";
                w.flower.discN = 20;
                w.flower.hasStamens = true;
                w.flower.stamenN = 34;
                w.flower.stamenLen = 0.22;
                w.flower.stamenSpread = 0.36;
                w.flower.stamenColour = "#3a2a52";
                w.flower.stamenAnther = "#1d1733";
                w.flower.stamenFat = 0.032;
                return w;
            }();
            return plan;
        }

        const WildPlan* wildPlanFind(const char* species) {
            if (strIs(species, "Crown Anemone")) return &crownAnemonePlan();
            return nullptr;
        }

        struct PlanDraw {
            const Recipe& p;
            const CoverSpec& s;
            const WildPlan& plan;
            Organs& organ;
            JsRandom& rng;
            double H = 0.0;
            double fade = 0.0;
            bool inBud = false;
            double climb = 1.0;
            double density = 1.0;
            double wide = 1.0;
            double phase = 0.0;
            double root = 0.0;
            double splay = 0.0;
            double drift = 0.0;
            math::Color green, petalColour, stemColour, twig;
            math::Vec3 up{0.0, 1.0, 0.0};

            PlanDraw(const Recipe& p_,
                     const CoverSpec& s_,
                     const WildPlan& plan_,
                     Organs& organ_,
                     JsRandom& rng_)
                : p(p_), s(s_), plan(plan_), organ(organ_), rng(rng_) {}

            double vary(double range = 0.3) {
                return 1.0 + (rng() - 0.5) * range * p.variation;
            }

            void blade(const math::Vec3& base,
                       const LeafSpec& spec,
                       double size,
                       const math::Vec3& normal,
                       const math::Vec3& dir) {
                math::Color colour = spec.colour
                                         ? paintCol(spec.colour).lerp(paintCol("#b4924f"), fade)
                                         : green;
                colour.multiplyScalar(vary(0.42));
                const double length = spec.len.value_or(0.0) * size;
                Organs::StripOpts o;
                o.axis = normal;
                o.pitch = spec.pitch.value_or(0.4) + (rng() - 0.5) * spec.stir.value_or(0.3);
                o.droop = spec.droop.value_or(0.6) * vary(0.5);
                o.roll = (rng() - 0.5) * spec.roll.value_or(0.5);
                o.shape = spec.shape ? spec.shape : "lance";
                o.rows = static_cast<int>(spec.rows.value_or(7.0));
                o.cols = static_cast<int>(spec.cols.value_or(2.0));
                o.fold = spec.fold.value_or(0.16);
                o.lobes = spec.lobes.value_or(0.0);
                o.depth = spec.depth.value_or(0.6);
                o.sweep = spec.sweep.value_or(0.6);
                o.teeth = spec.teeth.value_or(0.0);
                o.panel = static_cast<int>(spec.panel.value_or(0.0));
                o.ripple = spec.ripple.value_or(0.0);
                o.thick = spec.thick.value_or(0.0);
                o.notch = spec.notch.value_or(0.0);
                o.fringe = spec.fringe.value_or(0.0);
                o.shade = spec.shade;
                math::Color edgeCol;
                if (spec.edge) {
                    edgeCol = paintCol(spec.edge);
                    o.edge = &edgeCol;
                }
                if (spec.outline) {
                    std::vector<Organs::OutlinePt> pts;
                    if (outlinePoints(spec.outline, pts)) {
                        Organs::PlateOpts po;
                        po.axis = normal;
                        po.pitch = o.pitch;
                        po.droop = o.droop;
                        po.roll = o.roll;
                        po.rings = static_cast<int>(spec.rings.value_or(3.0));
                        po.cup = spec.cup.value_or(0.12);
                        po.nerve = spec.nerve.value_or(0.0);
                        po.palmate = spec.palmate;
                        po.width = spec.width.value_or(1.0);
                        po.teeth = spec.teeth.value_or(0.0);
                        po.panel = static_cast<int>(spec.panel.value_or(0.0));
                        po.wave = spec.wave.value_or(0.0);
                        po.shade = spec.plateShade;
                        organ.plate(base, dir, length, pts, colour, po);
                        return;
                    }
                }
                organ.strip(base, dir, length, spec.w.value_or(0.01) * size, colour, o);
            }

            void compound(const math::Vec3& base, double a, const LeafSpec& spec, double size) {
                if (!spec.leaflet) return;
                const LeafSpec& leaflet = *spec.leaflet;
                const int pairs = static_cast<int>(spec.pairs.value_or(3.0));
                const double rank = spec.rank.value_or(1.0);
                const double length = spec.len.value_or(0.0) * size;
                const double pitch = spec.pitch.value_or(0.6) + (rng() - 0.5) * 0.3;
                const double droop = spec.droop.value_or(0.7) * vary(0.4);
                const Organs::Plane at =
                    organ.plane(base, rayOf(a), up, length, pitch, droop,
                                (rng() - 0.5) * spec.roll.value_or(0.4));
                const double girth = spec.girth.value_or(0.0016) * std::sqrt(size);
                math::Color rachis = spec.stalkColour ? paintCol(spec.stalkColour) : green;
                if (!spec.stalkColour) rachis.lerp(paintCol("#a9bd6c"), 0.25);
                CurveOpts co;
                co.sides = 4;
                co.steps = 5;
                organ.curve({at(0.0, 0.0), at(0.0, length * 0.35), at(0.0, length * 0.7),
                             at(0.0, length)},
                            girth, girth * 0.5, rachis, co);

                auto pinna = [&](double y, double side, double grow, double r) {
                    const math::Vec3 root = at(0.0, y);
                    math::Vec3 ahead = at(0.0, y + length * 0.02);
                    ahead.sub(root);
                    ahead.normalize();
                    math::Vec3 across = at(length * 0.02, y);
                    across.sub(root);
                    across.normalize();
                    const double angle = side * spec.angle.value_or(1.1);
                    math::Vec3 dir = ahead;
                    dir.multiplyScalar(std::cos(angle));
                    dir.addScaledVector(across, std::sin(angle));
                    dir.normalize();
                    math::Vec3 normal = across;
                    normal.cross(ahead);
                    normal.normalize();
                    if (r > 1.0) {
                        const double l = length * spec.branch.value_or(0.45) * grow;
                        math::Vec3 tip = root;
                        tip.addScaledVector(dir, l);
                        CurveOpts co3;
                        co3.sides = 3;
                        organ.curve({root, tip}, girth * 0.6, girth * 0.3, rachis, co3);
                        const int inner = static_cast<int>(spec.inner.value_or(3.0));
                        math::Vec3 lateral = dir;
                        lateral.cross(normal);
                        lateral.normalize();
                        for (int j = 1; j <= inner; j++) {
                            const double frac = static_cast<double>(j) / inner;
                            const std::array<double, 2> signs =
                                j == inner ? std::array<double, 2>{0.0, 0.0}
                                           : std::array<double, 2>{-1.0, 1.0};
                            const int count = j == inner ? 1 : 2;
                            for (int si = 0; si < count; si++) {
                                const double s = signs[static_cast<size_t>(si)];
                                math::Vec3 d = dir;
                                d.multiplyScalar(std::cos(s * 1.0));
                                d.addScaledVector(lateral, std::sin(s * 1.0));
                                d.normalize();
                                LeafSpec ls = leaflet;
                                if (!ls.pitch.has_value()) ls.pitch = 0.0;
                                if (!ls.droop.has_value()) ls.droop = 0.4;
                                if (!ls.stir.has_value()) ls.stir = 0.4;
                                math::Vec3 b = root;
                                b.lerp(tip, frac);
                                blade(b, ls,
                                      size * grow * (s != 0.0 ? 0.8 : 1.0), normal, d);
                            }
                        }
                        return;
                    }
                    math::Vec3 stalk = root;
                    if (leaflet.stalk.value_or(0.0) != 0.0) {
                        stalk.addScaledVector(dir, *leaflet.stalk * size);
                        CurveOpts co3;
                        co3.sides = 3;
                        organ.curve({root, stalk}, girth * 0.6, girth * 0.4, rachis, co3);
                    }
                    LeafSpec ls = leaflet;
                    if (!ls.pitch.has_value()) ls.pitch = 0.0;
                    if (!ls.droop.has_value()) ls.droop = 0.4;
                    if (!ls.stir.has_value()) ls.stir = 0.3;
                    if (!ls.roll.has_value()) ls.roll = 0.3;
                    blade(stalk, ls, size * grow, normal, dir);
                };

                if (!spec.ternate) {
                    const double start = spec.start.value_or(0.35);
                    for (int j = 0; j < pairs; j++) {
                        const double t = static_cast<double>(j) / pairs;
                        for (double side : {-1.0, 1.0}) {
                            pinna(length * (start + (0.96 - start) * t), side,
                                  spec.even
                                      ? 1.0
                                      : 0.62 + 0.55 * std::sin(math::kPi * (0.18 + 0.72 * t)),
                                  rank);
                        }
                    }
                } else {
                    for (double side : {-1.0, 1.0}) pinna(length * 0.995, side, 1.0, rank);
                }
                pinna(length, 0.0, spec.ternate ? 1.08 : 1.0, rank);
            }

            void leaf(const math::Vec3& base, double a, const LeafSpec& spec, double size) {
                const double sz = size * vary(0.34);
                math::Vec3 root = base;
                if (spec.petiole.value_or(0.0) != 0.0) {
                    const double l = *spec.petiole * sz *
                                     (spec.uneven.value_or(0.0) != 0.0 ? vary(*spec.uneven) : 1.0);
                    const double rise =
                        spec.stand.value_or(0.9) + (rng() - 0.5) * spec.scatter.value_or(0.5);
                    const double arch = spec.arch.value_or(0.35);
                    const Organs::Plane at =
                        organ.plane(base, rayOf(a), up, l, rise + arch, 2.0 * arch);
                    const double girth = spec.girth.value_or(0.0018);
                    CurveOpts co;
                    co.sides = 4;
                    co.steps = 4;
                    const math::Color stemCol =
                        spec.stalkColour ? paintCol(spec.stalkColour) : stemColour;
                    root = organ.curve({base, at(0.0, l * 0.5), at(0.0, l)}, girth, girth * 0.7,
                                       stemCol, co);
                }
                if (spec.fan.value_or(0.0) != 0.0) {
                    const int fan = static_cast<int>(*spec.fan);
                    for (int k = 0; k < fan; k++) {
                        const double ang = (static_cast<double>(k) * 2.0 * math::kPi) / fan;
                        LeafSpec ls = spec.leaflet ? *spec.leaflet : LeafSpec{};
                        if (!ls.pitch.has_value()) ls.pitch = 0.3;
                        if (!ls.droop.has_value()) ls.droop = 0.5;
                        if (!ls.stir.has_value()) ls.stir = 0.3;
                        blade(root, ls, sz * (0.82 + 0.18 * std::cos(ang)), up,
                              rayOf(a + ang));
                    }
                    return;
                }
                if (spec.leaflet) {
                    compound(root, a, spec, sz);
                    return;
                }
                blade(root, spec, sz, up, rayOf(a));
            }

            void petals(const math::Vec3& base,
                        const math::Vec3& axis,
                        double spin,
                        double r,
                        const PetalRing& spec,
                        bool open) {
                const Frame around(axis);
                const int n = spec.n;
                math::Color colour = spec.colour
                                         ? paintCol(spec.colour).lerp(paintCol("#d8b98a"), fade)
                                         : petalColour;
                for (int i = 0; i < n; i++) {
                    const double a =
                        spin + ((static_cast<double>(i) + spec.shift) * 2.0 * math::kPi) / n;
                    const math::Vec3 dir = around(a);
                    const math::Vec3 fromBase = shiftOf(base, dir, r * spec.from);
                    const double length = r * spec.len * vary(spec.ragged);
                    const double width = r * spec.w * (open ? 1.0 : 0.7);
                    math::Color top = colour;
                    top.multiplyScalar(vary(0.22));
                    Organs::StripOpts o;
                    o.axis = axis;
                    o.panel = spec.panel;
                    o.shape = spec.shape;
                    o.rows = spec.rows;
                    o.cols = spec.cols;
                    o.fold = spec.fold;
                    o.lobes = spec.lobes;
                    o.depth = spec.depth;
                    o.sweep = spec.sweep;
                    o.teeth = spec.teeth;
                    o.ripple = spec.ripple;
                    o.thick = spec.thick;
                    o.notch = spec.notch;
                    o.fringe = spec.fringe;
                    o.pitch = open ? spec.e0 + (rng() - 0.5) * spec.stir : 1.5;
                    o.droop = open ? spec.e0 - spec.e1 : -0.25;
                    o.roll = spec.roll;
                    o.shade = spec.shade;
                    organ.strip(fromBase, dir, length, width, top, o);
                }
            }

            void flower(const math::Vec3& base,
                        const math::Vec3& axis,
                        double spin,
                        double size,
                        const PlanFlower& f,
                        bool open) {
                const double r = f.r * size;
                const Frame around(axis);
                for (const PetalRing& ring : f.petals) petals(base, axis, spin, r, ring, open);
                if (f.hasDisc) {
                    const double w = f.discW, h = f.discH;
                    const int n = f.discN;
                    const math::Color colour = paintCol(f.discHex);
                    std::vector<std::pair<double, double>> rows;
                    rows.emplace_back(0.0 * r, w * r);
                    rows.emplace_back(h * 0.55 * r, w * 0.93 * r);
                    rows.emplace_back(h * 0.9 * r, w * 0.62 * r);
                    rows.emplace_back(h * r, w * 0.02 * r);
                    const math::Vec3 discBase = shiftOf(base, axis, r * 0.02);
                    Organs::LatheOpts lo;
                    lo.sides = 12;
                    lo.panel = 3;
                    lo.shade = [](math::Color& c, double t, double, int) {
                        c.multiplyScalar(0.72 + 0.4 * t);
                    };
                    organ.lathe(discBase, axis, rows, colour, lo);
                    for (int k = 0; k < n; k++) {
                        const double t = std::sqrt((static_cast<double>(k) + 0.5) / n) * 0.95;
                        math::Vec3 at = base;
                        at.addScaledVector(around(static_cast<double>(k) * kGoldenTurn),
                                           r * w * t);
                        at.addScaledVector(axis,
                                           r * (0.02 + h * std::sqrt(1.0 - t * t * 0.8)));
                        math::Color c = colour;
                        c.multiplyScalar(0.85 + 0.45 * rng());
                        organ.ball(at, axis, r * w * 0.95 / std::sqrt(static_cast<double>(n)),
                                   r * w * f.discPile, c, 4, 2);
                    }
                }
                if (f.hasStamens) {
                    const int n = f.stamenN;
                    const math::Color hexCol = paintCol(f.stamenColour);
                    const math::Color antherCol = paintCol(f.stamenAnther);
                    for (int k = 0; k < n; k++) {
                        const double t = f.stamenRing
                                             ? 1.0
                                             : std::sqrt((static_cast<double>(k) + 0.6) / n);
                        const math::Vec3 dir = around(static_cast<double>(k) * kGoldenTurn);
                        math::Vec3 tip = base;
                        tip.addScaledVector(axis,
                                            r * f.stamenLen * (1.0 - 0.25 * t) * vary(0.2));
                        tip.addScaledVector(dir, r * f.stamenSpread * t);
                        const math::Vec3 from = shiftOf(base, dir, r * 0.05 * t);
                        CurveOpts co;
                        co.sides = 3;
                        organ.curve({from, tip}, r * f.stamenThin, r * f.stamenThin * 0.7,
                                    hexCol, co);
                        organ.ball(tip, axis, r * f.stamenFat,
                                   r * f.stamenFat * f.stamenLong, antherCol, 4, 2);
                    }
                }
            }

            void head(const std::function<math::Vec3(double)>& point,
                      math::Vec3 axis,
                      double a,
                      double size,
                      const PlanHead& h) {
                if (h.stalk) {
                    twig = paintCol(h.stalk);
                    twig.lerp(paintCol("#a98a50"), fade);
                } else {
                    twig = stemColour;
                }
                if (!strIs(h.type, "single")) return;
                math::Vec3 top = point(1.0);
                if (h.nod != 0.0) {
                    const double l = h.crook;
                    const math::Vec3 crown = shiftOf(shiftOf(top, rayOf(a), l * 0.5), up, l * 0.7);
                    const math::Vec3 end =
                        shiftOf(shiftOf(top, rayOf(a), l * 1.15), up, l * (0.7 - 0.7 * h.nod));
                    CurveOpts co;
                    co.steps = 7;
                    organ.curve({top, crown, end}, plan.girth * 0.7, plan.girth * 0.55,
                                h.colour ? paintCol(h.colour) : twig, co);
                    top = end;
                    math::Vec3 d = rayOf(a);
                    d.multiplyScalar(h.face);
                    axis = shiftOf(d, up, -h.nod);
                    axis.normalize();
                } else {
                    axis.addScaledVector(rayOf(a), h.lean * vary(1.1));
                    axis.normalize();
                }
                const bool open = !(inBud || strIs(p.variant, "buds"));
                flower(top, axis, rng() * 6.28, size, plan.flower, open);
            }

            void run() {
                const double shoot = [&] {
                    double m = 0.0;
                    for (const StemLeaf& l : plan.leaves)
                        m = std::max(m, l.at.has_value() ? *l.at : l.to);
                    return std::max(0.0, m);
                }();
                const bool flowering = true; /* no season on the shipped recipes */
                climb = flowering ? 1.0 : 1.0 / (shoot != 0.0 ? shoot : 1.0);
                fade = strIs(p.variant, "dry") || strIs(p.variant, "ripe") ? 0.8
                       : strIs(p.variant, "faded")                     ? 0.45
                                                                       : 0.0;
                inBud = strIs(p.variant, "buds") || strIs(p.variant, "young");

                green = paintCol(p.leaf);
                green.lerp(paintCol("#b4924f"), fade);
                petalColour = paintCol(p.tips);
                petalColour.lerp(paintCol("#d8b98a"), fade);
                stemColour = plan.stemColour ? paintCol(plan.stemColour) : green;
                if (!plan.stemColour) stemColour.lerp(paintCol("#a9bd6c"), 0.25);
                stemColour.lerp(paintCol("#a98a50"), fade);

                wide = p.spread / s.spread;
                density = p.density * (strIs(p.variant, "sparse")  ? 0.5
                                       : strIs(p.variant, "peak") ? 1.5
                                                                   : 1.0);
                phase = rng() * 2.0 * math::kPi;
                root = plan.root.value_or(0.12) * s.spread * H * wide;
                splay = plan.splay.value_or(0.5) * s.spread * H * wide;
                drift = strIs(p.variant, "windswept") ? 0.2 : 0.0;

                for (size_t k = 0; k < plan.basal.size(); k++) {
                    const BasalSet& set = plan.basal[k];
                    const int crowns = set.crowns;
                    const double n =
                        std::max(1.0, math::jsRound(set.n * math::jsMin(1.6, density)));
                    for (int i = 0; i < static_cast<int>(n); i++) {
                        const double a = phase + static_cast<double>(k) +
                                         static_cast<double>(i) * kGoldenTurn + 0.25 * rng();
                        const int c = i % crowns;
                        math::Vec3 at = rayOf(phase + static_cast<double>(c) * kGoldenTurn);
                        at.multiplyScalar(crowns > 1
                                              ? root * 1.6 *
                                                    std::sqrt(static_cast<double>(c) / crowns)
                                              : 0.0);
                        const double age = 1.0 - static_cast<double>(i) / n;
                        LeafSpec spec = set.leaf;
                        if (spec.petiole.value_or(0.0) != 0.0) {
                            spec.stand =
                                spec.stand.value_or(0.9) - set.fan.value_or(0.35) * (age - 0.5);
                        } else {
                            spec.pitch =
                                spec.pitch.value_or(0.4) - set.fan.value_or(0.5) * (age - 0.5);
                        }
                        math::Vec3 leafBase = shiftOf(at, rayOf(a), set.ring * age);
                        leafBase.y = set.lift.has_value() ? *set.lift : 0.001 * H;
                        leaf(leafBase, a, spec, 0.72 + 0.34 * age);
                    }
                }

                const int count =
                    static_cast<int>(std::max(1.0, math::jsRound(plan.stems * density)));
                for (int i = 0; i < count; i++) {
                    const double a =
                        phase + static_cast<double>(i) * kGoldenTurn + 0.3 * rng();
                    const math::Vec3 d = rayOf(a);
                    const double q = std::sqrt((static_cast<double>(i) + 0.3) / count);
                    math::Vec3 start = d;
                    start.multiplyScalar(root * q);
                    const double height =
                        H * plan.stature * (i == 0 ? 1.0 : 1.0 - plan.uneven * rng());
                    const double bow = (rng() - 0.5) * plan.bow.value_or(0.08) * height;
                    const math::Vec3 side = rayOf(a + math::kPi / 2.0);
                    const double reach = splay * q * vary(0.3);
                    const double curl = plan.curl.value_or(1.3);
                    const double wave = plan.wave.value_or(0.0);
                    const double creep = plan.creep.value_or(0.0);
                    const double arch = plan.arch.value_or(0.0);
                    auto stem = [&](double t) -> math::Vec3 {
                        math::Vec3 point = start;
                        point.addScaledVector(d, reach * std::pow(t, curl));
                        point.addScaledVector(side,
                                              bow * std::sin(math::kPi * t) +
                                                  wave * height * std::sin(7.0 * t + i));
                        const double low =
                            creep != 0.0
                                ? (t < creep
                                       ? 0.04 * t
                                       : (0.04 * creep +
                                          (1.0 - 0.04 * creep) *
                                              std::pow((t - creep) / (1.0 - creep), 1.5)))
                                : t;
                        point.y =
                            height * (arch != 0.0 ? t * (1.0 + arch - arch * t) : low);
                        point.x += p.lean * point.y + drift * H * t * t;
                        return point;
                    };
                    const double girth = plan.girth;
                    const int steps = plan.steps;
                    if (flowering || shoot != 0.0) {
                        std::vector<math::Vec3> pts;
                        pts.reserve(static_cast<size_t>(steps) + 1u);
                        for (int j = 0; j <= steps; j++)
                            pts.push_back(stem(static_cast<double>(j) / steps));
                        CurveOpts co;
                        co.steps = steps;
                        co.sides = plan.sides;
                        organ.curve(pts, girth, girth * plan.fine, stemColour, co);
                    }
                    auto direction = [&](double t) -> math::Vec3 {
                        math::Vec3 r = stem(math::jsMin(1.0, t + 0.02));
                        r.sub(stem(math::jsMax(0.0, t - 0.02)));
                        r.normalize();
                        return r;
                    };
                    for (size_t k = 0; k < plan.leaves.size(); k++) {
                        const StemLeaf& l = plan.leaves[k];
                        const int w = l.whorl;
                        for (int j = 0; j < static_cast<int>(l.n); j++) {
                            double t;
                            if (l.at.has_value()) {
                                t = *l.at;
                            } else {
                                const double frac =
                                    static_cast<double>(j) / std::max(1.0, l.n - 1.0);
                                t = l.from.value_or(0.0) + (l.to - l.from.value_or(0.0)) * frac *
                                                               (l.jitter != 0.0
                                                                    ? 1.0 - l.jitter * rng()
                                                                    : 1.0);
                            }
                            const double fromVal = l.from.has_value() ? *l.from : t;
                            const double size = 1.0 - l.taper * ((t - fromVal) /
                                                                 std::max(0.01, 1.0 - l.from.value_or(0.0)));
                            for (int m = 0; m < w; m++) {
                                const double baseAngle =
                                    l.ranked != 0.0
                                        ? (j % 2 ? 1.0 : -1.0) * l.ranked
                                        : static_cast<double>(k) +
                                              static_cast<double>(j) *
                                                  (w == 2 ? math::kPi / 2.0 : kGoldenTurn);
                                const double angle =
                                    a + baseAngle + l.twist * j +
                                    (static_cast<double>(m) * 2.0 * math::kPi) / w + 0.2 * rng();
                                leaf(stem(t * climb), angle, l.leaf, size);
                            }
                        }
                    }
                    const bool tops =
                        flowering && (plan.sterile == 0 || (i % plan.sterile != plan.sterile - 1));
                    if (!tops) continue;
                    head(stem, direction(1.0), a, 1.0, plan.head);
                }
            }
        };

        bool paintWildflowersPlan(MapBuffers& out,
                                  const Recipe& p,
                                  const Profile& profile,
                                  uint32_t seed,
                                  bool mesh) {
            const WildPlan* plan = wildPlanFind(p.species);
            if (!plan) return false;
            const CoverSpec& s = profile.cover;
            /* paintWildflowers(): cutoutReach(species) is 1 (no plan girdle). */
            const uint32_t views = mesh ? 3u : 4u;
            ProjectedAtlas atlas(out, p, s.spread, views, nullptr, 1.0);
            JsRandom rng(seed);
            Recipe drawP = p;  /* drawFlowers({ ...p, height: 1, spread: s.spread, lean: 0 }) */
            drawP.height = 1.0;
            drawP.spread = s.spread;
            drawP.lean = 0.0;
            Organs organ(atlas, drawP.height / s.height,
                         (1.05 * s.height) /
                             (drawP.resolution != 0.0 ? drawP.resolution : 512.0));
            PlanDraw draw(drawP, s, *plan, organ, rng);
            draw.H = s.height;
            draw.run();
            return true;
        }

        /* plants/paint.js paintCover(): card leaf atlas entry point. */
        bool paintCover(const Recipe& p,
                        const Profile& profile,
                        uint32_t seed,
                        MapBuffers& out,
                        NoiseSource& field) {
            if (p.density == 0.0) return true;
            const CoverSpec& s = profile.cover;
            if (!s.present) return false;
            if (profile.plantKind == PlantKind::Fern) {
                paintFern(out, p, profile, seed, field, profile.isPatchMesh);
                padCutouts(out, false);
                return true;
            }
            if (strIs(profile.coverPaint, "wildflowers")) {
                if (!paintWildflowersPlan(out, p, profile, seed, profile.isPatchMesh))
                    return false;
                padCutouts(out, false);
                return true;
            }
            if (!strIs(profile.coverPaint, "flowers")) return false;
            const double fade = strIs(p.variant, "dry")       ? 0.86
                                : strIs(p.variant, "faded")   ? 0.46
                                                              : 0.0;
            const Rgb base = mixRgb(rgbHex(p.leaf), Rgb{192.0, 139.0, 66.0}, fade);
            const Rgb tip = mixRgb(rgbHex(p.tips), Rgb{224.0, 191.0, 136.0}, fade);
            const bool mesh = profile.isPatchMesh;
            const uint32_t views = mesh ? 3u : 4u;
            for (uint32_t id = 0; id < views; id++) {
                JsRandom rng(seed + id * 19541u);
                const double scale =
                    1.0 + (rng() - 0.5) * p.variation * 0.42;
                Brush brush(out, id, p.roughness);
                flowers(brush, p, s, rng, litRgb(base, scale), tip);
            }
            padCutouts(out, false);
            return true;
        }
    }  // namespace

    bool generateCardMaps(const Recipe& p,
                          const Profile& profile,
                          uint32_t seed,
                          Variant& out) {
        const uint32_t n = static_cast<uint32_t>(
            p.resolution != 0.0 ? p.resolution : 128.0);
        MapBuffers m;
        m.n = n;
        m.height.assign(static_cast<size_t>(n) * n, 0.0f);
        m.albedo.assign(static_cast<size_t>(n) * n * 4u, 0);
        m.normal.assign(static_cast<size_t>(n) * n * 4u, 0);
        m.orm.assign(static_cast<size_t>(n) * n * 4u, 0);

        NoiseSource field(seed + 13u);
        if (!paintCover(p, profile, seed, m, field)) return false;

        /* maps.js normal pass for leaf maps (wood factor 0.009). */
        for (uint32_t j = 0; j < n; j++) {
            for (uint32_t x = 0; x < n; x++) {
                const uint32_t i = j * n + x;
                const double dx =
                    (static_cast<double>(m.height[j * n + ((x + n - 1u) % n)]) -
                     static_cast<double>(m.height[j * n + ((x + 1u) % n)])) *
                    static_cast<double>(n) * 0.009;
                const double dy =
                    (static_cast<double>(m.height[((j + n - 1u) % n) * n + x]) -
                     static_cast<double>(m.height[((j + 1u) % n) * n + x])) *
                    static_cast<double>(n) * 0.009;
                const double f = 127.0 / math::hypot3(dx, dy, 1.0);
                m.normal[static_cast<size_t>(i) * 4u] = clamp8(128.0 + dx * f);
                m.normal[static_cast<size_t>(i) * 4u + 1u] =
                    clamp8(128.0 + dy * f);
                m.normal[static_cast<size_t>(i) * 4u + 2u] = clamp8(128.0 + f);
                m.normal[static_cast<size_t>(i) * 4u + 3u] = 255;
            }
        }
        /* maps.js: ORM alpha carries the height field on leaf maps. */
        for (size_t i = 0; i < m.height.size(); i++) {
            m.orm[i * 4u + 3u] = clamp8(255.0 * sat(static_cast<double>(m.height[i])));
        }

        out.barkWidth = 1;
        out.barkHeight = 1;
        out.barkRgba = {255, 255, 255, 255};
        out.leafWidth = n;
        out.leafHeight = n;
        out.leafRgba = std::move(m.albedo);
        return true;
    }

}  // namespace engine::proctree::detail

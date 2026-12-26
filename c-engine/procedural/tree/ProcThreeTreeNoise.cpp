#include "procedural/tree/ProcThreeTreeNoise.h"

#include "procedural/tree/ProcThreeTreeMath.h"
#include "procedural/tree/ProcThreeTreeRandom.h"

#include <cmath>

namespace engine::proctree {
    namespace {
        inline double wrap(double i, double size) {
            return (i >= 0.0 && i < size) ? i : i - std::floor(i / size) * size;
        }
    }  // namespace

    NoiseSource::NoiseSource(uint32_t seed) : data_(65536) {
        JsRandom rng(seed);
        for (int i = 0; i < 65536; i++) data_[i] = static_cast<float>(rng());
    }

    const std::vector<double>& NoiseSource::neighbours(double w, double h) {
        const double key = w * 256.0 + h;
        auto it = grids_.find(key);
        if (it != grids_.end()) return it->second;

        const int wi = static_cast<int>(w);
        const int hi = static_cast<int>(h);
        std::vector<double> points(static_cast<size_t>(wi) * static_cast<size_t>(hi) * 18u);
        size_t offset = 0;
        for (int y = 0; y < hi; y++) {
            for (int x = 0; x < wi; x++) {
                for (int j = -1; j <= 1; j++) {
                    for (int i = -1; i <= 1; i++) {
                        const int k = static_cast<int>(wrap(y + j, hi)) * 256 +
                                      static_cast<int>(wrap(x + i, wi));
                        points[offset++] = static_cast<double>(i) + data_[static_cast<uint32_t>(k)];
                        points[offset++] =
                            static_cast<double>(j) + data_[static_cast<uint32_t>((k + 8117) & 65535)];
                    }
                }
            }
        }
        return grids_.emplace(key, std::move(points)).first->second;
    }

    double NoiseSource::cells(double u, double v, double w, double h) {
        const double x = u * w, y = v * h;
        const double ix = std::floor(x), iy = std::floor(y);
        const double fx = x - ix, fy = y - iy;
        const std::vector<double>& points = neighbours(w, h);
        const size_t start =
            static_cast<size_t>(wrap(iy, h) * w + wrap(ix, w)) * 18u;
        double first = 8.0, second = 8.0;
        for (size_t j = start; j < start + 18u; j += 2) {
            const double dx = points[j] - fx;
            const double dy = points[j + 1] - fy;
            const double d = dx * dx + dy * dy;
            if (d < first) {
                second = first;
                first = d;
            } else if (d < second) {
                second = d;
            }
        }
        return std::sqrt(second) - std::sqrt(first);
    }

    double NoiseSource::noise(double u, double v, double w, double h) {
        const double x = u * w, y = v * h;
        const double i = std::floor(x), j = std::floor(y);
        const double a = math::smooth(x - i);
        const double b = math::smooth(y - j);
        const double l = wrap(i, w);
        const double r = l + 1.0 == w ? 0.0 : l + 1.0;
        const double d = wrap(j, h) * 256.0;
        const double t = d + 256.0 == h * 256.0 ? 0.0 : d + 256.0;
        const auto at = [this](double idx) -> double {
            return data_[static_cast<uint32_t>(idx) & 65535u];
        };
        const double lo = math::mix(at(d + l), at(d + r), a);
        const double hi = math::mix(at(t + l), at(t + r), a);
        return math::mix(lo, hi, b);
    }

}  // namespace engine::proctree

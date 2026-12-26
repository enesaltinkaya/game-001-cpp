#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace engine::proctree {

/*
 * Port of src/noise.js noiseSource(seed): a 65536-entry float32 lattice seeded
 * by JsRandom plus two samplers:
 *   noise(u, v, w, h)  bilinear value noise on a w×h torus
 *   cells(u, v, w, h)  distance to the nearest of the 9 neighbour sites
 * The neighbour grids are cached per (w, h), like the JS Map.
 */
class NoiseSource {
public:
    NoiseSource() = default;
    explicit NoiseSource(uint32_t seed);

    double noise(double u, double v, double w, double h);
    double cells(double u, double v, double w, double h);
    /* Raw lattice value (JS exposes `data` in stoneField's sibling noise). */
    double value(int index) const { return data_[static_cast<uint32_t>(index) & 65535u]; }

private:
    const std::vector<double>& neighbours(double w, double h);

    std::vector<float> data_;
    std::map<double, std::vector<double>> grids_;
};

}  // namespace engine::proctree

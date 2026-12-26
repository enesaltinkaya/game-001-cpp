#pragma once

#include <cstdint>

namespace engine::proctree {

/*
 * JS-exact RNG from src/random.js:
 *   () => { let t = (seed = (seed + 0x6d2b79f5) | 0)
 *           t = Math.imul(t ^ (t >>> 15), t | 1)
 *           t ^= t + Math.imul(t ^ (t >>> 7), t | 61)
 *           return ((t ^ (t >>> 14)) >>> 0) / 4294967296 }
 * The state is an int32; every bitwise step wraps at 32 bits, so the stream
 * matches V8 bit for bit.
 */
struct JsRandom {
    uint32_t state = 0;

    JsRandom() = default;
    explicit JsRandom(uint32_t seed) : state(seed) {}

    double operator()() {
        state = static_cast<uint32_t>(static_cast<int32_t>(state + 0x6d2b79f5u));
        uint32_t t = state;
        t = (t ^ (t >> 15)) * (t | 1u);             /* Math.imul low 32 bits */
        const uint32_t b = (t ^ (t >> 7)) * (t | 61u);
        t = t ^ (t + b);
        return static_cast<double>(t ^ (t >> 14)) / 4294967296.0;
    }
};

}  // namespace engine::proctree

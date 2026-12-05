#pragma once

// Fixed point trig for Skylark.
//
// The Thumby and the PicoSystem are both Cortex-M0+ with no FPU (rule 8), so
// the flight model and the per pixel ground run on integers. Angles are
// uint16_t, 65536 to the turn, so they wrap for free. Sines are Q14.

#include <cstdint>

namespace skylark {

constexpr int32_t k_q14 = 1 << 14;

// Degrees to angle units, for writing constants readably.
constexpr int32_t deg(int32_t d) { return d * 65536 / 360; }

namespace detail {

// A quarter wave, 0 to 90 degrees in 256 steps, built at compile time from a
// Taylor series so there is no table to hand type and no libm in the build.
// constexpr, so it lands in flash.
constexpr double sine_series(double x) {
    double term = x, sum = x;
    for (int n = 1; n < 12; n++) {
        term *= -x * x / ((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}

struct QuarterWave {
    int16_t v[257];
    constexpr QuarterWave() : v() {
        for (int i = 0; i <= 256; i++) {
            const double x = 1.5707963267948966 * i / 256.0;
            v[i] = static_cast<int16_t>(sine_series(x) * k_q14 + 0.5);
        }
    }
};

constexpr QuarterWave k_quarter{};

}  // namespace detail

// Q14 sine of an angle, linearly interpolated between table steps.
inline int32_t sin_q14(uint16_t angle) {
    const int quadrant = angle >> 14;
    int32_t within = angle & 0x3FFF;
    if (quadrant & 1) within = 0x4000 - within;
    const int index = within >> 6;
    const int frac = within & 63;
    int32_t value = detail::k_quarter.v[index];
    if (index < 256) {
        value += ((detail::k_quarter.v[index + 1] - value) * frac) >> 6;
    }
    return quadrant & 2 ? -value : value;
}

inline int32_t cos_q14(uint16_t angle) {
    return sin_q14(static_cast<uint16_t>(angle + 0x4000));
}

// Signed difference between two angles, -32768..32767.
inline int32_t angle_delta(uint16_t to, uint16_t from) {
    return static_cast<int16_t>(static_cast<uint16_t>(to - from));
}

// Small deterministic generator. One per world, seeded at run start.
struct Rng {
    uint32_t state = 1;
    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    // Uniform in [lo, hi].
    int32_t range(int32_t lo, int32_t hi) {
        return lo + static_cast<int32_t>(next() % static_cast<uint32_t>(hi - lo + 1));
    }
};

}  // namespace skylark

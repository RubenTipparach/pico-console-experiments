#pragma once

// Skylark's rules: the aeroplane, the course, and what counts as a landing.
//
// Plain integer C++ with no SDK and no renderer, so the same file runs on the
// Thumby, both 32blit boards, desktop, the web and the host tests. One call
// to world_tick is one 10 ms step on every board.
//
// Units: positions are metres in Q8 (x east, y up, z north), speeds are
// metres per second in Q8, angles are uint16 turns (see fixed.hpp).

#include <cstdint>

#include "fixed.hpp"

namespace skylark {

constexpr int32_t k_q8 = 256;
constexpr int k_ticks_per_second = 100;

// The strip, centred on x = 0 and running north from z = 0.
constexpr int32_t k_runway_half_width = 15 * k_q8;
constexpr int32_t k_runway_length = 400 * k_q8;

constexpr int k_gates_per_lap = 6;

struct Input {
    bool left = false, right = false, up = false, down = false;
    bool throttle_up = false, throttle_down = false;
    bool any_pressed = false;
};

struct Plane {
    int32_t x = 0, y = 0, z = 0;
    uint16_t heading = 0;
    int16_t pitch = 0;  // nose up is positive
    int16_t roll = 0;   // right wing down is positive
    int32_t speed = 0;
    int32_t throttle = 0;  // 0..1000
    bool grounded = true;
    bool stalled = false;
};

struct Gate {
    int32_t x = 0, y = 0, z = 0;
    uint16_t heading = 0;  // the direction it is flown through
};

enum class Phase { title, flying, lap_done, crashed };

struct World {
    Phase phase = Phase::title;
    Plane plane;
    Gate gates[k_gates_per_lap];
    int next_gate = 0;
    int32_t gate_radius = 18 * k_q8;
    int lap = 1;
    int score = 0;
    int best = 0;
    // Ticks spent in the current phase, for blinking and for the pause
    // before a wreck accepts a button.
    uint32_t phase_ticks = 0;
    // Ticks since boot, for anything that blinks regardless of phase.
    uint32_t clock = 0;
    Rng rng;
};

void world_init(World& world, uint32_t seed);
void world_tick(World& world, const Input& input);

// True when (x, z) is on the strip. The renderer paints it, the rules land on
// it, and both have to agree about where it is.
bool on_runway(int32_t x, int32_t z);

// The aeroplane's nose, as a Q14 unit vector.
void forward_q14(const Plane& plane, int32_t& fx, int32_t& fy, int32_t& fz);

// Tuning that the tests and the renderer also read.
constexpr int32_t k_stall_speed = 20 * k_q8;
constexpr int32_t k_rotate_speed = 26 * k_q8;
constexpr int32_t k_max_altitude = 600 * k_q8;

}  // namespace skylark

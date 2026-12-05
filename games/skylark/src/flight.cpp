#include "flight.hpp"

namespace skylark {
namespace {

// Rates are written per second and divided down to a tick, so they read as
// the numbers a pilot would quote.
constexpr int32_t k_roll_rate = deg(120) / k_ticks_per_second;
constexpr int32_t k_roll_return = deg(60) / k_ticks_per_second;
constexpr int32_t k_max_roll = deg(75);
constexpr int32_t k_pitch_rate = deg(45) / k_ticks_per_second;
constexpr int32_t k_max_pitch = deg(60);
constexpr int32_t k_stall_drop = deg(30) / k_ticks_per_second;
constexpr int32_t k_stall_floor = -deg(35);
// Heading change per tick at a full 90 degree bank; a 45 degree bank turns
// at about seventy percent of this.
constexpr int32_t k_turn_rate = deg(35) / k_ticks_per_second;
constexpr int32_t k_steer_rate = deg(20) / k_ticks_per_second;
constexpr int32_t k_throttle_rate = 500 / k_ticks_per_second;

// m/s^2 in Q8.
constexpr int32_t k_thrust_full = 6 * k_q8;
constexpr int32_t k_gravity = 2509;  // 9.8 * 256
constexpr int32_t k_brake = 8 * k_q8;
constexpr int32_t k_rolling_drag = k_q8 / 2;
constexpr int32_t k_stall_sink = 3 * k_q8;

// What the strip will take.
constexpr int32_t k_max_sink = 4 * k_q8;
constexpr int32_t k_max_touchdown_roll = deg(12);
constexpr int32_t k_min_touchdown_pitch = -deg(10);
constexpr int32_t k_taxi_speed = 5 * k_q8;
constexpr int32_t k_stopped = 2 * k_q8;

constexpr uint32_t k_wreck_pause = 80;     // ticks before a button counts
constexpr uint32_t k_lap_banner = 150;     // ticks the lap banner shows
constexpr int k_landing_bonus = 5;

int32_t clamp(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

int32_t approach(int32_t v, int32_t target, int32_t step) {
    if (v < target) return v + step > target ? target : v + step;
    if (v > target) return v - step < target ? target : v - step;
    return v;
}

void park_on_runway(Plane& plane) {
    plane = Plane();
    plane.z = 20 * k_q8;
}

void lay_course(World& world) {
    // A loop of right hand turns starting off the north end of the strip and
    // ending somewhere out to the south west, so the last leg is finding the
    // runway again. See flight.hpp for the axes.
    const int32_t radius = world.rng.range(800, 1100) * k_q8;
    const int32_t cx = radius;
    const int32_t cz = 600 * k_q8;
    for (int i = 0; i < k_gates_per_lap; i++) {
        Gate& gate = world.gates[i];
        const uint16_t phi = static_cast<uint16_t>(
            deg(20) + i * deg(230) / (k_gates_per_lap - 1));
        const int32_t r = radius + world.rng.range(-150, 150) * k_q8;
        gate.x = cx - static_cast<int32_t>((static_cast<int64_t>(r) * cos_q14(phi)) >> 14);
        gate.z = cz + static_cast<int32_t>((static_cast<int64_t>(r) * sin_q14(phi)) >> 14);
        gate.y = world.rng.range(50, 200) * k_q8;
        gate.heading = phi;
    }
    world.next_gate = 0;
    const int32_t shrink = 2 * (world.lap - 1);
    world.gate_radius = (shrink >= 8 ? 10 : 18 - shrink) * k_q8;
}

void start_run(World& world) {
    // How long the title sat there is the only entropy a Thumby has, and it
    // is enough to give every flight its own course.
    world.rng.state ^= world.clock * 2654435761u;
    if (world.rng.state == 0) world.rng.state = 1;
    world.lap = 1;
    world.score = 0;
    lay_course(world);
    park_on_runway(world.plane);
    world.phase = Phase::flying;
    world.phase_ticks = 0;
}

void crash(World& world) {
    world.phase = Phase::crashed;
    world.phase_ticks = 0;
    if (world.score > world.best) world.best = world.score;
}

// Speed and position, given the attitude the controls have already set.
void integrate(Plane& plane, bool brake) {
    int32_t fx, fy, fz;
    forward_q14(plane, fx, fy, fz);

    int32_t accel = plane.throttle * k_thrust_full / 1000;
    // Drag rises with the square of speed and matches full thrust at 60 m/s.
    const int64_t v = plane.speed;
    accel -= static_cast<int32_t>(v * v * 6 / (3600LL * k_q8));
    accel -= static_cast<int32_t>((static_cast<int64_t>(k_gravity) * fy) >> 14);
    if (plane.grounded) {
        accel -= k_rolling_drag;
        if (brake) accel -= k_brake;
    }
    plane.speed += accel / k_ticks_per_second;
    if (plane.speed < 0) plane.speed = 0;

    const int64_t step = static_cast<int64_t>(k_ticks_per_second) * k_q14;
    plane.x += static_cast<int32_t>(static_cast<int64_t>(plane.speed) * fx / step);
    plane.y += static_cast<int32_t>(static_cast<int64_t>(plane.speed) * fy / step);
    plane.z += static_cast<int32_t>(static_cast<int64_t>(plane.speed) * fz / step);
    if (plane.stalled) plane.y -= k_stall_sink / k_ticks_per_second;
    if (plane.y > k_max_altitude) plane.y = k_max_altitude;
}

void steer(Plane& plane, const Input& input) {
    if (input.throttle_up) plane.throttle += k_throttle_rate;
    if (input.throttle_down) plane.throttle -= k_throttle_rate;
    plane.throttle = clamp(plane.throttle, 0, 1000);

    if (plane.grounded) {
        plane.roll = 0;
        if (plane.speed > k_q8 / 2) {
            if (input.left) plane.heading -= k_steer_rate;
            if (input.right) plane.heading += k_steer_rate;
        }
    } else {
        int32_t roll = plane.roll;
        if (input.left) roll -= k_roll_rate;
        else if (input.right) roll += k_roll_rate;
        else roll = approach(roll, 0, k_roll_return);
        plane.roll = static_cast<int16_t>(clamp(roll, -k_max_roll, k_max_roll));
        plane.heading = static_cast<uint16_t>(
            plane.heading + ((sin_q14(static_cast<uint16_t>(plane.roll)) * k_turn_rate) >> 14));
    }

    // Down is the stick pulled back, nose up, as in every flight sim.
    int32_t pitch = plane.pitch;
    if (input.down) pitch += k_pitch_rate;
    if (input.up) pitch -= k_pitch_rate;
    pitch = clamp(pitch, -k_max_pitch, k_max_pitch);

    plane.stalled = !plane.grounded && plane.speed < k_stall_speed;
    if (plane.stalled) pitch = approach(pitch, k_stall_floor, k_stall_drop);

    if (plane.grounded) {
        if (pitch < 0) pitch = 0;
        if (plane.speed < k_rotate_speed) pitch = 0;
    }
    plane.pitch = static_cast<int16_t>(pitch);
}

void check_gate(World& world, int32_t px, int32_t py, int32_t pz) {
    if (world.next_gate >= k_gates_per_lap) return;
    const Gate& gate = world.gates[world.next_gate];
    const int32_t nx = sin_q14(gate.heading);
    const int32_t nz = cos_q14(gate.heading);
    const Plane& plane = world.plane;
    const int64_t before = static_cast<int64_t>(px - gate.x) * nx +
                           static_cast<int64_t>(pz - gate.z) * nz;
    const int64_t after = static_cast<int64_t>(plane.x - gate.x) * nx +
                          static_cast<int64_t>(plane.z - gate.z) * nz;
    if (!(before < 0 && after >= 0)) return;
    // Lateral and vertical miss, in Q8 metres.
    const int64_t lateral = (static_cast<int64_t>(plane.x - gate.x) * nz -
                             static_cast<int64_t>(plane.z - gate.z) * nx) >> 14;
    const int64_t vertical = static_cast<int64_t>(py + plane.y) / 2 - gate.y;
    const int64_t r = world.gate_radius;
    if (lateral * lateral + vertical * vertical <= r * r) {
        world.next_gate++;
        world.score++;
    }
}

void fly(World& world, const Input& input) {
    Plane& plane = world.plane;
    const int32_t px = plane.x, py = plane.y, pz = plane.z;

    steer(plane, input);
    integrate(plane, input.throttle_down);
    check_gate(world, px, py, pz);

    if (plane.grounded) {
        if (plane.y > 0) {
            plane.grounded = false;
        } else {
            plane.y = 0;
            if (!on_runway(plane.x, plane.z) && plane.speed > k_taxi_speed) {
                crash(world);
                return;
            }
            if (world.next_gate >= k_gates_per_lap && plane.speed < k_stopped &&
                on_runway(plane.x, plane.z)) {
                world.score += k_landing_bonus;
                world.phase = Phase::lap_done;
                world.phase_ticks = 0;
            }
        }
        return;
    }

    if (plane.y <= 0) {
        int32_t fx, fy, fz;
        forward_q14(plane, fx, fy, fz);
        int32_t sink = static_cast<int32_t>(-(static_cast<int64_t>(plane.speed) * fy) >> 14);
        if (plane.stalled) sink += k_stall_sink;
        const int32_t roll = plane.roll < 0 ? -plane.roll : plane.roll;
        const bool landed = on_runway(plane.x, plane.z) && sink <= k_max_sink &&
                            roll <= k_max_touchdown_roll &&
                            plane.pitch >= k_min_touchdown_pitch;
        if (!landed) {
            plane.y = 0;
            crash(world);
            return;
        }
        plane.y = 0;
        plane.grounded = true;
        plane.stalled = false;
        plane.roll = 0;
        if (plane.pitch < 0) plane.pitch = 0;
    }
}

// The title screen's aeroplane: a lazy right hand circle over the field.
void cruise(Plane& plane) {
    plane.grounded = false;
    plane.stalled = false;
    plane.roll = static_cast<int16_t>(deg(18));
    plane.pitch = 0;
    plane.speed = 40 * k_q8;
    plane.heading = static_cast<uint16_t>(
        plane.heading + ((sin_q14(static_cast<uint16_t>(plane.roll)) * k_turn_rate) >> 14));
    int32_t fx, fy, fz;
    forward_q14(plane, fx, fy, fz);
    const int64_t step = static_cast<int64_t>(k_ticks_per_second) * k_q14;
    plane.x += static_cast<int32_t>(static_cast<int64_t>(plane.speed) * fx / step);
    plane.z += static_cast<int32_t>(static_cast<int64_t>(plane.speed) * fz / step);
}

}  // namespace

bool on_runway(int32_t x, int32_t z) {
    return x >= -k_runway_half_width && x <= k_runway_half_width && z >= 0 &&
           z <= k_runway_length;
}

void forward_q14(const Plane& plane, int32_t& fx, int32_t& fy, int32_t& fz) {
    const int32_t cp = cos_q14(static_cast<uint16_t>(plane.pitch));
    fx = (cp * sin_q14(plane.heading)) >> 14;
    fy = sin_q14(static_cast<uint16_t>(plane.pitch));
    fz = (cp * cos_q14(plane.heading)) >> 14;
}

void world_init(World& world, uint32_t seed) {
    const int best = world.best;
    world = World();
    world.best = best;
    world.rng.state = seed ? seed : 1;
    lay_course(world);
    // The title flies a circle south of the strip, high enough to see it.
    world.plane.x = 200 * k_q8;
    world.plane.y = 140 * k_q8;
    world.plane.z = -300 * k_q8;
    world.plane.heading = static_cast<uint16_t>(deg(300));
    world.phase = Phase::title;
}

void world_tick(World& world, const Input& input) {
    world.clock++;
    world.phase_ticks++;
    switch (world.phase) {
        case Phase::title:
            cruise(world.plane);
            if (input.any_pressed) start_run(world);
            break;
        case Phase::flying:
            fly(world, input);
            break;
        case Phase::lap_done:
            if (world.phase_ticks >= k_lap_banner) {
                world.lap++;
                lay_course(world);
                park_on_runway(world.plane);
                world.phase = Phase::flying;
                world.phase_ticks = 0;
            }
            break;
        case Phase::crashed:
            if (world.phase_ticks >= k_wreck_pause && input.any_pressed) {
                start_run(world);
            }
            break;
    }
}

}  // namespace skylark

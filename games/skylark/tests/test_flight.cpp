// Skylark's flight rules, proven on the host.

#include <cstdio>

#include "../tests/autopilot.hpp"
#include "fixed.hpp"
#include "flight.hpp"

using namespace skylark;

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        g_failures++;
    }
}

World started(uint32_t seed = 7) {
    World w;
    world_init(w, seed);
    Input press;
    press.any_pressed = true;
    world_tick(w, press);
    return w;
}

void test_trig() {
    check(sin_q14(0) == 0, "sin 0");
    check(sin_q14(static_cast<uint16_t>(deg(90))) == k_q14, "sin 90");
    const int32_t s30 = sin_q14(static_cast<uint16_t>(deg(30)));
    check(s30 > 8150 && s30 < 8230, "sin 30 is a half");
    check(sin_q14(static_cast<uint16_t>(deg(270))) == -k_q14, "sin 270");
    check(cos_q14(0) == k_q14, "cos 0");
}

void test_start() {
    World w;
    world_init(w, 7);
    check(w.phase == Phase::title, "boots to the title");
    Input none;
    for (int i = 0; i < 300; i++) world_tick(w, none);
    check(w.phase == Phase::title, "the title waits for a button");
    w = started();
    check(w.phase == Phase::flying, "a button starts a flight");
    check(w.plane.grounded && on_runway(w.plane.x, w.plane.z),
          "the flight starts parked on the strip");
}

void test_takeoff_and_overrun() {
    World w = started();
    Input full;
    full.throttle_up = true;
    // Without pulling up, the strip runs out.
    for (int i = 0; i < 6000 && w.phase == Phase::flying; i++) world_tick(w, full);
    check(w.phase == Phase::crashed, "running off the end of the strip is a crash");

    w = started();
    bool airborne = false;
    for (int i = 0; i < 3000 && w.phase == Phase::flying; i++) {
        Input in = full;
        in.down = w.plane.speed > k_rotate_speed;
        world_tick(w, in);
        if (!w.plane.grounded && w.plane.y > 20 * k_q8) { airborne = true; break; }
    }
    check(airborne, "full throttle and a pull past rotate speed takes off");
    check(w.phase == Phase::flying, "and does not crash doing it");
}

World on_approach(int32_t pitch_deg, int32_t x_m) {
    World w = started();
    w.plane.grounded = false;
    w.plane.x = x_m * k_q8;
    w.plane.z = 100 * k_q8;
    w.plane.y = 3 * k_q8;
    w.plane.speed = 30 * k_q8;
    w.plane.throttle = 300;
    w.plane.pitch = static_cast<int16_t>(deg(pitch_deg));
    return w;
}

void fly_until_ground(World& w, const Input& held = Input()) {
    for (int i = 0; i < 2000 && w.phase == Phase::flying && !w.plane.grounded; i++) {
        world_tick(w, held);
    }
}

void test_landing() {
    World w = on_approach(-3, 0);
    fly_until_ground(w);
    check(w.phase == Phase::flying && w.plane.grounded, "a gentle descent onto the strip lands");

    w = on_approach(-30, 0);
    fly_until_ground(w);
    check(w.phase == Phase::crashed, "a steep dive into the strip is a crash");

    w = on_approach(-3, 200);
    fly_until_ground(w);
    check(w.phase == Phase::crashed, "touching down off the strip is a crash");

    w = on_approach(-3, 0);
    // Held in the bank: with the stick centred the wings level themselves.
    w.plane.roll = static_cast<int16_t>(deg(40));
    Input banked;
    banked.right = true;
    fly_until_ground(w, banked);
    check(w.phase == Phase::crashed, "touching down banked is a crash");
}

void test_gate() {
    World w = started();
    const Gate g = w.gates[0];
    w.plane.grounded = false;
    w.plane.heading = g.heading;
    w.plane.speed = 40 * k_q8;
    w.plane.throttle = 700;
    w.plane.x = g.x - ((50 * sin_q14(g.heading)) >> 14) * k_q8;
    w.plane.z = g.z - ((50 * cos_q14(g.heading)) >> 14) * k_q8;
    w.plane.y = g.y;
    Input none;
    for (int i = 0; i < 300; i++) world_tick(w, none);
    check(w.next_gate == 1 && w.score == 1, "flying through the next gate scores it");

    World miss = started();
    miss.plane = w.plane;
    miss.plane.x = g.x - ((50 * sin_q14(g.heading)) >> 14) * k_q8 + 60 * k_q8;
    miss.plane.z = g.z - ((50 * cos_q14(g.heading)) >> 14) * k_q8;
    miss.plane.y = g.y;
    miss.next_gate = 0;
    miss.score = 0;
    for (int i = 0; i < 300; i++) world_tick(miss, none);
    check(miss.next_gate == 0, "passing beside a gate does not score it");
}

void test_stall() {
    World w = started();
    w.plane.grounded = false;
    w.plane.y = 300 * k_q8;
    w.plane.speed = 12 * k_q8;
    w.plane.throttle = 0;
    w.plane.pitch = static_cast<int16_t>(deg(10));
    Input none;
    world_tick(w, none);
    check(w.plane.stalled, "too slow in the air is a stall");
    for (int i = 0; i < 100; i++) world_tick(w, none);
    check(w.plane.pitch < 0, "a stall drops the nose");
}

void test_autopilot_flies_a_lap(uint32_t seed) {
    World w = started(seed);
    // Ten minutes of flying is far more than a lap needs.
    for (int i = 0; i < 60000 && w.phase == Phase::flying &&
                    w.next_gate < k_gates_per_lap; i++) {
        world_tick(w, test::autopilot(w));
    }
    char what[96];
    std::snprintf(what, sizeof what,
                  "seed %u: the autopilot flies all six gates (got %d)",
                  static_cast<unsigned>(seed), w.next_gate);
    check(w.next_gate == k_gates_per_lap && w.phase == Phase::flying, what);
}

void test_lap() {
    World w = started();
    w.next_gate = k_gates_per_lap;
    w.score = k_gates_per_lap;
    w.plane.speed = 10 * k_q8;
    Input brake;
    brake.throttle_down = true;
    for (int i = 0; i < 1000 && w.phase == Phase::flying; i++) world_tick(w, brake);
    check(w.phase == Phase::lap_done, "stopping on the strip after the last gate ends the lap");
    check(w.score == k_gates_per_lap + 5, "a landing is worth five");
    const int32_t radius = w.gate_radius;
    Input none;
    for (int i = 0; i < 400 && w.phase == Phase::lap_done; i++) world_tick(w, none);
    check(w.phase == Phase::flying && w.lap == 2, "the next lap starts");
    check(w.gate_radius < radius, "with smaller gates");
    check(w.next_gate == 0 && w.plane.grounded, "from the strip, at gate one");
}

void test_crash_then_restart() {
    World w = on_approach(-30, 0);
    fly_until_ground(w);
    Input press;
    press.any_pressed = true;
    world_tick(w, press);
    check(w.phase == Phase::crashed, "a wreck ignores a button pressed straight away");
    Input none;
    for (int i = 0; i < 100; i++) world_tick(w, none);
    world_tick(w, press);
    check(w.phase == Phase::flying && w.score == 0, "then any button flies again");
}

}  // namespace

int main() {
    test_trig();
    test_start();
    test_takeoff_and_overrun();
    test_landing();
    test_gate();
    test_stall();
    test_lap();
    test_crash_then_restart();
    for (uint32_t seed = 1; seed <= 12; seed++) test_autopilot_flies_a_lap(seed * 7919u);
    if (g_failures) {
        std::printf("skylark flight: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("skylark flight: all checks passed\n");
    return 0;
}

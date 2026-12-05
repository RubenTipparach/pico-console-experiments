#pragma once

// A crude autopilot for the tests and the preview: bank towards the next
// gate, hold its height, and keep the throttle up. If this can fly every
// gate of a lap, the course is flyable by the aeroplane the rules describe.

#include "flight.hpp"

namespace skylark {
namespace test {

inline Input autopilot(const World& world) {
    Input in;
    in.throttle_up = world.plane.throttle < 800;
    in.throttle_down = world.plane.throttle > 820;
    const Plane& p = world.plane;
    if (p.grounded) {
        if (p.speed > k_rotate_speed + 2 * k_q8) in.down = p.pitch < deg(10);
        return in;
    }
    if (world.next_gate >= k_gates_per_lap) return in;
    const Gate& g = world.gates[world.next_gate];
    // Follow the gate's own axis, the way a pilot lines up: aim at a point on
    // that line 200 m ahead of where the aeroplane is abeam it, never past
    // just beyond the gate. With a turning circle of about 100 m that
    // converges on the line instead of circling the gate. From the wrong
    // side, go round to a point well short of it first.
    const int64_t nx = sin_q14(g.heading), nz = cos_q14(g.heading);
    const int64_t along = ((p.x - g.x) * nx + (p.z - g.z) * nz) >> 14;
    int64_t carrot;
    if (along > -30 * k_q8) {
        carrot = -400 * k_q8;
    } else {
        carrot = along + 200 * k_q8;
        if (carrot > 40 * k_q8) carrot = 40 * k_q8;
    }
    const int64_t tx = g.x + carrot * nx / k_q14;
    const int64_t tz = g.z + carrot * nz / k_q14;
    const int64_t dx = tx - p.x, dz = tz - p.z;
    const int64_t hx = sin_q14(p.heading), hz = cos_q14(p.heading);
    const int64_t cross = hx * dz - hz * dx;  // > 0: gate is to the left
    const int64_t dot = hx * dx + hz * dz;
    int32_t want_roll;
    if (dot < 0) {
        want_roll = cross > 0 ? -deg(60) : deg(60);
    } else {
        // Bank in proportion to the bearing error, up to sixty degrees.
        // Ninety degrees of bank per unit of tan(error), capped at sixty.
        int64_t r = -cross * deg(90) / (dot < 1 ? 1 : dot);
        if (r > deg(60)) r = deg(60);
        if (r < -deg(60)) r = -deg(60);
        want_roll = static_cast<int32_t>(r);
    }
    if (p.roll < want_roll - deg(3)) in.right = true;
    else if (p.roll > want_roll + deg(3)) in.left = true;

    int64_t want_pitch = static_cast<int64_t>(g.y - p.y) * deg(1) / (2 * k_q8);
    if (want_pitch > deg(15)) want_pitch = deg(15);
    if (want_pitch < -deg(12)) want_pitch = -deg(12);
    if (p.pitch < want_pitch - deg(1)) in.down = true;
    else if (p.pitch > want_pitch + deg(1)) in.up = true;
    return in;
}

}  // namespace test
}  // namespace skylark

#include "view.hpp"

#include "skylark/gate.hpp"
#include "skylark/runway.hpp"
#include "skylark/tower.hpp"

namespace skylark {
namespace {

using pse::MonoCanvas;
using pse::k_mono_height;
using pse::k_mono_width;

// Pixel coordinates are handled doubled so the centre of a 72x40 screen,
// (35.5, 19.5), is a whole number: column u is at 2u - 71 from the middle,
// row v at 39 - 2v. The focal length is doubled to match: 40 pixels, about
// an 84 degree field across.
constexpr int32_t k_focal2 = 80;
constexpr int32_t k_near = k_q8 / 2;
constexpr int32_t k_eye_height = 2 * k_q8;
// Past this the fields become a flat haze: at that range a 64 m field is
// under a pixel and would only alias.
constexpr int64_t k_haze = 1000LL * k_q8;
constexpr int64_t k_draw_distance = 2500LL * k_q8;

struct Camera {
    int32_t x, y, z;
    // World directions of the screen's right, up and forward, Q14.
    int32_t right[3], up[3], fwd[3];
};

Camera make_camera(const Plane& plane) {
    Camera cam;
    cam.x = plane.x;
    cam.y = plane.y + k_eye_height;
    cam.z = plane.z;
    const int32_t sh = sin_q14(plane.heading), ch = cos_q14(plane.heading);
    const int32_t sp = sin_q14(static_cast<uint16_t>(plane.pitch));
    const int32_t cp = cos_q14(static_cast<uint16_t>(plane.pitch));
    const int32_t sr = sin_q14(static_cast<uint16_t>(plane.roll));
    const int32_t cr = cos_q14(static_cast<uint16_t>(plane.roll));

    cam.fwd[0] = (cp * sh) >> 14;
    cam.fwd[1] = sp;
    cam.fwd[2] = (cp * ch) >> 14;
    // Level right and up, before the roll.
    const int32_t r0[3] = {ch, 0, -sh};
    const int32_t u0[3] = {-((sp * sh) >> 14), cp, -((sp * ch) >> 14)};
    // Banking right drops the right wing: the screen's right tips down and
    // its up leans towards the old right.
    for (int i = 0; i < 3; i++) {
        cam.right[i] = (cr * r0[i] - sr * u0[i]) >> 14;
        cam.up[i] = (sr * r0[i] + cr * u0[i]) >> 14;
    }
    return cam;
}

struct CamPoint {
    int32_t x, y, z;  // Q8 metres, camera space
};

CamPoint to_camera(const Camera& cam, int32_t wx, int32_t wy, int32_t wz) {
    const int64_t dx = wx - cam.x, dy = wy - cam.y, dz = wz - cam.z;
    CamPoint p;
    p.x = static_cast<int32_t>((dx * cam.right[0] + dy * cam.right[1] + dz * cam.right[2]) >> 14);
    p.y = static_cast<int32_t>((dx * cam.up[0] + dy * cam.up[1] + dz * cam.up[2]) >> 14);
    p.z = static_cast<int32_t>((dx * cam.fwd[0] + dy * cam.fwd[1] + dz * cam.fwd[2]) >> 14);
    return p;
}

// Screen position of a camera space point in front of the near plane. Kept
// in int64 until clamped, since a point just past the plane projects a long
// way off and the line clipper wants the true direction.
void project(const CamPoint& p, int32_t& sx, int32_t& sy) {
    const int64_t z2 = 2LL * p.z;
    int64_t x = (71LL * p.z + static_cast<int64_t>(k_focal2) * p.x) / z2;
    int64_t y = (39LL * p.z - static_cast<int64_t>(k_focal2) * p.y) / z2;
    const int64_t lim = 1 << 20;
    sx = static_cast<int32_t>(x < -lim ? -lim : (x > lim ? lim : x));
    sy = static_cast<int32_t>(y < -lim ? -lim : (y > lim ? lim : y));
}

void draw_segment(MonoCanvas& canvas, CamPoint a, CamPoint b, uint8_t pattern) {
    if (a.z < k_near && b.z < k_near) return;
    if (a.z < k_near || b.z < k_near) {
        CamPoint& near = a.z < k_near ? a : b;
        const CamPoint& far = a.z < k_near ? b : a;
        const int64_t t_num = k_near - near.z;
        const int64_t t_den = far.z - near.z;
        near.x += static_cast<int32_t>((far.x - near.x) * t_num / t_den);
        near.y += static_cast<int32_t>((far.y - near.y) * t_num / t_den);
        near.z = k_near;
    }
    int32_t x0, y0, x1, y1;
    project(a, x0, y0);
    project(b, x1, y1);
    canvas.line(x0, y0, x1, y1, true, pattern);
}

constexpr int k_max_wire_vertices = 64;

void draw_wire(MonoCanvas& canvas, const Camera& cam, const pse::WireMesh& mesh,
               int32_t ox, int32_t oy, int32_t oz, uint16_t heading,
               int32_t size_q8, uint8_t pattern) {
    const int64_t dx = ox - cam.x, dz = oz - cam.z;
    if (dx > k_draw_distance || dx < -k_draw_distance ||
        dz > k_draw_distance || dz < -k_draw_distance) {
        return;
    }
    const int count = mesh.vertex_count < k_max_wire_vertices
                          ? mesh.vertex_count : k_max_wire_vertices;
    CamPoint points[k_max_wire_vertices];
    const int32_t sh = sin_q14(heading), ch = cos_q14(heading);
    for (int i = 0; i < count; i++) {
        // Model units to Q8 metres at this size, then turned to the heading:
        // the model's +z is its nose.
        const int64_t mx = static_cast<int64_t>(mesh.vertices[i * 3]) * size_q8 / mesh.scale;
        const int64_t my = static_cast<int64_t>(mesh.vertices[i * 3 + 1]) * size_q8 / mesh.scale;
        const int64_t mz = static_cast<int64_t>(mesh.vertices[i * 3 + 2]) * size_q8 / mesh.scale;
        const int32_t wx = ox + static_cast<int32_t>((mx * ch + mz * sh) >> 14);
        const int32_t wz = oz + static_cast<int32_t>((mz * ch - mx * sh) >> 14);
        points[i] = to_camera(cam, wx, oy + static_cast<int32_t>(my), wz);
    }
    for (int e = 0; e < mesh.edge_count; e++) {
        const int a = mesh.edges[e * 2], b = mesh.edges[e * 2 + 1];
        if (a >= count || b >= count) continue;
        draw_segment(canvas, points[a], points[b], pattern);
    }
}

// The ground, one pixel at a time: where each pixel's ray meets the field.
// Alternate 64 m fields are half lit and an eighth lit, the strip is black
// tarmac, and anything past the haze line is a flat quarter tone. The fields
// are anchored to the world, which is what makes the ground move.
void draw_ground(MonoCanvas& canvas, const Camera& cam) {
    const int64_t alt = cam.y;
    for (int v = 0; v < k_mono_height; v++) {
        const int32_t row = 39 - 2 * v;
        // Ray direction at column 0, and its change per column.
        int64_t dwx = -71LL * cam.right[0] + row * cam.up[0] + k_focal2 * cam.fwd[0];
        int64_t dwy = -71LL * cam.right[1] + row * cam.up[1] + k_focal2 * cam.fwd[1];
        int64_t dwz = -71LL * cam.right[2] + row * cam.up[2] + k_focal2 * cam.fwd[2];
        const int64_t step_x = 2LL * cam.right[0];
        const int64_t step_y = 2LL * cam.right[1];
        const int64_t step_z = 2LL * cam.right[2];
        for (int u = 0; u < k_mono_width; u++, dwx += step_x, dwy += step_y, dwz += step_z) {
            if (dwy >= 0) continue;  // sky
            // Distance along the ray to the ground, as a 16 bit fraction.
            const int64_t q = (alt << 16) / -dwy;
            const int64_t ox = (q * dwx) >> 16;
            const int64_t oz = (q * dwz) >> 16;
            bool on;
            if (ox > k_haze || ox < -k_haze || oz > k_haze || oz < -k_haze) {
                on = ((u + 2 * v) & 3) == 0;
            } else {
                const int32_t hx = cam.x + static_cast<int32_t>(ox);
                const int32_t hz = cam.z + static_cast<int32_t>(oz);
                if (on_runway(hx, hz)) {
                    on = false;
                } else if (((hx >> 14) ^ (hz >> 14)) & 1) {
                    on = ((u + v) & 1) == 0;
                } else {
                    on = (u & 3) == 0 && (v & 1) == 0;
                }
            }
            if (on) canvas.set(u, v, true);
        }
    }
}

// The line where the ground meets the sky, drawn solid so attitude reads at
// a glance. Wherever a ray is level with the ground: right.y * u + up.y * v
// + forward.y * f = 0 in doubled screen units.
void draw_horizon(MonoCanvas& canvas, const Camera& cam) {
    const int64_t a = cam.right[1], b = cam.up[1], c = k_focal2 * cam.fwd[1];
    const int64_t abs_a = a < 0 ? -a : a, abs_b = b < 0 ? -b : b;
    if (abs_b >= abs_a) {
        if (b == 0) return;
        // Solve for the row at each edge column.
        const int64_t r0 = -(a * -71 + c) / b, r1 = -(a * 71 + c) / b;
        canvas.line(0, static_cast<int>((39 - r0) / 2), 71,
                    static_cast<int>((39 - r1) / 2));
    } else {
        const int64_t c0 = -(b * 39 + c) / a, c1 = -(b * -39 + c) / a;
        canvas.line(static_cast<int>((c0 + 71) / 2), 0,
                    static_cast<int>((c1 + 71) / 2), 39);
    }
}

// A number into a buffer, for a HUD that cannot afford printf.
void format_int(char* out, int value) {
    char digits[12];
    int n = 0;
    bool negative = value < 0;
    unsigned v = negative ? static_cast<unsigned>(-value) : static_cast<unsigned>(value);
    do {
        digits[n++] = static_cast<char>('0' + v % 10);
        v /= 10;
    } while (v != 0 && n < 11);
    int i = 0;
    if (negative) out[i++] = '-';
    while (n > 0) out[i++] = digits[--n];
    out[i] = '\0';
}

// Text on a black plate, so it reads over the fields. Measured, never placed
// by eye (rule 9).
void label(MonoCanvas& canvas, const char* text, int x, int y) {
    const int w = pse::mono_text_width(text);
    canvas.fill_rect(x - 1, y - 1, w + 2, 9, false);
    pse::mono_text(canvas, text, x, y);
}

void label_centred(MonoCanvas& canvas, const char* text, int y) {
    label(canvas, text, (k_mono_width - pse::mono_text_width(text)) / 2, y);
}

void draw_marker(MonoCanvas& canvas) {
    // The flight path marker: a ring with wings, inverted so it shows over
    // sky and ground alike.
    static const int8_t k_dots[][2] = {
        {30, 20}, {31, 20}, {32, 20}, {33, 20}, {38, 20}, {39, 20}, {40, 20}, {41, 20},
        {35, 19}, {36, 19}, {35, 21}, {36, 21}, {34, 20}, {37, 20},
    };
    for (const auto& dot : k_dots) canvas.flip(dot[0], dot[1]);
}

void draw_bars(MonoCanvas& canvas, const Plane& plane) {
    // Throttle up the left edge, altitude up the right, each on a black
    // gutter. Full height is full throttle and 400 m.
    const int span = k_mono_height - 2;
    const int throttle = plane.throttle * span / 1000;
    int64_t alt = static_cast<int64_t>(plane.y) * span / (400 * k_q8);
    if (alt > span) alt = span;
    canvas.fill_rect(0, 0, 3, k_mono_height, false);
    canvas.fill_rect(k_mono_width - 3, 0, 3, k_mono_height, false);
    canvas.fill_rect(0, k_mono_height - 1 - throttle, 2, throttle, true);
    canvas.fill_rect(k_mono_width - 2, k_mono_height - 1 - static_cast<int>(alt), 2,
                     static_cast<int>(alt), true);
    canvas.set(0, 0, true);
    canvas.set(k_mono_width - 1, 0, true);
}

// When the next gate is off screen, a blinking pip on the edge in its
// direction. Behind counts as off screen.
void draw_gate_pointer(MonoCanvas& canvas, const Camera& cam, const World& world) {
    if (world.next_gate >= k_gates_per_lap) return;
    if ((world.clock / 16) & 1) return;
    const Gate& gate = world.gates[world.next_gate];
    const CamPoint p = to_camera(cam, gate.x, gate.y, gate.z);
    if (p.z > k_near) {
        int32_t sx, sy;
        project(p, sx, sy);
        if (sx >= 0 && sx < k_mono_width && sy >= 0 && sy < k_mono_height) return;
    }
    int64_t dx = p.x, dy = -p.y;
    if (dx == 0 && dy == 0) dy = 1;
    const int64_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    // Scale to the inside of the border: 31 across, 16 down from centre.
    int64_t px, py;
    if (ax * 16 > ay * 31) {
        px = dx > 0 ? 31 : -31;
        py = dy * 31 / ax;
    } else {
        py = dy > 0 ? 16 : -16;
        px = dx * 16 / ay;
    }
    const int x = 35 + static_cast<int>(px), y = 19 + static_cast<int>(py);
    canvas.fill_rect(x - 2, y - 2, 5, 5, false);
    canvas.fill_rect(x - 1, y - 1, 3, 3, true);
}

void draw_scene(const World& world, const Camera& cam, MonoCanvas& canvas) {
    canvas.clear(false);
    draw_ground(canvas, cam);
    draw_horizon(canvas, cam);

    draw_wire(canvas, cam, wires::skylark::runway, 0, 0, 0, 0, k_q8, 0xFF);
    draw_wire(canvas, cam, wires::skylark::tower, -60 * k_q8, 0, 150 * k_q8, 0,
              k_q8, 0xFF);

    for (int i = world.next_gate; i < k_gates_per_lap; i++) {
        const Gate& gate = world.gates[i];
        const uint8_t pattern = i == world.next_gate ? 0xFF : 0x55;
        draw_wire(canvas, cam, wires::skylark::gate, gate.x, gate.y, gate.z,
                  gate.heading, world.gate_radius, pattern);
        // The post down to the ground, so a gate's position over the map
        // reads at a distance. A line is a primitive, not a model.
        const CamPoint top = to_camera(cam, gate.x, gate.y - world.gate_radius, gate.z);
        const CamPoint foot = to_camera(cam, gate.x, 0, gate.z);
        draw_segment(canvas, top, foot, pattern);
    }
}

}  // namespace

void render_world(const World& world, MonoCanvas& canvas) {
    const Camera cam = make_camera(world.plane);
    draw_scene(world, cam, canvas);

    char text[16];
    switch (world.phase) {
        case Phase::title: {
            label_centred(canvas, "SKYLARK", 8);
            if (world.best > 0) {
                format_int(text, world.best);
                label_centred(canvas, text, 24);
            }
            break;
        }
        case Phase::flying: {
            draw_marker(canvas);
            draw_bars(canvas, world.plane);
            draw_gate_pointer(canvas, cam, world);
            format_int(text, world.next_gate);
            int n = 0;
            while (text[n] != '\0') n++;
            text[n] = '/';
            format_int(text + n + 1, k_gates_per_lap);
            label(canvas, text, 5, 2);
            const bool blink = (world.clock / 25) & 1;
            if (world.plane.stalled && blink) {
                label_centred(canvas, "STALL", 31);
            } else if (world.next_gate >= k_gates_per_lap && blink) {
                label_centred(canvas, "LAND", 31);
            }
            break;
        }
        case Phase::lap_done: {
            char lap[12];
            format_int(lap, world.lap + 1);
            text[0] = 'L'; text[1] = 'A'; text[2] = 'P'; text[3] = ' ';
            int i = 0;
            while (lap[i] != '\0' && i < 8) { text[4 + i] = lap[i]; i++; }
            text[4 + i] = '\0';
            label_centred(canvas, text, 16);
            break;
        }
        case Phase::crashed: {
            label_centred(canvas, "CRASH", 8);
            format_int(text, world.score);
            label_centred(canvas, text, 24);
            break;
        }
    }
}

}  // namespace skylark

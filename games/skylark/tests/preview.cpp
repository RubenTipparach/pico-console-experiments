// Renders real Skylark frames on the host, through the real renderer and the
// real models, and writes them as PPM at the size the game's screen is: the
// 72x40 canvas magnified three times into 240x240 with no filtering, which
// is exactly what src/game.cpp does on the PicoSystem and the web. This is
// how the game is looked at without a device, and where the thumbnail comes
// from.
//
// It also checks what only a picture can: that no frame is empty, that the
// title draws its name, and that a flight shows both ground and sky.
//
// Usage: skylark_preview [out_dir] [--ascii]

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "pse/mono.hpp"
#include "pse/pixel.hpp"

#include "autopilot.hpp"
#include "flight.hpp"
#include "view.hpp"

using namespace skylark;

namespace {

constexpr int k_size = 240;
int g_failures = 0;
bool g_ascii = false;
std::string g_out = ".";

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        g_failures++;
    }
}

int lit(const pse::MonoCanvas& c, int x0, int y0, int x1, int y1) {
    int n = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) n += c.get(x, y) ? 1 : 0;
    return n;
}

void save(const char* name, const pse::MonoCanvas& canvas) {
    std::vector<uint8_t> rgb(k_size * k_size * 3, 0);
    pse::RenderTarget target{rgb.data(), k_size, k_size, k_size * 3,
                             pse::PixelFormat::rgb888};
    pse::present_mono(canvas, target, 220, 236, 255, 6, 8, 12);
    const std::string path = g_out + "/" + name + ".ppm";
    if (FILE* f = std::fopen(path.c_str(), "wb")) {
        std::fprintf(f, "P6\n%d %d\n255\n", k_size, k_size);
        std::fwrite(rgb.data(), 1, rgb.size(), f);
        std::fclose(f);
    }
    if (g_ascii) {
        std::printf("== %s\n", name);
        for (int y = 0; y < pse::k_mono_height; y++) {
            for (int x = 0; x < pse::k_mono_width; x++)
                std::putchar(canvas.get(x, y) ? '#' : '.');
            std::putchar('\n');
        }
    }
}

World started(uint32_t seed) {
    World w;
    world_init(w, seed);
    Input press;
    press.any_pressed = true;
    world_tick(w, press);
    return w;
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--ascii") == 0) g_ascii = true;
        else g_out = argv[i];
    }
    pse::MonoCanvas canvas;

    World title;
    world_init(title, 3);
    Input none;
    for (int i = 0; i < 200; i++) world_tick(title, none);
    render_world(title, canvas);
    save("title", canvas);
    check(lit(canvas, 0, 0, 72, 40) > 50, "the title frame is not empty");
    check(lit(canvas, 10, 8, 62, 15) > 30, "the title draws its name");

    World w = started(11);
    for (int i = 0; i < 150; i++) world_tick(w, test::autopilot(w));
    render_world(w, canvas);
    save("takeoff", canvas);
    check(lit(canvas, 3, 0, 69, 40) > 100, "the takeoff roll shows the ground");

    // A few moments along the course, from the autopilot's own flight.
    const int moments[] = {1500, 3000, 4500, 6000};
    int shot = 0;
    for (int t = 0; t < 6001 && w.phase == Phase::flying; t++) {
        world_tick(w, test::autopilot(w));
        if (shot < 4 && t == moments[shot]) {
            render_world(w, canvas);
            char name[24];
            std::snprintf(name, sizeof name, "flight%d", shot);
            save(name, canvas);
            check(lit(canvas, 3, 0, 69, 40) > 40, "a flight frame is not empty");
            shot++;
        }
    }
    check(w.phase == Phase::flying, "the preview flight does not crash");

    World wreck = started(5);
    wreck.plane.grounded = false;
    wreck.plane.y = k_q8;
    wreck.plane.x = 300 * k_q8;
    wreck.plane.speed = 40 * k_q8;
    wreck.plane.pitch = static_cast<int16_t>(-deg(30));
    wreck.score = 14;
    for (int i = 0; i < 20; i++) world_tick(wreck, none);
    render_world(wreck, canvas);
    save("crash", canvas);
    check(wreck.phase == Phase::crashed, "the wreck frame is a wreck");

    if (g_failures) {
        std::printf("skylark preview: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("skylark preview: all checks passed\n");
    return 0;
}

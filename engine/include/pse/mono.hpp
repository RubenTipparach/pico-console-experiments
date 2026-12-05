#pragma once

#include <cstdint>

#include "pse/pixel.hpp"

namespace pse {

// A 72x40 one bit canvas: the Thumby's screen, and the whole of what a mono
// game draws into.
//
// The Thumby is the third board this repo builds for, and it is not a 32blit
// board: there is no SDK for it, no colour, and a screen a fiftieth the area
// of a PicoSystem's. Rather than teach the SDK about it, a game written for it
// draws into one of these, which is plain C++ with no SDK at all. Two things
// then put the same canvas on a screen:
//
//   - engine/src/thumby_pico.cpp sends the bytes, unchanged, to the Thumby's
//     SSD1306 over SPI, and
//   - present_mono() below magnifies it into any RenderTarget, which is how
//     the same game also builds for the PicoSystem, the Tufty, desktop and
//     the web through the 32blit SDK like every other game here.
//
// So a Thumby game still has a playable page in the gallery (rule 12) and
// still runs on both 32blit boards (rule 6), and the Thumby build is one more
// .uf2 of the same source rather than a fork of it.
//
// The bytes are in the panel's own order, so the device sends them with no
// conversion: horizontal addressing, five pages of eight rows, one byte per
// column per page, row 0 of a page in bit 0.
constexpr int k_mono_width = 72;
constexpr int k_mono_height = 40;
constexpr int k_mono_bytes = k_mono_width * k_mono_height / 8;

class MonoCanvas {
public:
    void clear(bool on = false);

    // Out of bounds writes are dropped, so callers can draw shapes that run
    // off the edge without clipping them first.
    void set(int x, int y, bool on = true);
    bool get(int x, int y) const;

    // A Bresenham line, clipped to the canvas first. The clip matters: a 3D
    // line projected from a point just past the near plane can have an end
    // tens of thousands of pixels away, and walking that pixel by pixel to
    // discover it is off screen would cost a frame.
    //
    // `pattern` is eight steps of dash: bit n says whether the nth pixel of
    // every eight along the line is drawn. 0xFF is solid, 0x55 dotted.
    void line(int x0, int y0, int x1, int y1, bool on = true,
              uint8_t pattern = 0xFF);

    // Invert one pixel, for a marker that has to show on any background.
    void flip(int x, int y) { set(x, y, !get(x, y)); }

    void fill_rect(int x, int y, int w, int h, bool on = true);
    void rect(int x, int y, int w, int h, bool on = true);

    const uint8_t* data() const { return bytes_; }

private:
    uint8_t bytes_[k_mono_bytes] = {};
};

// The engine's 5x7 font, on the mono canvas. Same glyphs and the same
// advance as pse::draw_text, so mono_text_width is text_width at scale 1.
int mono_text_width(const char* text);
void mono_text(MonoCanvas& canvas, const char* text, int x, int y,
               bool on = true);
void mono_text_centred(MonoCanvas& canvas, const char* text, int centre_x,
                       int y, bool on = true);

// Magnify a canvas into a colour target, centred, at the largest whole
// number scale that fits. Whole numbers only, for the reason the web shell
// pins its canvas: a fractional scale smears a one pixel line across two.
// Everything outside the picture is left as it was.
void present_mono(const MonoCanvas& canvas, const RenderTarget& target,
                  uint8_t on_r, uint8_t on_g, uint8_t on_b, uint8_t off_r,
                  uint8_t off_g, uint8_t off_b);

// The Thumby's six buttons. The 32blit builds map their own buttons onto
// these, so a mono game reads one set of names on every board.
enum MonoButton : uint8_t {
    k_mono_left = 1 << 0,
    k_mono_right = 1 << 1,
    k_mono_up = 1 << 2,
    k_mono_down = 1 << 3,
    k_mono_a = 1 << 4,
    k_mono_b = 1 << 5,
};

struct MonoInput {
    uint8_t held = 0;
    // Went down since the previous update. Edge triggered, like the SDK's
    // buttons.pressed.
    uint8_t pressed = 0;
};

// What a mono game is, to anything that runs one. The mono twin of pse::Game:
// the Thumby runner holds one of these, and owns main() itself.
struct MonoGame {
    void (*init)();
    // One fixed 10 ms step, the same tick the 32blit SDK's update() runs at,
    // so a game's constants mean the same thing on every board.
    void (*update)(const MonoInput& input);
    void (*render)(MonoCanvas& canvas);
};

}  // namespace pse

// The mono game's export, beside its PSE_GAME. extern "C" for the same reason
// as PSE_GAME: the generated Thumby main declares it without knowing the
// game's namespaces.
#define PSE_MONO_GAME(slug, init_fn, update_fn, render_fn) \
    extern "C" const ::pse::MonoGame pse_mono_game_##slug = { \
        init_fn, update_fn, render_fn}

#define PSE_MONO_GAME_DECL(slug) \
    extern "C" const ::pse::MonoGame pse_mono_game_##slug

// The only file in Skylark that knows the 32blit SDK exists.
//
// Skylark is a Thumby game first: 72x40 and one bit, drawn by mono_game.cpp
// into a pse::MonoCanvas. On the PicoSystem, the Tufty, desktop and the web
// this file reads the SDK's buttons into the Thumby's six and magnifies the
// canvas three times onto the 240x240 screen, so every board plays the same
// game from the same code and the gallery gets a playable page.

#include "32blit.hpp"

#include "pse/blit_target.hpp"
#include "pse/draw2d.hpp"
#include "pse/game.hpp"
#include "pse/mono.hpp"

PSE_MONO_GAME_DECL(skylark);

using namespace blit;

namespace {

pse::MonoCanvas g_canvas;
uint8_t g_previous = 0;

void game_init() {
    // 240x240, for a 216x120 picture at three times. 115 KB of framebuffer,
    // which this game can afford: its own state is under 1 KB.
    pse::set_screen_mode(pse::ScreenMode::hires);
    g_previous = 0;
    pse_mono_game_skylark.init();
}

void game_update(uint32_t time) {
    (void)time;
    uint8_t held = 0;
    if (buttons & Button::DPAD_LEFT) held |= pse::k_mono_left;
    if (buttons & Button::DPAD_RIGHT) held |= pse::k_mono_right;
    if (buttons & Button::DPAD_UP) held |= pse::k_mono_up;
    if (buttons & Button::DPAD_DOWN) held |= pse::k_mono_down;
    // The Thumby has two face buttons. X and Y double them, so a thumb
    // resting on either column of a four button pad still flies.
    if (buttons & (Button::A | Button::Y)) held |= pse::k_mono_a;
    if (buttons & (Button::B | Button::X)) held |= pse::k_mono_b;
    pse::MonoInput input;
    input.held = held;
    input.pressed = static_cast<uint8_t>(held & ~g_previous);
    g_previous = held;
    pse_mono_game_skylark.update(input);
}

void game_render(uint32_t time) {
    (void)time;
    pse_mono_game_skylark.render(g_canvas);
    const pse::RenderTarget target = pse::target_from_screen();
    pse::fill_rect(target, 0, 0, target.width, target.height, 0, 0, 0);
    // The Thumby's panel is white on black with a cold cast.
    pse::present_mono(g_canvas, target, 220, 236, 255, 6, 8, 12);
}

}  // namespace

PSE_GAME(skylark, game_init, game_update, game_render);

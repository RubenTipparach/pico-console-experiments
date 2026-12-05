// Skylark as a pse::MonoGame: the one thing every board runs.
//
// No SDK in here. The Thumby's runner calls these through the exported
// PSE_MONO_GAME, and src/game.cpp calls the same export from the 32blit
// SDK's entry points, so there is one game and two ways to put it on a
// screen.

#include "pse/mono.hpp"

#include "flight.hpp"
#include "view.hpp"

namespace {

skylark::World g_world;

void mono_init() { skylark::world_init(g_world, 0x5C1A12E5u); }

void mono_update(const pse::MonoInput& input) {
    skylark::Input in;
    in.left = input.held & pse::k_mono_left;
    in.right = input.held & pse::k_mono_right;
    in.up = input.held & pse::k_mono_up;
    in.down = input.held & pse::k_mono_down;
    in.throttle_up = input.held & pse::k_mono_a;
    in.throttle_down = input.held & pse::k_mono_b;
    // Any button starts a flight and any button flies again after a wreck
    // (rule 9: nothing on screen names one, so none can be wrong).
    in.any_pressed = input.pressed != 0;
    skylark::world_tick(g_world, in);
}

void mono_render(pse::MonoCanvas& canvas) {
    skylark::render_world(g_world, canvas);
}

}  // namespace

PSE_MONO_GAME(skylark, mono_init, mono_update, mono_render);

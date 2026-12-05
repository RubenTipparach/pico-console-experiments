#pragma once

// Skylark's picture: the World, from the cockpit, on a 72x40 one bit canvas.
// No SDK, so the Thumby, the 32blit builds and the preview all draw the same
// frame from the same code.

#include "pse/mono.hpp"

#include "flight.hpp"

namespace skylark {

void render_world(const World& world, pse::MonoCanvas& canvas);

}  // namespace skylark

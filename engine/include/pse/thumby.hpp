#pragma once

#include "pse/mono.hpp"

namespace pse {
namespace thumby {

// Run a mono game on a Thumby, for ever. The whole of the device side: it
// owns main(), the screen, the buttons and the clock, and the game sees a
// MonoInput and a MonoCanvas exactly as it does through the 32blit builds.
//
// Only compiled into Thumby builds (-DPSE_THUMBY=ON), which use the Pico SDK
// directly because the 32blit SDK has no Thumby board. A generated main per
// game calls this with the game's exported pse::MonoGame.
[[noreturn]] void run(const MonoGame& game);

}  // namespace thumby
}  // namespace pse

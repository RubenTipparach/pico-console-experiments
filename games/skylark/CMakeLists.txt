# Skylark builds twice from the same sources.
#
# add_picosystem_game is the 32blit build: PicoSystem, Tufty, desktop and the
# web page, with src/game.cpp putting the 72x40 picture on a colour screen.
# add_thumby_game is the Thumby build, against the Pico SDK, with the engine's
# runner driving the real 72x40 panel. Each call does nothing in the other's
# configuration, so this file is the same everywhere.

include(${CMAKE_CURRENT_LIST_DIR}/models.cmake)

add_picosystem_game(skylark
    SOURCES
        src/game.cpp
        src/mono_game.cpp
        src/flight.cpp
        src/view.cpp
    WIRES
        ${skylark_wire_files}
)

add_thumby_game(skylark
    SOURCES
        src/mono_game.cpp
        src/flight.cpp
        src/view.cpp
    WIRES
        ${skylark_wire_files}
)

# add_thumby_game(<name> SOURCES ... [WIRES ...] [DEFINES ...])
#
# The Thumby half of a mono game. A game that runs on the Thumby calls this
# beside its add_picosystem_game(), with the sources that make up its
# pse::MonoGame: no SDK facing file, since the Thumby has no 32blit SDK.
#
# Outside a Thumby build (-DPSE_THUMBY=ON) this does nothing, so a game's
# CMakeLists.txt is the same file in every configuration, which is how
# add_picosystem_game already behaves for the console. Inside one it is the
# other way round: add_picosystem_game does nothing (it is stubbed in the top
# level CMakeLists.txt) and this makes `<name>.uf2` against the Pico SDK.

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/python.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/wire_model.cmake)

set(PSE_THUMBY_MAIN ${CMAKE_CURRENT_LIST_DIR}/thumby_main.cpp.in
    CACHE INTERNAL "Forwards a Thumby main() to a game's pse::MonoGame")

function(add_thumby_game NAME)
    if(NOT PSE_THUMBY)
        return()
    endif()
    cmake_parse_arguments(GAME "" "" "SOURCES;WIRES;DEFINES" ${ARGN})
    if(NOT GAME_SOURCES)
        message(FATAL_ERROR "add_thumby_game(${NAME}): SOURCES is required")
    endif()

    set(generated_sources "")
    foreach(model ${GAME_WIRES})
        add_wire_model(${NAME} ${model} generated_sources)
    endforeach()

    string(REPLACE "-" "_" PSE_GAME_SYMBOL ${NAME})
    set(PSE_GAME_SLUG ${NAME})
    configure_file(${PSE_THUMBY_MAIN}
                   ${CMAKE_CURRENT_BINARY_DIR}/generated/thumby_main.cpp
                   @ONLY)
    list(APPEND generated_sources
         ${CMAKE_CURRENT_BINARY_DIR}/generated/thumby_main.cpp)

    add_executable(${NAME} ${GAME_SOURCES} ${generated_sources})
    target_include_directories(${NAME} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_BINARY_DIR}/generated
    )
    target_compile_definitions(${NAME} PRIVATE PSE_THUMBY=1 ${GAME_DEFINES})
    target_link_libraries(${NAME} pse-thumby)

    # USB serial carries the SDK's BOOTSEL reset interfaces, which is what
    # lets an uploader reboot a running Thumby into its bootloader. UART is
    # off: pins 0 and 1 are the link cable.
    pico_enable_stdio_usb(${NAME} 1)
    pico_enable_stdio_uart(${NAME} 0)
    pico_set_program_name(${NAME} ${NAME})
    pico_add_extra_outputs(${NAME})
endfunction()

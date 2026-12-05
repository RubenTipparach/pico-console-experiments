# Host side tests for Skylark, discovered by the top level BUILD_ENGINE_TESTS
# block like every other game's.
#
# The flight model is integer C++ with no SDK, so its promises are proven
# here: a takeoff, a landing, what counts as a crash, and an autopilot that
# has to fly every gate of a lap, which is what proves a course is flyable.
# The preview renders real frames through the real renderer and models, and
# is where the screenshot comes from.

include(${CMAKE_CURRENT_LIST_DIR}/../../../cmake/wire_model.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/../models.cmake)

set(skylark_generated "")
foreach(model ${skylark_wire_files})
    add_wire_model(skylark
        ${CMAKE_CURRENT_SOURCE_DIR}/../models/${model} skylark_generated)
endforeach()

add_executable(skylark_flight_tests
    test_flight.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/flight.cpp
)
target_include_directories(skylark_flight_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
add_test(NAME skylark_flight_tests COMMAND skylark_flight_tests)

add_executable(skylark_preview
    preview.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/flight.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/view.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/mono_game.cpp
    ${skylark_generated}
)
target_include_directories(skylark_preview PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
target_link_libraries(skylark_preview pse-core)
add_test(NAME skylark_preview COMMAND skylark_preview)

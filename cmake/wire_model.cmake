# add_wire_model(<slug> <model.obj> <out_sources_var>)
#
# The wireframe twin of add_obj_model: converts a .obj into a const
# pse::WireMesh at build time with tools/obj2wire.py. Same layout as the
# triangle tables, a header at "<slug>/<name>.hpp" in the build tree, so a
# game includes its own and two games can each have a gate.obj.

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/python.cmake)

set(PICO_OBJ2WIRE ${CMAKE_CURRENT_LIST_DIR}/../tools/obj2wire.py
    CACHE INTERNAL "obj2wire converter")

function(add_wire_model SLUG MODEL OUT_SOURCES)
    get_filename_component(model_path ${MODEL} ABSOLUTE
                           BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/models)
    get_filename_component(model_name ${MODEL} NAME_WE)
    string(REGEX REPLACE "[^A-Za-z0-9_]" "_" model_ns ${SLUG})

    set(generated_dir ${CMAKE_CURRENT_BINARY_DIR}/generated/${model_ns})
    set(generated_cpp ${generated_dir}/${model_name}.cpp)
    set(generated_hpp ${generated_dir}/${model_name}.hpp)

    # Both files in OUTPUT, for the ordering reason obj_model.cmake gives.
    add_custom_command(
        OUTPUT ${generated_cpp} ${generated_hpp}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${generated_dir}
        COMMAND ${PSE_PYTHON3} ${PICO_OBJ2WIRE}
                ${model_path}
                --out-cpp ${generated_cpp}
                --out-hpp ${generated_hpp}
                --name ${model_name}
                --namespace ${model_ns}
        DEPENDS ${model_path} ${PICO_OBJ2WIRE}
        COMMENT "obj2wire ${model_name}.obj"
        VERBATIM
    )

    set(${OUT_SOURCES} ${${OUT_SOURCES}} ${generated_cpp} PARENT_SCOPE)
endfunction()

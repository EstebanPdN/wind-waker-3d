# The renderer: Source/render, with its vertex programs assembled, checked and embedded.
set(WW_PICASSO "${DEVKITPRO}/tools/bin/picasso")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(ww_shader "${WW_SOURCE}/render/src/shaders/scene.v.pica" "${WW_SOURCE}/render/src/shaders/hand.v.pica") # Numbers 0 and 1
set(ww_shader_out "${CMAKE_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${ww_shader_out}")
add_custom_command(
    OUTPUT "${ww_shader_out}/programs.cpp" "${ww_shader_out}/scene_paths.inc"
    COMMAND "${WW_PICASSO}" -o "${ww_shader_out}/programs.shbin" ${ww_shader}
    COMMAND Python3::Interpreter -I "${WW_SOURCE}/../Tools/3ds/check_pica_shader.py" "${ww_shader_out}/programs.shbin"
    COMMAND Python3::Interpreter -I "${WW_SOURCE}/../Tools/3ds/scene_paths.py" "${ww_shader_out}/programs.shbin" "${ww_shader_out}/scene_paths.inc"
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=${ww_shader_out}/programs.shbin" "-DOUTPUT=${ww_shader_out}/programs.cpp" -DSYMBOL=wwVertexPrograms -P "${CMAKE_CURRENT_LIST_DIR}/../embed_shader.cmake"
    DEPENDS ${ww_shader} "${WW_SOURCE}/../Tools/3ds/scene_paths.py" "${WW_SOURCE}/../Tools/3ds/check_pica_shader.py" "${WW_SOURCE}/../Tools/3ds/pica_shader_paths.py"
    VERBATIM)

add_library(ww_render STATIC
    "${WW_SOURCE}/render/src/check_lists.cpp"
    "${WW_SOURCE}/render/src/device.cpp"
    "${WW_SOURCE}/render/src/painter.cpp"
    "${WW_SOURCE}/render/src/program_words.c"
    "${WW_SOURCE}/render/src/render.cpp"
    "${WW_SOURCE}/render/src/video.cpp"
    "${ww_shader_out}/programs.cpp")
target_include_directories(ww_render PUBLIC "${WW_SOURCE}/render/include" PRIVATE "${DEVKITPRO}/libctru/include" "${ww_shader_out}")
target_compile_options(ww_render PRIVATE ${WW_COMMON_OPTIONS} -O2 -g -ffast-math -Wall -Wextra -Wno-missing-field-initializers
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
# libctru is built with small enums; this one file reads its records.
set_source_files_properties("${WW_SOURCE}/render/src/program_words.c" PROPERTIES COMPILE_OPTIONS -fshort-enums)

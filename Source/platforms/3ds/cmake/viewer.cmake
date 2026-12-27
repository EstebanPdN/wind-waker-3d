# The viewer: converted models on the port's renderer, without the game. For tests; not part of a release.
#
# It also draws through the game's own model library, compiled as the game compiles it.
set(WW_PORT "${WW_SOURCE}/port/src")
add_library(ww_viewer_library OBJECT viewer/library.cpp
    "${WW_PORT}/decal.cpp" "${WW_PORT}/film.cpp" "${WW_PORT}/glow.cpp" "${WW_PORT}/moving.cpp" "${WW_PORT}/parts.cpp"
    "${WW_PORT}/photo.cpp" "${WW_PORT}/picture.cpp"
    "${WW_GAME}/src/JSystem/JMath/JMath.cpp"
    "${WW_GAME}/src/JSystem/JUtility/JUTNameTab.cpp"
    "${WW_SOURCE}/extern/aurora/lib/dolphin/mtx/mtx.c"
    "${WW_SOURCE}/extern/aurora/lib/dolphin/mtx/vec.c")
target_link_libraries(ww_viewer_library PRIVATE ww_game_flags)

add_executable(ww_viewer viewer/main.cpp viewer/model.cpp viewer/hand.cpp system/log.cpp
    $<TARGET_OBJECTS:ww_viewer_library> $<TARGET_OBJECTS:ww_game_j3d>)
set_target_properties(ww_viewer PROPERTIES SUFFIX .elf)
target_include_directories(ww_viewer PRIVATE "${DEVKITPRO}/libctru/include" "${WW_SOURCE}/port/include")
target_compile_options(ww_viewer PRIVATE ${WW_COMMON_OPTIONS} -O2 -g -Wall -Wextra -Wno-missing-field-initializers -fno-exceptions -fno-rtti)
target_link_libraries(ww_viewer PRIVATE ww_render ww_program ctru m)
if(TARGET ww_forge)
    target_sources(ww_viewer PRIVATE $<TARGET_OBJECTS:ww_forge>)
endif()
# forge.test only installs its own test title.
ww_package(ww_viewer TITLE "Wind Waker viewer" LONG "The Wind Waker 3DS: renderer test" PRODUCT CTR-P-WWVW ID 0xF7E52)

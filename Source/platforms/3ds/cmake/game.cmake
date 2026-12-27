# The decompiled game (Source/game), compiled for the New 3DS as the native little-endian target.
#
# Every unit the GameCube disc's executables hold is here: main.dol's units and the 416 relocatable modules
# (actors, scenes). On the console the modules were loaded on demand; here they are linked in and their loader
# (DynamicLink.cpp) finds them already present. No unit may be left out silently: the counts are checked.
#
# Units that only served the GameCube's graphics chip or its frame buffers have no counterpart: the PICA200 is given its
# own data by Tools/convert and its own commands by Source/render. The same goes for the four that ran the sound chip
# (Source/platforms/3ds/system/sound.cpp). They are listed here by name.

set(WW_GAME "${WW_SOURCE}/game")
set(WW_REGION "GZLE01" CACHE STRING "Disc layout: GZLE01 (USA) or GZLP01 (Europe)")
set_property(CACHE WW_REGION PROPERTY STRINGS GZLE01 GZLP01)
if(WW_REGION STREQUAL "GZLP01")
    set(WW_LAYOUT "${WW_SOURCE}/disc_layout/GZLP01")
    set(WW_VERSION 3)
    set(WW_PAL_SOURCES "${WW_GAME}/src")
    # The regional menu has its own pane layout. Keep the upstream source intact,
    # but give its texture reads the same storage as the native USA menu.
    set(pal_menu "${WW_PAL_SOURCES}/pal/d/d_menu_window.inc")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${pal_menu}")
    file(READ "${pal_menu}" menu_source)
    foreach(bytes IN ITEMS 0xC00 0x1000)
        string(REPLACE "alloc(${bytes}, 0x20)" "alloc(PORT_ICON_ROOM, native::kGpuAlign)" menu_source "${menu_source}")
    endforeach()
    string(REPLACE "0x506A1 * 3, parent, false" "0x506A1 * 2 + 33 * PORT_ICON_ROOM, parent, false" menu_source "${menu_source}")
    string(REGEX MATCHALL "alloc\\(PORT_ICON_ROOM, native::kGpuAlign\\)" slots "${menu_source}")
    list(LENGTH slots slot_count)
    if(NOT slot_count EQUAL 7 OR NOT menu_source MATCHES "33 [*] PORT_ICON_ROOM")
        message(FATAL_ERROR "Check buffer sizes in the upstream PAL pause menu")
    endif()
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/d_menu_window_pal.inc" CONTENT "${menu_source}" @ONLY)
    set_source_files_properties("${WW_GAME}/src/d/d_menu_window.cpp" PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}/generated")
elseif(WW_REGION STREQUAL "GZLE01")
    set(WW_LAYOUT "${WW_SOURCE}/disc_layout/GZLE01")
    set(WW_VERSION 2)
else()
    message(FATAL_ERROR "Unknown disc layout: ${WW_REGION}")
endif()

add_library(ww_game_flags INTERFACE)
target_include_directories(ww_game_flags INTERFACE
    "${WW_SOURCE}/port/include"        # host versions of helpers/ and pc/
    "${WW_SOURCE}/sdk/include"         # SDK header names only the game uses
    "${WW_SOURCE}/extern/aurora/include"
    "${WW_SOURCE}/render/include"
    "${WW_GAME}/include"
    "${WW_LAYOUT}"
    "${WW_GAME}/src"
    ${WW_PAL_SOURCES}
    "${WW_SOURCE}/port/include/msl")
target_compile_definitions(ww_game_flags INTERFACE
    TARGET_PC=1 VERSION=${WW_VERSION} NDEBUG=1 MTX_USE_PS=1 DUSK_TARGET_3DS=1 WW_3DS=1)
target_compile_options(ww_game_flags INTERFACE
    "SHELL:-include \"${WW_SOURCE}/port/include/pc/cos_pc_config.h\""
    "SHELL:-include \"${WW_SOURCE}/sdk/include/cos_sdk_extras.h\""
    -O2 -g1 ${WW_COMMON_OPTIONS}
    -fsigned-char
    # The decompiled code reads one object through pointers of other types everywhere.
    -fno-strict-aliasing
    # Loops the decompiled code writes past an array's declared end (0x20 entries read as one block) keep their count.
    -fno-aggressive-loop-optimizations
    # Some locals are written on one branch only; the GameCube compiler left old stack contents there.
    -ftrivial-auto-var-init=zero
    -fno-math-errno
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-fcheck-new;-fno-lifetime-dse;-fno-threadsafe-statics>"
    -Wno-multichar -Wno-unknown-pragmas -Wno-parentheses -Wno-dangling-else
    "$<$<COMPILE_LANGUAGE:CXX>:-Wno-trigraphs;-Wno-register;-Wno-narrowing;-Wno-invalid-offsetof;-Wno-volatile;-Wno-deprecated-enum-enum-conversion;-Wno-deprecated-enum-float-conversion;-Wno-write-strings;-Wno-conversion-null;-Wno-changes-meaning>")

function(ww_collect out)
    cmake_parse_arguments(A "" "" "IN;UNDER;FILES" ${ARGN})
    set(all)
    foreach(dir IN LISTS A_IN)
        file(GLOB found CONFIGURE_DEPENDS "${WW_GAME}/src/${dir}/*.cpp" "${WW_GAME}/src/${dir}/*.c")
        list(APPEND all ${found})
    endforeach()
    foreach(dir IN LISTS A_UNDER)
        file(GLOB_RECURSE found CONFIGURE_DEPENDS "${WW_GAME}/src/${dir}/*.cpp" "${WW_GAME}/src/${dir}/*.c")
        list(APPEND all ${found})
    endforeach()
    foreach(file IN LISTS A_FILES)
        list(APPEND all "${WW_GAME}/src/${file}")
    endforeach()
    list(SORT all)
    set(${out} ${all} PARENT_SCOPE)
endfunction()

ww_collect(ww_units_system UNDER SSystem)
ww_collect(ww_units_jcore IN JSystem/JKernel JSystem/JSupport JSystem/JUtility JSystem/JMath JSystem/JGadget
    JSystem/JFramework)
ww_collect(ww_units_j3d IN JSystem/J3DGraphBase JSystem/J3DGraphAnimator JSystem/J3DGraphLoader JSystem/J3DU)
ww_collect(ww_units_j2d IN JSystem/J2DGraph JSystem/JParticle)
ww_collect(ww_units_jstudio IN JSystem/JStage JSystem/JMessage UNDER JSystem/JStudio)
ww_collect(ww_units_framework IN f_pc f_op f_ap c FILES DynamicLink.cpp)
ww_collect(ww_units_machine IN m_Do)
ww_collect(ww_units_core IN d)
ww_collect(ww_units_actors IN d/actor)
ww_collect(ww_units_audio IN JSystem/JAudio JAZelAudio)

# Units whose locals were all looked at: each gets its value before it is read, so filling them with zeros first is lost time
# (1 to 2 ms of a step in the slow rooms on an Old 3DS). Check a new one with -Wmaybe-uninitialized, and by eye where a
# function fills something through a pointer: the compiler does not see that.
foreach(unit IN ITEMS JSystem/JParticle/JPAPen JSystem/JParticle/JPADraw JSystem/J3DGraphAnimator/J3DModel
    JSystem/J3DGraphAnimator/J3DJoint JSystem/J3DGraphBase/J3DTransform JSystem/J3DU/J3DUClipper m_Do/m_Do_mtx d/actor/d_a_sea)
    list(APPEND ww_filled_units "${WW_GAME}/src/${unit}.cpp")
endforeach()
foreach(unit IN LISTS ww_filled_units)
    if(NOT EXISTS "${unit}")
        message(FATAL_ERROR "No such unit: ${unit}")
    endif()
endforeach()

set(WW_GAME_MODULES system jcore j3d j2d jstudio framework machine core actors audio)
set(ww_unit_count 0)
set(WW_GAME_OBJECTS)
foreach(module IN LISTS WW_GAME_MODULES)
    add_library(ww_game_${module} OBJECT ${ww_units_${module}})
    target_link_libraries(ww_game_${module} PRIVATE ww_game_flags)
    list(APPEND WW_GAME_OBJECTS "$<TARGET_OBJECTS:ww_game_${module}>")
    foreach(unit IN LISTS ww_filled_units)
        if(unit IN_LIST ww_units_${module})
            set_property(SOURCE "${unit}" TARGET_DIRECTORY ww_game_${module} APPEND PROPERTY COMPILE_OPTIONS -ftrivial-auto-var-init=uninitialized)
        endif()
    endforeach()
    list(LENGTH ww_units_${module} count)
    math(EXPR ww_unit_count "${ww_unit_count} + ${count}")
endforeach()

set(WW_UNITS_ON_DISC 914)
set(WW_UNITS_REPLACED
    JSystem/JRenderer/JRenderer
    JSystem/JAudio/dspproc JSystem/JAudio/dsptask JSystem/JAudio/osdsp JSystem/JAudio/osdsp_task
    JSystem/JUtility/JUTCacheFont JSystem/JUtility/JUTDirectPrint JSystem/JUtility/JUTException
    JSystem/JUtility/JUTFontData_Ascfont_fix12
    JSystem/JUtility/JUTGraphFifo JSystem/JUtility/JUTPalette JSystem/JUtility/JUTTexture JSystem/JUtility/JUTXfb
    JSystem/J3DGraphBase/J3DGD JSystem/J3DGraphBase/J3DMatBlock JSystem/J3DGraphBase/J3DShapeMtx
    JSystem/J3DGraphBase/J3DVertex
    JSystem/J3DGraphAnimator/J3DCluster
    JSystem/J3DGraphLoader/J3DClusterLoader JSystem/J3DGraphLoader/J3DJointFactory
    JSystem/J3DGraphLoader/J3DMaterialFactory JSystem/J3DGraphLoader/J3DMaterialFactory_v21
    JSystem/J3DGraphLoader/J3DModelLoaderCalcSize JSystem/J3DGraphLoader/J3DShapeFactory
    JSystem/J3DU/J3DUDL JSystem/J3DU/J3DUMotion
    JSystem/JParticle/JPADrawSetupTev)
set(WW_UNITS_NEW
    JSystem/J2DGraph/J2DPen
    JSystem/J3DGraphBase/J3DSurface
    JSystem/JParticle/JPAPen)
list(LENGTH WW_UNITS_REPLACED ww_replaced)
list(LENGTH WW_UNITS_NEW ww_new)
math(EXPR ww_expected "${WW_UNITS_ON_DISC} - ${ww_replaced} + ${ww_new}")
message(STATUS "Game: ${ww_unit_count} units in ${WW_GAME_MODULES}")
if(NOT ww_unit_count EQUAL ww_expected)
    message(FATAL_ERROR "Expected ${ww_expected} units of the game, found ${ww_unit_count}: a unit was added or lost")
endif()

# What the port adds under the game: the services behind the headers in Source/port/include.
file(GLOB ww_port_sources CONFIGURE_DEPENDS "${WW_SOURCE}/port/src/*.cpp" "${WW_SOURCE}/port/src/*/*.cpp")
add_library(ww_port OBJECT ${ww_port_sources})
target_link_libraries(ww_port PRIVATE ww_game_flags)
target_compile_options(ww_port PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
# The names of the kinds of process, for the log.
file(STRINGS "${WW_GAME}/include/f_pc/f_pc_name.h" ww_process_lines REGEX "^ *(/\\*.*\\*/)? *fpcNm_[A-Za-z0-9_]+_e,")
set(ww_process_names "")
list(FILTER ww_process_lines EXCLUDE REGEX "0x00C4 .*KAMOME2|0x01E6 .*MSG3") # Of the demo's disc, of the European one
foreach(line IN LISTS ww_process_lines)
    string(REGEX REPLACE ".*fpcNm_([A-Za-z0-9_]+)_e,.*" "\\1" name "${line}")
    string(APPEND ww_process_names "\"${name}\",\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/generated/process_names.inc" CONTENT "${ww_process_names}")
target_include_directories(ww_port PRIVATE "${CMAKE_BINARY_DIR}/generated")
# These two include most of the game's headers, which are not written for such warnings.
set_source_files_properties("${WW_SOURCE}/port/src/harness.cpp" "${WW_SOURCE}/port/src/hooks.cpp" "${WW_SOURCE}/port/src/player_bot.cpp" PROPERTIES COMPILE_OPTIONS -w)

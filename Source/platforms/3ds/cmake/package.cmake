# Turns an executable into files the console and the emulator start: .3dsx, .cxi and .cia.
#
# The packages never hold game data: no RomFS, only the program, an icon and a banner.
set(WW_TOOLS "${DEVKITPRO}/tools/bin")
set(WW_ART "${WW_SOURCE}/../Assets/3ds")

add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/banner.bnr"
    COMMAND "${WW_TOOLS}/bannertool" makebanner -i "${WW_ART}/banner-256x128.png" -a "${WW_ART}/silence.wav" -o "${CMAKE_BINARY_DIR}/banner.bnr"
    DEPENDS "${WW_ART}/banner-256x128.png" "${WW_ART}/silence.wav" VERBATIM)
add_custom_target(ww_banner DEPENDS "${CMAKE_BINARY_DIR}/banner.bnr")

# One package serves both consoles. An Old 3DS reads SystemMode and ignores the rest: 80 MiB, the profile of the
# hardware-tested receiver workloads, never the developer-only 96 MiB. A New 3DS reads SystemModeExt, the clock, the
# second-level cache and core 2. What differs after that is decided when the program starts (os::old3ds).

# ww_package(<target> TITLE <short name> LONG <description> PRODUCT <CTR-P-XXXX> ID <unique id> [COMPRESS])
# makes the targets <target>_3dsx (quick, for the emulator) and <target>_cia.
function(ww_package target)
    cmake_parse_arguments(A "COMPRESS" "TITLE;LONG;PRODUCT;ID" "" ${ARGN})
    set(out "${CMAKE_BINARY_DIR}/${target}")
    set(WW_RSF_TITLE "${A_TITLE}")
    set(WW_RSF_PRODUCT "${A_PRODUCT}")
    set(WW_RSF_ID "${A_ID}")
    set(WW_SYSTEM_MODE 80MB)
    if(target STREQUAL "ww_viewer")
        set(WW_SYSTEM_MODE 64MB)
    endif()
    set(WW_RSF_COUNTERS "")
    if(WW_COUNTERS)
        set(WW_RSF_COUNTERS "    ControlPerformanceCounter: 62\n")
    endif()
    if(WW_SAMPLE)
        string(APPEND WW_RSF_COUNTERS "    Backdoor: 123\n")
    endif()
    set(WW_RSF_COMPRESS false)
    if(A_COMPRESS)
        set(WW_RSF_COMPRESS true)
    endif()
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../windwaker.rsf.in" "${out}.rsf" @ONLY)
    add_custom_command(OUTPUT "${out}.smdh"
        COMMAND "${WW_TOOLS}/smdhtool" --create "${A_TITLE}" "${A_LONG}" "estebanpdn" "${WW_ART}/icon-48.png" "${out}.smdh"
        DEPENDS "${WW_ART}/icon-48.png" VERBATIM)
    add_custom_command(OUTPUT "${out}.3dsx"
        COMMAND "${WW_TOOLS}/3dsxtool" "$<TARGET_FILE:${target}>" "${out}.3dsx" "--smdh=${out}.smdh"
        DEPENDS ${target} "${out}.smdh" VERBATIM)
    add_custom_target(${target}_3dsx DEPENDS "${out}.3dsx")
    add_custom_command(OUTPUT "${out}.cxi" "${out}.cia"
        COMMAND "${CMAKE_OBJCOPY}" --strip-debug "$<TARGET_FILE:${target}>" "${out}.stripped.elf"
        COMMAND "${WW_TOOLS}/makerom" -f ncch -o "${out}.cxi" -rsf "${out}.rsf" -elf "${out}.stripped.elf" -icon "${out}.smdh" -banner "${CMAKE_BINARY_DIR}/banner.bnr" -target t -exefslogo
        COMMAND "${WW_TOOLS}/makerom" -f cia -o "${out}.cia" -content "${out}.cxi:0:0" -target t
        COMMAND "${CMAKE_COMMAND}" -E rm "${out}.stripped.elf"
        DEPENDS ${target} "${out}.smdh" "${out}.rsf" ww_banner "${CMAKE_BINARY_DIR}/banner.bnr" VERBATIM)
    add_custom_target(${target}_cia DEPENDS "${out}.cia")
endfunction()

# Options of every executable. The enum warning: libctru is built with small enums, see CMakeLists.txt.
add_library(ww_program INTERFACE)
target_link_options(ww_program INTERFACE -specs=3dsx.specs -Wl,--gc-sections -Wl,--no-enum-size-warning -Wl,--no-warn-rwx-segments)
target_link_directories(ww_program INTERFACE "${DEVKITPRO}/libctru/lib")

# forge.test, the owner's own tool that runs a build on the consoles: its small part inside a test program.
get_filename_component(ww_forge_guess "${WW_SOURCE}/../../../TOOLS/FORGE STORE/tools/forge-test/device" ABSOLUTE)
set(WW_FORGE_TEST "${ww_forge_guess}" CACHE PATH "Folder of forge.test's port.c; empty: test builds without it")
if(WW_FORGE_TEST AND EXISTS "${WW_FORGE_TEST}/port.c")
    add_library(ww_forge OBJECT "${WW_FORGE_TEST}/port.c")
    target_include_directories(ww_forge PRIVATE "${DEVKITPRO}/libctru/include")
    target_compile_options(ww_forge PRIVATE -O2 -g -mword-relocations -ffunction-sections -w)
endif()

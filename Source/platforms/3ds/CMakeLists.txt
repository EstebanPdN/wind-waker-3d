# The Legend of Zelda: The Wind Waker, native New Nintendo 3DS port.
#
# Configure through Tools/3ds/build.py, which finds devkitPro, picks the build folder and removes old builds.
cmake_minimum_required(VERSION 3.25)
project(windwaker_3ds LANGUAGES C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
get_filename_component(WW_SOURCE "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

# Options every object shares.
#
# -fno-short-enums: enums are int-sized, as the game expects (it reads enums out of file data and keeps values
# outside the enumerators in them). devkitARM's default is the smallest type, and libctru and Citro3D are
# prebuilt that way; their few structs with enum members are only touched through runtime/ctru_abi.hpp.
set(WW_COMMON_OPTIONS -fno-short-enums -mword-relocations -ffunction-sections -fdata-sections
    "-ffile-prefix-map=${WW_SOURCE}/=" "-ffile-prefix-map=${CMAKE_BINARY_DIR}/=") # No folder of this computer in the program

include(cmake/package.cmake)
include(cmake/render.cmake)
include(cmake/game.cmake)
include(cmake/windwaker.cmake)
include(cmake/viewer.cmake)

# What the processor waits for (system/counters.cpp). Its packages ask for one more system call.
option(WW_COUNTERS "The plan's measure lines count cache misses and stalls on core 0" OFF)
if(WW_COUNTERS)
    set_source_files_properties(system/counters.cpp TARGET_DIRECTORY ww_system PROPERTIES COMPILE_DEFINITIONS WW_COUNTERS=1)
endif()
# Where the time of the real build goes (system/samples.cpp). Only for the New 3DS.
option(WW_SAMPLE "A thread notes twice a millisecond where the game is, for the plan's measure lines" OFF)
if(WW_SAMPLE)
    set_source_files_properties(system/samples.cpp system/profile.cpp TARGET_DIRECTORY ww_system PROPERTIES COMPILE_DEFINITIONS WW_SAMPLE=1)
endif()
# When every job of the GPU was given and when its interrupt came, for the first pictures of each measurement.
option(WW_GPU_TRACE "The log has the times of the GPU's jobs" OFF)
if(WW_GPU_TRACE)
    set_source_files_properties("${WW_SOURCE}/render/src/device.cpp" TARGET_DIRECTORY ww_render PROPERTIES COMPILE_DEFINITIONS WW_GPU_TRACE=1)
endif()
option(WW_CHECK_COPIES "The console compares the copies that a list draws with the buffers; for a test, it is slow" OFF)
if(WW_CHECK_COPIES)
    set_property(SOURCE "${WW_SOURCE}/render/src/device.cpp" "${WW_SOURCE}/render/src/painter.cpp" TARGET_DIRECTORY ww_render APPEND PROPERTY COMPILE_DEFINITIONS WW_CHECK_COPIES=1)
endif()
option(WW_CHECK_PAIRS "The builder compares the lists that it makes in pairs with lists made one by one; for a test, it is slow" OFF)
if(WW_CHECK_PAIRS)
    set_property(SOURCE "${WW_SOURCE}/render/src/render.cpp" "${WW_SOURCE}/render/src/painter.cpp" "${WW_SOURCE}/render/src/check_lists.cpp" TARGET_DIRECTORY ww_render APPEND PROPERTY COMPILE_DEFINITIONS WW_CHECK_PAIRS=1)
endif()
# Where the time goes, function by function (system/profile.cpp). Never in a build that is played.
option(WW_PROFILE "Every function of the game counts its calls for the plan's measure lines" OFF)
if(WW_PROFILE)
    target_compile_options(ww_game_flags INTERFACE -pg)
    target_compile_options(ww_render PRIVATE -pg)
    option(WW_PROFILE_SOUND "The profile is of the thread of the sound instead of the game's" OFF)
    set_source_files_properties(system/profile.cpp TARGET_DIRECTORY ww_system PROPERTIES COMPILE_DEFINITIONS "WW_PROFILE=1;$<$<BOOL:${WW_PROFILE_SOUND}>:WW_PROFILE_SOUND=1>")
endif()

# What runs often (cmake/training.cmake): a build that counts, or the real one, made with its counts.
option(WW_TRAIN "Every branch counts how often it is taken, for the plan's word training" OFF)
set(WW_TRAINING "${WW_SOURCE}/training/training.xz" CACHE FILEPATH "The counts of a training; empty: build without")
if(WW_TRAIN)
    set(ww_training -fprofile-generate -fprofile-update=single -fprofile-info-section=gcov_info)
    target_compile_options(ww_game_flags INTERFACE ${ww_training})
    target_compile_options(ww_render PRIVATE ${ww_training})
    set_source_files_properties(system/training.cpp TARGET_DIRECTORY ww_system PROPERTIES COMPILE_DEFINITIONS WW_TRAIN=1)
    target_link_libraries(ww_program INTERFACE gcov)
elseif(WW_TRAINING AND EXISTS "${WW_TRAINING}" AND NOT WW_PROFILE)
    set(WW_TRAINED_TARGETS ww_render ww_port ww_mtx)
    foreach(module IN LISTS WW_GAME_MODULES)
        list(APPEND WW_TRAINED_TARGETS ww_game_${module})
    endforeach()
    include(cmake/training.cmake)
endif()

add_custom_target(game_units)
foreach(module IN LISTS WW_GAME_MODULES)
    add_dependencies(game_units ww_game_${module})
endforeach()

# What runs often: Source/training/training.xz holds how many times each branch was taken while the game was played
# (system/training.cpp, Tools/3ds/training.py). The compiler puts those parts together, in the best order, and spends
# its efforts there. Included after all targets.
set(ww_counts "${CMAKE_BINARY_DIR}/training")
execute_process(COMMAND "${Python3_EXECUTABLE}" -I "${WW_SOURCE}/../Tools/3ds/training.py" unpack "${WW_TRAINING}" "${ww_counts}"
    OUTPUT_VARIABLE ww_trained OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${WW_TRAINING}")
set(ww_used 0)
foreach(target IN LISTS WW_TRAINED_TARGETS)
    get_target_property(sources ${target} SOURCES)
    # What the training did not reach is compiled as without it, not for the smallest size.
    target_compile_options(${target} PRIVATE -fprofile-partial-training -Wno-missing-profile -Wno-coverage-mismatch)
    foreach(source IN LISTS sources)
        file(RELATIVE_PATH name "${WW_SOURCE}" "${source}")
        string(REPLACE "/" "#" name "${name}")
        if(EXISTS "${ww_counts}/${name}.gcda")
            # Without a folder of its own -fprofile-use reads the file named like all by-products of the compiler. (With
            # one it asks for the object's whole path in one name, and that is longer than a name may be.)
            set_property(SOURCE "${source}" TARGET_DIRECTORY ${target} APPEND PROPERTY COMPILE_OPTIONS -fprofile-use
                -dumpdir "${ww_counts}/" -dumpbase "${name}")
            set_property(SOURCE "${source}" TARGET_DIRECTORY ${target} APPEND PROPERTY OBJECT_DEPENDS "${ww_counts}/${name}.gcda")
            math(EXPR ww_used "${ww_used} + 1")
        endif()
    endforeach()
endforeach()
target_link_options(ww_program INTERFACE "-Wl,--section-ordering-file=${CMAKE_CURRENT_LIST_DIR}/order.ld")
set_property(TARGET ww_test windwaker APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/order.ld")
message(STATUS "Training: ${ww_trained} stored, ${ww_used} used")

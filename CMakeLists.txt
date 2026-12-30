cmake_minimum_required(VERSION 3.20)
project(leadmatrix C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(LMX_BUILD_TESTS "Build unit tests" ON)
option(LMX_BUILD_TOOLS "Build offline verification & acoustic calibration tool" ON)
option(LMX_ENABLE_SANITIZERS "Enable ASan + UBSan (Linux GCC/Clang)" OFF)
option(LMX_BUILD_WEB "Build Emscripten WebAssembly module" OFF)

if (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Werror)
    if (LMX_ENABLE_SANITIZERS)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

set(LMX_CORE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/core/lmx_voice.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/lmx_gen.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/lmx_chop.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/lmx_fx.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/lmx_storage.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/lmx_gfx.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/lmx_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/lmx_engine.c"
)

add_library(lmx_core STATIC ${LMX_CORE_SOURCES})
target_include_directories(lmx_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/core/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/hal"
)
if (UNIX AND NOT EMSCRIPTEN)
    target_link_libraries(lmx_core PUBLIC m)
endif()

if (NOT EMSCRIPTEN AND NOT LMX_BUILD_WEB)
    add_library(lmx_hal_test STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/test/lmx_hal_test.c"
    )
    target_include_directories(lmx_hal_test PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/hal"
        "${CMAKE_CURRENT_SOURCE_DIR}/core/include"
    )

    if (LMX_BUILD_TESTS)
        enable_testing()
        function(lmx_add_test name src)
            add_executable(${name} "${CMAKE_CURRENT_SOURCE_DIR}/${src}")
            target_link_libraries(${name} PRIVATE lmx_core lmx_hal_test)
            if (UNIX AND NOT APPLE)
                target_link_libraries(${name} PRIVATE m)
            endif()
            add_test(NAME ${name} COMMAND ${name})
        endfunction()

        lmx_add_test(test_lmx_dsp_synth  tests/unit/test_lmx_dsp_synth.c)
        lmx_add_test(test_lmx_seq_stack  tests/unit/test_lmx_seq_stack.c)
        lmx_add_test(test_lmx_perf_audio tests/unit/test_lmx_perf_audio.c)
    endif()

    if (LMX_BUILD_TOOLS)
        add_executable(lmx_verify "${CMAKE_CURRENT_SOURCE_DIR}/tools/lmx_verify.c")
        target_link_libraries(lmx_verify PRIVATE lmx_core lmx_hal_test)
        if (UNIX AND NOT APPLE)
            target_link_libraries(lmx_verify PRIVATE m)
        endif()
        set_target_properties(lmx_verify PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")
    endif()
endif()

if (EMSCRIPTEN OR LMX_BUILD_WEB)
    add_executable(leadmatrix_web "${CMAKE_CURRENT_SOURCE_DIR}/platform/web/main_web.c")
    target_include_directories(leadmatrix_web PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/hal")
    target_link_libraries(leadmatrix_web PRIVATE lmx_core)
    set_target_properties(leadmatrix_web PROPERTIES OUTPUT_NAME "leadmatrix" SUFFIX ".js")
    target_link_options(leadmatrix_web PRIVATE
        "-sMODULARIZE=1"
        "-sEXPORT_NAME=LeadMatrixModule"
        "-sALLOW_MEMORY_GROWTH=1"
        "-sEXPORTED_FUNCTIONS=['_malloc','_free','_lmx_web_init','_lmx_web_process','_lmx_web_service','_lmx_web_render','_lmx_web_fb_rgba','_lmx_web_button','_lmx_web_key','_lmx_web_encoder','_lmx_web_btn_led','_lmx_web_key_led']"
        "-sEXPORTED_RUNTIME_METHODS=['HEAPF32','HEAPU8']"
    )
endif()

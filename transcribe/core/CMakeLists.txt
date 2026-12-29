# Static inference core: ggml, the Parakeet engine and the plugin logic.
# Configured once per architecture for a universal macOS build.
cmake_minimum_required(VERSION 3.20)
project(transcribe_core LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
if(APPLE)
    enable_language(OBJC)
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8)
else()
    set(CMAKE_CXX_VISIBILITY_PRESET hidden)
    set(CMAKE_C_VISIBILITY_PRESET hidden)
endif()

get_filename_component(REPOSITORY "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

set(BUILD_SHARED_LIBS OFF)
set(GGML_BACKEND_DL OFF)
set(GGML_OPENMP OFF)
set(GGML_BLAS OFF)
set(GGML_NATIVE OFF)
set(GGML_CCACHE OFF)
set(GGML_BUILD_TESTS OFF)
set(GGML_BUILD_EXAMPLES OFF)
set(GGML_LLAMAFILE OFF)

# Fixed CPU baselines; load_model checks the x86_64 features before using them.
set(TRANSCRIBE_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    set(TRANSCRIBE_ARCH "${CMAKE_OSX_ARCHITECTURES}")
endif()
if(TRANSCRIBE_ARCH MATCHES "^(arm64|aarch64|ARM64)$")
    if(APPLE)
        set(GGML_CPU_ARM_ARCH "armv8.2-a+dotprod")
        set(GGML_METAL ON)
        set(GGML_METAL_EMBED_LIBRARY ON)
    endif()
else()
    set(GGML_METAL OFF)
    set(GGML_AVX ON)
    set(GGML_AVX2 ON)
    set(GGML_FMA ON)
    set(GGML_F16C ON)
    set(GGML_BMI2 ON)
    set(GGML_AVX512 OFF)
endif()

set(PARAKEET_BUILD_LIBRARY ON)
set(PARAKEET_BUILD_EXECUTABLES OFF)
set(PARAKEET_BUILD_TESTS OFF)
set(PARAKEET_BUILD_EXAMPLES OFF)
set(PARAKEET_INSTALL OFF)
set(PARAKEET_USE_SYSTEM_GGML OFF)
set(PARAKEET_CCACHE OFF)
set(PARAKEET_COREML OFF)
set(PARAKEET_OPENMP OFF)

add_subdirectory("${REPOSITORY}/fabric-ggml-src/ggml" ggml EXCLUDE_FROM_ALL)
add_subdirectory("${REPOSITORY}/speech-src/engines/parakeet" parakeet EXCLUDE_FROM_ALL)

function(transcribe_commit directory output)
    execute_process(COMMAND git -C "${directory}" rev-parse --short=12 HEAD
        OUTPUT_VARIABLE value OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    set(${output} "${value}" PARENT_SCOPE)
endfunction()
transcribe_commit("${REPOSITORY}/speech-src" ENGINE_COMMIT)
transcribe_commit("${REPOSITORY}/fabric-ggml-src" GGML_COMMIT)
file(READ "${REPOSITORY}/VERSION" TRANSCRIBE_VERSION)
string(STRIP "${TRANSCRIBE_VERSION}" TRANSCRIBE_VERSION)

add_library(transcribe_core STATIC transcribe.cpp audio.cpp)
target_include_directories(transcribe_core
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${REPOSITORY}/miniaudio-src")
target_link_libraries(transcribe_core PRIVATE qvac-parakeet ggml)
target_compile_definitions(transcribe_core PRIVATE
    TRANSCRIBE_VERSION="${TRANSCRIBE_VERSION}"
    TRANSCRIBE_ENGINE_COMMIT="${ENGINE_COMMIT}"
    TRANSCRIBE_GGML_COMMIT="${GGML_COMMIT}")

# Per-architecture macOS builds merge every static library into one archive.
if(TRANSCRIBE_MERGED_LIBRARY)
    set(parts "$<TARGET_FILE:transcribe_core>" "$<TARGET_FILE:qvac-parakeet>")
    foreach(target ggml ggml-base ggml-cpu ggml-metal)
        if(TARGET ${target})
            list(APPEND parts "$<TARGET_FILE:${target}>")
        endif()
    endforeach()
    add_custom_target(transcribe_merged ALL
        COMMAND libtool -static -o "${TRANSCRIBE_MERGED_LIBRARY}" ${parts}
        DEPENDS transcribe_core
        BYPRODUCTS "${TRANSCRIBE_MERGED_LIBRARY}"
        VERBATIM)
endif()

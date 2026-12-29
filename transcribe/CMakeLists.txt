cmake_minimum_required(VERSION 3.20)

set(PLUGIN_NAME "transcribe" CACHE STRING "Plugin name")
project(${PLUGIN_NAME} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" PLUGIN_VERSION)
string(STRIP "${PLUGIN_VERSION}" PLUGIN_VERSION)
if(NOT PLUGIN_VERSION MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
    message(FATAL_ERROR "VERSION must be a numeric semantic version")
endif()
set(SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../4D-Plugin-SDK/4D Plugin API")
if(WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ggml's SIMD settings are per architecture, so a universal build compiles the
# inference core once per slice and merges the results.
list(LENGTH CMAKE_OSX_ARCHITECTURES arch_count)
if(APPLE AND arch_count GREATER 1)
    include(ExternalProject)
    set(slices "")
    set(slice_targets "")
    foreach(arch IN LISTS CMAKE_OSX_ARCHITECTURES)
        set(slice "${CMAKE_CURRENT_BINARY_DIR}/core-${arch}/libtranscribe_merged.a")
        ExternalProject_Add(core_${arch}
            SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/core"
            BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/core-${arch}"
            CMAKE_ARGS
                -DCMAKE_BUILD_TYPE=Release
                -DCMAKE_OSX_ARCHITECTURES=${arch}
                -DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}
                -DTRANSCRIBE_MERGED_LIBRARY=${slice}
            BUILD_ALWAYS ON
            BUILD_BYPRODUCTS "${slice}"
            INSTALL_COMMAND "")
        list(APPEND slices "${slice}")
        list(APPEND slice_targets core_${arch})
    endforeach()
    set(universal "${CMAKE_CURRENT_BINARY_DIR}/libtranscribe_universal.a")
    add_custom_command(OUTPUT "${universal}"
        COMMAND lipo -create ${slices} -output "${universal}"
        DEPENDS ${slices} VERBATIM)
    add_custom_target(transcribe_universal DEPENDS "${universal}")
    add_dependencies(transcribe_universal ${slice_targets})
    add_library(inference STATIC IMPORTED)
    set_target_properties(inference PROPERTIES IMPORTED_LOCATION "${universal}")
    add_dependencies(inference transcribe_universal)
else()
    add_subdirectory(core)
    add_library(inference INTERFACE)
    target_link_libraries(inference INTERFACE transcribe_core)
endif()
if(APPLE)
    foreach(framework Accelerate Foundation Metal MetalKit)
        find_library(FRAMEWORK_${framework} ${framework} REQUIRED)
        list(APPEND PLATFORM_LIBRARIES "${FRAMEWORK_${framework}}")
    endforeach()
endif()

set(PLUGIN_SOURCES ${PLUGIN_NAME}-4dplugin.cpp "${SDK_DIR}/4DPluginAPI.c")
set(PLUGIN_HEADERS ${PLUGIN_NAME}-4dplugin.h
    "${SDK_DIR}/4DPluginAPI.h" "${SDK_DIR}/EntryPoints.h"
    "${SDK_DIR}/PublicTypes.h" "${SDK_DIR}/PrivateTypes.h" "${SDK_DIR}/Flags.h")
set(PLUGIN_RESOURCES manifest.json constants.xlf)
set(TEST_PLUGINS "${CMAKE_CURRENT_SOURCE_DIR}/${PLUGIN_NAME}-test/Plugins")

if(APPLE)
    add_library(${PLUGIN_NAME} MODULE ${PLUGIN_SOURCES} ${PLUGIN_HEADERS} ${PLUGIN_RESOURCES})
    set_target_properties(${PLUGIN_NAME} PROPERTIES
        BUNDLE TRUE
        BUNDLE_EXTENSION bundle
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.4d.${PLUGIN_NAME}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PLUGIN_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PLUGIN_VERSION}"
        LINKER_LANGUAGE CXX
        LIBRARY_OUTPUT_DIRECTORY "${TEST_PLUGINS}"
        LIBRARY_OUTPUT_DIRECTORY_RELEASE "${TEST_PLUGINS}")
    set_source_files_properties(${PLUGIN_RESOURCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_source_files_properties("${SDK_DIR}/4DPluginAPI.c" PROPERTIES
        COMPILE_FLAGS "-Wno-int-conversion -Wno-multichar")
    find_library(COREGRAPHICS_FRAMEWORK CoreGraphics REQUIRED)
    target_link_libraries(${PLUGIN_NAME} PRIVATE inference "${COREGRAPHICS_FRAMEWORK}" ${PLATFORM_LIBRARIES})
    # Keep ggml and engine symbols private so other plugins cannot collide with them.
    target_link_options(${PLUGIN_NAME} PRIVATE
        "LINKER:-exported_symbol,_FourDPackex" "LINKER:-exported_symbol,_PluginMain" "LINKER:-dead_strip")
elseif(WIN32)
    add_library(${PLUGIN_NAME} SHARED ${PLUGIN_SOURCES} ${PLUGIN_HEADERS})
    set(PLUGIN_OUT_DIR "${TEST_PLUGINS}/${PLUGIN_NAME}/Contents/Windows64")
    set(RESOURCE_OUT_DIR "${TEST_PLUGINS}/${PLUGIN_NAME}/Contents/Resources")
    set_target_properties(${PLUGIN_NAME} PROPERTIES
        SUFFIX ".4DX"
        LINK_FLAGS "/DEF:\"${SDK_DIR}/4DPluginAPI.def\""
        RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_OUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PLUGIN_OUT_DIR}")
    target_link_libraries(${PLUGIN_NAME} PRIVATE inference)
    target_compile_options(${PLUGIN_NAME} PRIVATE /utf-8)
    add_custom_command(TARGET ${PLUGIN_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${RESOURCE_OUT_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/constants.xlf" "${RESOURCE_OUT_DIR}")
else()
    message(FATAL_ERROR "Only macOS and Windows plugins are supported; build core/ alone elsewhere")
endif()

target_include_directories(${PLUGIN_NAME} PRIVATE "${SDK_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/core")
set_source_files_properties("${SDK_DIR}/4DPluginAPI.c" PROPERTIES LANGUAGE CXX)
target_compile_definitions(${PLUGIN_NAME} PRIVATE UNICODE _UNICODE)

enable_testing()
add_executable(test_core tests/test_core.cpp)
target_include_directories(test_core PRIVATE core)
target_link_libraries(test_core PRIVATE inference ${PLATFORM_LIBRARIES})
if(MSVC)
    target_compile_options(test_core PRIVATE /utf-8)
endif()
set(TEST_DATA "${CMAKE_CURRENT_BINARY_DIR}/test-data")
add_test(NAME fetch_model COMMAND ${CMAKE_COMMAND}
    "-DDIRECTORY=${TEST_DATA}"
    "-DSAMPLE=${CMAKE_CURRENT_SOURCE_DIR}/../speech-src/engines/parakeet/test/samples/jfk.wav"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/fetch_model.cmake")
add_test(NAME core COMMAND test_core "${TEST_DATA}")
set_tests_properties(fetch_model PROPERTIES FIXTURES_SETUP model TIMEOUT 1200)
set_tests_properties(core PROPERTIES FIXTURES_REQUIRED model TIMEOUT 1800)

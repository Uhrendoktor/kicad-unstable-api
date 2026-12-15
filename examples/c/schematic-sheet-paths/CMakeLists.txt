cmake_minimum_required(VERSION 3.20)

project(kua_schematic_sheet_paths LANGUAGES C)

if(WIN32)
    set(KUA_EXTENSION_MODULE_SUFFIX ".dll")
elseif(APPLE)
    set(KUA_EXTENSION_MODULE_SUFFIX ".dylib")
else()
    set(KUA_EXTENSION_MODULE_SUFFIX ".so")
endif()

set(KUA_EXTENSION_MODULE
    "native/extensions/kua_schematic_sheet_paths${KUA_EXTENSION_MODULE_SUFFIX}")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml.in"
    "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    @ONLY)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_schematic_sheet_paths
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    SOURCES sheet_paths.c
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions")

if(MSVC)
    target_compile_options(kua_schematic_sheet_paths PRIVATE /W4)
else()
    target_compile_options(kua_schematic_sheet_paths PRIVATE -Wall -Wextra -Wpedantic)
endif()

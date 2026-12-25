cmake_minimum_required(VERSION 3.20)

project(kua_window_hierarchy_inspector LANGUAGES C)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml"
    "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    COPYONLY
)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_window_hierarchy_inspector
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    SOURCES window_hierarchy_inspector.c
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions")

if(MSVC)
    target_compile_options(kua_window_hierarchy_inspector PRIVATE /W4)
else()
    target_compile_options(kua_window_hierarchy_inspector PRIVATE -Wall -Wextra -Wpedantic)
endif()

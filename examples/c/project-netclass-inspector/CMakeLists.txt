cmake_minimum_required(VERSION 3.20)
project(kua_project_netclass_inspector LANGUAGES C)

include(../../../cmake/KuaExtension.cmake)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml"
    "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    COPYONLY
)

kua_add_extension(kua_project_netclass_inspector
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"
    SOURCES project_netclass_inspector.c
)

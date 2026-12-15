cmake_minimum_required(VERSION 3.20)
project(kua_c_capability_example LANGUAGES C)

include(../../cmake/KuaExtension.cmake)

if(WIN32)
    set(KUA_MODULE_SUFFIX ".dll")
elseif(APPLE)
    set(KUA_MODULE_SUFFIX ".dylib")
else()
    set(KUA_MODULE_SUFFIX ".so")
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml.in"
    "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    @ONLY
)

kua_add_extension(kua_c_capability_example
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"
    SOURCES capability_extension.c
)

add_subdirectory(canvas-candidate-inspector)

add_subdirectory(selection-framing)

add_subdirectory(selection-identity-inspector)

add_subdirectory(action-inventory)

add_subdirectory(schematic-sheet-paths)

add_subdirectory(project-netclass-inspector)

cmake_minimum_required(VERSION 3.20)
project(kua_cpp_wxwidgets_example LANGUAGES CXX)

include(../../cmake/KuaExtension.cmake)
include(../../cmake/KuaPythonExtensions.cmake)

kua_require_python_extension_build()

# KUA_WX_BUILD_CONFIG points at metadata exported from the exact KiCad build.

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml"
    "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    COPYONLY
)

kua_add_extension(kua_cpp_wxwidgets_example
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"
    SOURCES wx_panel_extension.cpp
)

target_link_libraries(kua_cpp_wxwidgets_example PRIVATE pybind11::module)
kua_apply_wx_build_config(kua_cpp_wxwidgets_example "${KUA_WX_BUILD_CONFIG}")

add_subdirectory(selection-window-api)

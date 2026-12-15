cmake_minimum_required(VERSION 3.20)
project(kua_cpp_wxwidgets_example LANGUAGES CXX)

include(../../cmake/KuaExtension.cmake)

# KUA_WX_BUILD_CONFIG points at metadata exported from the exact KiCad build.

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

kua_add_extension(kua_cpp_wxwidgets_example
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"
    SOURCES wx_panel_extension.cpp
)

kua_apply_wx_build_config(kua_cpp_wxwidgets_example "${KUA_WX_BUILD_CONFIG}")

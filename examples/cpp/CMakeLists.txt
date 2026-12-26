cmake_minimum_required(VERSION 3.20)
project(kua_cpp_wxwidgets_example LANGUAGES CXX)

include(../../cmake/KuaExtension.cmake)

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

kua_apply_wx_build_config(kua_cpp_wxwidgets_example "${KUA_WX_BUILD_CONFIG}")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/selection-subscription-plugin.toml"
    "${CMAKE_CURRENT_BINARY_DIR}/selection-subscription-plugin.toml"
    COPYONLY
)

kua_add_extension(kua_cpp_selection_subscription_example
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/selection-subscription-plugin.toml"
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"
    SOURCES selection_subscription_extension.cpp
)

kua_apply_wx_build_config(kua_cpp_selection_subscription_example "${KUA_WX_BUILD_CONFIG}")

# The exact-source validation builds this target through the established C++ example target.
add_dependencies(kua_cpp_wxwidgets_example kua_cpp_selection_subscription_example)

add_subdirectory(selection-window-api)

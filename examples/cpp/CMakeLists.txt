cmake_minimum_required(VERSION 3.20)
project(kua_cpp_wxwidgets_example LANGUAGES CXX)

include(../../cmake/KuaExtension.cmake)

kua_add_extension(kua_cpp_wxwidgets_example STAGE WX SOURCES wx_panel_extension.cpp)

add_subdirectory(selection-window-api)

add_subdirectory(selection-subscription)

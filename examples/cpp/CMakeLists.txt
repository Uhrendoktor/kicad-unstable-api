cmake_minimum_required(VERSION 3.20)
project(kua_cpp_wxwidgets_example LANGUAGES CXX)

include(../../cmake/KuaExtension.cmake)

kua_add_extension(kua_cpp_wxwidgets_example STAGE WX SOURCES wx_panel_extension.cpp)

add_subdirectory(selection-window-api)
add_subdirectory(native-previews)
add_subdirectory(selection-subscription)
add_subdirectory(canvas-input)

# The umbrella target is what the exact-source workflow builds; make sure all
# compiled C++ samples, including the API examples, are built with it.
add_dependencies(kua_cpp_wxwidgets_example
    kua_cpp_selection_window_api
    kua_cpp_selection_subscription_example
    kua_cpp_canvas_input)

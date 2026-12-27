cmake_minimum_required(VERSION 3.20)

project(kua_graphics_overlay_view_example LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_graphics_overlay_view_example STAGE WARNINGS SOURCES graphics_overlay_view.c)

option(KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE
    "Apply visible/normal-display requests to a configured native GAL layer" OFF)
set(KUA_GRAPHICS_EXAMPLE_LAYER_ID "0" CACHE STRING
    "Native GAL layer ID for the optional layer-state demonstration")

if(KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE)
    target_compile_definitions(kua_graphics_overlay_view_example PRIVATE
        KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE=1
        KUA_GRAPHICS_EXAMPLE_LAYER_ID=${KUA_GRAPHICS_EXAMPLE_LAYER_ID})
endif()

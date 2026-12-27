cmake_minimum_required(VERSION 3.20)

project(kua_window_hierarchy_inspector LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_window_hierarchy_inspector STAGE WARNINGS SOURCES window_hierarchy_inspector.c)

option(KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR
    "Open/reuse the native Symbol Editor when a primary Eeschema frame is created (demo only)" OFF)
if(KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR)
    target_compile_definitions(kua_window_hierarchy_inspector PRIVATE KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR=1)
endif()

# Compile the opt-in branch on every platform without producing or loading a second module.
add_library(kua_window_hierarchy_symbol_editor_compile_check OBJECT window_hierarchy_inspector.c)
add_dependencies(kua_window_hierarchy_symbol_editor_compile_check kua_window_hierarchy_inspector)
target_include_directories(kua_window_hierarchy_symbol_editor_compile_check PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../../include"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/kua_window_hierarchy_inspector")
target_compile_definitions(kua_window_hierarchy_symbol_editor_compile_check PRIVATE
    KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR=1)
set_target_properties(kua_window_hierarchy_symbol_editor_compile_check PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON)
kua_enable_warnings(kua_window_hierarchy_symbol_editor_compile_check)

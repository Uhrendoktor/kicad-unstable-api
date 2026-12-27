cmake_minimum_required(VERSION 3.20)

project(kua_window_controls_example LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_window_controls_example STAGE WARNINGS SOURCES window_controls.c)

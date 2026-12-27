cmake_minimum_required(VERSION 3.20)
project(kua_gui_dispatch_example LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_gui_dispatch_example STAGE WARNINGS SOURCES gui_dispatch.c)

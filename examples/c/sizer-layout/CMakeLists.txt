cmake_minimum_required(VERSION 3.20)

project(kua_sizer_layout_example LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_sizer_layout_example STAGE WARNINGS SOURCES sizer_layout.c)

cmake_minimum_required(VERSION 3.20)

project(kua_footprint_preview_example LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_footprint_preview_example STAGE WARNINGS SOURCES footprint_preview.c)

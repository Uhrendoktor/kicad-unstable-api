cmake_minimum_required(VERSION 3.20)

project(kua_schematic_sheet_paths LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_schematic_sheet_paths STAGE WARNINGS SOURCES sheet_paths.c)

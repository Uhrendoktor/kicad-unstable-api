cmake_minimum_required(VERSION 3.20)

project(kua_cross_probe_highlight LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_cross_probe_highlight STAGE WARNINGS SOURCES cross_probe_highlight.c)

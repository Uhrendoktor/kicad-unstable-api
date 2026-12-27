cmake_minimum_required(VERSION 3.20)

project(kua_canvas_candidate_inspector LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_canvas_candidate_inspector STAGE WARNINGS SOURCES canvas_candidate_inspector.c)

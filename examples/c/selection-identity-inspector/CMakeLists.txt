cmake_minimum_required(VERSION 3.20)

project(kua_selection_identity_inspector LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_selection_identity_inspector STAGE WARNINGS SOURCES selection_identity_inspector.c)

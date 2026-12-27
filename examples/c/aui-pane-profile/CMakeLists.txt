cmake_minimum_required(VERSION 3.20)

project(kua_aui_pane_profile LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_aui_pane_profile STAGE WARNINGS SOURCES aui_pane_profile.c)

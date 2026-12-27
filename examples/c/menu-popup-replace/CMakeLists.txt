cmake_minimum_required(VERSION 3.20)

project(kua_menu_popup_replace LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_menu_popup_replace STAGE WARNINGS SOURCES menu_popup_replace.c)

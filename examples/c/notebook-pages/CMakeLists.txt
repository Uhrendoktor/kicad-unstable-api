cmake_minimum_required(VERSION 3.20)

project(kua_notebook_pages_example LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_notebook_pages_example STAGE WARNINGS SOURCES notebook_pages.c)

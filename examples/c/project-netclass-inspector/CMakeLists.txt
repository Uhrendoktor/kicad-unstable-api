cmake_minimum_required(VERSION 3.20)
project(kua_project_netclass_inspector LANGUAGES C)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_project_netclass_inspector STAGE WARNINGS SOURCES project_netclass_inspector.c)

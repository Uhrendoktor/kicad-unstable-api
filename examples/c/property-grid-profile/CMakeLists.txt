cmake_minimum_required(VERSION 3.20)

project(kua_property_grid_profile LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_property_grid_profile STAGE WARNINGS SOURCES property_grid_profile.c)

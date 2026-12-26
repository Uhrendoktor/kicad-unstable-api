cmake_minimum_required(VERSION 3.20)

project(kua_action_inventory LANGUAGES C)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_action_inventory STAGE WARNINGS SOURCES action_inventory.c)

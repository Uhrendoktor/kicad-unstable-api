cmake_minimum_required(VERSION 3.20)

project(kua_cpp_native_previews_example LANGUAGES CXX)
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/KuaExtension.cmake")

kua_add_extension(kua_cpp_native_previews_example STAGE WX SOURCES native_previews.cpp)

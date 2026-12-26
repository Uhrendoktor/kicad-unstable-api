cmake_minimum_required(VERSION 3.20)
project(kua_external_python_plugin LANGUAGES C CXX)

if(NOT KUA_SOURCE_ROOT)
    message(FATAL_ERROR "KUA_SOURCE_ROOT must identify the KUA source checkout")
endif()
if(NOT KUA_PYTHON_HOST_LIBRARY OR NOT EXISTS "${KUA_PYTHON_HOST_LIBRARY}")
    message(FATAL_ERROR "KUA_PYTHON_HOST_LIBRARY must identify a built compatible host library")
endif()

include("${KUA_SOURCE_ROOT}/cmake/KuaPythonExtensions.cmake")
kua_add_python_extension(kua_external_python_build_test
    MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml"
    ENTRY plugin.py)

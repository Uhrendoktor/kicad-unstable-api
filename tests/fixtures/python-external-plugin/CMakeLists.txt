cmake_minimum_required(VERSION 3.20)
project(kua_external_python_plugin LANGUAGES C CXX)

if(NOT KUA_SOURCE_ROOT)
    message(FATAL_ERROR "KUA_SOURCE_ROOT must identify the KUA source checkout")
endif()
if(NOT KUA_PYTHON_HOST_LIBRARY OR NOT EXISTS "${KUA_PYTHON_HOST_LIBRARY}")
    message(FATAL_ERROR "KUA_PYTHON_HOST_LIBRARY must identify a built compatible host library")
endif()

include("${KUA_SOURCE_ROOT}/cmake/KuaPythonExtensions.cmake")
kua_add_python_extension(kua_external_python_build_test ENTRY plugin.py)

set(plugin_dir "$<TARGET_FILE_DIR:kua_external_python_build_test>")
add_custom_command(TARGET kua_external_python_build_test POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E compare_files "${KUA_PYTHON_HOST_LIBRARY}"
            "${plugin_dir}/kua_python_host${CMAKE_SHARED_LIBRARY_SUFFIX}"
    COMMAND Python3::Interpreter -m zipfile -t "${plugin_dir}/kua_external_python_build_test.python.zip"
    VERBATIM)

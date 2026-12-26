include(FetchContent)

# Enable dynamic pybind11 modules that can be imported in isolated CPython
# subinterpreters. The version is pinned because interpreter activation and
# teardown semantics are part of KUA's process ABI contract.
function(kua_require_python_extension_build)
    find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter Development.Module)
    set(PYBIND11_FINDPYTHON ON CACHE BOOL "Use CMake FindPython for pybind11" FORCE)
    find_package(pybind11 3.1.0 EXACT CONFIG QUIET)

    if(NOT pybind11_FOUND)
        FetchContent_Declare(
            pybind11
            GIT_REPOSITORY https://github.com/pybind/pybind11.git
            GIT_TAG v3.1.0
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(pybind11)
    endif()

    if(NOT TARGET pybind11::module)
        message(FATAL_ERROR "pybind11 3.1.0 did not provide the pybind11::module target.")
    endif()
endfunction()

include("${CMAKE_CURRENT_LIST_DIR}/KuaExtension.cmake")

# Build a single dual-entry-point library and its private Python import archive.
function(kua_add_python_extension target)
    cmake_parse_arguments(PARSE_ARGV 1 PY "WX" "MANIFEST;ENTRY;BINDINGS;PYPROJECT" "SOURCES;PACKAGES;EXTRAS")
    if(PY_UNPARSED_ARGUMENTS OR PY_KEYWORDS_MISSING_VALUES OR NOT PY_ENTRY OR
       NOT target MATCHES "^[a-zA-Z_][a-zA-Z0-9_]*$")
        message(FATAL_ERROR "kua_add_python_extension requires a Python identifier and ENTRY file/package")
    endif()
    if(NOT TARGET pybind11::module)
        kua_require_python_extension_build()
    endif()
    find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter Development.Embed)
    get_filename_component(entry "${PY_ENTRY}" NAME_WE)
    if(NOT PY_MANIFEST)
        set(PY_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml")
    endif()
    set(root "${CMAKE_CURRENT_BINARY_DIR}/plugins/${target}")
    set(output "${root}/native/extensions")
    set(helper "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    configure_file("${PY_MANIFEST}" "${root}/kua-plugin.toml" COPYONLY)
    set(options)
    if(PY_WX)
        list(APPEND options WX)
    endif()
    kua_add_extension(${target} ${options} CHECK_MODULE
        MANIFEST "${root}/kua-plugin.toml" OUTPUT_DIRECTORY "${output}"
        SOURCES "${helper}/python_module.cpp" ${PY_SOURCES} ${PY_BINDINGS})
    target_compile_definitions(${target} PRIVATE KUA_PYTHON_MODULE=${target} KUA_PYTHON_ENTRY="${entry}")
    if(PY_BINDINGS)
        target_compile_definitions(${target} PRIVATE KUA_PLUGIN_BINDINGS)
    endif()
    if(NOT PY_SOURCES)
        target_compile_definitions(${target} PRIVATE KUA_DEFAULT_NATIVE_ENTRY)
    endif()
    # Native loader opens the binary before the Python interpreter imports it.
    target_link_libraries(${target} PRIVATE pybind11::embed)
    target_include_directories(${target} PRIVATE "${helper}/../experiments/embedded-python/include")
    set(sources)
    set(files)
    foreach(path IN LISTS PY_ENTRY PY_PACKAGES)
        get_filename_component(path "${path}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        list(APPEND sources "${path}")
        if(IS_DIRECTORY "${path}")
            file(GLOB_RECURSE package CONFIGURE_DEPENDS "${path}/*.py")
            list(APPEND files ${package})
        else()
            list(APPEND files "${path}")
        endif()
    endforeach()
    if(NOT TARGET kua_python_host AND NOT KUA_PYTHON_HOST_LIBRARY)
        set(KUA_PYTHON_HOST_ONLY ON)
        add_subdirectory("${helper}/../experiments/embedded-python" "${CMAKE_BINARY_DIR}/kua-python-host" EXCLUDE_FROM_ALL)
    endif()
    if(KUA_PYTHON_HOST_LIBRARY)
        get_filename_component(host_file "${KUA_PYTHON_HOST_LIBRARY}" ABSOLUTE)
        set(host_dep "${host_file}")
    else()
        set(host_file "$<TARGET_FILE:kua_python_host>")
        set(host_dep kua_python_host)
    endif()
    set(runtime "${output}/kua_python_host${CMAKE_SHARED_LIBRARY_SUFFIX}")
    add_custom_command(OUTPUT "${runtime}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${output}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${host_file}" "${runtime}"
        DEPENDS ${host_dep} VERBATIM)
    set(dependencies)
    if(PY_PYPROJECT)
        get_filename_component(project_file "${PY_PYPROJECT}" ABSOLUTE)
        get_filename_component(project_root "${project_file}" DIRECTORY)
        list(APPEND files "${project_file}" "${project_root}/uv.lock")
        list(APPEND dependencies --project "${project_file}")
    endif()
    foreach(extra IN LISTS PY_EXTRAS)
        list(APPEND dependencies --extra "${extra}")
    endforeach()
    set(archive "${output}/${target}.python.zip")
    add_custom_command(OUTPUT "${archive}"
        COMMAND "${Python3_EXECUTABLE}" "${helper}/package_python.py" "${archive}" ${sources} ${dependencies}
        DEPENDS "${helper}/package_python.py" ${files} "${CMAKE_CURRENT_LIST_FILE}"
        VERBATIM)
    add_custom_target(${target}_python DEPENDS "${archive}" "${runtime}")
    add_dependencies(${target} ${target}_python)
endfunction()

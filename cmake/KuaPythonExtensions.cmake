include_guard(GLOBAL)
include(FetchContent)

# Enable dynamic pybind11 modules that can be imported in isolated CPython
# subinterpreters. The version is pinned because interpreter activation and
# teardown semantics are part of KUA's process ABI contract.
function(kua_require_python_extension_build)
    find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter Development.Module Development.Embed)
    if(TARGET pybind11::embed)
        return()
    endif()

    # Find the wheel in the selected interpreter, including virtual environments.
    execute_process(COMMAND "${Python3_EXECUTABLE}" -m pybind11 --cmakedir
        OUTPUT_VARIABLE pybind11_hint OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    set(PYBIND11_FINDPYTHON ON)
    find_package(pybind11 3.1.0 EXACT CONFIG QUIET HINTS "${pybind11_hint}")

    if(NOT pybind11_FOUND)
        FetchContent_Declare(
            pybind11
            GIT_REPOSITORY https://github.com/pybind/pybind11.git
            GIT_TAG v3.1.0
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(pybind11)
    endif()
endfunction()

include("${CMAKE_CURRENT_LIST_DIR}/KuaExtension.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/KuaPythonRuntime.cmake")

# Build a single dual-entry-point library and its private Python import archive.
function(kua_add_python_extension target)
    cmake_parse_arguments(PARSE_ARGV 1 PY "WX" "MANIFEST;ENTRY;BINDINGS;PYPROJECT;PLUGIN_PROJECT;WORKER;WORKER_REQUIREMENTS"
        "SOURCES;PACKAGES;EXTRAS;PLUGIN_EXTRAS")
    if(PY_UNPARSED_ARGUMENTS OR PY_KEYWORDS_MISSING_VALUES OR NOT PY_ENTRY OR
       NOT target MATCHES "^[a-zA-Z_][a-zA-Z0-9_]*$")
        message(FATAL_ERROR "kua_add_python_extension requires a Python identifier and ENTRY file/package")
    endif()
    kua_require_python_extension_build()
    get_filename_component(entry "${PY_ENTRY}" NAME_WE)
    if(NOT PY_MANIFEST)
        set(PY_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml")
    endif()
    set(root "${CMAKE_CURRENT_BINARY_DIR}/plugins/${target}")
    set(output "${root}/native/extensions")
    set(helper "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(plugin_manifest "${root}/kua-plugin.toml")
    configure_file("${PY_MANIFEST}" "${plugin_manifest}" COPYONLY)
    set(options)
    if(PY_WX)
        list(APPEND options WX)
    endif()
    kua_add_extension(${target} ${options} CHECK_MODULE EXPECTED_PYTHON_ENTRY "${entry}"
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
    target_link_libraries(${target} PRIVATE pybind11::module Python3::Python)
    set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    set(sources)
    set(files "${plugin_manifest}")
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
        kua_add_python_runtime()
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
    if(PY_WX OR PY_WORKER)
        target_compile_definitions(${target} PRIVATE KUA_PLUGIN_WX)
    endif()
    if(PY_WORKER)
        get_filename_component(worker "${PY_WORKER}" ABSOLUTE)
        list(APPEND files "${worker}")
        list(APPEND dependencies --worker "${worker}")
        target_compile_definitions(${target} PRIVATE KUA_WORKER_PYTHON="$<TARGET_FILE:Python3::Interpreter>")
    endif()
    if(PY_WORKER_REQUIREMENTS)
        if(NOT PY_WORKER)
            message(FATAL_ERROR "WORKER_REQUIREMENTS requires WORKER")
        endif()
        get_filename_component(requirements "${PY_WORKER_REQUIREMENTS}" ABSOLUTE)
        set_property(TARGET ${target} PROPERTY KUA_WORKER_REQUIREMENTS "${requirements}")
        list(APPEND files "${helper}/worker_bootstrap.py" "${requirements}")
        list(APPEND dependencies --worker-bootstrap --worker-requirements "${requirements}")
    endif()
    if(PY_PYPROJECT)
        get_filename_component(project_file "${PY_PYPROJECT}" ABSOLUTE)
        get_filename_component(project_root "${project_file}" DIRECTORY)
        list(APPEND files "${project_file}" "${project_root}/uv.lock")
        list(APPEND dependencies --project "${project_file}")
    endif()
    foreach(extra IN LISTS PY_EXTRAS)
        list(APPEND dependencies --extra "${extra}")
    endforeach()
    if(PY_PLUGIN_PROJECT)
        get_filename_component(plugin_project_file "${PY_PLUGIN_PROJECT}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        get_filename_component(plugin_project_root "${plugin_project_file}" DIRECTORY)
        if(NOT EXISTS "${plugin_project_file}" OR NOT EXISTS "${plugin_project_root}/uv.lock")
            message(FATAL_ERROR "PLUGIN_PROJECT requires pyproject.toml and an adjacent uv.lock")
        endif()
        list(APPEND files "${plugin_project_file}" "${plugin_project_root}/uv.lock")
        list(APPEND dependencies --plugin-project "${plugin_project_file}")
    elseif(PY_PLUGIN_EXTRAS)
        message(FATAL_ERROR "PLUGIN_EXTRAS requires PLUGIN_PROJECT")
    endif()
    foreach(extra IN LISTS PY_PLUGIN_EXTRAS)
        list(APPEND dependencies --plugin-extra "${extra}")
    endforeach()
    # Bind the Python archive and generated native header to the canonical
    # manifest entry point, in addition to the extension ID and native target.
    list(APPEND dependencies --manifest "${plugin_manifest}" --native-module "${target}")
    list(APPEND dependencies --entry "${entry}")
    set(archive "${output}/${target}.python.zip")
    add_custom_command(OUTPUT "${archive}"
        COMMAND Python3::Interpreter "${helper}/package_python.py" "${archive}" ${sources} ${dependencies}
        DEPENDS "${helper}/package_python.py" ${files} "${CMAKE_CURRENT_LIST_FILE}"
        VERBATIM)
    add_custom_target(${target}_python DEPENDS "${archive}" "${runtime}")
    add_dependencies(${target} ${target}_python)
endfunction()

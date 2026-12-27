include_guard(GLOBAL)

# Build the process-wide CPython host and the SDK binding generator as targets
# in the caller's main KUA build. External plugin projects may invoke this
# helper automatically or provide KUA_PYTHON_HOST_LIBRARY to reuse a host.
function(kua_add_python_runtime)
    if(TARGET kua_python_runtime AND TARGET kua_python_host)
        return()
    elseif(TARGET kua_python_runtime OR TARGET kua_python_host)
        message(FATAL_ERROR "KUA Python runtime targets must be created together")
    endif()

    if(NOT COMMAND kua_require_python_extension_build)
        message(FATAL_ERROR "Include KuaPythonExtensions.cmake before creating the KUA Python runtime")
    endif()
    kua_require_python_extension_build()
    find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter Development.Embed)
    find_package(Threads REQUIRED)

    get_filename_component(_kua_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    set(_kua_generator "${_kua_root}/tools/generate_python_sdk.py")
    set(_kua_sdk_header "${_kua_root}/include/kicad_unstable_api/python_sdk.hpp")
    set(_kua_generated "${CMAKE_CURRENT_BINARY_DIR}/generated/kua-python-sdk")
    set(_kua_generated_header "${_kua_generated}/kua_python_sdk_bindings.generated.hpp")
    set(_kua_generated_stub "${_kua_generated}/kua.pyi")

    add_custom_command(
        OUTPUT "${_kua_generated_header}" "${_kua_generated_stub}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_kua_generated}"
        COMMAND "${Python3_EXECUTABLE}" "${_kua_generator}"
            --header "${_kua_sdk_header}"
            --output-header "${_kua_generated_header}"
            --output-stub "${_kua_generated_stub}"
        DEPENDS
            "${_kua_generator}"
            "${_kua_sdk_header}"
            "${_kua_root}/tools/python-sdk-codegen-requirements.txt"
        COMMENT "Generating KUA Python bindings and stubs from C++ declarations"
        VERBATIM
    )
    add_custom_target(kua_python_sdk_codegen
        DEPENDS "${_kua_generated_header}" "${_kua_generated_stub}")

    add_library(kua_python_runtime OBJECT
        "${_kua_root}/src/python/plugin_runtime.cpp"
        "${_kua_root}/src/python/python_sdk_bindings.cpp"
        "${_kua_root}/src/module_loader.cpp")
    set_target_properties(kua_python_runtime PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden)
    target_compile_features(kua_python_runtime PUBLIC cxx_std_17)
    target_include_directories(kua_python_runtime PUBLIC
        "${_kua_root}/src"
        "${_kua_root}/src/python"
        "${_kua_root}/include"
        "${_kua_generated}")
    add_dependencies(kua_python_runtime kua_python_sdk_codegen)
    target_link_libraries(kua_python_runtime PUBLIC
        pybind11::embed Python3::Python Threads::Threads ${CMAKE_DL_LIBS})
    kua_enable_warnings(kua_python_runtime)

    set(_kua_runtime_output "${CMAKE_CURRENT_BINARY_DIR}")
    add_library(kua_python_host SHARED "${_kua_root}/src/python/python_host.cpp")
    target_link_libraries(kua_python_host PRIVATE kua_python_runtime)
    target_include_directories(kua_python_host PRIVATE
        "${_kua_root}/src"
        "${_kua_root}/src/python"
        "${_kua_root}/include")
    set_target_properties(kua_python_host PROPERTIES
        PREFIX ""
        OUTPUT_NAME "kua_python_host"
        CXX_VISIBILITY_PRESET hidden
        LIBRARY_OUTPUT_DIRECTORY "$<1:${_kua_runtime_output}>"
        RUNTIME_OUTPUT_DIRECTORY "$<1:${_kua_runtime_output}>")
    kua_enable_warnings(kua_python_host)

    set(KUA_PYTHON_SDK_GENERATED_HEADER "${_kua_generated_header}" CACHE FILEPATH
        "Generated KUA Python SDK binding header" FORCE)
    set(KUA_PYTHON_SDK_GENERATED_STUB "${_kua_generated_stub}" CACHE FILEPATH
        "Generated KUA Python SDK stub" FORCE)
    set(KUA_PYTHON_RUNTIME_OUTPUT_DIRECTORY "${_kua_runtime_output}" CACHE PATH
        "Output directory for the shared KUA Python host" FORCE)
endfunction()

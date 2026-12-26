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

get_filename_component(KUA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

# Minimal downstream-style binary dependencies: one explicitly safe for
# own-GIL subinterpreters and one that CPython must refuse to import.
Python3_add_library(kua_native_dependency_fixture MODULE WITH_SOABI
    native_dependency_fixture.cpp)
Python3_add_library(kua_incompatible_native_fixture MODULE WITH_SOABI
    incompatible_native_fixture.cpp)

add_executable(kua_subinterpreter_probe subinterpreter_probe.cpp)
target_link_libraries(kua_subinterpreter_probe PRIVATE kua_python_runtime)
target_compile_definitions(kua_subinterpreter_probe PRIVATE
    $<$<BOOL:${KUA_BLOCKS_SOURCE_DIR}>:KUA_TEST_BLOCKS>
    KUA_ACTION_PLUGIN_PATH="$<TARGET_FILE:kua_action_inventory_python>"
    KUA_SHEET_PLUGIN_PATH="$<TARGET_FILE:kua_schematic_sheet_paths_python>"
    KUA_NATIVE_DEPENDENCY_FIXTURE_DIR="$<TARGET_FILE_DIR:kua_native_dependency_fixture>"
    KUA_PYTHON_SDK_STUB_PATH="$<TARGET_PROPERTY:kua_python_runtime,KUA_SDK_STUB>")
add_dependencies(kua_subinterpreter_probe
    kua_action_inventory_python
    kua_schematic_sheet_paths_python
    kua_native_dependency_fixture
    kua_incompatible_native_fixture)
kua_enable_warnings(kua_subinterpreter_probe)

# This process intentionally has no CPython link dependency. It verifies the
# host attachment ABI and callback lifecycle through KUA's production loader.
add_executable(kua_bridge_probe
    bridge_probe.cpp
    "${KUA_SOURCE_ROOT}/src/module_loader.cpp")
target_include_directories(kua_bridge_probe PRIVATE
    "${KUA_SOURCE_ROOT}/src"
    "${KUA_SOURCE_ROOT}/include")
target_compile_definitions(kua_bridge_probe PRIVATE
    KUA_BLOCK_PLUGIN_PATH="$<TARGET_FILE:kua_block_selection>")
target_link_libraries(kua_bridge_probe PRIVATE ${CMAKE_DL_LIBS})
add_dependencies(kua_bridge_probe kua_block_selection)

add_test(NAME kua_python_native_bridge COMMAND kua_bridge_probe)
add_test(NAME kua_embedded_python_subinterpreters COMMAND kua_subinterpreter_probe)
set_tests_properties(kua_embedded_python_subinterpreters PROPERTIES TIMEOUT 60)

# Instrument a second copy of the interpreter lifecycle host and probe on
# Linux/macOS. Keeping the sanitized object library separate avoids linking
# sanitizer runtimes into the distributable KUA Python host or demo plugins.
option(KUA_BUILD_PYTHON_SANITIZER_PROBE
    "Build an additional ASan/UBSan embedded-Python lifecycle probe" ON)
if(KUA_BUILD_PYTHON_SANITIZER_PROBE
   AND (CMAKE_SYSTEM_NAME STREQUAL "Linux" OR APPLE)
   AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    get_target_property(_kua_sdk_stub kua_python_runtime KUA_SDK_STUB)
    get_filename_component(_kua_generated_sdk_dir "${_kua_sdk_stub}" DIRECTORY)

    add_library(kua_python_runtime_sanitized OBJECT
        "${KUA_SOURCE_ROOT}/src/python/plugin_runtime.cpp"
        "${KUA_SOURCE_ROOT}/src/python/python_sdk_bindings.cpp"
        "${KUA_SOURCE_ROOT}/src/module_loader.cpp")
    target_compile_features(kua_python_runtime_sanitized PRIVATE cxx_std_17)
    target_include_directories(kua_python_runtime_sanitized PRIVATE
        "${KUA_SOURCE_ROOT}/src"
        "${KUA_SOURCE_ROOT}/src/python"
        "${KUA_SOURCE_ROOT}/include"
        "${_kua_generated_sdk_dir}")
    target_link_libraries(kua_python_runtime_sanitized PRIVATE
        pybind11::embed Python3::Python Threads::Threads ${CMAKE_DL_LIBS})
    set_target_properties(kua_python_runtime_sanitized PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden)
    add_dependencies(kua_python_runtime_sanitized kua_python_sdk_codegen)

    add_executable(kua_subinterpreter_probe_sanitized subinterpreter_probe.cpp)
    target_compile_features(kua_subinterpreter_probe_sanitized PRIVATE cxx_std_17)
    target_include_directories(kua_subinterpreter_probe_sanitized PRIVATE
        "${KUA_SOURCE_ROOT}/src"
        "${KUA_SOURCE_ROOT}/src/python"
        "${KUA_SOURCE_ROOT}/include"
        "${_kua_generated_sdk_dir}")
    target_compile_definitions(kua_subinterpreter_probe_sanitized PRIVATE
        $<$<BOOL:${KUA_BLOCKS_SOURCE_DIR}>:KUA_TEST_BLOCKS>
        KUA_ACTION_PLUGIN_PATH="$<TARGET_FILE:kua_action_inventory_python>"
        KUA_SHEET_PLUGIN_PATH="$<TARGET_FILE:kua_schematic_sheet_paths_python>"
        KUA_NATIVE_DEPENDENCY_FIXTURE_DIR="$<TARGET_FILE_DIR:kua_native_dependency_fixture>"
        KUA_PYTHON_SDK_STUB_PATH="$<TARGET_PROPERTY:kua_python_runtime,KUA_SDK_STUB>")
    target_link_libraries(kua_subinterpreter_probe_sanitized PRIVATE
        kua_python_runtime_sanitized pybind11::embed Python3::Python
        Threads::Threads ${CMAKE_DL_LIBS})
    target_compile_options(kua_python_runtime_sanitized PRIVATE
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_compile_options(kua_subinterpreter_probe_sanitized PRIVATE
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(kua_subinterpreter_probe_sanitized PRIVATE
        -fsanitize=address,undefined)
    add_dependencies(kua_subinterpreter_probe_sanitized
        kua_action_inventory_python
        kua_schematic_sheet_paths_python
        kua_native_dependency_fixture
        kua_incompatible_native_fixture)
    kua_enable_warnings(kua_subinterpreter_probe_sanitized)

    add_test(NAME kua_embedded_python_subinterpreters_sanitized
        COMMAND kua_subinterpreter_probe_sanitized)
    set_tests_properties(kua_embedded_python_subinterpreters_sanitized PROPERTIES
        TIMEOUT 120
        LABELS "python;sanitizer"
        ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1")

    # The existing CI build command explicitly builds this probe target before
    # running all Python-labelled CTests. Make its sanitizer companion available
    # without changing the shared workflow's target list.
    add_dependencies(kua_subinterpreter_probe kua_subinterpreter_probe_sanitized)
endif()

# A separate CMake configure detects dependencies on targets from the KUA build.
add_test(NAME kua_python_external_plugin COMMAND "${CMAKE_CTEST_COMMAND}"
    --build-and-test "${KUA_SOURCE_ROOT}/tests/fixtures/python-external-plugin"
                     "${CMAKE_CURRENT_BINARY_DIR}/external-plugin"
    --build-generator "${CMAKE_GENERATOR}" --build-config "$<CONFIG>"
    --build-options "-DKUA_SOURCE_ROOT=${KUA_SOURCE_ROOT}"
                    "-DKUA_PYTHON_HOST_LIBRARY=$<TARGET_FILE:kua_python_host>"
                    "-DPython3_EXECUTABLE=$<TARGET_FILE:Python3::Interpreter>"
                    "-DCMAKE_BUILD_TYPE=$<CONFIG>")
# Exercise locked per-plugin dependency packaging with the exact CPython and
# uv versions selected for this embedded-runtime matrix cell. This includes
# subinterpreter imports and universal/native wheel acceptance policy.
add_test(NAME kua_python_plugin_dependency_archive
    COMMAND Python3::Interpreter "${KUA_SOURCE_ROOT}/tests/test_python_package.py")
set_tests_properties(kua_python_plugin_dependency_archive PROPERTIES
    LABELS "python" TIMEOUT 180)

set_tests_properties(kua_python_native_bridge kua_embedded_python_subinterpreters
    kua_python_external_plugin PROPERTIES LABELS "python")

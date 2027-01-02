include_guard(GLOBAL)

# Both kua_add_extension() and kua_add_python_extension() expose this opt-in
# target. No SDK consumer needs to copy the IPC plugin or add a packaging step
# to its default build. Building it requires matching native KiCad and wxWidgets inputs,
# uv, jsonschema and the KUA Python bootstrap dependencies.
#
# Set KUA_IPC_PROXY_DIR (production proxies with BUILD.txt and SHA256SUMS)
# and KUA_KICAD_SOURCE_DIR (matching source tree) to override the SDK defaults.
# KUA_STOCK_KIFACE_DIR, KUA_EESCHEMA_INSTALL_DIR and KUA_PCBNEW_INSTALL_DIR
# come from the build environment. Only disposable copies are used for tests.
function(_kua_ipc_installer target manifest)
    if(NOT CMAKE_SYSTEM_NAME MATCHES "^(Linux|Windows|Darwin)$" OR CMAKE_CROSSCOMPILING)
        return()
    endif()
    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    if(NOT KUA_IPC_PROXY_DIR)
        set(KUA_IPC_PROXY_DIR "${sdk}/build/stock-proxies")
    endif()
    if(NOT KUA_KICAD_SOURCE_DIR)
        set(KUA_KICAD_SOURCE_DIR "${sdk}/.cache/kicad-source")
    endif()
    set(output "${CMAKE_CURRENT_BINARY_DIR}/pcm/${target}")
    set(args)
    foreach(package IN LISTS KUA_IPC_EXTRA_PACKAGES)
        get_filename_component(package_file "${package}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
        list(APPEND args --include-package "${package_file}")
    endforeach()
    if(KUA_IPC_DIALOG)
        list(APPEND args --dialog "${KUA_IPC_DIALOG}")
    else()
        set(dialog_dir "${CMAKE_CURRENT_BINARY_DIR}/ipc-dialog/${target}")
        set(dialog "${dialog_dir}/kua_setup_dialog${CMAKE_EXECUTABLE_SUFFIX}")
        set(compiler)
        if(CMAKE_CXX_COMPILER)
            list(APPEND compiler "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}")
        endif()
        if(CMAKE_GENERATOR_PLATFORM)
            list(APPEND compiler -A "${CMAKE_GENERATOR_PLATFORM}")
        endif()
        if(CMAKE_GENERATOR_TOOLSET)
            list(APPEND compiler -T "${CMAKE_GENERATOR_TOOLSET}")
        endif()
        if(KUA_WX_BUILD_CONFIG)
            get_filename_component(KUA_WX_BUILD_CONFIG "${KUA_WX_BUILD_CONFIG}" ABSOLUTE)
        endif()
        add_custom_target(${target}_ipc_dialog
            COMMAND "${CMAKE_COMMAND}" -S "${sdk}/cmake/ipc_installer" -B "${dialog_dir}"
                    -G "${CMAKE_GENERATOR}" ${compiler} "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
                    "-DKUA_WX_BUILD_CONFIG=${KUA_WX_BUILD_CONFIG}"
            COMMAND "${CMAKE_COMMAND}" --build "${dialog_dir}" --config "$<CONFIG>"
            BYPRODUCTS "${dialog}"
            VERBATIM)
        list(APPEND args --dialog "${dialog}")
    endif()
    add_custom_target(${target}_ipc_installer
        COMMAND "${Python3_EXECUTABLE}" "${sdk}/cmake/ipc_installer/build.py"
                --manifest "${manifest}" --module "$<TARGET_FILE:${target}>"
                --source-dir "${CMAKE_CURRENT_SOURCE_DIR}" --output "${output}"
                --proxies "${KUA_IPC_PROXY_DIR}" --kicad-source "${KUA_KICAD_SOURCE_DIR}"
                ${args} "--worker-requirements=$<TARGET_PROPERTY:${target},KUA_WORKER_REQUIREMENTS>"
        BYPRODUCTS "${output}.zip"
        COMMENT "Build and verify the KiCad IPC installer for ${target}"
        VERBATIM)
    add_dependencies(${target}_ipc_installer ${target})
    if(TARGET ${target}_ipc_dialog)
        add_dependencies(${target}_ipc_installer ${target}_ipc_dialog)
    endif()
endfunction()

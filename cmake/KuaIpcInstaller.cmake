include_guard(GLOBAL)

# Both kua_add_extension() and kua_add_python_extension() expose this opt-in
# target. No SDK consumer needs to copy the IPC plugin or add a packaging step
# to its default build. Building it requires the exact Ubuntu nightly, matching
# wx-config, uv, jsonschema and the KUA Python bootstrap dependencies.
#
# Set KUA_IPC_PROXY_DIR (production proxies with BUILD.txt and SHA256SUMS)
# and KUA_KICAD_SOURCE_DIR (matching source tree) to override the SDK defaults.
# KUA_STOCK_KIFACE_DIR, KUA_EESCHEMA_INSTALL_DIR and KUA_PCBNEW_INSTALL_DIR
# come from the build environment. Only disposable copies are used for tests.
function(_kua_ipc_installer target manifest)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_CROSSCOMPILING)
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
    add_custom_target(${target}_ipc_installer
        COMMAND "${Python3_EXECUTABLE}" "${sdk}/cmake/ipc_installer/build.py"
                --manifest "${manifest}" --module "$<TARGET_FILE:${target}>"
                --source-dir "${CMAKE_CURRENT_SOURCE_DIR}" --output "${output}"
                --proxies "${KUA_IPC_PROXY_DIR}" --kicad-source "${KUA_KICAD_SOURCE_DIR}"
                "--worker-requirements=$<TARGET_PROPERTY:${target},KUA_WORKER_REQUIREMENTS>"
        BYPRODUCTS "${output}.zip"
        COMMENT "Build and verify the KiCad IPC installer for ${target}"
        VERBATIM)
    add_dependencies(${target}_ipc_installer ${target})
endfunction()

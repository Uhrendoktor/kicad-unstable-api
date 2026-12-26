/**
 * @file plugin_metadata.h
 * @brief Public macros for defining a KUA native extension module.
 *
 * @details The macros bind the generated plugin identity to one exported
 * KUA_ExtensionApi descriptor and its KUA_GetExtension ABI entry point.
 * KUA_PLUGIN_EXTENSION_ID is generated from kua-plugin.toml so native and
 * companion Python deployment share one canonical plugin identity.
 *
 * @see KUA_ExtensionApi
 * @see KUA_EXTENSION_ABI_V1
 * @see KUA_DEFINE_PLUGIN_WITH_INIT
 * @see KUA_DEFINE_PLUGIN
 */

#ifndef KICAD_UNSTABLE_API_PLUGIN_METADATA_H
#define KICAD_UNSTABLE_API_PLUGIN_METADATA_H

/*
 * Include this header in a native plugin. The build helper generates the
 * identity header from kua-plugin.toml so Python and C share one plugin ID.
 */
#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/kua_plugin_metadata.h>

#ifndef KUA_PLUGIN_EXTENSION_ID
#error "KUA_PLUGIN_EXTENSION_ID must be generated from kua-plugin.toml."
#endif

#ifdef __cplusplus
#define KUA_PLUGIN_EXTERN_C extern "C"
#else
#define KUA_PLUGIN_EXTERN_C
#endif

/**
 * @brief Define the native module entry point and descriptor with a custom initializer.
 * @details Expands to one static `KUA_ExtensionApi` descriptor and the exported
 * `KUA_GetExtension(uint32_t)` entry point. Use once in one source file per module.
 * The plugin ID is taken from the generated `KUA_PLUGIN_EXTENSION_ID`.
 * @param INITIALIZE Required function matching the `KUA_ExtensionApi.initialize`
 * signature. It receives the process-lifetime host table and returns nonzero to
 * accept the module or zero to reject it.
 * @param EDITOR_WINDOW_CREATED Optional editor-ready callback matching the
 * `on_editor_window_created` signature. It runs synchronously on the GUI thread
 * after initial editor UI setup and receives a callback-scoped context pointer.
 * Pass `0` when unused.
 * @param EDITOR_RESET Optional editor-reset callback matching the
 * `on_editor_reset` signature. It runs synchronously on the GUI thread; pass
 * `0` when unused.
 * @param SHUTDOWN Optional teardown callback matching the `shutdown` signature.
 * It runs during host shutdown after normal callbacks are disabled; pass `0`
 * when unused.
 * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
 * @see examples/cpp/wx_panel_extension.cpp
 */
#define KUA_DEFINE_PLUGIN_WITH_INIT(INITIALIZE, EDITOR_WINDOW_CREATED, EDITOR_RESET, SHUTDOWN)                         \
    static const KUA_ExtensionApi kua_plugin_extension_api = {KUA_EXTENSION_ABI_V1,                                    \
                                                              KUA_PLUGIN_EXTENSION_ID,                                 \
                                                              (INITIALIZE),                                            \
                                                              (EDITOR_WINDOW_CREATED),                                 \
                                                              (EDITOR_RESET),                                          \
                                                              (SHUTDOWN)};                                             \
    KUA_PLUGIN_EXTERN_C KUA_EXTENSION_EXPORT const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi)          \
    {                                                                                                                  \
        return requested_abi == KUA_EXTENSION_ABI_V1 ? &kua_plugin_extension_api : 0;                                  \
    }

/**
 * @brief Define a native plugin whose initialization always succeeds.
 * @details Expands to the same exported module descriptor as
 * `KUA_DEFINE_PLUGIN_WITH_INIT`, but supplies a default initializer that
 * ignores the host pointer and always returns nonzero. Use once in one source
 * file per module. Choose `KUA_DEFINE_PLUGIN_WITH_INIT` when initialization
 * must inspect host capabilities or may reject the module.
 * @param EDITOR_WINDOW_CREATED Optional editor-ready callback matching the
 * `on_editor_window_created` signature. It runs synchronously on the GUI thread
 * after initial editor UI setup and receives a callback-scoped context pointer.
 * Pass `0` when unused.
 * @param EDITOR_RESET Optional editor-reset callback matching the
 * `on_editor_reset` signature. It runs synchronously on the GUI thread; pass
 * `0` when unused.
 * @param SHUTDOWN Optional teardown callback matching the `shutdown` signature.
 * It runs during host shutdown after normal callbacks are disabled; pass `0`
 * when unused.
 * @example tests/native/test_plugin_macro.c
 * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
 */
#define KUA_DEFINE_PLUGIN(EDITOR_WINDOW_CREATED, EDITOR_RESET, SHUTDOWN)                                               \
    static int32_t kua_plugin_default_initialize(const KUA_HostApi* host)                                              \
    {                                                                                                                  \
        (void)host;                                                                                                    \
        return 1;                                                                                                      \
    }                                                                                                                  \
    KUA_DEFINE_PLUGIN_WITH_INIT(kua_plugin_default_initialize, EDITOR_WINDOW_CREATED, EDITOR_RESET, SHUTDOWN)

#endif

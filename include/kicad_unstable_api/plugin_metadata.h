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
 * @details Use once in one source file per module. Optional lifecycle callbacks may be 0.
 * The plugin ID is taken from the generated KUA_PLUGIN_EXTENSION_ID.
 */
#define KUA_DEFINE_PLUGIN_WITH_INIT(INITIALIZE, EDITOR_WINDOW_CREATED, EDITOR_RESET, SHUTDOWN)                         \
    static const KUA_ExtensionApi kua_plugin_extension_api = {KUA_EXTENSION_ABI_V1,                                    \
                                                              (uint32_t)sizeof(KUA_ExtensionApi),                      \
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
 * @details Use once in one source file per module. Supply optional editor-ready,
 * editor-reset and shutdown callbacks; pass 0 for callbacks you do not need.
 * Use KUA_DEFINE_PLUGIN_WITH_INIT when initialization must inspect the host API.
 */
#define KUA_DEFINE_PLUGIN(EDITOR_WINDOW_CREATED, EDITOR_RESET, SHUTDOWN)                                               \
    static int32_t kua_plugin_default_initialize(const KUA_HostApi* host)                                              \
    {                                                                                                                  \
        (void)host;                                                                                                    \
        return 1;                                                                                                      \
    }                                                                                                                  \
    KUA_DEFINE_PLUGIN_WITH_INIT(kua_plugin_default_initialize, EDITOR_WINDOW_CREATED, EDITOR_RESET, SHUTDOWN)

#endif

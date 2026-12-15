/**
 * @file capability_extension.c
 * @brief Minimal C11 client using the fixed-layout KUA capability ABI v1.
 *
 * Build this example with examples/c/CMakeLists.txt.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stddef.h>
#include <stdint.h>

static const KUA_HostApi* g_host;

/**
 * @brief Validate and retain the host capabilities required by this example.
 *
 * @param host Process-lifetime host descriptor supplied by KUA. The pointer
 * remains valid until process teardown.
 *
 * @return Nonzero to accept the extension; zero to reject it.
 *
 * @example examples/c/capability_extension.c
 */
static int32_t initialize(const KUA_HostApi* host)
{
    if (host == NULL || host->abi_version != KUA_EXTENSION_ABI_V1 ||
        host->core == NULL || host->core->log == NULL ||
        host->windows == NULL || host->windows->ui_window_get_class_name == NULL)
        return 0;

    g_host = host;
    return 1;
}

/**
 * @brief Log the runtime class of each editor window reported by KUA.
 *
 * @param context Callback-scoped editor identity and borrowed KUA root-window
 * handle. No KiCad native object pointers are exposed in this structure.
 *
 * @return No value. The callback runs synchronously on the GUI thread.
 *
 * @example examples/c/capability_extension.c
 */
static void on_editor_window_created(const KUA_EditorContext* context)
{
    char class_name[128];

    if (g_host == NULL || context == NULL || context->editor_window == 0)
        return;

    const int32_t result = g_host->windows->ui_window_get_class_name(
        context->editor_window, class_name, (uint32_t)sizeof(class_name));

    if (result > 0)
        g_host->core->log(1, class_name);
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, 0);

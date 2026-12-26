/**
 * @page kua_examples Native extension examples
 *
 * @brief Buildable C11 and C++ examples for the KUA v1 native extension ABI.
 * 
 * The example projects are small integration samples, not a complete plugin
 * framework. They demonstrate supported host operations through the same
 * public headers used by extension authors. Each project owns its own UI,
 * state and business logic and uses opaque KUA handles for editor objects.
 * 
 * The C11 subprojects cover action snapshots, canvas candidate queries,
 * GAL overlays, GUI dispatch, menus, notebooks, PropertyGrid, schematic
 * sheet paths, selection identity, layout and native window inspection.
 * The C++ examples demonstrate direct wxWidgets use and the borrowed-window
 * helper. None of the samples implies support for an unimplemented capability.
 * 
 * Configure the C11 examples with:
 * @code{.sh}
 * cmake -S examples/c -B build/examples-c -DCMAKE_BUILD_TYPE=Release
 * cmake --build build/examples-c --config Release --parallel
 * @endcode
 * 
 * Build C++/wxWidgets examples only with metadata exported from the exact
 * KiCad build whose wxWidgets runtime will load the extension.
 * 
 * @see KUA_HostApi
 * @see KUA_ExtensionApi
 * @see kua::borrowed_wx_window
 */
/**
 * @file capability_extension.c
 * @brief Minimal C11 client using the fixed-layout KUA capability ABI v1.
 *
 * Build this example with examples/c/CMakeLists.txt.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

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
    if (host == NULL || host->abi_version != KUA_EXTENSION_ABI_V1 || host->core == NULL || host->core->log == NULL ||
        host->windows == NULL || host->windows->ui_window_get_class_name == NULL || host->editor == NULL ||
        host->editor->ui_board_get_item_counts == NULL)
        return 0;

    g_host = host;
    return 1;
}

/**
 * @brief Log copied editor-window and PCB board information reported by KUA.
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

    const int32_t class_result =
        g_host->windows->ui_window_get_class_name(context->editor_window, class_name, (uint32_t)sizeof(class_name));

    if (class_result > 0)
        g_host->core->log(1, class_name);

    if (context->editor_kind == KUA_EDITOR_PCB) {
        uint64_t footprint_count = 0;
        uint64_t track_item_count = 0;
        uint64_t drawing_count = 0;
        uint64_t zone_count = 0;
        char message[192];

        const int32_t count_result = g_host->editor->ui_board_get_item_counts(
            context->editor_window, &footprint_count, &track_item_count, &drawing_count, &zone_count);

        if (count_result != 1) {
            g_host->core->log(2, "capability example: could not read PCB board item counts");
            return;
        }

        (void)snprintf(message, sizeof(message),
                       "PCB board items: footprints=%llu track_items=%llu drawings=%llu zones=%llu",
                       (unsigned long long)footprint_count, (unsigned long long)track_item_count,
                       (unsigned long long)drawing_count, (unsigned long long)zone_count);
        g_host->core->log(1, message);
    }
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, 0);

#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>

#define KUA_CROSS_PROBE_NET "GND"

static const KUA_HostApi* g_host;

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->editor ||
        !host->editor->ui_cross_probe_highlight_net) {
        return 0;
    }

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    int32_t result;
    char message[256];

    if (!g_host || !context || context->editor_window == 0 ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB)) {
        return;
    }

    result = g_host->editor->ui_cross_probe_highlight_net(context->editor_window, KUA_CROSS_PROBE_NET);
    (void)snprintf(message, sizeof(message),
                   "cross-probe-highlight: editor=%u net=%s dispatch_result=%d "
                   "(1 means accepted/dispatched, not remote application acknowledgement)",
                   (unsigned int)context->editor_kind, KUA_CROSS_PROBE_NET, (int)result);
    log_message(result == 1 ? 1 : 2, message);
}

/*
 * To clear the counterpart editor's native highlight, call:
 *   g_host->editor->ui_cross_probe_highlight_net(editor_frame, "");
 * The API does not change selection or mark the document modified.
 */

static void on_editor_reset(uint32_t editor_kind)
{
    (void)editor_kind;
}

static void shutdown_extension(void)
{
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

/**
 * @page example_c_footprint_preview C11 native footprint preview
 *
 * @brief Embed KiCad's interactive native footprint preview in an editor-owned panel.
 *
 * The extension creates a plugin-owned panel, asks the Editor capability to create
 * the PCB KIFACE's native footprint preview below it, loads a configured footprint,
 * sizes the child canvas and shows the panel. The preview has its own GAL view and
 * keeps KiCad's native pan/zoom interactions. It is a single-footprint preview, not
 * a symbol, schematic, full-board or design-block preview.
 *
 * @see KUA_EditorApi::ui_footprint_preview_create
 * @see KUA_WindowsApi
 */
/**
 * @file footprint_preview.c
 * @brief Demonstrate the KUA C ABI for the native interactive footprint preview.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct FootprintPreviewState
{
    const KUA_HostApi* host;
    uint64_t editor_frame;
    uint64_t window_observer;
    uint64_t panel;
    uint64_t preview;
    uint32_t editor_kind;
} FootprintPreviewState;

static FootprintPreviewState g_state;

static void log_message(int32_t level, const char* message)
{
    if (g_state.host && g_state.host->core && g_state.host->core->log && message)
        g_state.host->core->log(level, message);
}

static void clear_handles(void)
{
    g_state.editor_frame = 0;
    g_state.window_observer = 0;
    g_state.panel = 0;
    g_state.preview = 0;
}

static void on_editor_window_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    FootprintPreviewState* state = (FootprintPreviewState*)user_data;

    if (!state || state != &g_state || !state->editor_frame || window != state->editor_frame ||
        event_kind != KUA_UI_WINDOW_DESTROYING)
        return;

    /* The editor owns the panel and preview descendants once it begins destruction. */
    clear_handles();
}

static int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log ||
        !host->editor || !host->editor->ui_footprint_preview_create ||
        !host->editor->ui_footprint_preview_display || !host->editor->ui_footprint_preview_refresh ||
        !host->windows || !host->windows->ui_window_create || !host->windows->ui_window_destroy ||
        !host->windows->ui_window_observe || !host->windows->ui_window_unobserve ||
        !host->windows->ui_window_set_position || !host->windows->ui_window_set_size ||
        !host->windows->ui_window_show || !host->windows->ui_window_layout)
        return 0;

    g_state.host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    const KUA_WindowsApi* windows;
    const KUA_EditorApi* editor;
    int32_t displayed;
    char message[160];

    if (!g_state.host || !context || !context->editor_window || g_state.panel)
        return;

    windows = g_state.host->windows;
    editor = g_state.host->editor;
    g_state.editor_frame = context->editor_window;
    g_state.editor_kind = context->editor_kind;
    g_state.window_observer =
        windows->ui_window_observe(context->editor_window, on_editor_window_event, &g_state);
    if (!g_state.window_observer)
        goto failed;

    g_state.panel = windows->ui_window_create(context->editor_window, KUA_UI_WINDOW_PANEL, -1,
                                              "Native footprint preview", 0);
    if (!g_state.panel || windows->ui_window_set_position(g_state.panel, 24, 24) != 1 ||
        windows->ui_window_set_size(g_state.panel, 440, 300) != 1)
        goto failed;

    g_state.preview = editor->ui_footprint_preview_create(context->editor_window, g_state.panel);
    if (!g_state.preview || windows->ui_window_set_position(g_state.preview, 8, 8) != 1 ||
        windows->ui_window_set_size(g_state.preview, 420, 260) != 1)
        goto failed;

    displayed = editor->ui_footprint_preview_display(g_state.preview, "Resistor_SMD", "R_0603_1608Metric");
    if (displayed != 1) {
        log_message(2, displayed == 0 ? "footprint-preview: configured example footprint was not found"
                                      : "footprint-preview: native display request failed");
        goto failed;
    }

    if (editor->ui_footprint_preview_refresh(g_state.preview) != 1 ||
        windows->ui_window_layout(g_state.panel) < 0 ||
        windows->ui_window_show(g_state.preview, 1) < 0 ||
        windows->ui_window_show(g_state.panel, 1) < 0)
        goto failed;

    (void)snprintf(message, sizeof(message), "footprint-preview: ready|window=%llu",
                   (unsigned long long)g_state.preview);
    log_message(1, message);
    return;

failed:
    log_message(2, "footprint-preview: could not create or display native preview");
    if (g_state.panel && windows->ui_window_destroy)
        (void)windows->ui_window_destroy(g_state.panel);
    if (g_state.window_observer && windows->ui_window_unobserve)
        (void)windows->ui_window_unobserve(g_state.window_observer);
    clear_handles();
}

static void on_editor_reset(uint32_t editor_kind)
{
    const KUA_WindowsApi* windows;

    if (!g_state.editor_frame || g_state.editor_kind != editor_kind || !g_state.host || !g_state.host->windows)
        return;

    windows = g_state.host->windows;
    if (g_state.panel && windows->ui_window_destroy)
        (void)windows->ui_window_destroy(g_state.panel);
    if (g_state.window_observer && windows->ui_window_unobserve)
        (void)windows->ui_window_unobserve(g_state.window_observer);
    clear_handles();
}

static void shutdown_extension(void)
{
    /* The host disables normal UI APIs before shutdown. The parent owns cleanup. */
    (void)memset(&g_state, 0, sizeof(g_state));
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension)

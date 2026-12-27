/**
 * @page example_c_footprint_preview C11 native footprint preview
 * @brief Embed KiCad's interactive native footprint preview using the common Preview capability.
 *
 * The C ABI presents every renderer through one typed preview lifecycle. This focused example creates the currently
 * implemented footprint kind; symbol, hierarchical schematic and full PCB-layout factories use the same API shape
 * and are reported as unsupported until the corresponding native KiCad factories are available.
 *
 * @see KUA_PreviewApi
 * @see examples/cpp/native-previews/native_previews.cpp
 */
/**
 * @file footprint_preview.c
 * @brief Demonstrate the C ABI for the native interactive footprint preview.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct FootprintPreviewState
{
    const KUA_HostApi* host;
    uint64_t editor_frame;
    uint64_t observer;
    uint64_t panel;
    uint64_t preview;
    uint64_t preview_window;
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
    g_state.observer = 0;
    g_state.panel = 0;
    g_state.preview = 0;
    g_state.preview_window = 0;
}

static void on_editor_window_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    FootprintPreviewState* state = (FootprintPreviewState*)user_data;
    if (!state || state != &g_state || !state->editor_frame || window != state->editor_frame ||
        event_kind != KUA_UI_WINDOW_DESTROYING)
        return;
    clear_handles();
}

static int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log ||
        !host->previews || !host->previews->ui_preview_create || !host->previews->ui_preview_load_footprint ||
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
    const KUA_PreviewApi* previews;
    KUA_PreviewOptions options = {sizeof(KUA_PreviewOptions), 0};
    int32_t created;
    char message[160];

    if (!g_state.host || !context || !context->editor_window || g_state.panel)
        return;

    windows = g_state.host->windows;
    previews = g_state.host->previews;
    g_state.editor_frame = context->editor_window;
    g_state.observer = windows->ui_window_observe(context->editor_window, on_editor_window_event, &g_state);
    if (!g_state.observer)
        goto failed;

    g_state.panel = windows->ui_window_create(context->editor_window, KUA_UI_WINDOW_PANEL, -1,
                                              "Native footprint preview", 0);
    if (!g_state.panel || windows->ui_window_set_position(g_state.panel, 24, 24) != 1 ||
        windows->ui_window_set_size(g_state.panel, 440, 300) != 1)
        goto failed;

    created = previews->ui_preview_create(context->editor_window, g_state.panel, KUA_PREVIEW_FOOTPRINT, &options,
                                           &g_state.preview, &g_state.preview_window);
    if (created != 1 || !g_state.preview || !g_state.preview_window)
        goto failed;

    if (windows->ui_window_set_position(g_state.preview_window, 8, 8) != 1 ||
        windows->ui_window_set_size(g_state.preview_window, 420, 260) != 1 ||
        previews->ui_preview_load_footprint(g_state.preview, "Resistor_SMD", "R_0603_1608Metric") != 1 ||
        previews->ui_preview_fit(g_state.preview) != 1 ||
        windows->ui_window_layout(g_state.panel) < 0 ||
        windows->ui_window_show(g_state.preview_window, 1) < 0 ||
        windows->ui_window_show(g_state.panel, 1) < 0)
        goto failed;

    (void)snprintf(message, sizeof(message), "footprint-preview: ready|preview=%llu",
                   (unsigned long long)g_state.preview);
    log_message(1, message);
    return;

failed:
    log_message(2, "footprint-preview: native preview factory or configured library item is unavailable");
    if (g_state.preview && previews)
        (void)previews->ui_preview_destroy(g_state.preview);
    if (g_state.panel && windows)
        (void)windows->ui_window_destroy(g_state.panel);
    if (g_state.observer && windows)
        (void)windows->ui_window_unobserve(g_state.observer);
    clear_handles();
}

static void on_editor_reset(uint32_t editor_kind)
{
    (void)editor_kind;
    if (!g_state.host || !g_state.host->windows)
        return;
    if (g_state.preview && g_state.host->previews && g_state.host->previews->ui_preview_destroy)
        (void)g_state.host->previews->ui_preview_destroy(g_state.preview);
    if (g_state.panel && g_state.host->windows->ui_window_destroy)
        (void)g_state.host->windows->ui_window_destroy(g_state.panel);
    if (g_state.observer && g_state.host->windows->ui_window_unobserve)
        (void)g_state.host->windows->ui_window_unobserve(g_state.observer);
    clear_handles();
}

static void shutdown_extension(void)
{
    (void)memset(&g_state, 0, sizeof(g_state));
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension)

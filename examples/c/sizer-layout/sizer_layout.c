/**
 * @page example_c_sizer_layout C11 sizer layout
 *
 * @brief Build a native flex-grid sizer inside an editor-parented panel.
 * 
 * The extension creates a panel and child controls, attaches them to a
 * wxFlexGridSizer, configures proportions and borders, and triggers layout.
 * It uses opaque KUA handles and the native wxSizer ownership tree.
 * 
 * Destroying the panel cleans up the attached sizer and its child windows.
 * The editor frame and its root window remain borrowed.
 * 
 * @see KUA_WindowsApi
 * @see KUA_HostApi::windows
 */
/**
 * @file sizer_layout.c
 * @brief Demonstrate native wxSizer ownership and layout through KUA's C11 ABI.
 *
 * The extension creates a panel and two native controls, adds them to a
 * single-column flex-grid sizer, attaches that sizer as the panel's root
 * layout, and runs native layout.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct SizerLayoutState
{
    const KUA_HostApi* host;
    uint64_t editor_frame;
    uint64_t window_observer;
    uint64_t panel;
    uint32_t editor_kind;
    uint32_t created;
} SizerLayoutState;

static SizerLayoutState g_state;

static void log_message(int32_t level, const char* message)
{
    if (g_state.host && g_state.host->core && g_state.host->core->log && message)
        g_state.host->core->log(level, message);
}

static void destroy_panel(void)
{
    if (g_state.window_observer && g_state.host && g_state.host->windows && g_state.host->windows->ui_window_unobserve)
        (void)g_state.host->windows->ui_window_unobserve(g_state.window_observer);

    g_state.window_observer = 0;

    if (g_state.panel && g_state.host && g_state.host->windows && g_state.host->windows->ui_window_destroy)
        (void)g_state.host->windows->ui_window_destroy(g_state.panel);

    g_state.panel = 0;
    g_state.editor_frame = 0;
    g_state.editor_kind = 0;
    g_state.created = 0;
}

static void on_editor_frame_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    SizerLayoutState* state = (SizerLayoutState*)user_data;

    if (!state || state != &g_state || !state->editor_frame || window != state->editor_frame ||
        event_kind != KUA_UI_WINDOW_DESTROYING)
        return;

    /* The parent frame owns the child panel now; clear only our copied handles. */
    state->editor_frame = 0;
    state->window_observer = 0;
    state->panel = 0;
    state->editor_kind = 0;
    state->created = 0;
}

static int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->windows)
        return 0;

    const KUA_WindowsApi* api = host->windows;
    if (!api->ui_window_create || !api->ui_window_destroy || !api->ui_window_observe || !api->ui_window_unobserve ||
        !api->ui_window_set_position || !api->ui_window_set_size || !api->ui_window_show || !api->ui_window_raise ||
        !api->ui_sizer_create || !api->ui_sizer_add || !api->ui_window_set_sizer || !api->ui_window_layout)
        return 0;

    g_state.host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    const KUA_WindowsApi* api;
    uint64_t sizer = 0;
    uint64_t label = 0;
    uint64_t button = 0;
    char message[192];

    if (!g_state.host || !context || !context->editor_window || g_state.created)
        return;

    api = g_state.host->windows;
    g_state.editor_frame = context->editor_window;
    g_state.editor_kind = context->editor_kind;
    g_state.window_observer = api->ui_window_observe(context->editor_window, on_editor_frame_event, &g_state);
    if (!g_state.window_observer) {
        log_message(2, "sizer-layout: could not observe editor-frame destruction");
        g_state.editor_frame = 0;
        g_state.editor_kind = 0;
        return;
    }

    g_state.panel = api->ui_window_create(context->editor_window, KUA_UI_WINDOW_PANEL, -1, NULL, 0);
    if (!g_state.panel)
        goto failed;

    if (api->ui_window_set_position(g_state.panel, 24, 24) != 1 ||
        api->ui_window_set_size(g_state.panel, 380, 160) != 1)
        goto failed;

    label = api->ui_window_create(g_state.panel, KUA_UI_WINDOW_STATIC_TEXT, -1, "Sizer-managed content", 0);
    button = api->ui_window_create(g_state.panel, KUA_UI_WINDOW_BUTTON, -1, "Native layout", 0);
    sizer = api->ui_sizer_create(KUA_UI_SIZER_FLEX_GRID, 0, 0, 1, 12, 0);
    if (!label || !button || !sizer)
        goto failed;

    /*
     * Windows added to the sizer must be descendants of its eventual owner.
     * Each child is added once; SetSizer transfers the root sizer to the panel.
     */
    if (api->ui_sizer_add(sizer, label, 0, 0, 0) != 1 || api->ui_sizer_add(sizer, button, 0, 0, 0) != 1 ||
        api->ui_window_set_sizer(g_state.panel, sizer) != 1)
        goto failed;

    /*
     * wxWindow::Layout() may return zero when no geometry change was needed.
     * Negative is the KUA invalid-handle/type/thread failure; zero is valid.
     */
    if (api->ui_window_layout(g_state.panel) < 0 || api->ui_window_show(g_state.panel, 1) < 0 ||
        api->ui_window_raise(g_state.panel) != 1)
        goto failed;

    g_state.created = 1;
    (void)snprintf(message, sizeof(message), "sizer-layout: ready|editor=%u|panel=%llu",
                   (unsigned int)g_state.editor_kind, (unsigned long long)g_state.panel);
    log_message(1, message);
    return;

failed:
    log_message(2, "sizer-layout: native sizer operation failed");
    destroy_panel();
}

static void on_editor_reset(uint32_t editor_kind)
{
    if (g_state.editor_frame && g_state.editor_kind == editor_kind)
        destroy_panel();
}

static void shutdown_extension(void)
{
    /* The host disables normal UI APIs before shutdown; the parent frame owns child cleanup. */
    (void)memset(&g_state, 0, sizeof(g_state));
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension)

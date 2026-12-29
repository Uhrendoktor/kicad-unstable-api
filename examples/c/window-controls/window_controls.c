/**
 * @page example_c_window_controls C11 native window controls
 *
 * @brief Create an editor-parented panel with native text, checkbox, choice and report-mode list controls.
 *
 * The extension creates a panel under the editor window, adds standard
 * wxWidgets controls through the KUA Windows capability, including a report-mode
 * table with two columns, editable cells, row selection and row lifecycle operations.
 * It reads values back as copied UTF-8 data and scalar values.
 *
 * The sample owns its child panel and destroys it during cleanup. It does
 * not retain or delete the editor root or any borrowed native window.
 *
 * @see KUA_WindowsApi
 */
/**
 * @file window_controls.c
 * @brief Demonstrate native window and control operations through KUA's C11 ABI.
 *
 * The extension creates one child panel per editor instance, positions native
 * controls explicitly, updates their values and copies the resulting values
 * back into extension-owned buffers.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_CONTROL_TEXT_CAPACITY 128u

typedef struct WindowControlsState
{
    const KUA_HostApi* host;
    uint64_t editor_frame;
    uint64_t window_observer;
    uint64_t panel;
    uint32_t editor_kind;
    uint32_t created;
} WindowControlsState;

static WindowControlsState g_state;

static void log_message(int32_t level, const char* message)
{
    if (g_state.host && g_state.host->core && g_state.host->core->log && message)
        g_state.host->core->log(level, message);
}

static int32_t set_geometry(uint64_t window, int32_t x, int32_t y, int32_t width, int32_t height)
{
    const KUA_WindowsApi* api = g_state.host->windows;
    return api->ui_window_set_position(window, x, y) == 1 && api->ui_window_set_size(window, width, height) == 1 ? 1
                                                                                                                 : 0;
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
    WindowControlsState* state = (WindowControlsState*)user_data;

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
        !api->ui_window_show || !api->ui_window_set_text || !api->ui_text_ctrl_set_value ||
        !api->ui_text_ctrl_get_value || !api->ui_check_box_set_value || !api->ui_check_box_get_value ||
        !api->ui_choice_append || !api->ui_choice_clear || !api->ui_choice_get_count || !api->ui_choice_set_selection ||
        !api->ui_choice_get_selection || !api->ui_choice_get_string_selection || !api->ui_list_ctrl_append_column ||
        !api->ui_list_ctrl_insert_item || !api->ui_list_ctrl_set_item_text || !api->ui_list_ctrl_get_item_text ||
        !api->ui_list_ctrl_delete_item || !api->ui_list_ctrl_delete_all_items || !api->ui_list_ctrl_get_item_count ||
        !api->ui_list_ctrl_set_item_selected || !api->ui_list_ctrl_get_selected_item || !api->ui_window_enable ||
        !api->ui_window_raise || !api->ui_window_set_focus || !api->ui_window_set_size || !api->ui_window_get_size ||
        !api->ui_window_set_position || !api->ui_window_get_position)
        return 0;

    g_state.host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    const KUA_WindowsApi* api;
    uint64_t title = 0;
    uint64_t text = 0;
    uint64_t check = 0;
    uint64_t choice = 0;
    uint64_t list = 0;
    char text_value[KUA_CONTROL_TEXT_CAPACITY] = {0};
    char choice_value[KUA_CONTROL_TEXT_CAPACITY] = {0};
    char list_cell_value[KUA_CONTROL_TEXT_CAPACITY] = {0};
    char message[320];
    int32_t width = -1;
    int32_t height = -1;
    int32_t x = -1;
    int32_t y = -1;
    int32_t checked;
    int32_t choice_count;
    int32_t choice_selection;
    int32_t list_row_count;
    int32_t list_selected_row;

    if (!g_state.host || !context || !context->editor_window || g_state.created)
        return;

    api = g_state.host->windows;
    g_state.editor_frame = context->editor_window;
    g_state.editor_kind = context->editor_kind;
    g_state.window_observer = api->ui_window_observe(context->editor_window, on_editor_frame_event, &g_state);
    if (!g_state.window_observer) {
        log_message(2, "window-controls: could not observe editor-frame destruction");
        g_state.editor_frame = 0;
        g_state.editor_kind = 0;
        return;
    }

    g_state.panel = api->ui_window_create(context->editor_window, KUA_UI_WINDOW_PANEL, -1, NULL, 0);
    if (!g_state.panel)
        goto failed;

    if (!set_geometry(g_state.panel, 24, 24, 380, 224))
        goto failed;

    title = api->ui_window_create(g_state.panel, KUA_UI_WINDOW_STATIC_TEXT, -1, "Native controls", 0);
    text = api->ui_window_create(g_state.panel, KUA_UI_WINDOW_TEXT_CTRL, -1, "Initial value", 0);
    check = api->ui_window_create(g_state.panel, KUA_UI_WINDOW_CHECK_BOX, -1, "Enabled by the example", 0);
    choice = api->ui_window_create(g_state.panel, KUA_UI_WINDOW_CHOICE, -1, NULL, 0);
    if (!title || !text || !check || !choice)
        goto failed;

    if (api->ui_window_set_text(title, "C11 native window/control API") != 1 || !set_geometry(title, 12, 12, 344, 24) ||
        !set_geometry(text, 12, 46, 344, 28) || !set_geometry(check, 12, 84, 344, 28) ||
        !set_geometry(choice, 12, 122, 344, 28))
        goto failed;

    if (api->ui_text_ctrl_set_value(text, "Updated through ui_text_ctrl_set_value") != 1 ||
        api->ui_check_box_set_value(check, 1) != 1 || api->ui_choice_clear(choice) != 1 ||
        api->ui_choice_append(choice, "Eeschema") != 1 || api->ui_choice_append(choice, "PCB Editor") != 1 ||
        api->ui_choice_set_selection(choice, 1) != 1 || api->ui_window_enable(text, 1) != 1)
        goto failed;

    list = api->ui_window_create(g_state.panel, KUA_UI_WINDOW_LIST_CTRL, -1, NULL, 0);
    if (!list || !set_geometry(list, 12, 160, 344, 52) ||
        api->ui_list_ctrl_append_column(list, "Reference", 120) != 0 ||
        api->ui_list_ctrl_append_column(list, "Value", -2) != 1 || api->ui_list_ctrl_insert_item(list, 0, "R1") != 0 ||
        api->ui_list_ctrl_insert_item(list, 1, "R2") != 1 || api->ui_list_ctrl_set_item_text(list, 0, 1, "10k") != 1 ||
        api->ui_list_ctrl_get_item_text(list, 0, 1, list_cell_value, (uint32_t)sizeof(list_cell_value)) != 1 ||
        strcmp(list_cell_value, "10k") != 0 || api->ui_list_ctrl_set_item_selected(list, 1, 1) != 1)
        goto failed;

    list_selected_row = api->ui_list_ctrl_get_selected_item(list);
    list_row_count = api->ui_list_ctrl_get_item_count(list);
    if (list_selected_row != 1 || list_row_count != 2 || api->ui_list_ctrl_delete_item(list, 1) != 1 ||
        api->ui_list_ctrl_delete_all_items(list) != 1 || api->ui_list_ctrl_get_item_count(list) != 0)
        goto failed;

    if (api->ui_window_get_size(g_state.panel, &width, &height) != 1 ||
        api->ui_window_get_position(g_state.panel, &x, &y) != 1 ||
        api->ui_text_ctrl_get_value(text, text_value, (uint32_t)sizeof(text_value)) != 1)
        goto failed;

    checked = api->ui_check_box_get_value(check);
    choice_count = api->ui_choice_get_count(choice);
    choice_selection = api->ui_choice_get_selection(choice);
    if (checked < 0 || choice_count < 0 || choice_selection < 0 ||
        api->ui_choice_get_string_selection(choice, choice_value, (uint32_t)sizeof(choice_value)) != 1)
        goto failed;

    /*
     * Show() returns zero when there is no visibility-state transition; that
     * is valid for this idempotent demonstration. A negative result is an
     * invalid or stale handle.
     */
    if (api->ui_window_show(g_state.panel, 1) < 0 || api->ui_window_raise(g_state.panel) != 1 ||
        api->ui_window_set_focus(text) != 1)
        goto failed;

    g_state.created = 1;
    (void)snprintf(message, sizeof(message),
                   "window-controls: ready|editor=%u|panel=%llu|position=%d,%d|size=%d,%d|text=%s|checked=%d|"
                   "choice_count=%d|choice_selection=%d|choice=%s|list_rows=%d|list_selected=%d|list_value=%s",
                   (unsigned int)g_state.editor_kind, (unsigned long long)g_state.panel, (int)x, (int)y, (int)width,
                   (int)height, text_value, (int)checked, (int)choice_count, (int)choice_selection, choice_value,
                   (int)list_row_count, (int)list_selected_row, list_cell_value);
    log_message(1, message);
    return;

failed:
    log_message(2, "window-controls: create or control operation failed");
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

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

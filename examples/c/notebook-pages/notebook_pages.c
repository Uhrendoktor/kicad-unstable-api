/**
 * @page example_c_notebook_pages C11 notebook pages
 *
 * @brief Create a native notebook and manage its direct-child page windows.
 * 
 * The extension creates a notebook, inserts and appends pages, reads and
 * updates labels and selection, then demonstrates page detachment and
 * deletion. Notebook page windows must be direct notebook children.
 * 
 * Removing a page preserves its window; deleting a page destroys the window
 * and invalidates the corresponding KUA handle.
 * 
 * @see KUA_WindowsApi
 * @see KUA_HostApi::windows
 */
/**
 * @file notebook_pages.c
 * @brief Demonstrate native wxNotebook page operations through KUA's C11 ABI.
 *
 * The extension creates a parented notebook, manages its direct-child page
 * windows, copies page labels and selection state, and exercises the distinct
 * remove-without-destroy and delete-and-destroy operations.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_NOTEBOOK_LABEL_CAPACITY 128u

typedef struct NotebookPagesState
{
    const KUA_HostApi* host;
    uint64_t editor_frame;
    uint64_t window_observer;
    uint64_t panel;
    uint32_t editor_kind;
    uint32_t created;
} NotebookPagesState;

static NotebookPagesState g_state;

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
    NotebookPagesState* state = (NotebookPagesState*)user_data;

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
        !api->ui_notebook_add_page || !api->ui_notebook_insert_page || !api->ui_notebook_remove_page ||
        !api->ui_notebook_set_selection || !api->ui_notebook_get_page || !api->ui_notebook_set_page_text ||
        !api->ui_notebook_delete_page || !api->ui_notebook_get_page_count || !api->ui_notebook_get_selection ||
        !api->ui_notebook_get_page_text)
        return 0;

    g_state.host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    const KUA_WindowsApi* api;
    uint64_t notebook = 0;
    uint64_t general_page = 0;
    uint64_t details_page = 0;
    uint64_t first_page = 0;
    uint64_t second_page = 0;
    char label[KUA_NOTEBOOK_LABEL_CAPACITY] = {0};
    char message[320];
    int32_t page_count;
    int32_t selection;

    if (!g_state.host || !context || !context->editor_window || g_state.created)
        return;

    api = g_state.host->windows;
    g_state.editor_frame = context->editor_window;
    g_state.editor_kind = context->editor_kind;
    g_state.window_observer = api->ui_window_observe(context->editor_window, on_editor_frame_event, &g_state);
    if (!g_state.window_observer) {
        log_message(2, "notebook-pages: could not observe editor-frame destruction");
        g_state.editor_frame = 0;
        g_state.editor_kind = 0;
        return;
    }

    g_state.panel = api->ui_window_create(context->editor_window, KUA_UI_WINDOW_PANEL, -1, NULL, 0);
    if (!g_state.panel)
        goto failed;

    if (api->ui_window_set_position(g_state.panel, 24, 24) != 1 ||
        api->ui_window_set_size(g_state.panel, 420, 260) != 1)
        goto failed;

    notebook = api->ui_window_create(g_state.panel, KUA_UI_WINDOW_NOTEBOOK, -1, NULL, 0);
    if (!notebook || api->ui_window_set_position(notebook, 8, 8) != 1 ||
        api->ui_window_set_size(notebook, 396, 224) != 1)
        goto failed;

    /*
     * wxNotebook requires every page to be a direct child of the notebook.
     * Create the page windows with the notebook handle as their parent.
     */
    general_page = api->ui_window_create(notebook, KUA_UI_WINDOW_PANEL, -1, NULL, 0);
    details_page = api->ui_window_create(notebook, KUA_UI_WINDOW_PANEL, -1, NULL, 0);
    if (!general_page || !details_page)
        goto failed;

    if (api->ui_notebook_add_page(notebook, general_page, "General", 1) != 1 ||
        api->ui_notebook_insert_page(notebook, 0, details_page, "Details", 1) != 1)
        goto failed;

    page_count = api->ui_notebook_get_page_count(notebook);
    selection = api->ui_notebook_get_selection(notebook);
    first_page = api->ui_notebook_get_page(notebook, 0);
    second_page = api->ui_notebook_get_page(notebook, 1);
    if (page_count != 2 || selection != 0 || !first_page || !second_page)
        goto failed;

    if (api->ui_notebook_set_page_text(notebook, 0, "Details (updated)") != 1 ||
        api->ui_notebook_get_page_text(notebook, 0, label, (uint32_t)sizeof(label)) != 1 ||
        strcmp(label, "Details (updated)") != 0 || api->ui_notebook_set_selection(notebook, 1) != 1 ||
        api->ui_notebook_get_selection(notebook) != 1)
        goto failed;

    /*
     * RemovePage detaches the page from the tab control but keeps its native
     * panel and KUA handle alive. The same direct-child page can be appended
     * again; DeletePage later destroys that window and its registered handles.
     */
    if (api->ui_notebook_remove_page(notebook, 0) != 1 || api->ui_notebook_get_page_count(notebook) != 1 ||
        api->ui_notebook_add_page(notebook, details_page, "Details restored", 0) != 1 ||
        api->ui_notebook_get_page_count(notebook) != 2 || api->ui_notebook_delete_page(notebook, 1) != 1 ||
        api->ui_notebook_get_page_count(notebook) != 1)
        goto failed;

    if (api->ui_window_show(g_state.panel, 1) < 0 || api->ui_window_raise(g_state.panel) != 1)
        goto failed;

    g_state.created = 1;
    (void)snprintf(message, sizeof(message), "notebook-pages: ready|editor=%u|page_count=%d|selection=%d|label=%s",
                   (unsigned int)g_state.editor_kind, (int)api->ui_notebook_get_page_count(notebook),
                   (int)api->ui_notebook_get_selection(notebook), label);
    log_message(1, message);
    return;

failed:
    log_message(2, "notebook-pages: native notebook/page operation failed");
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

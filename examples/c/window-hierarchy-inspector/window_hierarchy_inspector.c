/**
 * @page example_c_window_hierarchy_inspector C11 window hierarchy inspector
 *
 * @brief Inspect editor top-level windows and their direct child windows.
 * 
 * The extension enumerates copied native class names, handles and geometry
 * for the editor window hierarchy. It uses bounded output arrays and
 * GUI-thread-only operations.
 * 
 * The inspector is read-only. It does not modify, own or retain native
 * wxWindow pointers; handles are used only while their native owners live.
 * 
 * @see KUA_WindowsApi
 * @see KUA_HostApi::windows
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_TOP_LEVEL_WINDOW_CAPACITY 32u
#define KUA_CHILD_WINDOW_CAPACITY 48u
#define KUA_WINDOW_CLASS_CAPACITY 128u
#define KUA_CONTROL_TEXT_CAPACITY 160u
#define KUA_NOTEBOOK_PAGE_SAMPLE_LIMIT 12u

#ifndef KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR
#define KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR 0
#endif

static const KUA_HostApi* g_host;

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void inspect_control_state(uint64_t handle, const char* class_name)
{
    char value[KUA_CONTROL_TEXT_CAPACITY] = {0};
    char message[320];

    if (strstr(class_name, "wxNotebook") != NULL) {
        const int32_t page_count = g_host->windows->ui_notebook_get_page_count(handle);
        const int32_t selected_page = g_host->windows->ui_notebook_get_selection(handle);

        (void)snprintf(message, sizeof(message), "window-control: class=%s notebook_pages=%d selected_page=%d",
                       class_name, (int)page_count, (int)selected_page);
        log_message(page_count >= 0 ? 1 : 2, message);

        if (page_count < 0)
            return;

        uint32_t page_limit = (uint32_t)page_count;
        if (page_limit > KUA_NOTEBOOK_PAGE_SAMPLE_LIMIT)
            page_limit = KUA_NOTEBOOK_PAGE_SAMPLE_LIMIT;

        for (uint32_t page = 0; page < page_limit; ++page) {
            value[0] = '\0';
            const int32_t text_result =
                g_host->windows->ui_notebook_get_page_text(handle, page, value, (uint32_t)sizeof(value));
            (void)snprintf(message, sizeof(message), "window-control: notebook_page=%u label=%s result=%d",
                           (unsigned int)page, text_result == 1 ? value : "(unavailable)", (int)text_result);
            log_message(text_result == 1 ? 1 : 2, message);
        }

        if ((uint32_t)page_count > KUA_NOTEBOOK_PAGE_SAMPLE_LIMIT)
            log_message(1, "window-control: notebook page labels truncated at the configured sample limit");
    } else if (strstr(class_name, "wxChoice") != NULL) {
        const int32_t item_count = g_host->windows->ui_choice_get_count(handle);
        const int32_t selection = g_host->windows->ui_choice_get_selection(handle);
        value[0] = '\0';
        const int32_t text_result =
            g_host->windows->ui_choice_get_string_selection(handle, value, (uint32_t)sizeof(value));

        (void)snprintf(message, sizeof(message),
                       "window-control: class=%s choice_items=%d selection=%d selected_text=%s text_result=%d",
                       class_name, (int)item_count, (int)selection, text_result == 1 ? value : "(unavailable)",
                       (int)text_result);
        log_message(item_count >= 0 && text_result == 1 ? 1 : 2, message);
    } else if (strstr(class_name, "wxTextCtrl") != NULL) {
        value[0] = '\0';
        const int32_t text_result = g_host->windows->ui_text_ctrl_get_value(handle, value, (uint32_t)sizeof(value));
        (void)snprintf(message, sizeof(message), "window-control: class=%s text=%s result=%d", class_name,
                       text_result == 1 ? value : "(unavailable)", (int)text_result);
        log_message(text_result == 1 ? 1 : 2, message);
    } else if (strstr(class_name, "wxCheckBox") != NULL) {
        const int32_t checked = g_host->windows->ui_check_box_get_value(handle);
        (void)snprintf(message, sizeof(message), "window-control: class=%s checked=%d", class_name, (int)checked);
        log_message(checked >= 0 ? 1 : 2, message);
    }
}

static void inspect_window(uint64_t handle, const char* relation, uint32_t index, uint32_t depth)
{
    char class_name[KUA_WINDOW_CLASS_CAPACITY] = {0};
    char message[384];
    int32_t width = -1;
    int32_t height = -1;
    int32_t x = -1;
    int32_t y = -1;
    const int32_t class_result =
        g_host->windows->ui_window_get_class_name(handle, class_name, (uint32_t)sizeof(class_name));
    const int32_t size_result = g_host->windows->ui_window_get_size(handle, &width, &height);
    const int32_t position_result = g_host->windows->ui_window_get_position(handle, &x, &y);

    (void)snprintf(message, sizeof(message),
                   "window-hierarchy: depth=%u relation=%s index=%u handle=%llu class=%s "
                   "position=%d,%d position_result=%d size=%d,%d size_result=%d class_result=%d",
                   (unsigned int)depth, relation, (unsigned int)index, (unsigned long long)handle,
                   class_result == 1 ? class_name : "(unavailable)", (int)x, (int)y, (int)position_result, (int)width,
                   (int)height, (int)size_result, (int)class_result);
    log_message(class_result == 1 && size_result == 1 && position_result == 1 ? 1 : 2, message);

    if (class_result == 1)
        inspect_control_state(handle, class_name);
}

static void inspect_editor_windows(uint64_t editor_frame, uint32_t editor_kind)
{
    uint64_t top_level[KUA_TOP_LEVEL_WINDOW_CAPACITY] = {0};
    char message[192];
    const int32_t total_top_level =
        g_host->windows->ui_window_get_top_level_windows(editor_frame, top_level, KUA_TOP_LEVEL_WINDOW_CAPACITY);

    if (total_top_level < 0) {
        (void)snprintf(message, sizeof(message),
                       "window-hierarchy: editor=%u could not enumerate top-level windows (result=%d)",
                       (unsigned int)editor_kind, (int)total_top_level);
        log_message(2, message);
        return;
    }

    (void)snprintf(message, sizeof(message), "window-hierarchy: editor=%u top_level_total=%d capacity=%u",
                   (unsigned int)editor_kind, (int)total_top_level, (unsigned int)KUA_TOP_LEVEL_WINDOW_CAPACITY);
    log_message(1, message);

    uint32_t top_count = (uint32_t)total_top_level;
    if (top_count > KUA_TOP_LEVEL_WINDOW_CAPACITY)
        top_count = KUA_TOP_LEVEL_WINDOW_CAPACITY;

    for (uint32_t i = 0; i < top_count; ++i) {
        uint64_t children[KUA_CHILD_WINDOW_CAPACITY] = {0};
        const int32_t total_children =
            g_host->windows->ui_window_get_children(top_level[i], children, KUA_CHILD_WINDOW_CAPACITY);

        inspect_window(top_level[i], "top-level", i, 0);

        if (total_children < 0) {
            (void)snprintf(message, sizeof(message),
                           "window-hierarchy: editor=%u top_level_index=%u child enumeration failed (result=%d)",
                           (unsigned int)editor_kind, (unsigned int)i, (int)total_children);
            log_message(2, message);
            continue;
        }

        uint32_t child_count = (uint32_t)total_children;
        if (child_count > KUA_CHILD_WINDOW_CAPACITY)
            child_count = KUA_CHILD_WINDOW_CAPACITY;

        for (uint32_t child = 0; child < child_count; ++child)
            inspect_window(children[child], "child", child, 1);

        if ((uint32_t)total_children > KUA_CHILD_WINDOW_CAPACITY) {
            (void)snprintf(message, sizeof(message),
                           "window-hierarchy: editor=%u top_level_index=%u children_truncated=%d capacity=%u",
                           (unsigned int)editor_kind, (unsigned int)i, (int)total_children,
                           (unsigned int)KUA_CHILD_WINDOW_CAPACITY);
            log_message(1, message);
        }
    }

    if ((uint32_t)total_top_level > KUA_TOP_LEVEL_WINDOW_CAPACITY)
        log_message(1, "window-hierarchy: top-level output truncated at the configured sample capacity");
}

static void inspect_symbol_editor(uint64_t eeschema_frame)
{
#if KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR
    const uint64_t symbol_editor_root = g_host->editor->ui_symbol_editor_open(eeschema_frame);

    if (symbol_editor_root == 0) {
        log_message(2, "window-hierarchy: native Symbol Editor could not be opened or reused");
        return;
    }

    log_message(1, "window-hierarchy: native Symbol Editor opened or reused; inspecting its opaque root");
    inspect_editor_windows(symbol_editor_root, KUA_EDITOR_SYMBOL_EDITOR);
#else
    (void)eeschema_frame;
#endif
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->windows ||
        !host->windows->ui_window_get_top_level_windows || !host->windows->ui_window_get_children ||
        !host->windows->ui_window_get_class_name || !host->windows->ui_window_get_size ||
        !host->windows->ui_window_get_position || !host->windows->ui_notebook_get_page_count ||
        !host->windows->ui_notebook_get_selection || !host->windows->ui_notebook_get_page_text ||
        !host->windows->ui_text_ctrl_get_value || !host->windows->ui_check_box_get_value ||
        !host->windows->ui_choice_get_count || !host->windows->ui_choice_get_selection ||
        !host->windows->ui_choice_get_string_selection)
        return 0;

#if KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR
    if (!host->editor || !host->editor->ui_symbol_editor_open)
        return 0;
#endif

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || !context->editor_window ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return;

    inspect_editor_windows(context->editor_window, context->editor_kind);

    if (context->editor_kind == KUA_EDITOR_SCHEMATIC)
        inspect_symbol_editor(context->editor_window);
}

static void shutdown_extension(void) { g_host = NULL; }

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown_extension);

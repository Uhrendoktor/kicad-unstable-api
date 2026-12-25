#include <kicad_unstable_api/plugin_metadata.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_WATCH_LIMIT 8u
#define KUA_MAX_FOCUS_ITEMS 256u
#define KUA_UUID_CAPACITY 128u
#define KUA_CLASS_CAPACITY 128u
#define KUA_SHEET_PATH_CAPACITY 1024u
#define KUA_PRIVATE_COMMAND_BASE 0x4B550000

typedef struct SelectionFocusWatch
{
    int active;
    int menu_attached;
    uint32_t editor_kind;
    uint64_t editor_frame;
    uint64_t menu_bar;
    uint64_t menu;
    uint64_t menu_binding;
    uint64_t window_observer;
    uint64_t append_probe_menu;
    uint32_t append_probe_index;
    int append_probe_attached;
    int32_t command_id;
} SelectionFocusWatch;

static const KUA_HostApi* g_host;
static SelectionFocusWatch g_watches[KUA_WATCH_LIMIT];

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void clear_watch(SelectionFocusWatch* watch)
{
    if (watch)
        memset(watch, 0, sizeof(*watch));
}

static SelectionFocusWatch* allocate_watch(void)
{
    uint32_t index;

    for (index = 0; index < KUA_WATCH_LIMIT; ++index) {
        if (!g_watches[index].active && g_watches[index].editor_frame == 0)
            return &g_watches[index];
    }

    return NULL;
}

static void detach_and_destroy_menu(SelectionFocusWatch* watch)
{
    int32_t count;
    int32_t index;
    int detached = 0;

    if (!watch || !g_host || watch->menu == 0)
        return;

    if (watch->menu_attached) {
        count = g_host->menus->ui_menu_bar_get_menu_count(watch->menu_bar);
        for (index = 0; index < count; ++index) {
            if (g_host->menus->ui_menu_bar_get_menu(watch->menu_bar, (uint32_t)index) == watch->menu) {
                detached = g_host->menus->ui_menu_bar_remove(watch->menu_bar, (uint32_t)index) == 1;
                break;
            }
        }
    } else {
        detached = 1;
    }

    if (detached) {
        (void)g_host->menus->ui_menu_destroy(watch->menu);
        watch->menu = 0;
        watch->menu_attached = 0;
    }
}

static int cleanup_append_probe_menu(SelectionFocusWatch* watch)
{
    int32_t count;
    int32_t index;
    int found = 0;

    if (!watch || watch->append_probe_menu == 0)
        return 1;

    if (watch->append_probe_attached) {
        count = g_host->menus->ui_menu_bar_get_menu_count(watch->menu_bar);
        if (count < 0) {
            /* The append index is stable during the synchronous install callback. */
            if (g_host->menus->ui_menu_bar_get_menu(watch->menu_bar, watch->append_probe_index) !=
                watch->append_probe_menu)
                return 0;

            if (g_host->menus->ui_menu_bar_remove(watch->menu_bar, watch->append_probe_index) != 1)
                return 0;
        } else {
            for (index = 0; index < count; ++index) {
                if (g_host->menus->ui_menu_bar_get_menu(watch->menu_bar, (uint32_t)index) ==
                    watch->append_probe_menu) {
                    found = 1;
                    if (g_host->menus->ui_menu_bar_remove(watch->menu_bar, (uint32_t)index) != 1)
                        return 0;
                    break;
                }
            }

            if (!found)
                return 0;
        }

        watch->append_probe_attached = 0;
    }

    if (g_host->menus->ui_menu_destroy(watch->append_probe_menu) != 1)
        return 0;

    watch->append_probe_menu = 0;
    watch->append_probe_index = 0;
    return 1;
}

static void stop_watch(SelectionFocusWatch* watch)
{
    if (!watch)
        return;

    if (g_host && watch->menu_binding) {
        (void)g_host->menus->ui_menu_unbind(watch->menu_binding);
        watch->menu_binding = 0;
    }

    detach_and_destroy_menu(watch);

    /* Keep the watch (and DESTROYING observer, when installed) until this menu is reclaimed. */
    if (!cleanup_append_probe_menu(watch))
        return;

    if (g_host && watch->window_observer) {
        (void)g_host->windows->ui_window_unobserve(watch->window_observer);
        watch->window_observer = 0;
    }

    clear_watch(watch);
}

static int add_menu_api_examples(SelectionFocusWatch* watch)
{
    int32_t check_command_id;
    int32_t submenu_command_id;
    int32_t submenu_item_id;
    char item_label[64] = {0};
    uint64_t submenu;
    uint64_t inserted_submenu;
    int32_t inserted_submenu_index;
    int32_t inserted_submenu_item_id;

    if (!watch || !g_host || watch->menu == 0)
        return 0;

    check_command_id = watch->command_id + 0x100;
    submenu_command_id = watch->command_id + 0x101;
    submenu_item_id = watch->command_id + 0x102;

    if (g_host->menus->ui_menu_insert(watch->menu, 1, check_command_id, "Show focus hints",
                                      "Enable or disable focus-hint display", KUA_UI_MENU_CHECK) != 1)
        return 0;

    if (g_host->menus->ui_menu_enable(watch->menu, check_command_id, 0) != 1 ||
        g_host->menus->ui_menu_is_enabled(watch->menu, check_command_id) != 0 ||
        g_host->menus->ui_menu_enable(watch->menu, check_command_id, 1) != 1 ||
        g_host->menus->ui_menu_is_enabled(watch->menu, check_command_id) != 1)
        return 0;

    if (g_host->menus->ui_menu_check(watch->menu, check_command_id, 1) != 1 ||
        g_host->menus->ui_menu_is_checked(watch->menu, check_command_id) != 1 ||
        g_host->menus->ui_menu_set_label(watch->menu, check_command_id, "Focus hints") != 1 ||
        g_host->menus->ui_menu_get_label(watch->menu, check_command_id, item_label, (uint32_t)sizeof(item_label)) !=
            1 ||
        strcmp(item_label, "Focus hints") != 0)
        return 0;

    if (g_host->menus->ui_menu_insert_separator(watch->menu, 1) != 1 ||
        g_host->menus->ui_menu_append_separator(watch->menu) != 1)
        return 0;

    submenu = g_host->menus->ui_menu_create(watch->editor_frame);
    if (submenu == 0)
        return 0;

    if (g_host->menus->ui_menu_append(submenu, submenu_command_id, "About KUA", "Example submenu item",
                                      KUA_UI_MENU_NORMAL) != 1) {
        (void)g_host->menus->ui_menu_destroy(submenu);
        return 0;
    }

    if (g_host->menus->ui_menu_append_submenu(watch->menu, submenu, submenu_item_id, "More",
                                              "Additional example commands") != 1) {
        (void)g_host->menus->ui_menu_destroy(submenu);
        return 0;
    }

    inserted_submenu = g_host->menus->ui_menu_create(watch->editor_frame);
    if (inserted_submenu == 0)
        return 0;

    inserted_submenu_item_id = submenu_item_id + 1;
    if (g_host->menus->ui_menu_append(inserted_submenu, submenu_command_id + 1, "Temporary indexed submenu",
                                      "Inserted and removed to demonstrate indexed submenu ownership",
                                      KUA_UI_MENU_NORMAL) != 1) {
        (void)g_host->menus->ui_menu_destroy(inserted_submenu);
        return 0;
    }

    inserted_submenu_index = g_host->menus->ui_menu_get_item_count(watch->menu);
    if (inserted_submenu_index < 0 ||
        g_host->menus->ui_menu_insert_submenu(watch->menu, (uint32_t)inserted_submenu_index, inserted_submenu,
                                              inserted_submenu_item_id, "Indexed submenu probe",
                                              "Temporary indexed ownership round-trip") != 1) {
        (void)g_host->menus->ui_menu_destroy(inserted_submenu);
        return 0;
    }

    if (g_host->menus->ui_menu_delete(watch->menu, inserted_submenu_item_id) != 1 ||
        g_host->menus->ui_menu_destroy(inserted_submenu) != 1)
        return 0;

    return 1;
}

static void focus_current_selection(void* user_data)
{
    SelectionFocusWatch* watch = (SelectionFocusWatch*)user_data;
    char item_uuid_storage[KUA_MAX_FOCUS_ITEMS][KUA_UUID_CAPACITY];
    char item_class[KUA_CLASS_CAPACITY];
    char document_uuid[KUA_UUID_CAPACITY] = {0};
    char sheet_path[KUA_SHEET_PATH_CAPACITY] = {0};
    const char* item_uuids[KUA_MAX_FOCUS_ITEMS];
    int32_t count;
    int32_t result;
    uint32_t index;
    int selection_preserved = 1;
    char message[256];

    if (!watch || !watch->active || !g_host || watch->editor_frame == 0)
        return;

    count = g_host->editor->ui_selection_get_count(watch->editor_frame);
    if (count < 0) {
        log_message(3, "selection-framing: could not read the active selection");
        return;
    }
    if (count == 0) {
        log_message(1, "selection-framing: select one or more items before using Frame selected items");
        return;
    }
    if ((uint32_t)count > KUA_MAX_FOCUS_ITEMS) {
        log_message(2, "selection-framing: the native focus API accepts at most 256 selected items");
        return;
    }

    for (index = 0; index < (uint32_t)count; ++index) {
        char current_document[KUA_UUID_CAPACITY];
        char current_sheet[KUA_SHEET_PATH_CAPACITY];
        int32_t identity_result = g_host->editor->ui_selection_get_item_identity(
            watch->editor_frame, index, item_uuid_storage[index], KUA_UUID_CAPACITY, item_class, KUA_CLASS_CAPACITY,
            current_document, KUA_UUID_CAPACITY, current_sheet, KUA_SHEET_PATH_CAPACITY);

        if (identity_result != 1 || item_uuid_storage[index][0] == '\0' || current_document[0] == '\0') {
            log_message(3, "selection-framing: selected-item identity is unavailable or ambiguous");
            return;
        }

        item_uuids[index] = item_uuid_storage[index];
        if (index == 0) {
            (void)snprintf(document_uuid, sizeof(document_uuid), "%s", current_document);
            (void)snprintf(sheet_path, sizeof(sheet_path), "%s", current_sheet);
        } else if (strcmp(current_document, document_uuid) != 0 || strcmp(current_sheet, sheet_path) != 0) {
            log_message(2, "selection-framing: selection spans multiple documents or sheet instances");
            return;
        }
    }

    if (count == 1) {
        result = g_host->editor->ui_document_focus_item(watch->editor_frame, document_uuid, sheet_path,
                                                        item_uuid_storage[0], 0.12);
    } else {
        result = g_host->editor->ui_document_focus_items(watch->editor_frame, document_uuid, sheet_path, item_uuids,
                                                         (uint32_t)count, 0.12);
    }

    if (result != 1) {
        (void)snprintf(message, sizeof(message),
                       "selection-framing: focus failed (result=%d, selected=%d); view was not changed", (int)result,
                       (int)count);
        log_message(result == 0 ? 2 : 3, message);
        return;
    }

    if (g_host->editor->ui_selection_get_count(watch->editor_frame) != count) {
        selection_preserved = 0;
    } else {
        for (index = 0; index < (uint32_t)count; ++index) {
            char after_uuid[KUA_UUID_CAPACITY];
            char after_class[KUA_CLASS_CAPACITY];
            char after_document[KUA_UUID_CAPACITY];
            char after_sheet[KUA_SHEET_PATH_CAPACITY];

            if (g_host->editor->ui_selection_get_item_identity(
                    watch->editor_frame, index, after_uuid, KUA_UUID_CAPACITY, after_class, KUA_CLASS_CAPACITY,
                    after_document, KUA_UUID_CAPACITY, after_sheet, KUA_SHEET_PATH_CAPACITY) != 1 ||
                strcmp(after_uuid, item_uuid_storage[index]) != 0 || strcmp(after_document, document_uuid) != 0 ||
                strcmp(after_sheet, sheet_path) != 0) {
                selection_preserved = 0;
                break;
            }
        }
    }

    (void)snprintf(message, sizeof(message),
                   "selection-framing: focused %d item(s), editor=%u, selection_preserved=%d, document_unchanged=1",
                   (int)count, (unsigned int)watch->editor_kind, selection_preserved);
    log_message(selection_preserved ? 1 : 2, message);
}

static void on_window_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    SelectionFocusWatch* watch = (SelectionFocusWatch*)user_data;

    if (watch && watch->active && event_kind == KUA_UI_WINDOW_DESTROYING && window == watch->editor_frame) {
        /* The host is revoking frame-scoped handles and bindings; do not call UI APIs here. */
        clear_watch(watch);
    }
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1)
        return 0;

    if (!host->core || !host->core->log || !host->windows || !host->windows->ui_window_observe ||
        !host->windows->ui_window_unobserve || !host->menus || !host->menus->ui_menu_bar_get ||
        !host->menus->ui_menu_create || !host->menus->ui_menu_append || !host->menus->ui_menu_bar_append ||
        !host->menus->ui_menu_bar_insert || !host->menus->ui_menu_bar_get_menu_count ||
        !host->menus->ui_menu_bar_get_menu || !host->menus->ui_menu_bar_remove || !host->menus->ui_menu_destroy ||
        !host->menus->ui_menu_bind || !host->menus->ui_menu_unbind || !host->menus->ui_menu_delete ||
        !host->menus->ui_menu_get_item_count || !host->menus->ui_menu_get_item_details ||
        !host->menus->ui_menu_insert || !host->menus->ui_menu_insert_separator ||
        !host->menus->ui_menu_append_separator || !host->menus->ui_menu_enable || !host->menus->ui_menu_is_enabled ||
        !host->menus->ui_menu_check || !host->menus->ui_menu_is_checked || !host->menus->ui_menu_set_label ||
        !host->menus->ui_menu_get_label || !host->menus->ui_menu_append_submenu ||
        !host->menus->ui_menu_insert_submenu || !host->menus->ui_menu_bar_set_label ||
        !host->menus->ui_menu_bar_get_label || !host->editor || !host->editor->ui_selection_get_count ||
        !host->editor->ui_selection_get_item_identity || !host->editor->ui_document_focus_item ||
        !host->editor->ui_document_focus_items) {
        return 0;
    }

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    SelectionFocusWatch* watch;
    uint64_t frame;
    uint64_t menu_bar;
    uint64_t menu;
    uint64_t binding;
    uint64_t observer;
    uint32_t slot;
    int32_t menu_item_count;
    int32_t menu_item_id;
    uint32_t menu_item_kind;
    int32_t menu_item_enabled;
    int32_t menu_item_checked;
    int32_t menu_item_has_submenu;
    int32_t menu_bar_count;
    int32_t append_probe_index;
    int32_t append_probe_removed;
    uint64_t append_probe_menu;
    char menu_item_label[128];
    char menu_item_help[256];
    char menu_bar_title[64];
    char message[192];

    if (!g_host || !context || !context->editor_window ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB)) {
        return;
    }

    frame = context->editor_window;
    if (frame == 0)
        return;

    for (slot = 0; slot < KUA_WATCH_LIMIT; ++slot) {
        if (g_watches[slot].active && g_watches[slot].editor_frame == frame)
            return;
    }

    watch = allocate_watch();
    if (!watch) {
        log_message(3, "selection-framing: maximum number of watched editor frames reached");
        return;
    }

    clear_watch(watch);
    watch->active = 1;
    watch->editor_kind = context->editor_kind;
    watch->editor_frame = frame;
    watch->command_id = KUA_PRIVATE_COMMAND_BASE + (int32_t)(watch - g_watches);

    menu_bar = g_host->menus->ui_menu_bar_get(frame);
    if (menu_bar == 0)
        goto failed;

    watch->menu_bar = menu_bar;
    append_probe_index = g_host->menus->ui_menu_bar_get_menu_count(menu_bar);
    if (append_probe_index < 0)
        goto failed;

    append_probe_menu = g_host->menus->ui_menu_create(frame);
    if (append_probe_menu == 0)
        goto failed;

    /* Track the original handle before transferring ownership to wxMenuBar. */
    watch->append_probe_menu = append_probe_menu;
    watch->append_probe_index = (uint32_t)append_probe_index;
    if (g_host->menus->ui_menu_bar_append(menu_bar, append_probe_menu, "Temporary append ownership probe") != 1)
        goto failed;
    watch->append_probe_attached = 1;

    /* Locate the exact appended handle; retain the pre-append index as a cleanup fallback. */
    menu_bar_count = g_host->menus->ui_menu_bar_get_menu_count(menu_bar);
    if (menu_bar_count < 0)
        goto failed;
    for (append_probe_index = 0; append_probe_index < menu_bar_count; ++append_probe_index) {
        if (g_host->menus->ui_menu_bar_get_menu(menu_bar, (uint32_t)append_probe_index) == append_probe_menu)
            break;
    }
    if (append_probe_index >= menu_bar_count)
        goto failed;
    watch->append_probe_index = (uint32_t)append_probe_index;

    append_probe_removed =
        g_host->menus->ui_menu_bar_remove(menu_bar, watch->append_probe_index);
    if (append_probe_removed != 1)
        goto failed;

    watch->append_probe_attached = 0;
    if (g_host->menus->ui_menu_destroy(append_probe_menu) != 1)
        goto failed;
    watch->append_probe_menu = 0;
    watch->append_probe_index = 0;

    menu = g_host->menus->ui_menu_create(frame);
    if (menu == 0)
        goto failed;

    watch->menu_bar = menu_bar;
    watch->menu = menu;

    if (g_host->menus->ui_menu_append(menu, watch->command_id, "Frame selected items",
                                      "Fit selected items in the current editor view without changing selection",
                                      KUA_UI_MENU_NORMAL) != 1) {
        goto failed;
    }

    menu_item_count = g_host->menus->ui_menu_get_item_count(menu);
    if (menu_item_count != 1 ||
        g_host->menus->ui_menu_get_item_details(menu, 0, &menu_item_id, &menu_item_kind, &menu_item_enabled,
                                                &menu_item_checked, &menu_item_has_submenu, menu_item_label,
                                                (uint32_t)sizeof(menu_item_label), menu_item_help,
                                                (uint32_t)sizeof(menu_item_help)) != 1 ||
        menu_item_id != watch->command_id || menu_item_kind != KUA_UI_MENU_NORMAL || menu_item_enabled != 1 ||
        menu_item_checked != 0 || menu_item_has_submenu != 0 || strcmp(menu_item_label, "Frame selected items") != 0 ||
        strcmp(menu_item_help, "Fit selected items in the current editor view without changing selection") != 0) {
        goto failed;
    }

    (void)snprintf(message, sizeof(message),
                   "selection-framing: verified menu item count=%d, copied label/help and state", (int)menu_item_count);
    log_message(1, message);

    if (!add_menu_api_examples(watch))
        goto failed;

    menu_bar_count = g_host->menus->ui_menu_bar_get_menu_count(menu_bar);
    if (menu_bar_count < 0 || g_host->menus->ui_menu_bar_insert(menu_bar, (uint32_t)menu_bar_count, menu, "KUA") != 1)
        goto failed;
    watch->menu_attached = 1;

    menu_bar_count = g_host->menus->ui_menu_bar_get_menu_count(menu_bar);
    if (menu_bar_count <= 0 ||
        g_host->menus->ui_menu_bar_set_label(menu_bar, (uint32_t)(menu_bar_count - 1), "KUA View") != 1)
        goto failed;
    menu_bar_title[0] = '\0';
    if (g_host->menus->ui_menu_bar_get_label(menu_bar, (uint32_t)(menu_bar_count - 1), menu_bar_title,
                                             (uint32_t)sizeof(menu_bar_title)) != 1 ||
        strcmp(menu_bar_title, "KUA View") != 0)
        goto failed;

    binding = g_host->menus->ui_menu_bind(frame, watch->command_id, focus_current_selection, watch);
    if (binding == 0)
        goto failed;
    watch->menu_binding = binding;

    observer = g_host->windows->ui_window_observe(frame, on_window_event, watch);
    if (observer == 0)
        goto failed;
    watch->window_observer = observer;

    (void)snprintf(message, sizeof(message), "selection-framing: installed KUA View menu in editor=%u frame=%llu",
                   (unsigned int)watch->editor_kind, (unsigned long long)watch->editor_frame);
    log_message(1, message);
    return;

failed:
    stop_watch(watch);
    log_message(3, "selection-framing: could not install the Frame selected items menu");
}

static void on_editor_reset(uint32_t editor_kind)
{
    uint32_t index;

    for (index = 0; index < KUA_WATCH_LIMIT; ++index) {
        SelectionFocusWatch* watch = &g_watches[index];
        if (watch->active && watch->editor_kind == editor_kind)
            stop_watch(watch);
    }
}

static void shutdown_extension(void)
{
    /* Frame-scoped menu bindings and observers are revoked by the host before shutdown. */
    memset(g_watches, 0, sizeof(g_watches));
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

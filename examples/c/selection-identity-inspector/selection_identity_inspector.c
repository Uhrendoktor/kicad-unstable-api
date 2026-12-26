/**
 * @page example_c_selection_identity_inspector C11 selection identity inspector
 *
 * @brief Observe coalesced selection snapshots and inspect copied item identity.
 *
 * The extension subscribes to selection changes, then queries selected-item
 * UUID, class, root document UUID, Eeschema sheet-instance path and bounds.
 * It uses document-scoped identity lookups and never receives native item
 * pointers.
 *
 * Observer callbacks may coalesce changes within the sampling interval.
 * This sample demonstrates snapshots, not TOOL_MANAGER event classification.
 *
 * @see KUA_EditorApi
 * @see KUA_UiSelectionEventCallback
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_WATCH_LIMIT 16u
#define KUA_MAX_ITEMS_TO_REPORT 32
#define KUA_UUID_CAPACITY 128u
#define KUA_CLASS_CAPACITY 128u
#define KUA_SHEET_PATH_CAPACITY 1024u

typedef struct SelectionWatch
{
    int active;
    uint32_t editor_kind;
    uint64_t editor_frame;
    uint64_t selection_observer;
    uint64_t window_observer;
} SelectionWatch;

static const KUA_HostApi* g_host;
static SelectionWatch g_watches[KUA_WATCH_LIMIT];

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void clear_watch(SelectionWatch* watch)
{
    if (watch)
        memset(watch, 0, sizeof(*watch));
}

static SelectionWatch* allocate_watch(void)
{
    uint32_t index;

    for (index = 0; index < KUA_WATCH_LIMIT; ++index) {
        if (!g_watches[index].active && g_watches[index].editor_frame == 0)
            return &g_watches[index];
    }

    return NULL;
}

static void stop_watch(SelectionWatch* watch)
{
    if (!watch)
        return;

    if (g_host && watch->selection_observer != 0 && g_host->editor->ui_selection_unobserve)
        (void)g_host->editor->ui_selection_unobserve(watch->selection_observer);

    if (g_host && watch->window_observer != 0 && g_host->windows->ui_window_unobserve)
        (void)g_host->windows->ui_window_unobserve(watch->window_observer);

    clear_watch(watch);
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1)
        return 0;

    if (!host->core || !host->core->log || !host->windows || !host->windows->ui_window_observe ||
        !host->windows->ui_window_unobserve || !host->editor || !host->editor->ui_document_get_identity ||
        !host->editor->ui_selection_get_count || !host->editor->ui_selection_get_item_identity ||
        !host->editor->ui_selection_get_item_bounds || !host->editor->ui_document_get_item_class ||
        !host->editor->ui_document_get_item_bounds || !host->editor->ui_document_get_builtin_field_value ||
        !host->editor->ui_selection_observe ||
        !host->editor->ui_selection_unobserve) {
        return 0;
    }

    g_host = host;
    return 1;
}

static void on_window_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    SelectionWatch* watch = (SelectionWatch*)user_data;

    if (!watch || !watch->active)
        return;

    if (event_kind == KUA_UI_WINDOW_DESTROYING && window == watch->editor_frame) {
        /* Frame close/destruction revokes the selection observer in the host. */
        watch->active = 0;
        watch->editor_frame = 0;
        watch->selection_observer = 0;
        watch->window_observer = 0;
    }
}

static void report_selection(SelectionWatch* watch, int32_t notified_count)
{
    char root_document_uuid[KUA_UUID_CAPACITY] = {0};
    char message[2048];
    int32_t identity_length;
    int32_t live_count;
    int32_t report_count;
    int32_t index;

    identity_length = g_host->editor->ui_document_get_identity(watch->editor_frame, root_document_uuid,
                                                               (uint32_t)sizeof(root_document_uuid));
    if (identity_length < 0 || (uint32_t)identity_length >= sizeof(root_document_uuid)) {
        (void)snprintf(message, sizeof(message),
                       "selection-snapshot: editor=%u cannot read root document UUID result=%d",
                       (unsigned int)watch->editor_kind, (int)identity_length);
        log_message(3, message);
        return;
    }

    live_count = g_host->editor->ui_selection_get_count(watch->editor_frame);
    if (live_count < 0) {
        (void)snprintf(message, sizeof(message), "selection-snapshot: editor=%u cannot read selection count",
                       (unsigned int)watch->editor_kind);
        log_message(3, message);
        return;
    }

    if (live_count != notified_count) {
        (void)snprintf(message, sizeof(message), "selection-snapshot: editor=%u observer count=%d current count=%d",
                       (unsigned int)watch->editor_kind, (int)notified_count, (int)live_count);
        log_message(2, message);
    }

    if (live_count == 0) {
        (void)snprintf(message, sizeof(message), "selection-snapshot: editor=%u document=%s selection=empty",
                       (unsigned int)watch->editor_kind, root_document_uuid);
        log_message(1, message);
        return;
    }

    report_count = live_count;
    if (report_count > KUA_MAX_ITEMS_TO_REPORT)
        report_count = KUA_MAX_ITEMS_TO_REPORT;

    (void)snprintf(message, sizeof(message), "selection-snapshot: editor=%u document=%s count=%d%s",
                   (unsigned int)watch->editor_kind, root_document_uuid, (int)live_count,
                   live_count > report_count ? " (first 32 items shown)" : "");
    log_message(1, message);

    for (index = 0; index < report_count; ++index) {
        char item_uuid[KUA_UUID_CAPACITY] = {0};
        char item_class[KUA_CLASS_CAPACITY] = {0};
        char item_document_uuid[KUA_UUID_CAPACITY] = {0};
        char document_item_class[KUA_CLASS_CAPACITY] = {0};
        char sheet_path[KUA_SHEET_PATH_CAPACITY] = {0};
        int32_t has_bounds = 0;
        double left = 0.0;
        double top = 0.0;
        double right = 0.0;
        double bottom = 0.0;
        int32_t identity_result;
        int32_t bounds_result;

        identity_result = g_host->editor->ui_selection_get_item_identity(
            watch->editor_frame, (uint32_t)index, item_uuid, (uint32_t)sizeof(item_uuid), item_class,
            (uint32_t)sizeof(item_class), item_document_uuid, (uint32_t)sizeof(item_document_uuid), sheet_path,
            (uint32_t)sizeof(sheet_path));

        if (identity_result != 1) {
            (void)snprintf(message, sizeof(message),
                           "selection-snapshot: editor=%u item[%d] identity unavailable result=%d",
                           (unsigned int)watch->editor_kind, (int)index, (int)identity_result);
            log_message(2, message);
            continue;
        }

        if (strcmp(root_document_uuid, item_document_uuid) != 0) {
            (void)snprintf(message, sizeof(message), "selection-snapshot: editor=%u item[%d] document UUID mismatch",
                           (unsigned int)watch->editor_kind, (int)index);
            log_message(3, message);
            continue;
        }

        const int32_t document_class_length = g_host->editor->ui_document_get_item_class(
            watch->editor_frame, item_document_uuid, sheet_path, item_uuid, NULL, 0);
        const int32_t document_class_read =
            g_host->editor->ui_document_get_item_class(watch->editor_frame, item_document_uuid, sheet_path, item_uuid,
                                                       document_item_class, (uint32_t)sizeof(document_item_class));
        const int document_class_matches = document_class_length >= 0 && document_class_read == document_class_length &&
                                           (uint32_t)document_class_read < sizeof(document_item_class) &&
                                           strcmp(document_item_class, item_class) == 0;

        if (document_class_matches) {
            (void)snprintf(message, sizeof(message),
                           "document-class: editor=%u item=%s class=%s bytes=%d matches-selection-class=1",
                           (unsigned int)watch->editor_kind, item_uuid, document_item_class, (int)document_class_read);
            log_message(1, message);
        } else {
            (void)snprintf(message, sizeof(message),
                           "document-class: editor=%u item=%s result=%d length=%d matches-selection-class=0",
                           (unsigned int)watch->editor_kind, item_uuid, (int)document_class_read,
                           (int)document_class_length);
            log_message(2, message);
        }

        bounds_result = g_host->editor->ui_selection_get_item_bounds(watch->editor_frame, (uint32_t)index, &has_bounds,
                                                                     &left, &top, &right, &bottom);
        int32_t document_has_bounds = 0;
        double document_left = 0.0, document_top = 0.0, document_right = 0.0, document_bottom = 0.0;
        int32_t document_bounds_result = g_host->editor->ui_document_get_item_bounds(
            watch->editor_frame, item_document_uuid, sheet_path, item_uuid, &document_has_bounds, &document_left,
            &document_top, &document_right, &document_bottom);

        if (bounds_result != 1) {
            (void)snprintf(message, sizeof(message),
                           "selection-snapshot: editor=%u item[%d] bounds unavailable result=%d",
                           (unsigned int)watch->editor_kind, (int)index, (int)bounds_result);
            log_message(2, message);
            continue;
        }

        if (has_bounds) {
            (void)snprintf(message, sizeof(message),
                           "selection-item: editor=%u index=%d item=%s class=%s document=%s sheet=%s "
                           "bounds=[%.3f,%.3f,%.3f,%.3f] IU",
                           (unsigned int)watch->editor_kind, (int)index, item_uuid, item_class, item_document_uuid,
                           sheet_path, left, top, right, bottom);
        } else {
            (void)snprintf(message, sizeof(message),
                           "selection-item: editor=%u index=%d item=%s class=%s document=%s sheet=%s "
                           "bounds=unavailable",
                           (unsigned int)watch->editor_kind, (int)index, item_uuid, item_class, item_document_uuid,
                           sheet_path);
        }

        log_message(1, message);
        if (document_bounds_result == 1) {
            (void)snprintf(message, sizeof(message),
                           "document-bounds: editor=%u item=%s has_bounds=%d bounds=[%.3f,%.3f,%.3f,%.3f] IU",
                           (unsigned int)watch->editor_kind, item_uuid, (int)document_has_bounds, document_left,
                           document_top, document_right, document_bottom);
            log_message(1, message);
        } else {
            log_message(2, "document-bounds: UUID-resolved bounds were unavailable for a selected item");
        }

        // Built-in field snapshots are available for placed schematic symbols and PCB footprints.
        // Unsupported item kinds and absent fields return zero with found=0.
        int32_t field_found = 0;
        char field_value[256] = {0};
        const int32_t field_length = g_host->editor->ui_document_get_builtin_field_value(
            watch->editor_frame, item_document_uuid, sheet_path, item_uuid, KUA_UI_DOCUMENT_FIELD_VALUE, &field_found,
            field_value, (uint32_t)sizeof(field_value));
        if (field_length >= 0 && field_found == 1) {
            (void)snprintf(message, sizeof(message), "document-field-value: editor=%u item=%s raw_value=%s length=%d",
                           (unsigned int)watch->editor_kind, item_uuid, field_value, (int)field_length);
            log_message(1, message);
        }
    }
}

static void on_selection_changed(uint64_t editor_frame, uint32_t event_kind, int32_t selection_count, void* user_data)
{
    SelectionWatch* watch = (SelectionWatch*)user_data;

    if (!watch || !watch->active || !g_host || editor_frame != watch->editor_frame ||
        event_kind != KUA_UI_SELECTION_CHANGED || selection_count < 0) {
        return;
    }

    report_selection(watch, selection_count);
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    SelectionWatch* watch;
    uint64_t frame_handle;
    char message[192];

    if (!g_host || !context || !context->editor_window ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB)) {
        return;
    }

    frame_handle = context->editor_window;
    if (frame_handle == 0)
        return;

    {
        uint32_t index;
        for (index = 0; index < KUA_WATCH_LIMIT; ++index) {
            if (g_watches[index].active && g_watches[index].editor_frame == frame_handle)
                return;
        }
    }

    watch = allocate_watch();
    if (!watch) {
        log_message(3, "selection-snapshot: maximum number of watched editor frames reached");
        return;
    }

    clear_watch(watch);
    watch->active = 1;
    watch->editor_kind = context->editor_kind;
    watch->editor_frame = frame_handle;

    watch->window_observer = g_host->windows->ui_window_observe(frame_handle, on_window_event, watch);
    if (watch->window_observer == 0) {
        clear_watch(watch);
        return;
    }

    watch->selection_observer = g_host->editor->ui_selection_observe(frame_handle, on_selection_changed, watch);
    if (watch->selection_observer == 0) {
        (void)g_host->windows->ui_window_unobserve(watch->window_observer);
        clear_watch(watch);
        return;
    }

    (void)snprintf(message, sizeof(message), "selection-snapshot: watching editor=%u frame=%llu",
                   (unsigned int)watch->editor_kind, (unsigned long long)watch->editor_frame);
    log_message(1, message);
}

static void on_editor_reset(uint32_t editor_kind)
{
    uint32_t index;

    for (index = 0; index < KUA_WATCH_LIMIT; ++index) {
        SelectionWatch* watch = &g_watches[index];
        if (watch->active && watch->editor_kind == editor_kind)
            stop_watch(watch);
    }
}

static void shutdown_extension(void)
{
    /* The host revokes frame-scoped observers before extension shutdown. */
    memset(g_watches, 0, sizeof(g_watches));
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

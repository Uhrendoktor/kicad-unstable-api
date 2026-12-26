/**
 * @page example_c_canvas_candidate_inspector C11 canvas candidate inspector
 *
 * @brief Query unique geometric candidates under the GAL canvas pointer.
 * 
 * The sample subscribes to primary-canvas pointer movement and queries
 * spatial candidates using the public view API. It displays copied UUID,
 * class, document, sheet, layer and bounds data when one candidate resolves.
 * 
 * A geometric candidate is not guaranteed to be visible or pixel-topmost.
 * The query does not inspect hidden-layer state or reproduce KiCad draw order;
 * it must not be used as authoritative hover or selection identity.
 * 
 * @see KUA_GraphicsApi
 * @see KUA_HostApi::graphics
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_WATCH_LIMIT 16u
#define KUA_ITEM_UUID_CAPACITY 128u
#define KUA_ITEM_CLASS_CAPACITY 128u
#define KUA_DOCUMENT_UUID_CAPACITY 128u
#define KUA_SHEET_PATH_CAPACITY 1024u

typedef struct CanvasWatch
{
    int active;
    uint32_t editor_kind;
    uint64_t editor_frame;
    uint64_t input_subscription;
    uint64_t window_observer;
    int32_t last_result;
    uint32_t last_candidate_count;
    int32_t last_view_layer;
    char last_item_uuid[KUA_ITEM_UUID_CAPACITY];
    char last_item_class[KUA_ITEM_CLASS_CAPACITY];
} CanvasWatch;

static const KUA_HostApi* g_host;
static CanvasWatch g_watches[KUA_WATCH_LIMIT];

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void clear_watch(CanvasWatch* watch)
{
    if (watch)
        memset(watch, 0, sizeof(*watch));
}

static CanvasWatch* allocate_watch(void)
{
    uint32_t index;

    for (index = 0; index < KUA_WATCH_LIMIT; ++index) {
        if (!g_watches[index].active && g_watches[index].editor_frame == 0)
            return &g_watches[index];
    }

    return NULL;
}

static void stop_watch(CanvasWatch* watch)
{
    if (!watch)
        return;

    if (g_host && watch->input_subscription != 0 && g_host->graphics->ui_canvas_input_unsubscribe)
        (void)g_host->graphics->ui_canvas_input_unsubscribe(watch->input_subscription);

    if (g_host && watch->window_observer != 0 && g_host->windows->ui_window_unobserve)
        (void)g_host->windows->ui_window_unobserve(watch->window_observer);

    clear_watch(watch);
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1)
        return 0;

    if (!host->core || !host->core->log || !host->windows || !host->windows->ui_window_observe ||
        !host->windows->ui_window_unobserve || !host->graphics || !host->graphics->ui_canvas_input_subscribe ||
        !host->graphics->ui_canvas_input_unsubscribe || !host->graphics->ui_canvas_query_unique_item_candidate) {
        return 0;
    }

    g_host = host;
    return 1;
}

static void on_window_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    CanvasWatch* watch = (CanvasWatch*)user_data;

    if (!watch || !watch->active)
        return;

    if (event_kind == KUA_UI_WINDOW_DESTROYING && window == watch->editor_frame) {
        /* The host automatically removes frame-scoped subscriptions and observers on destruction. */
        watch->active = 0;
        watch->editor_frame = 0;
        watch->input_subscription = 0;
        watch->window_observer = 0;
        watch->last_result = -99;
    }
}

static void report_no_candidate(CanvasWatch* watch)
{
    char message[192];

    if (watch->last_result != 0) {
        (void)snprintf(message, sizeof(message), "canvas-candidate: editor=%u no geometric candidate",
                       (unsigned int)watch->editor_kind);
        log_message(1, message);
    }

    watch->last_result = 0;
    watch->last_candidate_count = 0;
    watch->last_item_uuid[0] = '\0';
    watch->last_item_class[0] = '\0';
}

static void report_ambiguous(CanvasWatch* watch, uint32_t candidate_count)
{
    char message[192];

    if (watch->last_result != 2 || watch->last_candidate_count != candidate_count) {
        (void)snprintf(message, sizeof(message), "canvas-candidate: editor=%u ambiguous geometric candidates=%u",
                       (unsigned int)watch->editor_kind, (unsigned int)candidate_count);
        log_message(1, message);
    }

    watch->last_result = 2;
    watch->last_candidate_count = candidate_count;
    watch->last_item_uuid[0] = '\0';
    watch->last_item_class[0] = '\0';
}

static void report_query_error(CanvasWatch* watch, int32_t result)
{
    char message[192];

    if (watch->last_result != -1) {
        (void)snprintf(message, sizeof(message), "canvas-candidate: editor=%u query failed result=%d",
                       (unsigned int)watch->editor_kind, (int)result);
        log_message(3, message);
    }

    watch->last_result = -1;
    watch->last_candidate_count = 0;
    watch->last_item_uuid[0] = '\0';
    watch->last_item_class[0] = '\0';
}

static void report_unique_candidate(CanvasWatch* watch, const char* item_uuid, const char* item_class,
                                    const char* document_uuid, const char* sheet_path, int32_t view_layer,
                                    int32_t has_bounds, double left, double top, double right, double bottom)
{
    char message[1024];
    const int changed = watch->last_result != 1 || strcmp(watch->last_item_uuid, item_uuid) != 0 ||
                        strcmp(watch->last_item_class, item_class) != 0 || watch->last_view_layer != view_layer;

    if (changed) {
        (void)snprintf(message, sizeof(message),
                       "canvas-candidate: editor=%u item=%s class=%s document=%s sheet=%s layer=%d "
                       "has_bounds=%d bounds=[%.3f,%.3f,%.3f,%.3f]",
                       (unsigned int)watch->editor_kind, item_uuid, item_class, document_uuid, sheet_path,
                       (int)view_layer, (int)has_bounds, left, top, right, bottom);
        log_message(1, message);
    }

    watch->last_result = 1;
    watch->last_candidate_count = 1;
    watch->last_view_layer = view_layer;
    (void)snprintf(watch->last_item_uuid, sizeof(watch->last_item_uuid), "%s", item_uuid);
    (void)snprintf(watch->last_item_class, sizeof(watch->last_item_class), "%s", item_class);
}

static int32_t on_canvas_input(uint64_t editor_frame, const KUA_UiCanvasInputEvent* event, void* user_data)
{
    CanvasWatch* watch = (CanvasWatch*)user_data;
    char item_uuid[KUA_ITEM_UUID_CAPACITY] = {0};
    char item_class[KUA_ITEM_CLASS_CAPACITY] = {0};
    char document_uuid[KUA_DOCUMENT_UUID_CAPACITY] = {0};
    char sheet_path[KUA_SHEET_PATH_CAPACITY] = {0};
    int32_t view_layer = 0;
    int32_t has_bounds = 0;
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;
    uint32_t candidate_count = 0;
    int32_t result;

    if (!watch || !watch->active || !g_host || editor_frame != watch->editor_frame || !event ||
        event->event_kind != KUA_UI_CANVAS_POINTER_MOVE) {
        return 0;
    }

    result = g_host->graphics->ui_canvas_query_unique_item_candidate(
        editor_frame, event->world_x, event->world_y, 0, item_uuid, (uint32_t)sizeof(item_uuid), item_class,
        (uint32_t)sizeof(item_class), document_uuid, (uint32_t)sizeof(document_uuid), sheet_path,
        (uint32_t)sizeof(sheet_path), &view_layer, &has_bounds, &left, &top, &right, &bottom, &candidate_count);

    if (result == 1) {
        report_unique_candidate(watch, item_uuid, item_class, document_uuid, sheet_path, view_layer, has_bounds, left,
                                top, right, bottom);
    } else if (result == 0) {
        /* The no-hit contract does not promise that any output buffer was written. */
        report_no_candidate(watch);
    } else if (result == 2) {
        /* Ambiguity writes only candidate_count; do not inspect the identity/bounds outputs. */
        report_ambiguous(watch, candidate_count);
    } else {
        /* Errors guarantee no output is modified; do not inspect any output. */
        report_query_error(watch, result);
    }

    /* This is an observational extension: leave normal KiCad mouse handling untouched. */
    return 0;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    CanvasWatch* watch;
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
        log_message(3, "canvas-candidate: maximum number of watched editor frames reached");
        return;
    }

    clear_watch(watch);
    watch->active = 1;
    watch->editor_kind = context->editor_kind;
    watch->editor_frame = frame_handle;
    watch->last_result = -99;

    watch->window_observer = g_host->windows->ui_window_observe(frame_handle, on_window_event, watch);
    if (watch->window_observer == 0) {
        clear_watch(watch);
        return;
    }

    watch->input_subscription = g_host->graphics->ui_canvas_input_subscribe(frame_handle, on_canvas_input, watch);
    if (watch->input_subscription == 0) {
        (void)g_host->windows->ui_window_unobserve(watch->window_observer);
        clear_watch(watch);
        return;
    }

    (void)snprintf(message, sizeof(message), "canvas-candidate: watching editor=%u frame=%llu",
                   (unsigned int)watch->editor_kind, (unsigned long long)watch->editor_frame);
    log_message(1, message);
}

static void on_editor_reset(uint32_t editor_kind)
{
    uint32_t index;

    for (index = 0; index < KUA_WATCH_LIMIT; ++index) {
        CanvasWatch* watch = &g_watches[index];
        if (watch->active && watch->editor_kind == editor_kind)
            stop_watch(watch);
    }
}

static void shutdown_extension(void)
{
    /* The host disables callbacks and removes frame-scoped subscriptions before shutdown. */
    memset(g_watches, 0, sizeof(g_watches));
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

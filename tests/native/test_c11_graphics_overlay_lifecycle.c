/*
 * Compile the real GAL overlay/view C sample and exercise its lifecycle and
 * drawing path against a deterministic fake KUA host.
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE 1
#define KUA_GRAPHICS_EXAMPLE_LAYER_ID 42
#define static
#include "../../examples/c/graphics-overlay-view/graphics_overlay_view.c"
#undef static

typedef enum CallKind
{
    CALL_OBSERVE = 1,
    CALL_UNOBSERVE,
    CALL_VIEWPORT,
    CALL_SCALE_READ,
    CALL_CENTER_READ,
    CALL_PIXEL_SIZE,
    CALL_TO_SCREEN,
    CALL_TO_WORLD,
    CALL_OVERLAY_CREATE,
    CALL_OVERLAY_CLEAR,
    CALL_OVERLAY_DESTROY,
    CALL_OVERLAY_STYLE,
    CALL_OVERLAY_LINE,
    CALL_OVERLAY_CIRCLE,
    CALL_OVERLAY_RECTANGLE,
    CALL_OVERLAY_SEGMENT,
    CALL_OVERLAY_ARC,
    CALL_OVERLAY_POLYGON,
    CALL_OVERLAY_POLYLINE,
    CALL_OVERLAY_TEXT,
    CALL_LAYER_VISIBLE,
    CALL_LAYER_DISPLAY_ONLY,
    CALL_FIT_BOUNDS,
    CALL_SCALE_SET,
    CALL_CENTER_SET,
    CALL_REFRESH
} CallKind;

static CallKind g_calls[256];
static size_t g_call_count;
static char g_logs[16][256];
static size_t g_log_count;
static KUA_UiWindowEventCallback g_observer_callbacks[16];
static void* g_observer_user_data[16];
static uint64_t g_observer_frames[16];
static size_t g_observer_count;
static uint64_t g_next_observer;
static uint64_t g_next_overlay;
static uint64_t g_last_overlay_created;
static uint64_t g_expected_frame;
static CallKind g_fail_call;
static int g_reject_observer;
static int g_fail_overlay_create;
static int g_invalid_viewport;
static int g_bad_arguments;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            (void)fprintf(stderr, "check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition);                      \
            return __LINE__;                                                                                           \
        }                                                                                                              \
    } while (0)

static void record_call(CallKind kind)
{
    if (g_call_count < sizeof(g_calls) / sizeof(g_calls[0]))
        g_calls[g_call_count++] = kind;
}

static int32_t result_for(CallKind kind)
{
    record_call(kind);
    return kind == g_fail_call ? -1 : 1;
}

static size_t count_calls(CallKind kind)
{
    size_t i;
    size_t count = 0;
    for (i = 0; i < g_call_count; ++i) {
        if (g_calls[i] == kind)
            ++count;
    }
    return count;
}

static int last_calls_are(CallKind first, CallKind second, CallKind third)
{
    return g_call_count >= 3 && g_calls[g_call_count - 3] == first &&
           g_calls[g_call_count - 2] == second && g_calls[g_call_count - 1] == third;
}

static size_t active_state_count(void)
{
    size_t i;
    size_t count = 0;
    for (i = 0; i < KUA_GRAPHICS_STATE_LIMIT; ++i) {
        if (g_states[i].active)
            ++count;
    }
    return count;
}

static int has_log(const char* fragment)
{
    size_t i;
    for (i = 0; i < g_log_count; ++i) {
        if (strstr(g_logs[i], fragment) != NULL)
            return 1;
    }
    return 0;
}

static void test_log(int32_t level, const char* message)
{
    (void)level;
    if (g_log_count < sizeof(g_logs) / sizeof(g_logs[0])) {
        (void)snprintf(g_logs[g_log_count], sizeof(g_logs[g_log_count]), "%s", message ? message : "");
        ++g_log_count;
    }
}

static uint64_t test_window_observe(uint64_t frame, KUA_UiWindowEventCallback callback, void* user_data)
{
    record_call(CALL_OBSERVE);
    if (frame == 0 || !callback || g_reject_observer)
        return 0;

    if (g_observer_count >= sizeof(g_observer_callbacks) / sizeof(g_observer_callbacks[0]))
        return 0;

    g_observer_frames[g_observer_count] = frame;
    g_observer_callbacks[g_observer_count] = callback;
    g_observer_user_data[g_observer_count] = user_data;
    ++g_observer_count;
    return g_next_observer++;
}

static int32_t test_window_unobserve(uint64_t observer)
{
    if (observer == 0)
        g_bad_arguments = 1;
    return result_for(CALL_UNOBSERVE);
}

static int32_t test_viewport(uint64_t frame, double* left, double* top, double* right, double* bottom)
{
    if (frame != g_expected_frame || !left || !top || !right || !bottom)
        g_bad_arguments = 1;
    *left = -12000.0;
    *top = -9000.0;
    *right = g_invalid_viewport ? -12000.0 : 12000.0;
    *bottom = 9000.0;
    return result_for(CALL_VIEWPORT);
}

static int32_t test_scale_read(uint64_t frame, double* scale)
{
    if (frame != g_expected_frame || !scale)
        g_bad_arguments = 1;
    *scale = 2.5;
    return result_for(CALL_SCALE_READ);
}

static int32_t test_center_read(uint64_t frame, double* x, double* y)
{
    if (frame != g_expected_frame || !x || !y)
        g_bad_arguments = 1;
    *x = 100.0;
    *y = 200.0;
    return result_for(CALL_CENTER_READ);
}

static int32_t test_pixel_size(uint64_t frame, int32_t* width, int32_t* height)
{
    if (frame != g_expected_frame || !width || !height)
        g_bad_arguments = 1;
    *width = 1200;
    *height = 900;
    return result_for(CALL_PIXEL_SIZE);
}

static int32_t test_to_screen(uint64_t frame, int32_t absolute, double world_x, double world_y,
                              double* screen_x, double* screen_y)
{
    if (frame != g_expected_frame || absolute != 1 || !screen_x || !screen_y ||
        world_x != 100.0 || world_y != 200.0)
        g_bad_arguments = 1;
    *screen_x = world_x;
    *screen_y = world_y;
    return result_for(CALL_TO_SCREEN);
}

static int32_t test_to_world(uint64_t frame, int32_t absolute, double screen_x, double screen_y,
                             double* world_x, double* world_y)
{
    if (frame != g_expected_frame || absolute != 1 || !world_x || !world_y ||
        screen_x != 100.0 || screen_y != 200.0)
        g_bad_arguments = 1;
    *world_x = screen_x;
    *world_y = screen_y;
    return result_for(CALL_TO_WORLD);
}

static uint64_t test_overlay_create(uint64_t frame)
{
    if (frame != g_expected_frame)
        g_bad_arguments = 1;
    record_call(CALL_OVERLAY_CREATE);
    if (g_fail_overlay_create)
        return 0;
    g_last_overlay_created = g_next_overlay++;
    return g_last_overlay_created;
}

static int32_t test_overlay_clear(uint64_t overlay)
{
    if (overlay == 0)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_CLEAR);
}

static int32_t test_overlay_destroy(uint64_t overlay)
{
    if (overlay == 0)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_DESTROY);
}

static int32_t test_overlay_style(uint64_t overlay, double stroke_r, double stroke_g, double stroke_b, double stroke_a,
                                  double fill_r, double fill_g, double fill_b, double fill_a, double line_width,
                                  int32_t stroke_enabled, int32_t fill_enabled)
{
    if (overlay != g_last_overlay_created || stroke_r != 0.10 || stroke_g != 0.72 || stroke_b != 0.92 ||
        stroke_a != 0.95 || fill_r != 0.08 || fill_g != 0.24 || fill_b != 0.42 || fill_a != 0.22 ||
        line_width <= 0.0 || stroke_enabled != 1 || fill_enabled != 1)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_STYLE);
}

static int32_t test_overlay_line(uint64_t overlay, double x1, double y1, double x2, double y2)
{
    if (overlay != g_last_overlay_created || x1 >= x2 || y1 != y2)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_LINE);
}

static int32_t test_overlay_circle(uint64_t overlay, double x, double y, double radius)
{
    if (overlay != g_last_overlay_created || x != -1400.0 || y != 200.0 || radius != 750.0)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_CIRCLE);
}

static int32_t test_overlay_rectangle(uint64_t overlay, double x1, double y1, double x2, double y2)
{
    if (overlay != g_last_overlay_created || x1 >= x2 || y1 >= y2)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_RECTANGLE);
}

static int32_t test_overlay_segment(uint64_t overlay, double x1, double y1, double x2, double y2, double width)
{
    if (overlay != g_last_overlay_created || x1 == x2 || y1 == y2 || width <= 0.0)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_SEGMENT);
}

static int32_t test_overlay_arc(uint64_t overlay, double center_x, double center_y, double radius,
                                double start_degrees, double end_degrees)
{
    if (overlay != g_last_overlay_created || center_x != 100.0 || center_y != 2450.0 || radius != 1125.0 || start_degrees != 15.0 || end_degrees != 225.0)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_ARC);
}

static int32_t test_overlay_polygon(uint64_t overlay, const double* xy_pairs, uint32_t point_count)
{
    if (overlay != g_last_overlay_created || !xy_pairs || point_count != 4)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_POLYGON);
}

static int32_t test_overlay_polyline(uint64_t overlay, const double* xy_pairs, uint32_t point_count)
{
    if (overlay != g_last_overlay_created || !xy_pairs || point_count != 5)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_POLYLINE);
}

static int32_t test_overlay_text(uint64_t overlay, const char* text, int32_t x, int32_t y, double angle,
                                 int32_t glyph_width, int32_t glyph_height)
{
    if (overlay != g_last_overlay_created || !text || strcmp(text, "KUA GAL overlay") != 0 ||
        x != 100 || y != 200 || angle != 0.0 || glyph_width <= 0 || glyph_height <= 0)
        g_bad_arguments = 1;
    return result_for(CALL_OVERLAY_TEXT);
}

static int32_t test_layer_visible(uint64_t frame, int32_t layer, int32_t visible)
{
    if (frame != g_expected_frame || layer != 42 || visible != 1)
        g_bad_arguments = 1;
    return result_for(CALL_LAYER_VISIBLE);
}

static int32_t test_layer_display_only(uint64_t frame, int32_t layer, int32_t display_only)
{
    if (frame != g_expected_frame || layer != 42 || display_only != 0)
        g_bad_arguments = 1;
    return result_for(CALL_LAYER_DISPLAY_ONLY);
}

static int32_t test_fit_bounds(uint64_t frame, double left, double top, double right, double bottom, double margin)
{
    if (frame != g_expected_frame || left != -12000.0 || top != -9000.0 || right != 12000.0 ||
        bottom != 9000.0 || margin != 0.02)
        g_bad_arguments = 1;
    return result_for(CALL_FIT_BOUNDS);
}

static int32_t test_scale_set(uint64_t frame, double scale)
{
    if (frame != g_expected_frame || scale != 2.5)
        g_bad_arguments = 1;
    return result_for(CALL_SCALE_SET);
}

static int32_t test_center_set(uint64_t frame, double x, double y)
{
    if (frame != g_expected_frame || x != 100.0 || y != 200.0)
        g_bad_arguments = 1;
    return result_for(CALL_CENTER_SET);
}

static int32_t test_refresh(uint64_t frame)
{
    if (frame != g_expected_frame)
        g_bad_arguments = 1;
    return result_for(CALL_REFRESH);
}

static void reset_harness(void)
{
    (void)memset(g_states, 0, sizeof(g_states));
    (void)memset(g_calls, 0, sizeof(g_calls));
    (void)memset(g_logs, 0, sizeof(g_logs));
    (void)memset(g_observer_callbacks, 0, sizeof(g_observer_callbacks));
    (void)memset(g_observer_user_data, 0, sizeof(g_observer_user_data));
    (void)memset(g_observer_frames, 0, sizeof(g_observer_frames));
    g_host = NULL;
    g_call_count = 0;
    g_log_count = 0;
    g_observer_count = 0;
    g_next_observer = UINT64_C(0x5000);
    g_next_overlay = UINT64_C(0x7000);
    g_last_overlay_created = 0;
    g_expected_frame = 0;
    g_fail_call = 0;
    g_reject_observer = 0;
    g_fail_overlay_create = 0;
    g_invalid_viewport = 0;
    g_bad_arguments = 0;
}

static void configure_host(KUA_HostApi* host, KUA_CoreApi* core, KUA_WindowsApi* windows,
                           KUA_GraphicsApi* graphics)
{
    (void)memset(host, 0, sizeof(*host));
    (void)memset(core, 0, sizeof(*core));
    (void)memset(windows, 0, sizeof(*windows));
    (void)memset(graphics, 0, sizeof(*graphics));

    core->log = test_log;
    windows->ui_window_observe = test_window_observe;
    windows->ui_window_unobserve = test_window_unobserve;

    graphics->overlay_create = test_overlay_create;
    graphics->overlay_clear = test_overlay_clear;
    graphics->overlay_destroy = test_overlay_destroy;
    graphics->overlay_set_style = test_overlay_style;
    graphics->overlay_line = test_overlay_line;
    graphics->overlay_circle = test_overlay_circle;
    graphics->overlay_rectangle = test_overlay_rectangle;
    graphics->overlay_segment = test_overlay_segment;
    graphics->overlay_arc = test_overlay_arc;
    graphics->overlay_polygon = test_overlay_polygon;
    graphics->overlay_polyline = test_overlay_polyline;
    graphics->overlay_bitmap_text = test_overlay_text;
    graphics->ui_view_to_world = test_to_world;
    graphics->ui_view_to_screen = test_to_screen;
    graphics->ui_view_get_scale = test_scale_read;
    graphics->ui_view_get_center = test_center_read;
    graphics->ui_view_get_screen_pixel_size = test_pixel_size;
    graphics->ui_view_get_viewport = test_viewport;
    graphics->ui_view_refresh = test_refresh;
    graphics->ui_view_set_layer_visible = test_layer_visible;
    graphics->ui_view_set_layer_display_only = test_layer_display_only;
    graphics->ui_view_set_scale = test_scale_set;
    graphics->ui_view_set_center = test_center_set;
    graphics->ui_view_fit_bounds = test_fit_bounds;

    host->abi_version = KUA_EXTENSION_ABI_V1;
    host->core = core;
    host->windows = windows;
    host->graphics = graphics;
}

static KUA_EditorContext editor_context(uint32_t editor_kind, uint64_t frame)
{
    KUA_EditorContext context = {0};
    context.editor_kind = editor_kind;
    context.editor_window = frame;
    return context;
}

int main(void)
{
    KUA_HostApi host;
    KUA_CoreApi core;
    KUA_WindowsApi windows;
    KUA_GraphicsApi graphics;
    KUA_EditorContext schematic;
    KUA_EditorContext pcb;
    KUA_EditorContext symbol_editor;
    KUA_UiWindowEventCallback pcb_destroy_callback;
    void* pcb_destroy_user_data;
    size_t calls_before;

    /* Initialization rejects an incompatible ABI and any missing required graphics callback. */
    reset_harness();
    configure_host(&host, &core, &windows, &graphics);
    host.abi_version = 99;
    CHECK(initialize(&host) == 0);
    CHECK(g_host == NULL);
    host.abi_version = KUA_EXTENSION_ABI_V1;
    graphics.overlay_arc = NULL;
    CHECK(initialize(&host) == 0);
    CHECK(g_host == NULL);
    graphics.overlay_arc = test_overlay_arc;
    CHECK(initialize(&host) == 1);
    CHECK(g_host == &host);

    schematic = editor_context(KUA_EDITOR_SCHEMATIC, UINT64_C(0x100));
    pcb = editor_context(KUA_EDITOR_PCB, UINT64_C(0x200));
    symbol_editor = editor_context(KUA_EDITOR_SYMBOL_EDITOR, UINT64_C(0x300));

    /* Non-primary frames are ignored; both primary editor kinds are supported. */
    on_editor_window_created(&symbol_editor);
    CHECK(g_observer_count == 0);
    g_expected_frame = schematic.editor_window;
    on_editor_window_created(&schematic);
    CHECK(active_state_count() == 1);
    CHECK(g_observer_count == 1);
    CHECK(count_calls(CALL_OVERLAY_CREATE) == 1);
    CHECK(count_calls(CALL_OVERLAY_ARC) == 1);
    CHECK(count_calls(CALL_OVERLAY_POLYGON) == 1);
    CHECK(count_calls(CALL_OVERLAY_POLYLINE) == 1);
    CHECK(count_calls(CALL_OVERLAY_TEXT) == 1);
    CHECK(count_calls(CALL_LAYER_VISIBLE) == 1);
    CHECK(count_calls(CALL_LAYER_DISPLAY_ONLY) == 1);
    CHECK(count_calls(CALL_FIT_BOUNDS) == 1);
    CHECK(count_calls(CALL_SCALE_SET) == 1);
    CHECK(count_calls(CALL_CENTER_SET) == 1);
    CHECK(count_calls(CALL_REFRESH) == 1);
    CHECK(has_log("graphics-overlay-view: editor=1"));
    CHECK(g_bad_arguments == 0);

    /* Duplicate notifications for the same frame cannot allocate a second state/overlay. */
    calls_before = g_call_count;
    on_editor_window_created(&schematic);
    CHECK(g_call_count == calls_before);
    CHECK(g_observer_count == 1);
    CHECK(active_state_count() == 1);

    /* Reset is isolated by editor kind and releases observer before overlay resources. */
    g_expected_frame = pcb.editor_window;
    on_editor_window_created(&pcb);
    CHECK(active_state_count() == 2);
    CHECK(g_observer_count == 2);
    CHECK(count_calls(CALL_OVERLAY_CREATE) == 2);
    calls_before = g_call_count;
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(active_state_count() == 1);
    CHECK(g_states[1].editor_frame == pcb.editor_window);
    CHECK(g_call_count == calls_before + 3);
    CHECK(last_calls_are(CALL_UNOBSERVE, CALL_OVERLAY_CLEAR, CALL_OVERLAY_DESTROY));
    CHECK(g_states[0].active == 0);
    calls_before = g_call_count;
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_call_count == calls_before);
    CHECK(g_bad_arguments == 0);

    /* DESTROYING invalidates local tokens only; the host owns native teardown. */
    pcb_destroy_callback = g_observer_callbacks[1];
    pcb_destroy_user_data = g_observer_user_data[1];
    calls_before = g_call_count;
    pcb_destroy_callback(pcb.editor_window + 1, KUA_UI_WINDOW_DESTROYING, pcb_destroy_user_data);
    CHECK(active_state_count() == 1);
    pcb_destroy_callback(pcb.editor_window, KUA_UI_WINDOW_SHOWN, pcb_destroy_user_data);
    CHECK(active_state_count() == 1);
    pcb_destroy_callback(pcb.editor_window, KUA_UI_WINDOW_DESTROYING, pcb_destroy_user_data);
    CHECK(active_state_count() == 0);
    CHECK(g_call_count == calls_before);
    shutdown_extension();
    CHECK(g_host == NULL);
    CHECK(active_state_count() == 0);

    /* A failed draw after overlay creation follows the same ordered cleanup path. */
    reset_harness();
    configure_host(&host, &core, &windows, &graphics);
    CHECK(initialize(&host) == 1);
    g_expected_frame = schematic.editor_window;
    g_fail_call = CALL_OVERLAY_ARC;
    on_editor_window_created(&schematic);
    CHECK(active_state_count() == 0);
    CHECK(count_calls(CALL_OVERLAY_ARC) == 1);
    CHECK(last_calls_are(CALL_UNOBSERVE, CALL_OVERLAY_CLEAR, CALL_OVERLAY_DESTROY));
    CHECK(has_log("could not complete the overlay/view demonstration"));
    CHECK(g_bad_arguments == 0);
    shutdown_extension();

    /* An observer refusal clears the slot without attempting any overlay operation. */
    reset_harness();
    configure_host(&host, &core, &windows, &graphics);
    CHECK(initialize(&host) == 1);
    g_reject_observer = 1;
    g_expected_frame = schematic.editor_window;
    on_editor_window_created(&schematic);
    CHECK(active_state_count() == 0);
    CHECK(count_calls(CALL_OBSERVE) == 1);
    CHECK(count_calls(CALL_OVERLAY_CREATE) == 0);
    CHECK(count_calls(CALL_UNOBSERVE) == 0);
    shutdown_extension();

    /* Overlay creation failure releases the observer but no nonexistent overlay. */
    reset_harness();
    configure_host(&host, &core, &windows, &graphics);
    CHECK(initialize(&host) == 1);
    g_fail_overlay_create = 1;
    g_expected_frame = schematic.editor_window;
    on_editor_window_created(&schematic);
    CHECK(active_state_count() == 0);
    CHECK(count_calls(CALL_OVERLAY_CREATE) == 1);
    CHECK(count_calls(CALL_UNOBSERVE) == 1);
    CHECK(count_calls(CALL_OVERLAY_CLEAR) == 0);
    CHECK(count_calls(CALL_OVERLAY_DESTROY) == 0);
    shutdown_extension();

    /* An invalid viewport is rejected before overlay allocation and still revokes the observer. */
    reset_harness();
    configure_host(&host, &core, &windows, &graphics);
    CHECK(initialize(&host) == 1);
    g_invalid_viewport = 1;
    g_expected_frame = schematic.editor_window;
    on_editor_window_created(&schematic);
    CHECK(active_state_count() == 0);
    CHECK(count_calls(CALL_VIEWPORT) == 1);
    CHECK(count_calls(CALL_OVERLAY_CREATE) == 0);
    CHECK(count_calls(CALL_UNOBSERVE) == 1);
    CHECK(count_calls(CALL_OVERLAY_CLEAR) == 0);
    CHECK(count_calls(CALL_OVERLAY_DESTROY) == 0);
    CHECK(g_bad_arguments == 0);
    shutdown_extension();
    return 0;
}

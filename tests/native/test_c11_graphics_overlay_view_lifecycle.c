/*
 * Compile the real GAL overlay/view C11 example into this harness and execute
 * its initialization, drawing, view restoration and cleanup callbacks against a fake
 * KUA host. No private source fragments are asserted.
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Include standard headers before exposing the sample's internal test seam. */
#define static
#include "../../examples/c/graphics-overlay-view/graphics_overlay_view.c"
#undef static

typedef enum CallKind
{
    CALL_LOG = 1,
    CALL_OBSERVE,
    CALL_UNOBSERVE,
    CALL_VIEWPORT,
    CALL_SCALE_GET,
    CALL_CENTER_GET,
    CALL_PIXEL_SIZE,
    CALL_TO_SCREEN,
    CALL_TO_WORLD,
    CALL_OVERLAY_CREATE,
    CALL_STYLE,
    CALL_LINE,
    CALL_CIRCLE,
    CALL_RECTANGLE,
    CALL_SEGMENT,
    CALL_ARC,
    CALL_POLYGON,
    CALL_POLYLINE,
    CALL_BITMAP_TEXT,
    CALL_FIT_BOUNDS,
    CALL_SCALE_SET,
    CALL_CENTER_SET,
    CALL_REFRESH,
    CALL_OVERLAY_CLEAR,
    CALL_OVERLAY_DESTROY,
    CALL_LAYER_VISIBLE,
    CALL_LAYER_DISPLAY_ONLY
} CallKind;

typedef struct RecordedCall
{
    CallKind kind;
    uint64_t first;
    uint64_t second;
    double x;
    double y;
} RecordedCall;

static const uint64_t kEditorFrame = UINT64_C(0x100);
static const uint64_t kSecondEditorFrame = UINT64_C(0x101);
static const uint64_t kOverlay = UINT64_C(0x900);
static const uint64_t kObserver = UINT64_C(0x500);

static RecordedCall g_calls[128];
static size_t g_call_count;
static size_t g_log_count;
static size_t g_overlay_create_count;
static size_t g_observe_count;
static int g_fail_call;
static KUA_UiWindowEventCallback g_observer_callback;
static void* g_observer_user_data;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            (void)fprintf(stderr, "check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition);                      \
            return __LINE__;                                                                                           \
        }                                                                                                              \
    } while (0)

static void record_call(CallKind kind, uint64_t first, uint64_t second, double x, double y)
{
    if (g_call_count < sizeof(g_calls) / sizeof(g_calls[0])) {
        g_calls[g_call_count].kind = kind;
        g_calls[g_call_count].first = first;
        g_calls[g_call_count].second = second;
        g_calls[g_call_count].x = x;
        g_calls[g_call_count].y = y;
        ++g_call_count;
    }
}

static size_t count_calls(CallKind kind)
{
    size_t i;
    size_t count = 0;

    for (i = 0; i < g_call_count; ++i) {
        if (g_calls[i].kind == kind)
            ++count;
    }

    return count;
}

static size_t find_call(CallKind kind, size_t start)
{
    size_t i;

    for (i = start; i < g_call_count; ++i) {
        if (g_calls[i].kind == kind)
            return i;
    }

    return SIZE_MAX;
}

static void test_log(int32_t level, const char* message)
{
    (void)level;
    (void)message;
    ++g_log_count;
    record_call(CALL_LOG, 0, 0, 0.0, 0.0);
}

static uint64_t test_window_observe(uint64_t editor_frame, KUA_UiWindowEventCallback callback, void* user_data)
{
    if (!callback || !user_data || (editor_frame != kEditorFrame && editor_frame != kSecondEditorFrame))
        return 0;

    ++g_observe_count;
    g_observer_callback = callback;
    g_observer_user_data = user_data;
    record_call(CALL_OBSERVE, editor_frame, 0, 0.0, 0.0);
    return kObserver;
}

static int32_t test_window_unobserve(uint64_t observer)
{
    record_call(CALL_UNOBSERVE, observer, 0, 0.0, 0.0);
    return observer == kObserver ? 1 : -1;
}

static int32_t test_viewport(uint64_t frame, double* left, double* top, double* right, double* bottom)
{
    if (frame == 0 || !left || !top || !right || !bottom)
        return -1;

    *left = -100.0;
    *top = -80.0;
    *right = 100.0;
    *bottom = 80.0;
    record_call(CALL_VIEWPORT, frame, 0, *left, *top);
    return 1;
}

static int32_t test_scale_get(uint64_t frame, double* scale)
{
    if (frame == 0 || !scale)
        return -1;

    *scale = 2.0;
    record_call(CALL_SCALE_GET, frame, 0, *scale, 0.0);
    return 1;
}

static int32_t test_center_get(uint64_t frame, double* center_x, double* center_y)
{
    if (frame == 0 || !center_x || !center_y)
        return -1;

    *center_x = 30.0;
    *center_y = 40.0;
    record_call(CALL_CENTER_GET, frame, 0, *center_x, *center_y);
    return 1;
}

static int32_t test_pixel_size(uint64_t frame, int32_t* width, int32_t* height)
{
    if (frame == 0 || !width || !height)
        return -1;

    *width = 800;
    *height = 600;
    record_call(CALL_PIXEL_SIZE, frame, 0, (double)*width, (double)*height);
    return 1;
}

static int32_t test_to_screen(uint64_t frame, int32_t absolute, double world_x, double world_y, double* screen_x,
                              double* screen_y)
{
    if (frame == 0 || absolute != 1 || !screen_x || !screen_y)
        return -1;

    *screen_x = world_x * 2.0 + 5.0;
    *screen_y = world_y * 2.0 - 7.0;
    record_call(CALL_TO_SCREEN, frame, (uint64_t)absolute, world_x, world_y);
    return 1;
}

static int32_t test_to_world(uint64_t frame, int32_t absolute, double screen_x, double screen_y, double* world_x,
                             double* world_y)
{
    if (frame == 0 || absolute != 1 || !world_x || !world_y)
        return -1;

    *world_x = (screen_x - 5.0) / 2.0;
    *world_y = (screen_y + 7.0) / 2.0;
    record_call(CALL_TO_WORLD, frame, (uint64_t)absolute, screen_x, screen_y);
    return 1;
}

static uint64_t test_overlay_create(uint64_t frame)
{
    if (frame == 0)
        return 0;

    ++g_overlay_create_count;
    record_call(CALL_OVERLAY_CREATE, frame, kOverlay, 0.0, 0.0);
    return kOverlay;
}

static int32_t test_overlay_destroy(uint64_t overlay)
{
    record_call(CALL_OVERLAY_DESTROY, overlay, 0, 0.0, 0.0);
    return overlay == kOverlay ? 1 : -1;
}

static int32_t test_overlay_clear(uint64_t overlay)
{
    record_call(CALL_OVERLAY_CLEAR, overlay, 0, 0.0, 0.0);
    return overlay == kOverlay ? 1 : -1;
}

static int32_t test_style(uint64_t overlay, double stroke_r, double stroke_g, double stroke_b, double stroke_a,
                          double fill_r, double fill_g, double fill_b, double fill_a, double line_width,
                          int32_t stroke_enabled, int32_t fill_enabled)
{
    (void)stroke_r;
    (void)stroke_g;
    (void)stroke_b;
    (void)stroke_a;
    (void)fill_r;
    (void)fill_g;
    (void)fill_b;
    (void)fill_a;
    (void)line_width;
    (void)stroke_enabled;
    (void)fill_enabled;
    record_call(CALL_STYLE, overlay, 0, line_width, 0.0);
    return overlay == kOverlay && g_fail_call != CALL_STYLE ? 1 : -1;
}

static int32_t test_line(uint64_t overlay, double x1, double y1, double x2, double y2)
{
    (void)x2;
    (void)y2;
    record_call(CALL_LINE, overlay, 0, x1, y1);
    return overlay == kOverlay && g_fail_call != CALL_LINE ? 1 : -1;
}

static int32_t test_circle(uint64_t overlay, double cx, double cy, double radius)
{
    (void)radius;
    record_call(CALL_CIRCLE, overlay, 0, cx, cy);
    return overlay == kOverlay && g_fail_call != CALL_CIRCLE ? 1 : -1;
}

static int32_t test_rectangle(uint64_t overlay, double x1, double y1, double x2, double y2)
{
    (void)x2;
    (void)y2;
    record_call(CALL_RECTANGLE, overlay, 0, x1, y1);
    return overlay == kOverlay && g_fail_call != CALL_RECTANGLE ? 1 : -1;
}

static int32_t test_segment(uint64_t overlay, double x1, double y1, double x2, double y2, double width)
{
    (void)x2;
    (void)y2;
    record_call(CALL_SEGMENT, overlay, 0, x1, y1);
    return overlay == kOverlay && width >= 0.0 && g_fail_call != CALL_SEGMENT ? 1 : -1;
}

static int32_t test_arc(uint64_t overlay, double center_x, double center_y, double radius, double start_degrees,
                        double end_degrees)
{
    (void)start_degrees;
    (void)end_degrees;
    record_call(CALL_ARC, overlay, 0, center_x, center_y);
    return overlay == kOverlay && radius >= 0.0 && g_fail_call != CALL_ARC ? 1 : -1;
}

static int32_t test_polygon(uint64_t overlay, const double* xy_pairs, uint32_t point_count)
{
    record_call(CALL_POLYGON, overlay, point_count, 0.0, 0.0);
    return overlay == kOverlay && xy_pairs && point_count >= 3 && g_fail_call != CALL_POLYGON ? 1 : -1;
}

static int32_t test_polyline(uint64_t overlay, const double* xy_pairs, uint32_t point_count)
{
    record_call(CALL_POLYLINE, overlay, point_count, 0.0, 0.0);
    return overlay == kOverlay && xy_pairs && point_count >= 2 && g_fail_call != CALL_POLYLINE ? 1 : -1;
}

static int32_t test_bitmap_text(uint64_t overlay, const char* text, int32_t x, int32_t y, double angle_degrees,
                                int32_t glyph_width, int32_t glyph_height)
{
    (void)x;
    (void)y;
    (void)angle_degrees;
    record_call(CALL_BITMAP_TEXT, overlay, 0, (double)glyph_width, (double)glyph_height);
    return overlay == kOverlay && text && glyph_width > 0 && glyph_height > 0 && g_fail_call != CALL_BITMAP_TEXT ? 1
                                                                                                                 : -1;
}

static int32_t test_layer_visible(uint64_t frame, int32_t layer, int32_t visible)
{
    record_call(CALL_LAYER_VISIBLE, frame, (uint64_t)(uint32_t)layer, (double)visible, 0.0);
    return 1;
}

static int32_t test_layer_display_only(uint64_t frame, int32_t layer, int32_t display_only)
{
    record_call(CALL_LAYER_DISPLAY_ONLY, frame, (uint64_t)(uint32_t)layer, (double)display_only, 0.0);
    return 1;
}

static int32_t test_fit_bounds(uint64_t frame, double left, double top, double right, double bottom, double margin)
{
    (void)right;
    (void)bottom;
    record_call(CALL_FIT_BOUNDS, frame, 0, left, top);
    return frame != 0 && margin >= 0.0 && margin < 0.5 && g_fail_call != CALL_FIT_BOUNDS ? 1 : -1;
}

static int32_t test_scale_set(uint64_t frame, double scale)
{
    record_call(CALL_SCALE_SET, frame, 0, scale, 0.0);
    return frame != 0 && scale > 0.0 && g_fail_call != CALL_SCALE_SET ? 1 : -1;
}

static int32_t test_center_set(uint64_t frame, double center_x, double center_y)
{
    record_call(CALL_CENTER_SET, frame, 0, center_x, center_y);
    return frame != 0 && g_fail_call != CALL_CENTER_SET ? 1 : -1;
}

static int32_t test_refresh(uint64_t frame)
{
    record_call(CALL_REFRESH, frame, 0, 0.0, 0.0);
    return frame != 0 && g_fail_call != CALL_REFRESH ? 1 : -1;
}

static void reset_harness(void)
{
    (void)memset(g_calls, 0, sizeof(g_calls));
    (void)memset(g_states, 0, sizeof(g_states));
    g_call_count = 0;
    g_log_count = 0;
    g_overlay_create_count = 0;
    g_observe_count = 0;
    g_fail_call = 0;
    g_observer_callback = NULL;
    g_observer_user_data = NULL;
    g_host = NULL;
}

static void configure_host(KUA_HostApi* host, KUA_CoreApi* core, KUA_WindowsApi* windows, KUA_GraphicsApi* graphics)
{
    (void)memset(host, 0, sizeof(*host));
    (void)memset(core, 0, sizeof(*core));
    (void)memset(windows, 0, sizeof(*windows));
    (void)memset(graphics, 0, sizeof(*graphics));

    core->log = test_log;
    windows->ui_window_observe = test_window_observe;
    windows->ui_window_unobserve = test_window_unobserve;

    graphics->overlay_create = test_overlay_create;
    graphics->overlay_destroy = test_overlay_destroy;
    graphics->overlay_clear = test_overlay_clear;
    graphics->overlay_set_style = test_style;
    graphics->overlay_line = test_line;
    graphics->overlay_circle = test_circle;
    graphics->overlay_rectangle = test_rectangle;
    graphics->overlay_segment = test_segment;
    graphics->overlay_arc = test_arc;
    graphics->overlay_polygon = test_polygon;
    graphics->overlay_polyline = test_polyline;
    graphics->overlay_bitmap_text = test_bitmap_text;
    graphics->ui_view_to_world = test_to_world;
    graphics->ui_view_to_screen = test_to_screen;
    graphics->ui_view_get_scale = test_scale_get;
    graphics->ui_view_get_center = test_center_get;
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

int main(void)
{
    KUA_HostApi host;
    KUA_HostApi incomplete_host;
    KUA_CoreApi core;
    KUA_WindowsApi windows;
    KUA_GraphicsApi graphics;
    KUA_GraphicsApi incomplete_graphics;
    KUA_EditorContext context = {0};
    size_t cleanup_start;
    size_t fit_index;
    size_t scale_index;
    size_t center_index;
    size_t refresh_index;
    size_t calls_before_destroy;

    reset_harness();
    configure_host(&host, &core, &windows, &graphics);

    /* Missing required operations must reject initialization without caching the host. */
    incomplete_graphics = graphics;
    incomplete_graphics.overlay_create = NULL;
    incomplete_host = host;
    incomplete_host.graphics = &incomplete_graphics;
    CHECK(initialize(&incomplete_host) == 0);
    CHECK(g_host == NULL);

    CHECK(initialize(&host) == 1);
    CHECK(g_host == &host);

    /* Non-primary editor contexts and empty frame handles are ignored. */
    context.editor_kind = KUA_EDITOR_SYMBOL_EDITOR;
    context.editor_window = kEditorFrame;
    on_editor_window_created(&context);
    CHECK(g_call_count == 0);
    context.editor_kind = KUA_EDITOR_SCHEMATIC;
    context.editor_window = 0;
    on_editor_window_created(&context);
    CHECK(g_call_count == 0);

    /* A real example callback samples/transforms the view and draws every primitive. */
    context.editor_window = kEditorFrame;
    on_editor_window_created(&context);
    CHECK(g_observe_count == 1);
    CHECK(g_overlay_create_count == 1);
    CHECK(g_states[0].active == 1);
    CHECK(g_states[0].editor_frame == kEditorFrame);
    CHECK(g_states[0].overlay == kOverlay);
    CHECK(count_calls(CALL_VIEWPORT) == 1);
    CHECK(count_calls(CALL_SCALE_GET) == 1);
    CHECK(count_calls(CALL_CENTER_GET) == 1);
    CHECK(count_calls(CALL_PIXEL_SIZE) == 1);
    CHECK(count_calls(CALL_TO_SCREEN) == 1);
    CHECK(count_calls(CALL_TO_WORLD) == 1);
    CHECK(count_calls(CALL_STYLE) == 1);
    CHECK(count_calls(CALL_LINE) == 1);
    CHECK(count_calls(CALL_CIRCLE) == 1);
    CHECK(count_calls(CALL_RECTANGLE) == 1);
    CHECK(count_calls(CALL_SEGMENT) == 1);
    CHECK(count_calls(CALL_ARC) == 1);
    CHECK(count_calls(CALL_POLYGON) == 1);
    CHECK(count_calls(CALL_POLYLINE) == 1);
    CHECK(count_calls(CALL_BITMAP_TEXT) == 1);
    CHECK(count_calls(CALL_FIT_BOUNDS) == 1);
    CHECK(count_calls(CALL_SCALE_SET) == 1);
    CHECK(count_calls(CALL_CENTER_SET) == 1);
    CHECK(count_calls(CALL_REFRESH) == 1);
#if KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE
    CHECK(count_calls(CALL_LAYER_VISIBLE) == 1);
    CHECK(count_calls(CALL_LAYER_DISPLAY_ONLY) == 1);
    {
        const size_t visible_index = find_call(CALL_LAYER_VISIBLE, 0);
        const size_t display_only_index = find_call(CALL_LAYER_DISPLAY_ONLY, 0);
        CHECK(g_calls[visible_index].first == kEditorFrame);
        CHECK(g_calls[visible_index].second == (uint64_t)(uint32_t)KUA_GRAPHICS_EXAMPLE_LAYER_ID);
        CHECK(g_calls[visible_index].x == 1.0);
        CHECK(g_calls[display_only_index].first == kEditorFrame);
        CHECK(g_calls[display_only_index].second == (uint64_t)(uint32_t)KUA_GRAPHICS_EXAMPLE_LAYER_ID);
        CHECK(g_calls[display_only_index].x == 0.0);
    }
#else
    CHECK(count_calls(CALL_LAYER_VISIBLE) == 0);
    CHECK(count_calls(CALL_LAYER_DISPLAY_ONLY) == 0);
#endif
    fit_index = find_call(CALL_FIT_BOUNDS, 0);
    scale_index = find_call(CALL_SCALE_SET, 0);
    center_index = find_call(CALL_CENTER_SET, 0);
    refresh_index = find_call(CALL_REFRESH, 0);
    CHECK(fit_index < scale_index && scale_index < center_index && center_index < refresh_index);
    CHECK(g_calls[find_call(CALL_TO_WORLD, 0)].x == g_calls[find_call(CALL_TO_SCREEN, 0)].x * 2.0 + 5.0);
    CHECK(g_calls[find_call(CALL_TO_WORLD, 0)].y == g_calls[find_call(CALL_TO_SCREEN, 0)].y * 2.0 - 7.0);

    /* Duplicate notifications for an already active frame must not duplicate resources. */
    on_editor_window_created(&context);
    CHECK(g_observe_count == 1);
    CHECK(g_overlay_create_count == 1);
    CHECK(count_calls(CALL_OBSERVE) == 1);

    /* A normal reset removes the observer, clears the overlay and destroys it in order. */
    cleanup_start = g_call_count;
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_states[0].active == 0);
    CHECK(g_states[0].editor_frame == 0);
    CHECK(find_call(CALL_UNOBSERVE, cleanup_start) < find_call(CALL_OVERLAY_CLEAR, cleanup_start));
    CHECK(find_call(CALL_OVERLAY_CLEAR, cleanup_start) < find_call(CALL_OVERLAY_DESTROY, cleanup_start));

    /* Frame DESTROYING only invalidates local tokens; the host owns native teardown. */
    context.editor_kind = KUA_EDITOR_PCB;
    context.editor_window = kSecondEditorFrame;
    on_editor_window_created(&context);
    CHECK(g_states[0].active == 1);
    CHECK(g_observer_callback != NULL);
    CHECK(g_observer_user_data == &g_states[0]);
    calls_before_destroy = g_call_count;
    g_observer_callback(kSecondEditorFrame, KUA_UI_WINDOW_DESTROYING, g_observer_user_data);
    CHECK(g_call_count == calls_before_destroy);
    CHECK(g_states[0].active == 0);
    CHECK(g_states[0].editor_frame == 0);

    /* A drawing failure after overlay creation follows the same cleanup path. */
    context.editor_kind = KUA_EDITOR_SCHEMATIC;
    context.editor_window = kEditorFrame;
    g_fail_call = CALL_LINE;
    cleanup_start = g_call_count;
    on_editor_window_created(&context);
    CHECK(g_states[0].active == 0);
    CHECK(find_call(CALL_UNOBSERVE, cleanup_start) < find_call(CALL_OVERLAY_CLEAR, cleanup_start));
    CHECK(find_call(CALL_OVERLAY_CLEAR, cleanup_start) < find_call(CALL_OVERLAY_DESTROY, cleanup_start));
    CHECK(count_calls(CALL_LINE) >= 3);
    g_fail_call = 0;

    /* Final shutdown drops extension bookkeeping without calling the revoked UI API. */
    context.editor_kind = KUA_EDITOR_PCB;
    context.editor_window = kSecondEditorFrame;
    on_editor_window_created(&context);
    CHECK(g_states[0].active == 1);
    calls_before_destroy = g_call_count;
    shutdown_extension();
    CHECK(g_call_count == calls_before_destroy);
    CHECK(g_host == NULL);
    CHECK(g_states[0].active == 0);
    CHECK(g_states[0].editor_frame == 0);
    return 0;
}

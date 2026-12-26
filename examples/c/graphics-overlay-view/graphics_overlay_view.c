/**
 * @page example_c_graphics_overlay_view C11 GAL overlay and view
 *
 * @brief Draw transient GAL geometry and inspect editor view transforms.
 * 
 * The extension creates a view overlay, draws lines, circles and rectangles,
 * and reads or changes camera position, scale and layer visibility. It runs
 * in primary Eeschema and PCB Editor contexts and restores the original
 * camera state after the demonstration.
 * 
 * Overlay and view handles are editor-scoped and GUI-thread-only. The sample
 * changes no schematic or board objects and adds nothing to undo history.
 * 
 * @see KUA_GraphicsApi
 * @see KUA_HostApi::graphics
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_GRAPHICS_STATE_LIMIT 8u

#ifndef KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE
#define KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE 0
#endif

#ifndef KUA_GRAPHICS_EXAMPLE_LAYER_ID
#define KUA_GRAPHICS_EXAMPLE_LAYER_ID 0
#endif

typedef struct GraphicsState
{
    int active;
    uint32_t editor_kind;
    uint64_t editor_frame;
    uint64_t overlay;
    uint64_t window_observer;
} GraphicsState;

static const KUA_HostApi* g_host;
static GraphicsState g_states[KUA_GRAPHICS_STATE_LIMIT];

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void clear_state(GraphicsState* state)
{
    if (state)
        memset(state, 0, sizeof(*state));
}

static GraphicsState* allocate_state(void)
{
    uint32_t index;

    for (index = 0; index < KUA_GRAPHICS_STATE_LIMIT; ++index) {
        if (!g_states[index].active && g_states[index].editor_frame == 0)
            return &g_states[index];
    }

    return NULL;
}

static int draw_overlay_demo(GraphicsState* state)
{
    const KUA_GraphicsApi* graphics;
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;
    double scale = 0.0;
    double center_x = 0.0;
    double center_y = 0.0;
    double screen_x = 0.0;
    double screen_y = 0.0;
    double roundtrip_x = 0.0;
    double roundtrip_y = 0.0;
    double horizontal_span;
    double vertical_span;
    double unit;
    double stroke_width;
    int32_t pixel_width = 0;
    int32_t pixel_height = 0;
    int32_t text_x;
    int32_t text_y;
    int32_t glyph_size;
    double polygon[8];
    double polyline[10];
    char message[192];

    if (!g_host || !state || !state->active || state->editor_frame == 0)
        return 0;

    graphics = g_host->graphics;
    if (!graphics || graphics->ui_view_get_viewport(state->editor_frame, &left, &top, &right, &bottom) != 1 ||
        graphics->ui_view_get_scale(state->editor_frame, &scale) != 1 ||
        graphics->ui_view_get_center(state->editor_frame, &center_x, &center_y) != 1 ||
        graphics->ui_view_get_screen_pixel_size(state->editor_frame, &pixel_width, &pixel_height) != 1 ||
        pixel_width <= 0 || pixel_height <= 0)
        return 0;

    horizontal_span = right - left;
    vertical_span = bottom - top;
    if (horizontal_span <= 0.0 || vertical_span <= 0.0 || center_x < (double)INT32_MIN ||
        center_x > (double)INT32_MAX || center_y < (double)INT32_MIN || center_y > (double)INT32_MAX)
        return 0;

    unit = (horizontal_span < vertical_span ? horizontal_span : vertical_span) / 24.0;
    if (unit <= 0.0 || unit > (double)INT32_MAX / 2.0)
        return 0;

    if (graphics->ui_view_to_screen(state->editor_frame, 1, center_x, center_y, &screen_x, &screen_y) != 1 ||
        graphics->ui_view_to_world(state->editor_frame, 1, screen_x, screen_y, &roundtrip_x, &roundtrip_y) != 1)
        return 0;

    state->overlay = graphics->overlay_create(state->editor_frame);
    if (state->overlay == 0)
        return 0;

    stroke_width = unit / 12.0;
    if (graphics->overlay_set_style(state->overlay, 0.10, 0.72, 0.92, 0.95, 0.08, 0.24, 0.42, 0.22, stroke_width, 1,
                                    1) != 1)
        return 0;

    if (graphics->overlay_line(state->overlay, center_x - 4.0 * unit, center_y - 3.0 * unit, center_x + 4.0 * unit,
                               center_y - 3.0 * unit) != 1 ||
        graphics->overlay_circle(state->overlay, center_x - 2.0 * unit, center_y, unit) != 1 ||
        graphics->overlay_rectangle(state->overlay, center_x + unit, center_y - unit, center_x + 3.0 * unit,
                                    center_y + unit) != 1 ||
        graphics->overlay_segment(state->overlay, center_x + 2.0 * unit, center_y + 3.0 * unit, center_x + 4.0 * unit,
                                  center_y + 5.0 * unit, stroke_width * 2.0) != 1 ||
        graphics->overlay_arc(state->overlay, center_x, center_y + 3.0 * unit, 1.5 * unit, 15.0, 225.0) != 1)
        return 0;

    polygon[0] = center_x - 2.0 * unit;
    polygon[1] = center_y + 3.0 * unit;
    polygon[2] = center_x;
    polygon[3] = center_y + 5.0 * unit;
    polygon[4] = center_x + 2.0 * unit;
    polygon[5] = center_y + 3.0 * unit;
    polygon[6] = center_x;
    polygon[7] = center_y + 2.0 * unit;

    polyline[0] = center_x - 4.0 * unit;
    polyline[1] = center_y + 7.0 * unit;
    polyline[2] = center_x - 2.0 * unit;
    polyline[3] = center_y + 6.0 * unit;
    polyline[4] = center_x;
    polyline[5] = center_y + 7.0 * unit;
    polyline[6] = center_x + 2.0 * unit;
    polyline[7] = center_y + 6.0 * unit;
    polyline[8] = center_x + 4.0 * unit;
    polyline[9] = center_y + 7.0 * unit;

    if (graphics->overlay_polygon(state->overlay, polygon, 4) != 1 ||
        graphics->overlay_polyline(state->overlay, polyline, 5) != 1)
        return 0;

    text_x = (int32_t)center_x;
    text_y = (int32_t)center_y;
    glyph_size = (int32_t)(unit / 3.0);
    if (glyph_size < 1)
        glyph_size = 1;

    if (graphics->overlay_bitmap_text(state->overlay, "KUA GAL overlay", text_x, text_y, 0.0, glyph_size, glyph_size) !=
        1)
        return 0;

    if (KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE &&
        (graphics->ui_view_set_layer_visible(state->editor_frame, KUA_GRAPHICS_EXAMPLE_LAYER_ID, 1) != 1 ||
         graphics->ui_view_set_layer_display_only(state->editor_frame, KUA_GRAPHICS_EXAMPLE_LAYER_ID, 0) != 1))
        return 0;

    /*
     * Exercise the native setters/fit call, then restore the camera values
     * sampled above. KiCad still applies its native min/max and boundary clamps.
     */
    if (graphics->ui_view_fit_bounds(state->editor_frame, left, top, right, bottom, 0.02) != 1 ||
        graphics->ui_view_set_scale(state->editor_frame, scale) != 1 ||
        graphics->ui_view_set_center(state->editor_frame, center_x, center_y) != 1 ||
        graphics->ui_view_refresh(state->editor_frame) != 1)
        return 0;

    (void)snprintf(message, sizeof(message),
                   "graphics-overlay-view: editor=%u pixels=%dx%d scale=%.6f center=(%.3f,%.3f) "
                   "roundtrip=(%.3f,%.3f)",
                   (unsigned int)state->editor_kind, (int)pixel_width, (int)pixel_height, scale, center_x, center_y,
                   roundtrip_x, roundtrip_y);
    log_message(1, message);
    return 1;
}

static void stop_state(GraphicsState* state)
{
    if (!state)
        return;

    if (g_host && state->window_observer != 0 && g_host->windows && g_host->windows->ui_window_unobserve)
        (void)g_host->windows->ui_window_unobserve(state->window_observer);

    if (g_host && state->overlay != 0 && g_host->graphics) {
        if (g_host->graphics->overlay_clear)
            (void)g_host->graphics->overlay_clear(state->overlay);
        if (g_host->graphics->overlay_destroy)
            (void)g_host->graphics->overlay_destroy(state->overlay);
    }

    clear_state(state);
}

static void on_window_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    GraphicsState* state = (GraphicsState*)user_data;

    if (!state || !state->active || event_kind != KUA_UI_WINDOW_DESTROYING || window != state->editor_frame)
        return;

    /* Frame-scoped overlay/observer handles are revoked by the host at destruction. */
    clear_state(state);
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->windows ||
        !host->windows->ui_window_observe || !host->windows->ui_window_unobserve || !host->graphics ||
        !host->graphics->overlay_create || !host->graphics->overlay_destroy || !host->graphics->overlay_clear ||
        !host->graphics->overlay_set_style || !host->graphics->overlay_line || !host->graphics->overlay_circle ||
        !host->graphics->overlay_rectangle || !host->graphics->overlay_segment || !host->graphics->overlay_arc ||
        !host->graphics->overlay_polygon || !host->graphics->overlay_polyline || !host->graphics->overlay_bitmap_text ||
        !host->graphics->ui_view_to_world || !host->graphics->ui_view_to_screen || !host->graphics->ui_view_get_scale ||
        !host->graphics->ui_view_get_center || !host->graphics->ui_view_get_screen_pixel_size ||
        !host->graphics->ui_view_get_viewport || !host->graphics->ui_view_refresh ||
        !host->graphics->ui_view_set_layer_visible || !host->graphics->ui_view_set_layer_display_only ||
        !host->graphics->ui_view_set_scale || !host->graphics->ui_view_set_center ||
        !host->graphics->ui_view_fit_bounds)
        return 0;

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    GraphicsState* state;
    uint64_t frame;

    if (!g_host || !context || (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return;

    frame = context->editor_window;
    if (frame == 0)
        return;

    {
        uint32_t index;
        for (index = 0; index < KUA_GRAPHICS_STATE_LIMIT; ++index) {
            if (g_states[index].active && g_states[index].editor_frame == frame)
                return;
        }
    }

    state = allocate_state();
    if (!state) {
        log_message(3, "graphics-overlay-view: maximum number of watched editor frames reached");
        return;
    }

    clear_state(state);
    state->active = 1;
    state->editor_kind = context->editor_kind;
    state->editor_frame = frame;

    state->window_observer = g_host->windows->ui_window_observe(frame, on_window_event, state);
    if (state->window_observer == 0) {
        clear_state(state);
        return;
    }

    if (!draw_overlay_demo(state)) {
        log_message(2, "graphics-overlay-view: could not complete the overlay/view demonstration");
        stop_state(state);
        return;
    }
}

static void on_editor_reset(uint32_t editor_kind)
{
    uint32_t index;

    for (index = 0; index < KUA_GRAPHICS_STATE_LIMIT; ++index) {
        GraphicsState* state = &g_states[index];
        if (state->active && state->editor_kind == editor_kind)
            stop_state(state);
    }
}

static void shutdown_extension(void)
{
    /* The host revokes frame-scoped overlays and observers before extension shutdown. */
    memset(g_states, 0, sizeof(g_states));
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

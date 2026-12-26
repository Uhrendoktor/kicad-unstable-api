/**
 * @page example_c_graphics_overlay_view C11 GAL overlay and view example
 *
 * # C11 GAL overlay and view example
 *
 * This C11 extension runs in primary Eeschema and PCB Editor windows. It reads
 * the active GAL viewport, scale, center and canvas pixel size; round-trips the
 * viewport center through the screen/world transforms; creates a transient GAL
 * overlay; and draws a small set of native GAL primitives.
 *
 * The example exercises all overlay operations, including style, line, circle,
 * rectangle, explicit-width segment, arc, polygon, polyline and bitmap text. It
 * also demonstrates viewport fitting, scale/center restoration, explicit canvas
 * refresh, and frame-scoped overlay cleanup. The initial viewport bounds and
 * camera values are sampled before fitting; the original scale and center are
 * then restored through the native setters.
 *
 * The layer visibility/display-only calls are intentionally opt-in because the
 * ABI accepts a native GAL layer ID and does not expose a matching getter to
 * snapshot and restore an arbitrary layer's prior state. To exercise those two
 * setters, configure the project with a layer ID for the exact KiCad build:
 *
 * ~~~~sh
 * cmake -S examples/c/graphics-overlay-view -B build/graphics-overlay-view \
 *   -DKUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE=ON \
 *   -DKUA_GRAPHICS_EXAMPLE_LAYER_ID=123
 * cmake --build build/graphics-overlay-view --config Release --parallel
 * ~~~~
 *
 * Replace 123 with a valid native GAL layer ID from the KiCad build under test.
 * That opt-in requests the selected layer to be visible and in normal display
 * mode. It does not claim that a numeric layer ID is portable across KiCad
 * versions or editor builds. Leave the option off for the default drawing-only
 * sample.
 *
 * ## Lifetime and ownership
 *
 * The extension stores only a borrowed KUA editor-window handle, the returned
 * opaque overlay handle and a window-observer token. It does not retain KiCad,
 * GAL, canvas or wxWidgets pointers. It clears and destroys the overlay during
 * editor reset. When the editor root starts destruction, the callback only
 * forgets the frame-scoped handles; the host revokes the underlying resources as
 * part of native window teardown. The extension shutdown callback does not call
 * UI APIs after the host has disabled normal callbacks.
 *
 * The drawing is centered on the current viewport and is intended as a visible
 * API demonstration, not an interactive drawing tool. It does not change the
 * document, selection, active tool or undo history.
 *
 * ## Build
 *
 * From the repository root, the standalone target is `kua_graphics_overlay_view_example`:
 *
 * ~~~~sh
 * cmake -S examples/c/graphics-overlay-view -B build/graphics-overlay-view \
 *   -DCMAKE_BUILD_TYPE=Release
 * cmake --build build/graphics-overlay-view --config Release --parallel
 * ~~~~
 *
 * The generated module and matching manifest are placed under
 * build/graphics-overlay-view/native/extensions/. The same C source is
 * compiled as part of the top-level C11 example build and the cross-platform
 * adapter/ABI test matrix.
 *
 * Install the generated module and manifest beside the matching KUA proxy in a
 * disposable KiCad installation built from the same source revision. The
 * example requires ABI v1 hosts that expose the complete Graphics capability
 * table.
 *
 * ## Scope
 *
 * This sample demonstrates existing overlay and view operations only. It does
 * not add exact visible/topmost item hit-testing, native action/tool dispatch,
 * cross-probe/highlight, sheet navigation, document mutation or undoable move
 * semantics. The geometric candidate API remains a separate, weaker contract.
 *
 * @example examples/c/graphics-overlay-view/graphics_overlay_view.c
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

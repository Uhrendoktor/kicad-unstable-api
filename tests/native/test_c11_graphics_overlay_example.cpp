#include <kicad_unstable_api/plugin_metadata.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi);

namespace
{
constexpr uint64_t kEditorFrame = UINT64_C(0x100);
constexpr uint64_t kObserverToken = UINT64_C(0x200);
constexpr uint64_t kOverlayHandle = UINT64_C(0x300);
constexpr int32_t kExampleLayer = 42;

std::vector<std::string> g_calls;
KUA_UiWindowEventCallback g_window_callback = nullptr;
void* g_window_callback_data = nullptr;
bool g_bad_call = false;
bool g_fail_style = false;

#define CHECK(condition)                                                                                                \
    do {                                                                                                                \
        if (!(condition)) {                                                                                             \
            std::fprintf(stderr, "check failed at %s:%d: %s\\n", __FILE__, __LINE__, #condition);                      \
            return __LINE__;                                                                                            \
        }                                                                                                               \
    } while (false)

void record(const char* name) { g_calls.emplace_back(name); }

bool near(double actual, double expected)
{
    return std::fabs(actual - expected) < 1e-9;
}

void expect(bool condition)
{
    if (!condition)
        g_bad_call = true;
}

size_t first_call(const char* name)
{
    const auto found = std::find(g_calls.begin(), g_calls.end(), name);
    return found == g_calls.end() ? g_calls.size() : static_cast<size_t>(found - g_calls.begin());
}

int32_t count_call(const char* name)
{
    return static_cast<int32_t>(std::count(g_calls.begin(), g_calls.end(), name));
}

void reset_scenario()
{
    g_calls.clear();
    g_window_callback = nullptr;
    g_window_callback_data = nullptr;
    g_bad_call = false;
    g_fail_style = false;
}

void host_log(int32_t, const char*) { record("log"); }

uint64_t window_observe(uint64_t editor_frame, KUA_UiWindowEventCallback callback, void* user_data)
{
    record("observe");
    expect(editor_frame == kEditorFrame && callback != nullptr && user_data != nullptr);
    g_window_callback = callback;
    g_window_callback_data = user_data;
    return kObserverToken;
}

int32_t window_unobserve(uint64_t observer)
{
    record("unobserve");
    expect(observer == kObserverToken);
    return observer == kObserverToken ? 1 : -1;
}

uint64_t overlay_create(uint64_t editor_frame)
{
    record("overlay_create");
    expect(editor_frame == kEditorFrame);
    return editor_frame == kEditorFrame ? kOverlayHandle : 0;
}

int32_t overlay_destroy(uint64_t overlay)
{
    record("overlay_destroy");
    expect(overlay == kOverlayHandle);
    return overlay == kOverlayHandle ? 1 : -1;
}

int32_t overlay_clear(uint64_t overlay)
{
    record("overlay_clear");
    expect(overlay == kOverlayHandle);
    return overlay == kOverlayHandle ? 1 : -1;
}

int32_t overlay_set_style(uint64_t overlay, double stroke_r, double stroke_g, double stroke_b, double stroke_a,
                          double fill_r, double fill_g, double fill_b, double fill_a, double line_width,
                          int32_t stroke_enabled, int32_t fill_enabled)
{
    record("overlay_set_style");
    expect(overlay == kOverlayHandle);
    expect(near(stroke_r, 0.10) && near(stroke_g, 0.72) && near(stroke_b, 0.92) && near(stroke_a, 0.95));
    expect(near(fill_r, 0.08) && near(fill_g, 0.24) && near(fill_b, 0.42) && near(fill_a, 0.22));
    expect(std::isfinite(line_width) && line_width > 0.0);
    expect(stroke_enabled == 1 && fill_enabled == 1);
    return g_fail_style ? -1 : 1;
}

int32_t overlay_line(uint64_t overlay, double x1, double y1, double x2, double y2)
{
    record("overlay_line");
    expect(overlay == kOverlayHandle);
    expect(std::isfinite(x1) && std::isfinite(y1) && std::isfinite(x2) && std::isfinite(y2));
    return 1;
}

int32_t overlay_circle(uint64_t overlay, double cx, double cy, double radius)
{
    record("overlay_circle");
    expect(overlay == kOverlayHandle);
    expect(std::isfinite(cx) && std::isfinite(cy) && std::isfinite(radius) && radius >= 0.0);
    return 1;
}

int32_t overlay_rectangle(uint64_t overlay, double x1, double y1, double x2, double y2)
{
    record("overlay_rectangle");
    expect(overlay == kOverlayHandle);
    expect(std::isfinite(x1) && std::isfinite(y1) && std::isfinite(x2) && std::isfinite(y2));
    return 1;
}

int32_t overlay_segment(uint64_t overlay, double x1, double y1, double x2, double y2, double width)
{
    record("overlay_segment");
    expect(overlay == kOverlayHandle);
    expect(std::isfinite(x1) && std::isfinite(y1) && std::isfinite(x2) && std::isfinite(y2));
    expect(std::isfinite(width) && width >= 0.0);
    return 1;
}

int32_t overlay_arc(uint64_t overlay, double center_x, double center_y, double radius, double start_degrees,
                    double end_degrees)
{
    record("overlay_arc");
    expect(overlay == kOverlayHandle);
    expect(std::isfinite(center_x) && std::isfinite(center_y) && std::isfinite(radius) && radius >= 0.0);
    expect(std::isfinite(start_degrees) && std::isfinite(end_degrees));
    return 1;
}

int32_t overlay_polygon(uint64_t overlay, const double* xy_pairs, uint32_t point_count)
{
    record("overlay_polygon");
    expect(overlay == kOverlayHandle && xy_pairs != nullptr && point_count == 4);
    for (uint32_t i = 0; xy_pairs && i < point_count * 2; ++i)
        expect(std::isfinite(xy_pairs[i]));
    return 1;
}

int32_t overlay_polyline(uint64_t overlay, const double* xy_pairs, uint32_t point_count)
{
    record("overlay_polyline");
    expect(overlay == kOverlayHandle && xy_pairs != nullptr && point_count == 5);
    for (uint32_t i = 0; xy_pairs && i < point_count * 2; ++i)
        expect(std::isfinite(xy_pairs[i]));
    return 1;
}

int32_t overlay_bitmap_text(uint64_t overlay, const char* utf8_text, int32_t x, int32_t y, double angle_degrees,
                            int32_t glyph_width, int32_t glyph_height)
{
    record("overlay_bitmap_text");
    expect(overlay == kOverlayHandle && utf8_text != nullptr);
    expect(utf8_text && std::strcmp(utf8_text, "KUA GAL overlay") == 0);
    expect(x == 12000 && y == 8000 && near(angle_degrees, 0.0));
    expect(glyph_width > 0 && glyph_height > 0);
    return 1;
}

int32_t view_to_world(uint64_t editor_frame, int32_t absolute, double screen_x, double screen_y, double* world_x,
                      double* world_y)
{
    record("ui_view_to_world");
    expect(editor_frame == kEditorFrame && absolute == 1);
    expect(near(screen_x, 600.0) && near(screen_y, 400.0));
    expect(world_x != nullptr && world_y != nullptr && world_x != world_y);
    if (!world_x || !world_y || world_x == world_y)
        return -1;
    *world_x = 12000.0;
    *world_y = 8000.0;
    return 1;
}

int32_t view_to_screen(uint64_t editor_frame, int32_t absolute, double world_x, double world_y, double* screen_x,
                       double* screen_y)
{
    record("ui_view_to_screen");
    expect(editor_frame == kEditorFrame && absolute == 1);
    expect(near(world_x, 12000.0) && near(world_y, 8000.0));
    expect(screen_x != nullptr && screen_y != nullptr && screen_x != screen_y);
    if (!screen_x || !screen_y || screen_x == screen_y)
        return -1;
    *screen_x = 600.0;
    *screen_y = 400.0;
    return 1;
}

int32_t view_get_scale(uint64_t editor_frame, double* scale)
{
    record("ui_view_get_scale");
    expect(editor_frame == kEditorFrame && scale != nullptr);
    if (!scale)
        return -1;
    *scale = 0.25;
    return 1;
}

int32_t view_get_center(uint64_t editor_frame, double* center_x, double* center_y)
{
    record("ui_view_get_center");
    expect(editor_frame == kEditorFrame && center_x && center_y && center_x != center_y);
    if (!center_x || !center_y || center_x == center_y)
        return -1;
    *center_x = 12000.0;
    *center_y = 8000.0;
    return 1;
}

int32_t view_get_screen_pixel_size(uint64_t editor_frame, int32_t* width, int32_t* height)
{
    record("ui_view_get_screen_pixel_size");
    expect(editor_frame == kEditorFrame && width && height && width != height);
    if (!width || !height || width == height)
        return -1;
    *width = 1200;
    *height = 800;
    return 1;
}

int32_t view_get_viewport(uint64_t editor_frame, double* left, double* top, double* right, double* bottom)
{
    record("ui_view_get_viewport");
    expect(editor_frame == kEditorFrame && left && top && right && bottom);
    expect(left != top && left != right && left != bottom && top != right && top != bottom && right != bottom);
    if (!left || !top || !right || !bottom || left == top || left == right || left == bottom ||
        top == right || top == bottom || right == bottom)
        return -1;
    *left = 0.0;
    *top = 0.0;
    *right = 24000.0;
    *bottom = 16000.0;
    return 1;
}

int32_t view_refresh(uint64_t editor_frame)
{
    record("ui_view_refresh");
    expect(editor_frame == kEditorFrame);
    return 1;
}

int32_t view_set_layer_visible(uint64_t editor_frame, int32_t layer, int32_t visible)
{
    record("ui_view_set_layer_visible");
    expect(editor_frame == kEditorFrame && layer == kExampleLayer && visible == 1);
    return 1;
}

int32_t view_set_layer_display_only(uint64_t editor_frame, int32_t layer, int32_t display_only)
{
    record("ui_view_set_layer_display_only");
    expect(editor_frame == kEditorFrame && layer == kExampleLayer && display_only == 0);
    return 1;
}

int32_t view_set_scale(uint64_t editor_frame, double scale)
{
    record("ui_view_set_scale");
    expect(editor_frame == kEditorFrame && near(scale, 0.25));
    return 1;
}

int32_t view_set_center(uint64_t editor_frame, double center_x, double center_y)
{
    record("ui_view_set_center");
    expect(editor_frame == kEditorFrame && near(center_x, 12000.0) && near(center_y, 8000.0));
    return 1;
}

int32_t view_fit_bounds(uint64_t editor_frame, double left, double top, double right, double bottom,
                        double margin_fraction)
{
    record("ui_view_fit_bounds");
    expect(editor_frame == kEditorFrame);
    expect(near(left, 0.0) && near(top, 0.0) && near(right, 24000.0) && near(bottom, 16000.0));
    expect(near(margin_fraction, 0.02));
    return 1;
}

void fill_windows_api(KUA_WindowsApi& windows)
{
    windows.ui_window_observe = &window_observe;
    windows.ui_window_unobserve = &window_unobserve;
}

void fill_graphics_api(KUA_GraphicsApi& graphics)
{
    graphics.overlay_create = &overlay_create;
    graphics.overlay_destroy = &overlay_destroy;
    graphics.overlay_clear = &overlay_clear;
    graphics.overlay_set_style = &overlay_set_style;
    graphics.overlay_line = &overlay_line;
    graphics.overlay_circle = &overlay_circle;
    graphics.overlay_rectangle = &overlay_rectangle;
    graphics.ui_view_to_world = &view_to_world;
    graphics.ui_view_to_screen = &view_to_screen;
    graphics.ui_view_get_scale = &view_get_scale;
    graphics.ui_view_get_center = &view_get_center;
    graphics.ui_view_get_screen_pixel_size = &view_get_screen_pixel_size;
    graphics.ui_view_get_viewport = &view_get_viewport;
    graphics.ui_view_refresh = &view_refresh;
    graphics.overlay_segment = &overlay_segment;
    graphics.overlay_arc = &overlay_arc;
    graphics.overlay_polygon = &overlay_polygon;
    graphics.overlay_polyline = &overlay_polyline;
    graphics.overlay_bitmap_text = &overlay_bitmap_text;
    graphics.ui_view_set_layer_visible = &view_set_layer_visible;
    graphics.ui_view_set_layer_display_only = &view_set_layer_display_only;
    graphics.ui_view_set_scale = &view_set_scale;
    graphics.ui_view_set_center = &view_set_center;
    graphics.ui_view_fit_bounds = &view_fit_bounds;
}

void check_demo_calls()
{
    const char* expected[] = {
        "overlay_create",
        "overlay_set_style",
        "overlay_line",
        "overlay_circle",
        "overlay_rectangle",
        "overlay_segment",
        "overlay_arc",
        "overlay_polygon",
        "overlay_polyline",
        "overlay_bitmap_text",
        "ui_view_to_screen",
        "ui_view_to_world",
        "ui_view_get_scale",
        "ui_view_get_center",
        "ui_view_get_screen_pixel_size",
        "ui_view_get_viewport",
        "ui_view_fit_bounds",
        "ui_view_set_scale",
        "ui_view_set_center",
        "ui_view_refresh",
        "ui_view_set_layer_visible",
        "ui_view_set_layer_display_only",
    };

    for (const char* name : expected)
        expect(count_call(name) == 1);
}

} // namespace

int main()
{
    KUA_CoreApi core{};
    core.abi_version = KUA_EXTENSION_ABI_V1;
    core.log = &host_log;

    KUA_WindowsApi windows{};
    fill_windows_api(windows);

    KUA_GraphicsApi graphics{};
    fill_graphics_api(graphics);

    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.core = &core;
    host.windows = &windows;
    host.graphics = &graphics;

    const KUA_ExtensionApi* extension = KUA_GetExtension(KUA_EXTENSION_ABI_V1);
    CHECK(extension != nullptr);
    CHECK(extension->initialize != nullptr);
    CHECK(extension->on_editor_window_created != nullptr);
    CHECK(extension->on_editor_reset != nullptr);
    CHECK(extension->shutdown != nullptr);

    KUA_EditorContext context{};
    context.editor_kind = KUA_EDITOR_SCHEMATIC;
    context.editor_window = kEditorFrame;

    // Normal reset removes the observer and clears/destroys the extension-owned overlay.
    reset_scenario();
    CHECK(extension->initialize(&host) == 1);
    extension->on_editor_window_created(&context);
    CHECK(g_window_callback != nullptr);
    CHECK(!g_bad_call);
    check_demo_calls();
    CHECK(!g_bad_call);
    CHECK(count_call("observe") == 1);
    CHECK(count_call("overlay_clear") == 0);
    CHECK(count_call("overlay_destroy") == 0);

    const size_t before_mismatched_reset = g_calls.size();
    extension->on_editor_reset(KUA_EDITOR_PCB);
    CHECK(g_calls.size() == before_mismatched_reset);
    extension->on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(count_call("unobserve") == 1);
    CHECK(count_call("overlay_clear") == 1);
    CHECK(count_call("overlay_destroy") == 1);
    CHECK(first_call("unobserve") < first_call("overlay_clear"));
    CHECK(first_call("overlay_clear") < first_call("overlay_destroy"));
    CHECK(!g_bad_call);

    // A parent DESTROYING notification invalidates local state without any KUA UI calls.
    reset_scenario();
    extension->on_editor_window_created(&context);
    CHECK(g_window_callback != nullptr);
    CHECK(!g_bad_call);
    check_demo_calls();
    CHECK(!g_bad_call);
    const size_t before_frame_destroy = g_calls.size();
    g_window_callback(kEditorFrame, KUA_UI_WINDOW_DESTROYING, g_window_callback_data);
    CHECK(g_calls.size() == before_frame_destroy);
    extension->on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_calls.size() == before_frame_destroy);
    extension->shutdown();
    CHECK(g_calls.size() == before_frame_destroy);

    // A failed drawing call must still release the observer and partially-created overlay.
    reset_scenario();
    g_fail_style = true;
    CHECK(extension->initialize(&host) == 1);
    extension->on_editor_window_created(&context);
    CHECK(g_window_callback != nullptr);
    CHECK(count_call("overlay_create") == 1);
    CHECK(count_call("overlay_set_style") == 1);
    CHECK(count_call("overlay_line") == 0);
    CHECK(count_call("unobserve") == 1);
    CHECK(count_call("overlay_clear") == 1);
    CHECK(count_call("overlay_destroy") == 1);
    CHECK(first_call("unobserve") < first_call("overlay_clear"));
    CHECK(first_call("overlay_clear") < first_call("overlay_destroy"));
    CHECK(!g_bad_call);
    extension->shutdown();
    return 0;
}

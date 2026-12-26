#include <kicad_unstable_api/graphics_client.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace
{
std::uint64_t g_overlay_token{};
std::uint64_t g_last_handle{};
std::uint64_t g_last_frame{};
std::int32_t g_result{1};
std::int32_t g_view_result{1};
bool g_nonfinite_transform_output{};
bool g_invalid_viewport_output{};
double g_values[12]{};
std::int32_t g_absolute{};
std::uint32_t g_calls{};

std::uint64_t fake_overlay_create(std::uint64_t frame)
{
    ++g_calls;
    g_last_frame = frame;
    return g_overlay_token;
}

std::int32_t fake_overlay_destroy(std::uint64_t overlay)
{
    ++g_calls;
    g_last_handle = overlay;
    return g_result;
}

std::int32_t fake_overlay_clear(std::uint64_t overlay)
{
    ++g_calls;
    g_last_handle = overlay;
    return g_result;
}

std::int32_t fake_overlay_set_style(std::uint64_t overlay, double sr, double sg, double sb, double sa, double fr,
                                    double fg, double fb, double fa, double width, std::int32_t stroke,
                                    std::int32_t fill)
{
    ++g_calls;
    g_last_handle = overlay;
    const double values[]{sr, sg, sb, sa, fr, fg, fb, fa, width, static_cast<double>(stroke), static_cast<double>(fill)};
    for (std::size_t i = 0; i < 11; ++i)
        g_values[i] = values[i];
    return g_result;
}

std::int32_t fake_overlay_line(std::uint64_t overlay, double x1, double y1, double x2, double y2)
{
    ++g_calls;
    g_last_handle = overlay;
    g_values[0] = x1;
    g_values[1] = y1;
    g_values[2] = x2;
    g_values[3] = y2;
    return g_result;
}

std::int32_t fake_overlay_circle(std::uint64_t overlay, double cx, double cy, double radius)
{
    ++g_calls;
    g_last_handle = overlay;
    g_values[0] = cx;
    g_values[1] = cy;
    g_values[2] = radius;
    return g_result;
}

std::int32_t fake_overlay_rectangle(std::uint64_t overlay, double x1, double y1, double x2, double y2)
{
    ++g_calls;
    g_last_handle = overlay;
    g_values[0] = x1;
    g_values[1] = y1;
    g_values[2] = x2;
    g_values[3] = y2;
    return g_result;
}

std::int32_t fake_view_to_world(std::uint64_t frame, std::int32_t absolute, double x, double y, double* wx, double* wy)
{
    ++g_calls;
    g_last_frame = frame;
    g_absolute = absolute;
    g_values[0] = x;
    g_values[1] = y;
    if (g_view_result == 1) {
        *wx = g_nonfinite_transform_output ? std::numeric_limits<double>::quiet_NaN() : x * 2.0;
        *wy = y * 2.0;
    }
    return g_view_result;
}

std::int32_t fake_view_to_screen(std::uint64_t frame, std::int32_t absolute, double x, double y, double* sx, double* sy)
{
    ++g_calls;
    g_last_frame = frame;
    g_absolute = absolute;
    g_values[0] = x;
    g_values[1] = y;
    if (g_view_result == 1) {
        *sx = g_nonfinite_transform_output ? std::numeric_limits<double>::infinity() : x / 2.0;
        *sy = y / 2.0;
    }
    return g_view_result;
}

std::int32_t fake_view_get_scale(std::uint64_t frame, double* scale)
{
    ++g_calls;
    g_last_frame = frame;
    if (g_view_result == 1)
        *scale = 0.25;
    return g_view_result;
}

std::int32_t fake_view_get_center(std::uint64_t frame, double* x, double* y)
{
    ++g_calls;
    g_last_frame = frame;
    if (g_view_result == 1) {
        *x = 100.0;
        *y = 200.0;
    }
    return g_view_result;
}

std::int32_t fake_view_get_screen_pixel_size(std::uint64_t frame, std::int32_t* width, std::int32_t* height)
{
    ++g_calls;
    g_last_frame = frame;
    if (g_view_result == 1) {
        *width = 0;
        *height = 800;
    }
    return g_view_result;
}

std::int32_t fake_view_get_viewport(std::uint64_t frame, double* left, double* top, double* right, double* bottom)
{
    ++g_calls;
    g_last_frame = frame;
    if (g_view_result == 1) {
        *left = -100.0;
        *top = -200.0;
        *right = g_invalid_viewport_output ? -100.0 : 100.0;
        *bottom = 200.0;
    }
    return g_view_result;
}

std::int32_t fake_view_refresh(std::uint64_t frame)
{
    ++g_calls;
    g_last_frame = frame;
    return g_result;
}

std::int32_t fake_view_set_scale(std::uint64_t frame, double scale)
{
    ++g_calls;
    g_last_frame = frame;
    g_values[0] = scale;
    return g_result;
}

std::int32_t fake_view_set_center(std::uint64_t frame, double x, double y)
{
    ++g_calls;
    g_last_frame = frame;
    g_values[0] = x;
    g_values[1] = y;
    return g_result;
}

std::int32_t fake_view_fit_bounds(std::uint64_t frame, double left, double top, double right, double bottom, double margin)
{
    ++g_calls;
    g_last_frame = frame;
    g_values[0] = left;
    g_values[1] = top;
    g_values[2] = right;
    g_values[3] = bottom;
    g_values[4] = margin;
    return g_result;
}
} // namespace

int main()
{
    using kua::graphics_client;
    using kua::graphics_operation_result;
    using kua::overlay_handle;
    using kua::rgba_color;
    using kua::screen_point;
    using kua::world_point;
    using kua::world_viewport;

    graphics_client null_client(nullptr);
    if (null_client.available() || null_client.create_overlay(kua::editor_frame_handle(1)).has_value() ||
        null_client.view_scale(kua::editor_frame_handle(1)).has_value())
        return 1;
    if (null_client.clear_overlay(overlay_handle(1)) != graphics_operation_result::error)
        return 2;

    KUA_HostApi host{};
    KUA_GraphicsApi graphics{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.graphics = &graphics;
    graphics_client client(&host);
    if (!client.available())
        return 3;

    if (client.create_overlay(kua::editor_frame_handle{}).has_value() ||
        client.view_to_world(kua::editor_frame_handle(7), screen_point{1.0, 2.0}).has_value())
        return 4;

    graphics.overlay_create = fake_overlay_create;
    graphics.overlay_destroy = fake_overlay_destroy;
    graphics.overlay_clear = fake_overlay_clear;
    graphics.overlay_set_style = fake_overlay_set_style;
    graphics.overlay_line = fake_overlay_line;
    graphics.overlay_circle = fake_overlay_circle;
    graphics.overlay_rectangle = fake_overlay_rectangle;
    graphics.ui_view_to_world = fake_view_to_world;
    graphics.ui_view_to_screen = fake_view_to_screen;
    graphics.ui_view_get_scale = fake_view_get_scale;
    graphics.ui_view_get_center = fake_view_get_center;
    graphics.ui_view_get_screen_pixel_size = fake_view_get_screen_pixel_size;
    graphics.ui_view_get_viewport = fake_view_get_viewport;
    graphics.ui_view_refresh = fake_view_refresh;
    graphics.ui_view_set_scale = fake_view_set_scale;
    graphics.ui_view_set_center = fake_view_set_center;
    graphics.ui_view_fit_bounds = fake_view_fit_bounds;

    g_overlay_token = 0;
    if (client.create_overlay(kua::editor_frame_handle(7)).has_value() || g_last_frame != 7)
        return 5;
    constexpr std::uint64_t overlay_value = UINT64_C(0x1020304050607080);
    g_overlay_token = overlay_value;
    const auto overlay = client.create_overlay(kua::editor_frame_handle(7));
    if (!overlay || overlay->value() != overlay_value)
        return 6;

    if (client.set_style(*overlay, rgba_color{1.0, 0.5, 0.0, 1.0}, rgba_color{0.1, 0.2, 0.3, 0.4}, 2.5, true,
                         false) != graphics_operation_result::applied ||
        g_values[0] != 1.0 || g_values[8] != 2.5 || g_values[9] != 1.0 || g_values[10] != 0.0)
        return 7;
    const std::uint32_t before_invalid_style = g_calls;
    if (client.set_style(*overlay, rgba_color{2.0, 0.0, 0.0, 1.0}, rgba_color{}, 1.0, true, true) !=
            graphics_operation_result::error ||
        g_calls != before_invalid_style)
        return 8;

    if (client.line(*overlay, world_point{1.0, 2.0}, world_point{3.0, 4.0}) != graphics_operation_result::applied ||
        g_values[2] != 3.0 || g_values[3] != 4.0)
        return 9;
    if (client.line(*overlay, world_point{std::numeric_limits<double>::quiet_NaN(), 0.0}, world_point{}) !=
        graphics_operation_result::error)
        return 10;
    if (client.circle(*overlay, world_point{5.0, 6.0}, 7.0) != graphics_operation_result::applied ||
        g_values[2] != 7.0)
        return 11;
    if (client.circle(*overlay, world_point{}, -1.0) != graphics_operation_result::error)
        return 12;
    if (client.rectangle(*overlay, world_point{1.0, 2.0}, world_point{3.0, 4.0}) !=
            graphics_operation_result::applied ||
        g_values[0] != 1.0 || g_values[3] != 4.0)
        return 13;

    g_result = 1;
    if (client.clear_overlay(*overlay) != graphics_operation_result::applied || g_last_handle != overlay_value ||
        client.destroy_overlay(*overlay) != graphics_operation_result::applied)
        return 14;
    g_result = -1;
    if (client.clear_overlay(*overlay) != graphics_operation_result::error ||
        client.destroy_overlay(overlay_handle{}) != graphics_operation_result::error)
        return 15;

    g_view_result = 1;
    const auto world = client.view_to_world(kua::editor_frame_handle(7), screen_point{3.0, 4.0}, false);
    if (!world || world->x != 6.0 || world->y != 8.0 || g_absolute != 0)
        return 16;
    const auto screen = client.view_to_screen(kua::editor_frame_handle(7), world_point{6.0, 8.0}, true);
    if (!screen || screen->x != 3.0 || screen->y != 4.0 || g_absolute != 1)
        return 17;
    g_nonfinite_transform_output = true;
    if (client.view_to_world(kua::editor_frame_handle(7), screen_point{3.0, 4.0}).has_value() ||
        client.view_to_screen(kua::editor_frame_handle(7), world_point{6.0, 8.0}).has_value())
        return 23;
    g_nonfinite_transform_output = false;
    g_view_result = -1;
    if (client.view_to_world(kua::editor_frame_handle(7), screen_point{1.0, 2.0}).has_value() ||
        client.view_scale(kua::editor_frame_handle(7)).has_value())
        return 18;

    g_view_result = 1;
    const auto scale = client.view_scale(kua::editor_frame_handle(7));
    const auto center = client.view_center(kua::editor_frame_handle(7));
    const auto size = client.screen_size(kua::editor_frame_handle(7));
    const auto viewport = client.viewport(kua::editor_frame_handle(7));
    if (!scale || *scale != 0.25 || !center || center->x != 100.0 || center->y != 200.0 || !size ||
        size->width != 0 || size->height != 800 || !viewport || viewport->left != -100.0 || viewport->bottom != 200.0)
        return 19;
    g_invalid_viewport_output = true;
    if (client.viewport(kua::editor_frame_handle(7)).has_value())
        return 24;
    g_invalid_viewport_output = false;

    if (client.refresh(kua::editor_frame_handle(7)) != graphics_operation_result::applied ||
        client.set_view_scale(kua::editor_frame_handle(7), 0.5) != graphics_operation_result::applied ||
        client.set_view_scale(kua::editor_frame_handle(7), 0.0) != graphics_operation_result::error ||
        client.set_view_center(kua::editor_frame_handle(7), world_point{10.0, 20.0}) !=
            graphics_operation_result::applied)
        return 20;
    if (client.fit_bounds(kua::editor_frame_handle(7), world_viewport{-10.0, -20.0, 10.0, 20.0}, 0.1) !=
            graphics_operation_result::applied ||
        client.fit_bounds(kua::editor_frame_handle(7), world_viewport{10.0, 0.0, 5.0, 20.0}, 0.1) !=
            graphics_operation_result::error ||
        client.fit_bounds(kua::editor_frame_handle(7), world_viewport{-1.0, -1.0, 1.0, 1.0}, 0.5) !=
            graphics_operation_result::error)
        return 21;

    host.abi_version = 0;
    graphics_client wrong_version(&host);
    if (wrong_version.available() || wrong_version.refresh(kua::editor_frame_handle(7)) != graphics_operation_result::error)
        return 22;

    return 0;
}
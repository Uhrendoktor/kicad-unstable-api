#include "overlay_api.h"

#include "kicad_unstable_api/extension_api.h"

#if defined(KUA_SYNTHETIC_ABI)

namespace kua::proxy_internal
{

int32_t overlay_clear(uint64_t) { return -1; }

int32_t overlay_set_style(uint64_t, double, double, double, double, double, double, double, double,
                          double, int32_t, int32_t) { return -1; }

int32_t overlay_line(uint64_t, double, double, double, double) { return -1; }

int32_t overlay_circle(uint64_t, double, double, double) { return -1; }

int32_t overlay_rectangle(uint64_t, double, double, double, double) { return -1; }

int32_t overlay_segment(uint64_t, double, double, double, double, double) { return -1; }

int32_t overlay_arc(uint64_t, double, double, double, double, double) { return -1; }

int32_t overlay_polygon(uint64_t, const double*, uint32_t) { return -1; }

int32_t overlay_polyline(uint64_t, const double*, uint32_t) { return -1; }

int32_t overlay_bitmap_text(uint64_t, const char*, int32_t, int32_t, double, int32_t, int32_t) { return -1; }

} // namespace kua::proxy_internal

#else

#include <eda_draw_frame.h>
#include <view/view_overlay.h>
#include <geometry/eda_angle.h>
#include <gal/color4d.h>
#include <wx/string.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace kua::proxy_internal
{
namespace
{

KIGFX::VIEW_OVERLAY* find_overlay(uint64_t handle, EDA_DRAW_PANEL_GAL** canvas_out)
{
    void* overlay = nullptr;
    void* canvas = nullptr;
    if (!canvas_out || !resolve_overlay_access(handle, &overlay, &canvas))
        return nullptr;

    *canvas_out = static_cast<EDA_DRAW_PANEL_GAL*>(canvas);
    return static_cast<KIGFX::VIEW_OVERLAY*>(overlay);
}

} // namespace

int32_t overlay_clear(uint64_t handle)
{
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;
    overlay->Clear();
    canvas->Refresh(false);
    return 1;
}

int32_t overlay_set_style(uint64_t handle, double sr, double sg, double sb, double sa,
                          double fr, double fg, double fb, double fa, double width,
                          int32_t stroke, int32_t fill)
{
    if (width < 0.0 ||
        sr < 0.0 || sr > 1.0 || sg < 0.0 || sg > 1.0 || sb < 0.0 || sb > 1.0 || sa < 0.0 || sa > 1.0 ||
        fr < 0.0 || fr > 1.0 || fg < 0.0 || fg > 1.0 || fb < 0.0 || fb > 1.0 || fa < 0.0 || fa > 1.0)
        return -1;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;
    overlay->SetStrokeColor(KIGFX::COLOR4D(sr, sg, sb, sa));
    overlay->SetFillColor(KIGFX::COLOR4D(fr, fg, fb, fa));
    overlay->SetLineWidth(width);
    overlay->SetIsStroke(stroke != 0);
    overlay->SetIsFill(fill != 0);
    canvas->Refresh(false);
    return 1;
}

int32_t overlay_line(uint64_t handle, double x1, double y1, double x2, double y2)
{
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;
    overlay->Line(VECTOR2D(x1, y1), VECTOR2D(x2, y2));
    canvas->Refresh(false);
    return 1;
}

int32_t overlay_circle(uint64_t handle, double cx, double cy, double radius)
{
    if (radius < 0.0)
        return -1;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;
    overlay->Circle(VECTOR2D(cx, cy), radius);
    canvas->Refresh(false);
    return 1;
}

int32_t overlay_rectangle(uint64_t handle, double x1, double y1, double x2, double y2)
{
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;
    overlay->Rectangle(VECTOR2D(x1, y1), VECTOR2D(x2, y2));
    canvas->Refresh(false);
    return 1;
}

int32_t overlay_segment(uint64_t handle, double x1, double y1,
                        double x2, double y2, double width)
{
    if (!std::isfinite(x1) || !std::isfinite(y1) ||
        !std::isfinite(x2) || !std::isfinite(y2) ||
        !std::isfinite(width) || width < 0.0)
        return -1;

    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;

    overlay->Segment(VECTOR2D(x1, y1), VECTOR2D(x2, y2), width);
    canvas->Refresh(false);
    return 1;
}

int32_t overlay_arc(uint64_t handle, double center_x, double center_y,
                    double radius, double start_degrees, double end_degrees)
{
    if (!std::isfinite(center_x) || !std::isfinite(center_y) ||
        !std::isfinite(radius) || radius < 0.0 ||
        !std::isfinite(start_degrees) || !std::isfinite(end_degrees))
        return -1;

    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;

    overlay->Arc(VECTOR2D(center_x, center_y), radius,
                        EDA_ANGLE(start_degrees, DEGREES_T),
                        EDA_ANGLE(end_degrees, DEGREES_T));
    canvas->Refresh(false);
    return 1;
}

int32_t overlay_polygon(uint64_t handle, const double* xy_pairs, uint32_t point_count)
{
    constexpr uint32_t kMaxOverlayPoints = 4096;
    if (!xy_pairs || point_count < 3 ||
        point_count > kMaxOverlayPoints)
        return -1;

    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;

    std::vector<VECTOR2D> points;
    points.reserve(point_count);
    for (uint32_t i = 0; i < point_count; ++i)
    {
        const double x = xy_pairs[2 * i];
        const double y = xy_pairs[2 * i + 1];
        if (!std::isfinite(x) || !std::isfinite(y))
            return -1;
        points.emplace_back(x, y);
    }

    overlay->Polygon(points.data(), static_cast<int>(points.size()));
    canvas->Refresh(false);
    return 1;
}

int32_t overlay_polyline(uint64_t handle, const double* xy_pairs, uint32_t point_count)
{
    constexpr uint32_t kMaxOverlayPoints = 4096;
    if (!xy_pairs || point_count < 2 ||
        point_count > kMaxOverlayPoints)
        return -1;

    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;

    std::vector<VECTOR2D> points;
    points.reserve(point_count);
    for (uint32_t i = 0; i < point_count; ++i)
    {
        const double x = xy_pairs[2 * i];
        const double y = xy_pairs[2 * i + 1];
        if (!std::isfinite(x) || !std::isfinite(y))
            return -1;
        points.emplace_back(x, y);
    }

    // VIEW_OVERLAY::Polyline uses integer SHAPE_LINE_CHAIN coordinates. Preserve
    // KUA's double-IU precision using the equivalent sequence of native Line calls.
    overlay->SetIsStroke(true);
    overlay->SetIsFill(false);
    for (size_t i = 1; i < points.size(); ++i)
        overlay->Line(points[i - 1], points[i]);

    canvas->Refresh(false);
    return 1;
}

int32_t overlay_bitmap_text(uint64_t handle, const char* utf8_text,
                            int32_t x, int32_t y, double angle_degrees,
                            int32_t glyph_width, int32_t glyph_height)
{
    constexpr size_t kMaxOverlayTextBytes = 4096;
    if (!utf8_text || !std::isfinite(angle_degrees) ||
        glyph_width <= 0 || glyph_height <= 0 ||
        std::strlen(utf8_text) > kMaxOverlayTextBytes)
        return -1;

    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    auto* overlay = find_overlay(handle, &canvas);
    if (!overlay || !canvas)
        return -1;

    overlay->SetGlyphSize(VECTOR2I(glyph_width, glyph_height));
    overlay->BitmapText(wxString::FromUTF8(utf8_text), VECTOR2I(x, y),
                               EDA_ANGLE(angle_degrees, DEGREES_T));
    canvas->Refresh(false);
    return 1;
}

} // namespace kua::proxy_internal

#endif

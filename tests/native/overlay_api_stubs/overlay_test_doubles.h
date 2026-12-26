#pragma once

#include <cstdint>

namespace overlay_test
{
struct CallCounts
{
    int resolve{};
    int refresh{};
    int mutations{};
};

inline CallCounts calls{};
inline bool resolve_succeeds = true;
inline constexpr std::uint64_t kHandle = UINT64_C(0x12345678);
} // namespace overlay_test

struct VECTOR2D
{
    double x{};
    double y{};

    VECTOR2D(double x_value, double y_value) : x(x_value), y(y_value) {}
};

struct VECTOR2I
{
    int x{};
    int y{};

    VECTOR2I(int x_value, int y_value) : x(x_value), y(y_value) {}
};

enum AngleUnit
{
    DEGREES_T
};

class EDA_ANGLE
{
  public:
    EDA_ANGLE(double, AngleUnit) {}
};

class wxString
{
  public:
    static wxString FromUTF8(const char*) { return {}; }
};

class EDA_DRAW_PANEL_GAL
{
  public:
    void Refresh(bool) { ++overlay_test::calls.refresh; }
};

namespace KIGFX
{
class COLOR4D
{
  public:
    COLOR4D(double, double, double, double) {}
};

class VIEW_OVERLAY
{
  public:
    void Clear() { ++overlay_test::calls.mutations; }
    void SetStrokeColor(const COLOR4D&) { ++overlay_test::calls.mutations; }
    void SetFillColor(const COLOR4D&) { ++overlay_test::calls.mutations; }
    void SetLineWidth(double) { ++overlay_test::calls.mutations; }
    void SetIsStroke(bool) { ++overlay_test::calls.mutations; }
    void SetIsFill(bool) { ++overlay_test::calls.mutations; }
    void Line(const VECTOR2D&, const VECTOR2D&) { ++overlay_test::calls.mutations; }
    void Circle(const VECTOR2D&, double) { ++overlay_test::calls.mutations; }
    void Rectangle(const VECTOR2D&, const VECTOR2D&) { ++overlay_test::calls.mutations; }
    void Segment(const VECTOR2D&, const VECTOR2D&, double) { ++overlay_test::calls.mutations; }
    void Arc(const VECTOR2D&, double, const EDA_ANGLE&, const EDA_ANGLE&) { ++overlay_test::calls.mutations; }
    void Polygon(const VECTOR2D*, int) { ++overlay_test::calls.mutations; }
    void SetGlyphSize(const VECTOR2I&) { ++overlay_test::calls.mutations; }
    void BitmapText(const wxString&, const VECTOR2I&, const EDA_ANGLE&) { ++overlay_test::calls.mutations; }
};
} // namespace KIGFX

namespace overlay_test
{
inline KIGFX::VIEW_OVERLAY overlay;
inline EDA_DRAW_PANEL_GAL canvas;
} // namespace overlay_test

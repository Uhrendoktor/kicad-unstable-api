#include "overlay_api.h"
#include "overlay_test_doubles.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <limits>

namespace kua::proxy_internal
{
bool resolve_overlay_access(uint64_t handle, void** overlay, void** canvas)
{
    ++overlay_test::calls.resolve;
    if (!overlay || !canvas || !overlay_test::resolve_succeeds || handle != overlay_test::kHandle)
        return false;

    *overlay = &overlay_test::overlay;
    *canvas = &overlay_test::canvas;
    return true;
}
} // namespace kua::proxy_internal

// Compile the actual production implementation against deterministic KiCad
// doubles. Only the native drawing surface is replaced; the validation and
// dispatch code under test is src/overlay_api.cpp itself.
#include "../../src/overlay_api.cpp"

#define CHECK(condition)                                                                                               \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(condition))                                                                                              \
        {                                                                                                              \
            (void)std::fprintf(stderr, "check failed at %s:%d: %s\\n", __FILE__, __LINE__, #condition);                 \
            return __LINE__;                                                                                           \
        }                                                                                                              \
    } while (false)

namespace
{
void reset_calls()
{
    overlay_test::calls = {};
    overlay_test::resolve_succeeds = true;
}

template <typename Callable>
bool rejected_before_lookup(Callable&& call)
{
    reset_calls();
    const int32_t result = call();
    return result == -1 && overlay_test::calls.resolve == 0 && overlay_test::calls.mutations == 0 &&
           overlay_test::calls.refresh == 0;
}
} // namespace

int main()
{
    using namespace kua::proxy_internal;

    const std::array<double, 3> invalid_values{
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(),
    };

    const std::array<double, 9> style{
        0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 1.25,
    };
    for (std::size_t parameter = 0; parameter < style.size(); ++parameter)
    {
        for (double invalid : invalid_values)
        {
            auto values = style;
            values[parameter] = invalid;
            CHECK(rejected_before_lookup([&]() {
                return overlay_set_style(overlay_test::kHandle, values[0], values[1], values[2], values[3], values[4],
                                         values[5], values[6], values[7], values[8], 1, 1);
            }));
        }
    }

    const std::array<double, 4> line{1.0, 2.0, 3.0, 4.0};
    for (std::size_t parameter = 0; parameter < line.size(); ++parameter)
    {
        for (double invalid : invalid_values)
        {
            auto values = line;
            values[parameter] = invalid;
            CHECK(rejected_before_lookup([&]() {
                return overlay_line(overlay_test::kHandle, values[0], values[1], values[2], values[3]);
            }));
        }
    }

    const std::array<double, 3> circle{1.0, 2.0, 3.0};
    for (std::size_t parameter = 0; parameter < circle.size(); ++parameter)
    {
        for (double invalid : invalid_values)
        {
            auto values = circle;
            values[parameter] = invalid;
            CHECK(rejected_before_lookup([&]() {
                return overlay_circle(overlay_test::kHandle, values[0], values[1], values[2]);
            }));
        }
    }

    const std::array<double, 4> rectangle{1.0, 2.0, 3.0, 4.0};
    for (std::size_t parameter = 0; parameter < rectangle.size(); ++parameter)
    {
        for (double invalid : invalid_values)
        {
            auto values = rectangle;
            values[parameter] = invalid;
            CHECK(rejected_before_lookup([&]() {
                return overlay_rectangle(overlay_test::kHandle, values[0], values[1], values[2], values[3]);
            }));
        }
    }

    // Finite but out-of-range values are rejected by the same pre-lookup guards.
    CHECK(rejected_before_lookup([&]() {
        return overlay_set_style(overlay_test::kHandle, -0.01, style[1], style[2], style[3], style[4], style[5],
                                 style[6], style[7], style[8], 1, 1);
    }));
    CHECK(rejected_before_lookup([&]() {
        return overlay_set_style(overlay_test::kHandle, style[0], style[1], style[2], style[3], style[4], style[5],
                                 style[6], style[7], -1.0, 1, 1);
    }));
    CHECK(rejected_before_lookup([&]() { return overlay_circle(overlay_test::kHandle, 0.0, 0.0, -1.0); }));

    // Valid finite input must resolve the handle, perform exactly one operation
    // family update, and refresh the owning canvas.
    reset_calls();
    CHECK(overlay_set_style(overlay_test::kHandle, style[0], style[1], style[2], style[3], style[4], style[5],
                            style[6], style[7], style[8], 1, 1) == 1);
    CHECK(overlay_test::calls.resolve == 1);
    CHECK(overlay_test::calls.mutations == 5);
    CHECK(overlay_test::calls.refresh == 1);

    reset_calls();
    CHECK(overlay_line(overlay_test::kHandle, line[0], line[1], line[2], line[3]) == 1);
    CHECK(overlay_test::calls.resolve == 1 && overlay_test::calls.mutations == 1 &&
          overlay_test::calls.refresh == 1);

    reset_calls();
    CHECK(overlay_circle(overlay_test::kHandle, circle[0], circle[1], circle[2]) == 1);
    CHECK(overlay_test::calls.resolve == 1 && overlay_test::calls.mutations == 1 &&
          overlay_test::calls.refresh == 1);

    reset_calls();
    CHECK(overlay_rectangle(overlay_test::kHandle, rectangle[0], rectangle[1], rectangle[2], rectangle[3]) == 1);
    CHECK(overlay_test::calls.resolve == 1 && overlay_test::calls.mutations == 1 &&
          overlay_test::calls.refresh == 1);

    // A native handle lookup failure remains a normal error for valid input.
    reset_calls();
    overlay_test::resolve_succeeds = false;
    CHECK(overlay_line(overlay_test::kHandle, line[0], line[1], line[2], line[3]) == -1);
    CHECK(overlay_test::calls.resolve == 1);
    CHECK(overlay_test::calls.mutations == 0);
    CHECK(overlay_test::calls.refresh == 0);
    return 0;
}

#pragma once

#include <cstdint>

namespace kua::proxy_internal
{

// The runtime owns overlay handles, VIEW_OVERLAY shared_ptrs and canvas
// lifetimes. Returned objects are borrowed for the synchronous GUI-thread call.
bool resolve_overlay_access(uint64_t handle, void** overlay, void** canvas);

int32_t overlay_clear(uint64_t handle);

int32_t overlay_set_style(uint64_t handle, double sr, double sg, double sb, double sa,
                          double fr, double fg, double fb, double fa, double width,
                          int32_t stroke, int32_t fill);

int32_t overlay_line(uint64_t handle, double x1, double y1, double x2, double y2);

int32_t overlay_circle(uint64_t handle, double cx, double cy, double radius);

int32_t overlay_rectangle(uint64_t handle, double x1, double y1, double x2, double y2);

int32_t overlay_segment(uint64_t handle, double x1, double y1,
                        double x2, double y2, double width);

int32_t overlay_arc(uint64_t handle, double center_x, double center_y,
                    double radius, double start_degrees, double end_degrees);

int32_t overlay_polygon(uint64_t handle, const double* xy_pairs, uint32_t point_count);

int32_t overlay_polyline(uint64_t handle, const double* xy_pairs, uint32_t point_count);

int32_t overlay_bitmap_text(uint64_t handle, const char* utf8_text,
                            int32_t x, int32_t y, double angle_degrees,
                            int32_t glyph_width, int32_t glyph_height);

} // namespace kua::proxy_internal

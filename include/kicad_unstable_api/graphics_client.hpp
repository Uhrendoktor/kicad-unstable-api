#ifndef KICAD_UNSTABLE_API_GRAPHICS_CLIENT_HPP
#define KICAD_UNSTABLE_API_GRAPHICS_CLIENT_HPP

/**
 * @file graphics_client.hpp
 * @brief Header-only C++ client for KUA GAL overlays and value-only view transforms.
 *
 * @details The client wraps the existing KUA_GraphicsApi table. It exposes
 * opaque overlay handles and copied coordinate/view values only; no KiCad
 * canvas, VIEW or native GAL pointer crosses the public C++ surface.
 *
 * @see kua_graphics_client
 * @example tests/native/test_kua_graphics_client.cpp
 */

/**
 * @page kua_graphics_client C++ Graphics and GAL overlay client
 * @brief Header-only C++ facade for the existing KUA Graphics capability.
 *
 * @details The client wraps the fixed ABI v1 `KUA_GraphicsApi` table. It
 * exposes editor-scoped overlay tokens and copied coordinate/view values;
 * no KiCad canvas, `VIEW`, GAL object or borrowed native pointer crosses the
 * C++ client surface. It adds no C ABI entries and no native ownership model.
 * Every call still relies on the host's editor-context, token-liveness and GUI-thread checks.
 *
 * @section kua_graphics_lifetime Lifetime and threading
 *
 * A `graphics_client` borrows the immutable Graphics table from the
 * process-lifetime `KUA_HostApi` descriptor. The descriptor and table must
 * outlive the client. The client caches only this borrowed table pointer, not
 * editor or view state.
 *
 * An `overlay_handle` is a host token scoped to one live editor frame, not
 * ownership of a KiCad canvas or view. Destroy overlays explicitly on the GUI
 * thread before their editor closes. The host validates stale/foreign tokens
 * and editor context for every call. The client does not queue calls, extend
 * native lifetimes or automatically destroy overlays.
 *
 * Calls are synchronous and must run on the owning editor's GUI thread.
 * Returned transforms and view snapshots are values copied at the time of the
 * call; they are not live views or retained native state.
 *
 * @section kua_graphics_coordinates Coordinate types
 *
 * `world_point` and `world_viewport` use KiCad world-space internal units
 * (IU). `screen_point` and `screen_pixel_size` use GAL canvas screen pixels.
 * The GAL view scale is a dimensionless native scale factor. Point transforms
 * include the current view translation; they convert absolute coordinates,
 * not translation-free vectors.
 *
 * @section kua_graphics_operations Operations and limits
 *
 * - `create_overlay(frame)` creates an editor-scoped overlay token;
 *   `destroy_overlay` releases it and `clear_overlay` removes its geometry.
 * - `set_style` sets finite normalized RGBA stroke/fill colors, a finite
 *   non-negative width in IU, and the stroke/fill enable flags.
 * - `line`, `circle`, `rectangle`, `segment`, `arc`, `polygon`,
 *   `polyline` and `bitmap_text` draw in world-space IU. Coordinate inputs
 *   must be finite. Widths/radii/dimensions must be non-negative; polygon
 *   accepts 3–4096 points and polyline 2–4096 points. Bitmap text is consumed
 *   synchronously, must be valid NUL-terminated UTF-8 of at most 4096 bytes,
 *   and requires positive glyph dimensions.
 * - `view_to_world` and `view_to_screen` return optional copied points.
 *   `view_scale`, `view_center`, `screen_size` and `viewport` return
 *   optional copied state; zero screen dimensions are valid.
 * - `refresh`, `set_view_scale`, `set_view_center` and `fit_bounds`
 *   perform native view operations on the GUI thread. Bounds use IU and the
 *   fit margin fraction is in `[0, 0.5)`.
 * - `set_layer_visible` and `set_layer_display_only` use native GAL layer
 *   identifiers, not AUI docking layer indices.
 *
 * `graphics_operation_result` maps native result 1 to `applied` and every
 * other result to `error`; these wrapped mutations do not expose a distinct
 * zero/`not_applied` result. Getter and transform methods use
 * `std::optional` and return values only after host success and validation.
 *
 * @section kua_graphics_polyline_state Polyline style side effect
 *
 * The native `overlay_polyline` implementation persistently sets the
 * overlay's stroke flag to true and fill flag to false before drawing. It does
 * not restore the previous flags afterward. Therefore, a caller that wants
 * later geometry to use another style must call `set_style()` again after
 * `polyline()`; do not assume the previous stroke/fill flags were preserved.
 *
 * @section kua_graphics_limitations Explicit limitations
 *
 * This client does not provide native item selection, tool-manager dispatch,
 * preview contexts or an authoritative topmost/pixel-visible hit test. The
 * existing canvas candidate query is geometric only: hidden per-item GAL
 * state and exact renderer stacking are not represented. Do not treat those
 * geometric candidates as the active editor's hover or selection engine.
 *
 * @section kua_graphics_example Example
 * @code{.cpp}
 * #include <kicad_unstable_api/graphics_client.hpp>
 *
 * kua::graphics_client graphics(host);
 * auto overlay = graphics.create_overlay(editor_frame);
 * if (overlay) {
 *     graphics.set_style(*overlay,
 *         kua::rgba_color{0.1, 0.6, 1.0, 1.0},
 *         kua::rgba_color{0.1, 0.6, 1.0, 0.2}, 2.0, true, true);
 *     graphics.circle(*overlay, kua::world_point{0.0, 0.0}, 1000000.0);
 *     graphics.polyline(*overlay, points); // Resets style to stroke=true, fill=false.
 *     graphics.set_style(*overlay, stroke, fill, 2.0, true, true);
 *     graphics.refresh(editor_frame);
 *     graphics.destroy_overlay(*overlay);
 * }
 * @endcode
 *
 * @see kua::graphics_client
 * @see KUA_GraphicsApi
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cmath>
#include <cstring>
#include <cstdint>
#include <optional>
#include <vector>

namespace kua
{

/** @brief Result of a Graphics operation whose C ABI contract is 1 on success and -1 on failure. */
enum class graphics_operation_result : std::int32_t
{
    error = -1,
    applied = 1
};

/** @brief Point in KiCad world-space internal units (IU). */
struct world_point
{
    double x{};
    double y{};
};

/** @brief Point in GAL canvas screen pixels. */
struct screen_point
{
    double x{};
    double y{};
};

/** @brief RGBA color with normalized channels in the inclusive range [0,1]. */
struct rgba_color
{
    double red{};
    double green{};
    double blue{};
    double alpha{1.0};
};

/** @brief GAL canvas dimensions in screen pixels; zero is a valid dimension. */
struct screen_pixel_size
{
    std::int32_t width{};
    std::int32_t height{};
};

/** @brief GAL viewport rectangle in world-space IU. */
struct world_viewport
{
    double left{};
    double top{};
    double right{};
    double bottom{};
};

namespace detail
{
[[nodiscard]] inline graphics_operation_result map_graphics_operation_result(std::int32_t result) noexcept
{
    return result == 1 ? graphics_operation_result::applied : graphics_operation_result::error;
}

[[nodiscard]] inline bool finite_point(world_point point) noexcept
{
    return std::isfinite(point.x) && std::isfinite(point.y);
}

[[nodiscard]] inline bool finite_point(screen_point point) noexcept
{
    return std::isfinite(point.x) && std::isfinite(point.y);
}

[[nodiscard]] inline bool valid_color(rgba_color color) noexcept
{
    const auto channel_ok = [](double channel) { return std::isfinite(channel) && channel >= 0.0 && channel <= 1.0; };
    return channel_ok(color.red) && channel_ok(color.green) && channel_ok(color.blue) && channel_ok(color.alpha);
}
} // namespace detail

/**
 * @brief Non-owning convenience client for KUA's native GAL Graphics capability.
 *
 * @details The client borrows the immutable Graphics table from a v1
 * KUA_HostApi. The host descriptor and table must outlive the client. An
 * overlay_handle is an editor-scoped token, not ownership of a KiCad VIEW or
 * canvas. Destroy overlays explicitly before editor close; the host remains
 * authoritative for stale/foreign-handle and GUI-thread validation.
 *
 * The client exposes geometric overlay drawing and read/write view-value
 * operations. It does not expose a native topmost/pixel-visible hit test,
 * selection mutation, tool dispatch, or a preview context.
 */
class graphics_client final
{
  public:
    /**
     * @brief Borrow the Graphics capability table from a v1 host descriptor.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * A null descriptor, non-v1 ABI or unavailable Graphics table creates an unavailable client.
     */
    explicit graphics_client(const KUA_HostApi* host) noexcept
        : m_graphics(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->graphics : nullptr)
    {}

    /** @brief Test whether the host supplied the Graphics capability table. */
    [[nodiscard]] bool available() const noexcept { return m_graphics != nullptr; }

    /**
     * @brief Create an overlay bound to the live primary editor's native GAL view.
     *
     * @param frame Live editor-root window handle from KUA_EditorContext.
     * @return An editor-scoped overlay token, or std::nullopt when unavailable,
     * frame is zero, or the host cannot resolve a primary GAL view/canvas.
     */
    [[nodiscard]] std::optional<overlay_handle> create_overlay(editor_frame_handle frame) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_create || !frame)
            return std::nullopt;

        const std::uint64_t token = m_graphics->overlay_create(frame.value());
        if (token == 0)
            return std::nullopt;

        return overlay_handle(token);
    }

    /** @brief Destroy a live overlay and release its host-side resource. */
    [[nodiscard]] graphics_operation_result destroy_overlay(overlay_handle overlay) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_destroy || !overlay)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(m_graphics->overlay_destroy(overlay.value()));
    }

    /** @brief Remove all geometry from an overlay without destroying the overlay token. */
    [[nodiscard]] graphics_operation_result clear_overlay(overlay_handle overlay) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_clear || !overlay)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(m_graphics->overlay_clear(overlay.value()));
    }

    /**
     * @brief Set stroke/fill styles. Color channels are finite normalized RGBA values.
     *
     * @param overlay Live overlay token.
     * @param stroke Stroke color; all channels must be in [0,1].
     * @param fill Fill color; all channels must be in [0,1].
     * @param line_width Non-negative stroke width in world-space IU.
     * @param stroke_enabled Enable outline drawing.
     * @param fill_enabled Enable filled geometry.
     * @return applied on success; error for invalid values, unavailable calls or stale handles.
     */
    [[nodiscard]] graphics_operation_result set_style(overlay_handle overlay, rgba_color stroke, rgba_color fill,
                                                      double line_width, bool stroke_enabled,
                                                      bool fill_enabled) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_set_style || !overlay || !detail::valid_color(stroke) ||
            !detail::valid_color(fill) || !std::isfinite(line_width) || line_width < 0.0)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(m_graphics->overlay_set_style(
            overlay.value(), stroke.red, stroke.green, stroke.blue, stroke.alpha, fill.red, fill.green, fill.blue,
            fill.alpha, line_width, stroke_enabled ? 1 : 0, fill_enabled ? 1 : 0));
    }

    /** @brief Draw a line between two world-space points in IU. */
    [[nodiscard]] graphics_operation_result line(overlay_handle overlay, world_point start,
                                                 world_point end) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_line || !overlay || !detail::finite_point(start) ||
            !detail::finite_point(end))
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(
            m_graphics->overlay_line(overlay.value(), start.x, start.y, end.x, end.y));
    }

    /** @brief Draw a circle with a non-negative world-space radius in IU. */
    [[nodiscard]] graphics_operation_result circle(overlay_handle overlay, world_point center,
                                                   double radius) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_circle || !overlay || !detail::finite_point(center) ||
            !std::isfinite(radius) || radius < 0.0)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(
            m_graphics->overlay_circle(overlay.value(), center.x, center.y, radius));
    }

    /** @brief Draw a rectangle from two world-space corner points in IU. */
    [[nodiscard]] graphics_operation_result rectangle(overlay_handle overlay, world_point first,
                                                      world_point second) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_rectangle || !overlay || !detail::finite_point(first) ||
            !detail::finite_point(second))
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(
            m_graphics->overlay_rectangle(overlay.value(), first.x, first.y, second.x, second.y));
    }

    /** @brief Draw a stroked segment with explicit non-negative width in world-space IU. */
    [[nodiscard]] graphics_operation_result segment(overlay_handle overlay, world_point start, world_point end,
                                                    double width) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_segment || !overlay || !detail::finite_point(start) ||
            !detail::finite_point(end) || !std::isfinite(width) || width < 0.0)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(
            m_graphics->overlay_segment(overlay.value(), start.x, start.y, end.x, end.y, width));
    }

    /** @brief Draw an arc; angles are in degrees and radius is in world-space IU. */
    [[nodiscard]] graphics_operation_result arc(overlay_handle overlay, world_point center, double radius,
                                                double start_degrees, double end_degrees) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_arc || !overlay || !detail::finite_point(center) ||
            !std::isfinite(radius) || radius < 0.0 || !std::isfinite(start_degrees) || !std::isfinite(end_degrees))
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(
            m_graphics->overlay_arc(overlay.value(), center.x, center.y, radius, start_degrees, end_degrees));
    }

    /**
     * @brief Draw a closed polygon from at least three world-space points.
     *
     * @param overlay Live overlay token.
     * @param points World-space IU vertices; the host consumes the interleaved coordinate array synchronously.
     * @return applied on success; error when fewer than three or more than 4096 points are supplied, a coordinate is
     * non-finite, or the host rejects the operation.
     */
    [[nodiscard]] graphics_operation_result polygon(overlay_handle overlay,
                                                    const std::vector<world_point>& points) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_polygon || !overlay || points.size() < 3U || points.size() > 4096U)
            return graphics_operation_result::error;

        std::vector<double> xy_pairs;
        try {
            xy_pairs.reserve(points.size() * 2);
            for (const world_point point : points) {
                if (!detail::finite_point(point))
                    return graphics_operation_result::error;
                xy_pairs.push_back(point.x);
                xy_pairs.push_back(point.y);
            }
        } catch (...) {
            return graphics_operation_result::error;
        }

        return detail::map_graphics_operation_result(
            m_graphics->overlay_polygon(overlay.value(), xy_pairs.data(), static_cast<std::uint32_t>(points.size())));
    }

    /**
     * @brief Draw an open polyline from at least two world-space points.
     *
     * @details The native host persistently changes this overlay's style to
     * stroke=true and fill=false before drawing and does not restore the prior
     * flags. Call set_style() again before later geometry that needs another
     * style; the previous stroke/fill state is not preserved.
     *
     * @param overlay Live overlay token.
     * @param points World-space IU vertices; the host consumes the interleaved coordinate array synchronously.
     * @return applied on success; error when fewer than two or more than 4096 points are supplied, a coordinate is
     * non-finite, or the host rejects the operation.
     */
    [[nodiscard]] graphics_operation_result polyline(overlay_handle overlay,
                                                     const std::vector<world_point>& points) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_polyline || !overlay || points.size() < 2U || points.size() > 4096U)
            return graphics_operation_result::error;

        std::vector<double> xy_pairs;
        try {
            xy_pairs.reserve(points.size() * 2);
            for (const world_point point : points) {
                if (!detail::finite_point(point))
                    return graphics_operation_result::error;
                xy_pairs.push_back(point.x);
                xy_pairs.push_back(point.y);
            }
        } catch (...) {
            return graphics_operation_result::error;
        }

        return detail::map_graphics_operation_result(
            m_graphics->overlay_polyline(overlay.value(), xy_pairs.data(), static_cast<std::uint32_t>(points.size())));
    }

    /**
     * @brief Draw UTF-8 GAL bitmap text at an integer world-space IU position.
     *
     * @param overlay Live overlay token.
     * @param utf8_text Non-null, NUL-terminated UTF-8 text of at most 4096 bytes; consumed synchronously.
     * @param x Integer X coordinate in world-space IU.
     * @param y Integer Y coordinate in world-space IU.
     * @param angle_degrees Finite rotation angle in degrees.
     * @param glyph_width Positive native GAL glyph width.
     * @param glyph_height Positive native GAL glyph height.
     * @return applied on success; error for invalid parameters or host rejection.
     */
    [[nodiscard]] graphics_operation_result bitmap_text(overlay_handle overlay, const char* utf8_text, std::int32_t x,
                                                        std::int32_t y, double angle_degrees, std::int32_t glyph_width,
                                                        std::int32_t glyph_height) const noexcept
    {
        if (!m_graphics || !m_graphics->overlay_bitmap_text || !overlay || !utf8_text ||
            std::strlen(utf8_text) > 4096 || !std::isfinite(angle_degrees) || glyph_width <= 0 || glyph_height <= 0)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(m_graphics->overlay_bitmap_text(
            overlay.value(), utf8_text, x, y, angle_degrees, glyph_width, glyph_height));
    }
    /**
     * @brief Convert a canvas screen-pixel point to world-space IU.
     *
     * @param frame Live primary Eeschema/PCB editor frame with a matching GAL view and canvas.
     * @param point Screen-pixel point to transform.
     * @param absolute True transforms a point including translation; false transforms a vector without translation.
     * @return The converted point, or std::nullopt when the view/canvas is unavailable or inputs are invalid.
     */
    [[nodiscard]] std::optional<world_point> view_to_world(editor_frame_handle frame, screen_point point,
                                                           bool absolute = true) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_to_world || !frame || !detail::finite_point(point))
            return std::nullopt;

        world_point result{};
        const std::int32_t status =
            m_graphics->ui_view_to_world(frame.value(), absolute ? 1 : 0, point.x, point.y, &result.x, &result.y);
        if (status != 1 || !detail::finite_point(result))
            return std::nullopt;

        return result;
    }

    /**
     * @brief Convert a world-space IU point to canvas screen pixels.
     *
     * @param frame Live primary Eeschema/PCB editor frame with a matching GAL view and canvas.
     * @param point World-space point to transform.
     * @param absolute True transforms a point including translation; false transforms a vector without translation.
     * @return The converted point, or std::nullopt when the view/canvas is unavailable or inputs are invalid.
     */
    [[nodiscard]] std::optional<screen_point> view_to_screen(editor_frame_handle frame, world_point point,
                                                             bool absolute = true) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_to_screen || !frame || !detail::finite_point(point))
            return std::nullopt;

        screen_point result{};
        const std::int32_t status =
            m_graphics->ui_view_to_screen(frame.value(), absolute ? 1 : 0, point.x, point.y, &result.x, &result.y);
        if (status != 1 || !detail::finite_point(result))
            return std::nullopt;

        return result;
    }

    /** @brief Read the native GAL zoom scale factor; this is not a pixel or IU length. */
    [[nodiscard]] std::optional<double> view_scale(editor_frame_handle frame) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_get_scale || !frame)
            return std::nullopt;

        double scale{};
        if (m_graphics->ui_view_get_scale(frame.value(), &scale) != 1 || !std::isfinite(scale) || scale <= 0.0)
            return std::nullopt;

        return scale;
    }

    /** @brief Read the GAL viewport center in world-space IU. */
    [[nodiscard]] std::optional<world_point> view_center(editor_frame_handle frame) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_get_center || !frame)
            return std::nullopt;

        world_point center{};
        if (m_graphics->ui_view_get_center(frame.value(), &center.x, &center.y) != 1 || !detail::finite_point(center))
            return std::nullopt;

        return center;
    }

    /** @brief Read the GAL canvas viewport size in screen pixels; zero dimensions are valid. */
    [[nodiscard]] std::optional<screen_pixel_size> screen_size(editor_frame_handle frame) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_get_screen_pixel_size || !frame)
            return std::nullopt;

        screen_pixel_size size{};
        if (m_graphics->ui_view_get_screen_pixel_size(frame.value(), &size.width, &size.height) != 1 ||
            size.width < 0 || size.height < 0)
            return std::nullopt;

        return size;
    }

    /** @brief Read the current world-space GAL viewport extents in IU. */
    [[nodiscard]] std::optional<world_viewport> viewport(editor_frame_handle frame) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_get_viewport || !frame)
            return std::nullopt;

        world_viewport bounds{};
        if (m_graphics->ui_view_get_viewport(frame.value(), &bounds.left, &bounds.top, &bounds.right, &bounds.bottom) !=
                1 ||
            !std::isfinite(bounds.left) || !std::isfinite(bounds.top) || !std::isfinite(bounds.right) ||
            !std::isfinite(bounds.bottom) || bounds.right < bounds.left || bounds.bottom < bounds.top)
            return std::nullopt;

        return bounds;
    }

    /** @brief Request a repaint without changing view or document state. */
    [[nodiscard]] graphics_operation_result refresh(editor_frame_handle frame) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_refresh || !frame)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(m_graphics->ui_view_refresh(frame.value()));
    }

    /** @brief Set a positive finite GAL view scale and request a refresh. */
    [[nodiscard]] graphics_operation_result set_view_scale(editor_frame_handle frame, double scale) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_set_scale || !frame || !std::isfinite(scale) || scale <= 0.0)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(m_graphics->ui_view_set_scale(frame.value(), scale));
    }

    /** @brief Set the world-space GAL viewport center in IU and request a refresh. */
    [[nodiscard]] graphics_operation_result set_view_center(editor_frame_handle frame,
                                                            world_point center) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_set_center || !frame || !detail::finite_point(center))
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(m_graphics->ui_view_set_center(frame.value(), center.x, center.y));
    }

    /** @brief Set one native GAL layer visible or hidden; this is not an AUI docking layer. */
    [[nodiscard]] graphics_operation_result set_layer_visible(editor_frame_handle frame, std::int32_t layer,
                                                              bool visible) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_set_layer_visible || !frame)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(
            m_graphics->ui_view_set_layer_visible(frame.value(), layer, visible ? 1 : 0));
    }

    /** @brief Enable or disable native GAL display-only mode for one layer. */
    [[nodiscard]] graphics_operation_result set_layer_display_only(editor_frame_handle frame, std::int32_t layer,
                                                                   bool display_only) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_set_layer_display_only || !frame)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(
            m_graphics->ui_view_set_layer_display_only(frame.value(), layer, display_only ? 1 : 0));
    }

    /**
     * @brief Fit a world-space rectangle into the GAL viewport with bounded margins.
     *
     * @param frame Live primary Eeschema/PCB editor frame.
     * @param bounds World-space IU rectangle; right must exceed left and bottom must exceed top.
     * @param margin_fraction Per-side fraction of each canvas dimension reserved as empty padding, in [0,0.5).
     */
    [[nodiscard]] graphics_operation_result fit_bounds(editor_frame_handle frame, world_viewport bounds,
                                                       double margin_fraction) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_view_fit_bounds || !frame || !std::isfinite(bounds.left) ||
            !std::isfinite(bounds.top) || !std::isfinite(bounds.right) || !std::isfinite(bounds.bottom) ||
            bounds.left >= bounds.right || bounds.top >= bounds.bottom || !std::isfinite(margin_fraction) ||
            margin_fraction < 0.0 || margin_fraction >= 0.5)
            return graphics_operation_result::error;

        return detail::map_graphics_operation_result(m_graphics->ui_view_fit_bounds(
            frame.value(), bounds.left, bounds.top, bounds.right, bounds.bottom, margin_fraction));
    }

  private:
    const KUA_GraphicsApi* m_graphics{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_GRAPHICS_CLIENT_HPP
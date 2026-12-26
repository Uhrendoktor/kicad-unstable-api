# C++ Graphics and GAL overlay client

`graphics_client.hpp` is a header-only C++ facade over the existing `KUA_GraphicsApi` table. It wraps editor-scoped overlay tokens, geometric drawing and copied GAL view values without exposing KiCad canvas/VIEW pointers or changing the C ABI.

## Lifetime and threading

The client borrows the immutable Graphics table from a v1 `KUA_HostApi`; the host descriptor and table must outlive the client. An overlay token is editor-scoped and must be explicitly destroyed before the owning editor closes. The token wrapper does not own the canvas or extend native lifetime.

All methods remain subject to the KUA GUI-thread and editor-context rules. The client does not queue operations or validate native liveness independently. The host remains authoritative for stale/foreign handles.

## Coordinate types

`world_point` and `world_viewport` use KiCad world-space internal units (IU). `screen_point` and `screen_pixel_size` use GAL canvas screen pixels. `view_to_world()` and `view_to_screen()` distinguish absolute point transforms (include view translation) from vector transforms (exclude translation). The GAL view scale is a dimensionless native scale factor, not a length.

## Operations

| C++ method | C ABI member | Contract |
| --- | --- | --- |
| `create_overlay(frame)` | `overlay_create` | Returns an optional editor-scoped overlay token. |
| `destroy_overlay/clear_overlay` | `overlay_destroy/overlay_clear` | Explicit release or geometry clear. |
| `set_style/line/circle/rectangle/segment/arc/bitmap_text` | `overlay_set_style/overlay_line/overlay_circle/overlay_rectangle/overlay_segment/overlay_arc/overlay_bitmap_text` | Validates finite coordinates, normalized RGBA channels and non-negative dimensions/angles before forwarding. Segment width and circle/arc radius use IU; arc angles use degrees. Bitmap text is synchronously consumed, limited to 4096 UTF-8 bytes, and requires positive glyph dimensions. |
| `polygon(points)` / `polyline(points)` | `overlay_polygon/overlay_polyline` | Copies typed `world_point` values into a synchronous interleaved coordinate array; polygon accepts 3–4096 points and polyline 2–4096 points. |
| `view_to_world/view_to_screen` | `ui_view_to_world/ui_view_to_screen` | Returns an optional copied point; no native pointer or output buffer escapes. |
| `view_scale/view_center/screen_size/viewport` | `ui_view_get_*` | Returns optional copied view state. Zero screen dimensions remain valid. |
| `refresh/set_view_scale/set_view_center/fit_bounds` | `ui_view_*` | Performs native view operations on the GUI thread. Bounds use IU and margin fraction is in `[0,0.5)`. |
| `set_layer_visible/set_layer_display_only` | `ui_view_set_layer_visible/ui_view_set_layer_display_only` | Set a native GAL layer ID; these are not AUI docking layer indices. |

`graphics_operation_result` maps native `1` to `applied` and every other result to `error`; these members document no zero/`not_applied` outcome. Getter/transform methods use `std::optional` and only return values after the host reports success and the wrapper validates the copied result.

## Explicit limitations

This client does not implement native item selection, tool-manager dispatch, preview contexts or an authoritative topmost/pixel-visible hit test. The existing candidate-query API is geometric only: it is not guaranteed to match renderer stacking/hidden-item state, so it must not be used as if it were the active editor's hover or selection engine.

## Example

```cpp
#include <kicad_unstable_api/graphics_client.hpp>

kua::graphics_client graphics(host);
auto overlay = graphics.create_overlay(editor_frame);
if (overlay) {
    graphics.set_style(*overlay, kua::rgba_color{0.1, 0.6, 1.0, 1.0}, kua::rgba_color{0.1, 0.6, 1.0, 0.2}, 2.0, true, true);
    graphics.circle(*overlay, kua::world_point{0.0, 0.0}, 1000000.0);
    const auto cursor = graphics.view_to_world(editor_frame, kua::screen_point{mouse_x, mouse_y});
    graphics.refresh(editor_frame);
    graphics.destroy_overlay(*overlay);
}
```

Keep overlay and frame handles only while their native editor/view owners are alive. Destroy the overlay on the GUI thread before editor teardown; the wrapper does not automatically destroy it.
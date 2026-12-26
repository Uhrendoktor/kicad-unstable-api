# KUA Host API reference

This reference describes the fixed-layout `KUA_HostApi` root descriptor and its capability tables in [`extension_api.h`](../../include/kicad_unstable_api/extension_api.h). The public header is the source of truth for exact C signatures and field order. `abi_version` selects the complete fixed v1 layout; a NULL capability pointer means that capability is unavailable. Fixed v1 structures do not use blanket `struct_size` checks. Every exposed host function, extension lifecycle callback, public struct/field, callback typedef and enum value has a Doxygen comment in that header covering its purpose, use scenario, arguments and return behavior. This page adds grouped behavior and ownership guidance; it is not a promise of compatibility with future KiCad releases.

**Current surface:** 191 capability operations in `KUA_EXTENSION_ABI_V1`, grouped into Core, Dispatch, Editor, Windows, Menus, Docking, Properties and Graphics tables. The ABI version selects the complete v1 layout; optional capabilities are represented by NULL table pointers. Do not reinterpret a different ABI version as v1.

## Common contract

- Except `log` and `post_to_gui`, native UI/editor operations are GUI-thread-only. Call them from `on_editor_window_created` or from a callback queued with `post_to_gui`.
- Handles are opaque `uint64_t` tokens, not pointers. Zero is generally an invalid handle; the exact return convention is documented by the operation.
- Handles are tied to the owning editor/window. Native destruction invalidates affected handles and callback tokens. Do not retain a handle after its owner is destroyed or use it from another editor.
- C strings passed into a function are UTF-8 and are read only for that call. Callback-provided string pointers are callback-scoped; copy them before returning.
- C++ exceptions thrown by `KUA_GetExtension` or later extension callbacks are caught by the host and logged; an entry-point exception rejects and unloads the candidate module, void notifications are contained, and value-returning callbacks receive a value-initialized fallback (null for a pointer). A throwing initializer rejects the extension and a throwing PropertyGrid pre-change callback vetoes the edit.
- Several output APIs use a required-byte-count convention; others return only success/failure and truncate. Read each operation's description below rather than assuming one global string contract.
- Return values are intentionally operation-specific. Common values are `1` for success, `0` for a native type mismatch/no-op or rejected native operation, `-1` for invalid input/handle/thread, and `0` for handle-producing functions on failure. Counts and queries have their own conventions.

## Return-value conventions

The C ABI intentionally uses operation-specific results; do not treat every `int32_t` as a Boolean or as a generic success flag.

- **Status operations** generally return `1` when a native mutation or binding succeeds, `0` when the requested native operation is not applied (for example an absent item or a native veto), and `-1` for invalid arguments, stale/wrong-type handles or calls from the wrong thread. The function entry identifies exceptions.
- **Boolean queries** return `1` for true, `0` for false and usually `-1` for an invalid handle or unsupported type.
- **Count/index queries** return the count or zero-based index; negative results represent an invalid query or a missing selection where documented.
- **Handle-producing functions** return a nonzero opaque handle on success and `0` on failure.
- **String/output functions** either return the required UTF-8 byte length (excluding NUL) or a success/error status such as `1`/`-1`. The individual entry documents whether a NULL/zero-capacity length query is supported and whether output is truncated.
- **Void notifications** return no value. A throwing value-returning extension callback is caught and receives a value-initialized fallback (`0` for integers and `NULL` for pointers).

## Per-function return contracts

This section is normative for the integer result returned by each listed host-table member. It complements the operation descriptions in the function index; it does not collapse all `int32_t` results into a single success convention.

### Operations returning `1` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->graphics->overlay_destroy` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->graphics->overlay_clear` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->graphics->overlay_set_style` | Returns `1` after applying the style and refreshing the canvas; returns `-1` for a non-finite colour channel/line width, a negative width, a channel outside `[0,1]`, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_line` | Draws a line from finite world-space IU coordinates; returns `1` on success or `-1` for non-finite coordinates, an unavailable overlay/canvas, or a disallowed GUI-thread/lifecycle call. It does not use `0`. |
| `host->graphics->overlay_circle` | Draws a circle from a finite center and finite non-negative radius in IU; returns `1` on success or `-1` for non-finite values, a negative radius, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_rectangle` | Draws a rectangle from finite world-space IU corner coordinates; returns `1` on success or `-1` for non-finite coordinates, an unavailable overlay/canvas, or a disallowed GUI-thread/lifecycle call. It does not use `0`. |
| `host->windows->ui_window_set_text` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_sizer_add` | Returns `1` after attaching the child to the sizer; returns `-1` for invalid sizer/child handles, unsupported child kinds, a window already in a sizer, cross-editor ownership, an already-parented/owned sizer, a cycle, negative `proportion` or `border`, or a call off the GUI thread. It never returns `0`. |
| `host->windows->ui_window_set_sizer` | Returns `1` after installing the sizer (also when it is already the window's root sizer); returns `-1` for invalid handles, a sizer already parented or owned by another window, a sizer-tree cycle, or a sizer containing a window outside the target window's descendant tree. It never returns `0`. |
| `host->windows->ui_notebook_set_selection` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->menus->ui_menu_append` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->menus->ui_menu_delete` | Returns `1` after deleting the matching existing item (detaching a KUA-owned submenu when supported); returns `-1` for an invalid menu, an ID that does not resolve to an item in the menu/submenu hierarchy, a popup-active menu, or a call off the GUI thread. |
| `host->menus->ui_menu_unbind` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->docking->ui_aui_update` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_window_unobserve` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_text_ctrl_set_value` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_check_box_set_value` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_choice_clear` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_choice_set_selection` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_window_enable` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_window_raise` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_window_set_focus` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_window_set_size` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->windows->ui_window_set_position` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->menus->ui_menu_bar_set_label` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->menus->ui_menu_enable` | Returns `1` after enabling/disabling the matching existing item; returns `-1` for an invalid menu, an ID that does not resolve to an item, or a call off the GUI thread. |
| `host->menus->ui_menu_set_label` | Returns `1` after changing the matching existing item's label; returns `-1` for a NULL label, invalid menu, an ID that does not resolve to an item, or a call off the GUI thread. |
| `host->menus->ui_menu_destroy` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->docking->ui_aui_pane_show` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_set_string` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_set_label` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_set_help` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_set_attribute_string` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_set_attribute_bool` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_set_attribute_int` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_set_attribute_float` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_clear_attribute` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_append_category` | Returns `1` when the category row is appended and resolves as a category; returns `-1` for a null label, null/empty name, invalid grid handle, duplicate property name, or a result that is not a category. It never returns `0`. |
| `host->properties->ui_property_grid_append_string` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_append_bool` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_append_int` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_append_float` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->properties->ui_property_grid_append_string_in_category` | Returns `1` after appending under the named category; returns `-1` for null/empty category or property name, null label/value, invalid grid, missing/non-category parent, duplicate property name, or a failed native append. It never returns `0`. |
| `host->properties->ui_property_grid_append_bool_in_category` | Returns `1` after appending under the named category; returns `-1` for null/empty category or property name, null label, invalid grid, missing/non-category parent, duplicate property name, or a failed native append. It never returns `0`. |
| `host->properties->ui_property_grid_append_int_in_category` | Returns `1` after appending under the named category; returns `-1` when the value is outside the platform's native `long` range, category/name/label is invalid, the parent is missing/not a category, the property name already exists, or the native append fails. It never returns `0`. |
| `host->properties->ui_property_grid_append_float_in_category` | Returns `1` after appending under the named category; returns `-1` for a non-finite value, invalid category/name/label/grid, missing/non-category parent, duplicate property name, or failed native append. It never returns `0`. |
| `host->properties->ui_property_grid_insert_string_before` | Returns `1` after inserting before the named sibling; returns `-1` for invalid strings/grid, missing anchor, an anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`. |
| `host->properties->ui_property_grid_insert_bool_before` | Returns `1` after inserting before the named sibling; returns `-1` for invalid names/label/grid, missing anchor, an anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`. |
| `host->properties->ui_property_grid_insert_int_before` | Returns `1` after inserting before the named sibling; returns `-1` for an integer outside the platform's native `long` range, invalid names/label/grid, missing anchor, anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`. |
| `host->properties->ui_property_grid_insert_float_before` | Returns `1` after inserting before the named sibling; returns `-1` for a non-finite value, invalid names/label/grid, missing anchor, an anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`. |
| `host->properties->ui_property_grid_unbind_event` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->graphics->ui_view_refresh` | Resolve the live primary Eeschema/PCB editor's matching GAL view/canvas pair and call `EDA_DRAW_PANEL_GAL::Refresh(false)` to request repaint without background erasure or changing camera, layer, document, selection or undo state. Returns `1` after issuing the request; returns `-1` for an invalid/unavailable or mismatched frame/view/canvas, a wrong-thread call or disabled host callbacks. It never returns `0`. |
| `host->graphics->ui_view_set_layer_visible` | Returns `1` and refreshes the canvas after calling KiCad's native GAL setter; an unknown GAL layer ID is ignored by KiCad and still returns `1`. Returns `-1` unless `visible` is exactly `0` or `1`, the frame/view/canvas is live, and the call is permitted on the GUI thread. |
| `host->graphics->ui_view_set_layer_display_only` | Returns `1` and refreshes the canvas after calling KiCad's native GAL setter; an unknown GAL layer ID is ignored by KiCad and still returns `1`. Returns `-1` unless `display_only` is exactly `0` or `1`, the frame/view/canvas is live, and the call is permitted on the GUI thread. |
| `host->graphics->ui_view_set_scale` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->graphics->ui_view_set_center` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->graphics->ui_view_fit_bounds` | Returns `1` after fitting and refreshing the view; returns `-1` for non-finite or degenerate bounds, a margin outside `[0, 0.5)`, an unavailable frame/view/canvas, a non-positive canvas size, or a GUI-thread violation. This member does not use `0`. |
| `host->docking->ui_aui_restore_maximized_pane` | Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles, an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does not use `0`. |
| `host->graphics->overlay_segment` | Returns `1` after drawing and refreshing; returns `-1` for non-finite coordinates/width, negative width, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_arc` | Returns `1` after drawing and refreshing; returns `-1` for non-finite center/radius/angles, negative radius, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_polygon` | Returns `1` after drawing and refreshing; returns `-1` for a null point array, fewer than 3 or more than 4096 points, non-finite coordinates, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_polyline` | Returns `1` after drawing and refreshing; returns `-1` for a null point array, fewer than 2 or more than 4096 points, non-finite coordinates, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_bitmap_text` | Returns `1` after drawing and refreshing; returns `-1` for null text, text longer than 4096 bytes, a non-finite angle, non-positive glyph dimensions, or an unresolved overlay/canvas. It never returns `0`. |

### Eeschema sheet-path count and indexed lookup

| Host-table member | Exact result semantics |
| --- | --- |
| `host->editor->ui_schematic_get_sheet_path_count` | Returns `1` and writes the full active-root schematic path count; returns `-1` for a null count pointer, invalid/stale editor frame, mismatched root document UUID, PCB Editor, or a call off the GUI thread. The count output is untouched on `-1`. |
| `host->editor->ui_schematic_get_sheet_path_at` | Returns the required UTF-8 byte length excluding NUL, `0` for an out-of-range index without modifying the buffer, or `-1` for invalid arguments/handles, a mismatched root document UUID, PCB Editor, or a call off the GUI thread. A NULL buffer is valid only with zero capacity; a non-NULL buffer is NUL-terminated and truncated to capacity minus one. |

### Project net-class snapshots

The project is resolved through the owning primary editor frame's KIWAY. Index
zero is the default class and the remaining names follow the native map's
lexical order. These are copied explicit values only: `-1` means a dimension
is unspecified; inherited/effective values and net assignments are not
calculated.

| Function | Contract |
|---|---|
| `host->editor->ui_project_get_net_class_count` | Return the number of explicit classes including the default class; return zero when no project net settings are loaded, or -1 when the frame/KIWAY/thread cannot be resolved. |
| `host->editor->ui_project_get_net_class_name` | Return the required UTF-8 byte length excluding NUL. NULL/zero is a length query. A short buffer is left completely unchanged; an out-of-range index or unavailable settings returns zero without writing. |
| `host->editor->ui_project_get_net_class_properties` | Copy the nine explicit electrical dimensions and the default-class flag into `KUA_NetClassProperties`; returns 1 on success, 0 for a missing index/settings, or -1 on invalid context/output. |

### Bounded UTF-8 output returning `1` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->windows->ui_window_get_class_name` | Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1` for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not use `0`. |
| `host->windows->ui_notebook_get_page_text` | Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1` for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not use `0`. |
| `host->menus->ui_menu_bar_get_label` | Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1` for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not use `0`. |
| `host->menus->ui_menu_get_label` | Returns `1` after writing the matching existing item's NUL-terminated UTF-8 label (truncated to fit when necessary); returns `-1` for an invalid buffer/capacity, menu, an ID that does not resolve to an item, or a call off the GUI thread. |
| `host->properties->ui_property_grid_get_string` | Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1` for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not use `0`. |
| `host->properties->ui_property_grid_get_label` | Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1` for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not use `0`. |
| `host->properties->ui_property_grid_get_help` | Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1` for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not use `0`. |
| `host->windows->ui_choice_get_string_selection` | Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1` for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not use `0`. |

### Coordinate transforms returning `1` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->graphics->ui_view_to_world` | Returns `1` after writing both world-coordinate outputs; returns `-1` for NULL output pointers, `absolute` other than `0`/`1`, non-finite screen inputs or transformed world outputs, an unavailable/stale view, or a GUI-thread violation. Output pointers are unchanged on `-1`; this member does not use `0`. |
| `host->graphics->ui_view_to_screen` | Returns `1` after writing both screen-coordinate outputs; returns `-1` for NULL output pointers, `absolute` other than `0`/`1`, non-finite world inputs or transformed screen outputs, an unavailable/stale view, or a GUI-thread violation. Output pointers are unchanged on `-1`; this member does not use `0`. |

### Document identity returning a UTF-8 byte length or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->editor->ui_document_get_identity` | Returns the required UTF-8 byte length excluding NUL; a null buffer with zero capacity is a valid length query, and a supplied buffer is NUL-terminated and truncated to capacity minus one. Returns `-1` for an invalid frame, unavailable document UUID, a null buffer with nonzero capacity, or a calling-thread violation. |

### Document item-class lookup returning a UTF-8 byte length, 0 or -1

| Host-table member | Exact result semantics |
| --- | --- |
| `host->editor->ui_document_get_item_class` | Returns the required UTF-8 byte length excluding NUL; a null buffer with zero capacity is a valid length query, and a supplied buffer is NUL-terminated and truncated to capacity minus one. Returns 0 when a well-formed UUID is not found on the supplied sheet path, without modifying the buffer. Eeschema accepts any valid full sheet-instance path beneath the active root schematic, including a non-displayed sheet; separate paths remain addressable when they share a screen. Returns -1 for invalid arguments/UUID/buffer, a mismatched document, a malformed or non-existent path beneath that root, an unavailable frame, or a calling-thread violation. Demonstrated by the [C11 selection identity inspector](../../examples/c/selection-identity-inspector/README.md). |

### Document item bounds lookup returning 1, 0 or -1

| Host-table member | Exact result semantics |
| --- | --- |
| `host->editor->ui_document_get_item_bounds` | Returns 1 when a well-formed UUID resolves in the matching document and supplied sheet path, writing `has_bounds` and all four world-space IU coordinates; Eeschema accepts any valid full sheet-instance path beneath the active root schematic, even when that sheet is not displayed, and preserves distinct paths that share one screen; a missing/uninitialized `BOX2I` is represented by `has_bounds=0` and zero coordinates. Returns 0 when a well-formed UUID is not found, without modifying outputs. Returns -1 for null/invalid arguments, malformed UUID, foreign document/sheet, invalid frame, overlapping output storage, or a calling-thread violation; no output is modified on error. |


The [C11 selection-framing example](../../examples/c/selection-framing/README.md) demonstrates `ui_document_focus_items` with a native menu command and checks that the current selection remains unchanged.

### Selection mutation returning `1`, `0` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->editor->ui_selection_set_item_selected` | Returns 1 when the item has the requested selection state, 0 when a well-formed UUID is not found, and -1 for a mismatched document, invalid/foreign sheet path, invalid UUID/selected value/handle, unavailable editor view, or a calling-thread violation. |
| `host->editor->ui_selection_clear` | Returns 1 after clearing the active selection (including when already empty), and -1 for a mismatched document, invalid/foreign sheet path/handle, unavailable editor view, or a calling-thread violation. |
| `host->editor->ui_document_focus_item` | Focus a UUID-resolved native item's non-degenerate bounding box in the current GAL viewport; the [C11 selection-framing example](../../examples/c/selection-framing/README.md) uses it for a single selected item. Returns 1 on success, 0 when the item is missing or has unusable bounds, and -1 for invalid identity, context or thread. |
| `host->editor->ui_document_focus_items` | Returns 1 after fitting the union of all requested item bounds and refreshing the view; returns 0 when any well-formed item UUID is not found or any item has no usable non-degenerate bounds; returns -1 for invalid arguments/UUID/margin, a mismatched document or sheet, an unavailable frame/view/canvas, or a calling-thread violation. |
| `host->editor->ui_action_get_count` | Returns the count of actions supplied by the owning KIFACE's virtual GetActions() method (zero is valid), or -1 for an invalid/stale/non-primary editor frame, an unavailable native KIFACE, or a call off the GUI thread. |
| `host->editor->ui_action_get_descriptor` | Returns 1 after copying one fixed-size v1 descriptor and both UTF-8 strings, 0 when the index is outside the current action list, or -1 for a null descriptor pointer, null/zero-capacity/overlapping outputs, insufficient string capacity, an invalid frame/KIFACE or a call off the GUI thread. No output is modified on failure. |

### Selection identity and observer results

| Host-table member | Exact result semantics |
| --- | --- |
| `host->editor->ui_selection_get_item_identity` | Returns `1` after populating the requested item-identity outputs; returns `-1` for invalid output buffers/capacities, editor or selection handles, an invalid item index, or a missing/ambiguous schematic sheet-instance path. This member does not use `0`. |
| `host->editor->ui_selection_get_item_bounds` | Returns `1` after copying the selected item's bounds-availability flag and all four world-space IU coordinates; items without an initialized native bounding box receive `has_bounds=0` and zero coordinates. Returns `-1` for invalid arguments, editor/selection handles, an invalid index/item, overlapping output storage, or a calling-thread violation. No output is modified on failure. |
| `host->editor->ui_selection_observe` | Nonzero observer token on success; returns `0` for a null callback, invalid frame, timer-start failure, or a call off the GUI thread. |
| `host->editor->ui_selection_unobserve` | Returns `1` when the observer is removed; returns `-1` for an unknown/stale token or a call off the GUI thread. It never returns `0`. |
| `host->graphics->ui_canvas_input_subscribe` | Nonzero subscription token on success; returns `0` for a null callback, invalid/stale/non-primary frame, unavailable canvas/view or a call off the GUI thread. |
| `host->graphics->ui_canvas_input_unsubscribe` | Returns `1` when the subscription is removed; returns `-1` for an unknown/stale token or a call off the GUI thread. This member does not use `0`. |
| `host->editor->ui_symbol_editor_open` | Returns a nonzero stable root handle for the native Symbol Editor owned by the supplied live primary Eeschema frame; repeated calls in that project return the same handle. Returns `0` for PCB Editor, invalid/stale/non-root Eeschema handles, unavailable KIWAY/player or a call off the GUI thread. The [opt-in C11 window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md) demonstrates open/reuse and opaque-root enumeration; it does not load or select a library symbol. |

### Menu item snapshots returning `1` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->menus->ui_menu_get_item_details` | Returns 1 after copying item ID, kind, enabled/checked state, submenu presence, label and help text; returns -1 for a stale/foreign menu, invalid item index, null or overlapping output storage, undersized string buffers, or a call off the GUI thread. No output is modified on failure. |

### Native operations returning `1`, `0` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->menus->ui_menu_popup` | Returns `1` when wxWindow::PopupMenu displays the menu, `0` when the native call declines to display it, and `-1` for invalid/cross-editor handles, a borrowed/attached/submenu menu, a reentrant popup, or a call off the GUI thread. |
| `host->windows->ui_window_destroy` | Returns `1` when the native operation succeeds, `0` when wxWindow::Destroy() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->windows->ui_window_show` | `show == 0` hides the window; any nonzero value shows it. Returns `1` when `wxWindow::Show(show != 0)` returns true, `0` when it returns false (for example, no visibility-state change), and `-1` when the window handle is invalid/stale. |
| `host->windows->ui_window_layout` | Returns `1` when the native operation succeeds, `0` when wxWindow::Layout() returns false for the valid window, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->windows->ui_notebook_add_page` | Returns `1` when wxNotebook::AddPage() succeeds and `0` when it returns false; returns `-1` for invalid notebook/page handles or types, different editor frames, a page that is not a direct notebook child, a null label, or a call off the GUI thread. |
| `host->windows->ui_notebook_insert_page` | Returns `1` when wxNotebook::InsertPage() succeeds and `0` when it returns false; returns `-1` for invalid notebook/page handles or types, different editor frames, an index greater than page_count, a page that is not a direct notebook child, a null label, or a call off the GUI thread. |
| `host->windows->ui_notebook_remove_page` | Returns `1` when wxNotebook::RemovePage() succeeds and the page remains alive, and `0` when the native call returns false; returns `-1` for an invalid notebook handle/type, an index outside the current page range, or a call off the GUI thread. |
| `host->windows->ui_notebook_set_page_text` | Returns `1` when the native operation succeeds, `0` when wxNotebook::SetPageText() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->windows->ui_notebook_delete_page` | Returns `1` when wxNotebook::DeletePage() succeeds and the page's window-destroy hook invalidates its KUA handles, and `0` when the native call returns false; returns `-1` for an invalid notebook handle/type, an index outside the current page range, or a call off the GUI thread. |
| `host->menus->ui_menu_bar_append` | Returns `1` when the native operation succeeds, `0` when wxMenuBar::Append() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->menus->ui_menu_bar_remove` | Returns `1` when the native operation succeeds, `0` when wxMenuBar::Remove(index) returns no detached wxMenu (for example, the index is not populated), and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->menus->ui_menu_bar_insert` | Returns `1` when the native operation succeeds, `0` when wxMenuBar::Insert() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->menus->ui_menu_insert` | Returns `1` when the native operation succeeds, `0` when wxMenu::Insert() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->menus->ui_menu_append_separator` | Returns `1` when the native operation succeeds, `0` when wxMenu::AppendSeparator() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->menus->ui_menu_insert_separator` | Returns `1` when the native operation succeeds, `0` when wxMenu::InsertSeparator() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->docking->ui_aui_add_pane` | Returns `1` when the native operation succeeds, `0` when wxAuiManager::AddPane() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->docking->ui_aui_detach_pane` | Returns `1` when the native operation succeeds, `0` when wxAuiManager::DetachPane() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->docking->ui_aui_insert_pane` | Returns `1` when the native operation succeeds, `0` when wxAuiManager::InsertPane() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->docking->ui_aui_load_perspective` | Returns `1` when the native operation succeeds, `0` when wxAuiManager::LoadPerspective() returns false, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations. |
| `host->menus->ui_menu_append_submenu` | Returns `1` when the native operation succeeds, `0` when wxMenu::Append(submenu) returns false, and `-1` for invalid arguments, handles, an ID already present in the parent menu's child-item hierarchy, unsupported native object types, or calling-thread violations. |
| `host->menus->ui_menu_insert_submenu` | Returns `1` when the native operation succeeds, `0` when wxMenu::Insert(submenu) returns false, and `-1` for invalid arguments, handles, an ID already present in the parent menu's child-item hierarchy, invalid indices, unsupported native object types, or calling-thread violations. |

### Menu check state returning `1`, `0` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->menus->ui_menu_check` | `id` must resolve to an existing checkable item. Returns `1` when its checked state matches the requested value after the call, `0` when it does not, and `-1` for an invalid menu, missing/non-checkable item, or calling-thread violation. |

### PropertyGrid typed values returning `1`, `0` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->properties->ui_property_grid_set_bool` | Returns `1` when the typed value is assigned, `0` when the existing property has a different native property type, and `-1` for an invalid name/handle/value, a value outside the supported native range, or a calling-thread violation. |
| `host->properties->ui_property_grid_get_bool` | Returns `1` when the output value is written, `0` when the existing property has a different native property type, and `-1` for an invalid name/handle/output pointer or a calling-thread violation. |
| `host->properties->ui_property_grid_set_int` | Returns `1` when the typed value is assigned, `0` when the existing property has a different native property type, and `-1` for an invalid name/handle/value, a value outside the supported native range, or a calling-thread violation. |
| `host->properties->ui_property_grid_get_int` | Returns `1` when the output value is written, `0` when the existing property has a different native property type, and `-1` for an invalid name/handle/output pointer or a calling-thread violation. |
| `host->properties->ui_property_grid_set_float` | Returns `1` when the typed value is assigned, `0` when the existing property has a different native property type, and `-1` for an invalid name/handle/value, a value outside the supported native range, or a calling-thread violation. |
| `host->properties->ui_property_grid_get_float` | Returns `1` when the output value is written, `0` when the existing property has a different native property type, and `-1` for an invalid name/handle/output pointer or a calling-thread violation. |

### PropertyGrid attribute getters returning `1`, `0` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->properties->ui_property_grid_get_attribute_string` | Returns `1` when the attribute value is written to the output, `0` when the attribute is absent or stored as a different wxVariant type, and `-1` for invalid arguments, property/grid handles, output pointers, or calling-thread violations. |
| `host->properties->ui_property_grid_get_attribute_bool` | Returns `1` when the attribute value is written to the output, `0` when the attribute is absent or stored as a different wxVariant type, and `-1` for invalid arguments, property/grid handles, output pointers, or calling-thread violations. |
| `host->properties->ui_property_grid_get_attribute_int` | Returns `1` when the attribute value is written to the output, `0` when the attribute is absent or stored as a different wxVariant type, and `-1` for invalid arguments, property/grid handles, output pointers, or calling-thread violations. |
| `host->properties->ui_property_grid_get_attribute_float` | Returns `1` when the attribute value is written to the output, `0` when the attribute is absent or stored as a different wxVariant type, and `-1` for invalid arguments, property/grid handles, output pointers, or calling-thread violations. |

### PropertyGrid deletion returning `1`, `0` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->properties->ui_property_grid_delete` | Returns `1` when the named property is deleted, `0` when the property name is valid but no such property exists, and `-1` for invalid arguments, grid handles, or calling-thread violations. |

### AUI pane snapshots returning `1`, `0` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->docking->ui_aui_get_pane_state` | Returns `1` after copying the pane snapshot into the caller's struct, `0` when the valid AUI manager has no managed pane with that name, and `-1` for an invalid struct size, manager/window handle, or calling-thread violation. |
| `host->docking->ui_aui_pane_get_details` | Returns `1` after copying the pane snapshot into the caller's struct, `0` when the valid AUI manager has no managed pane with that name, and `-1` for an invalid struct size, manager/window handle, or calling-thread violation. |

### AUI pane operations returning `1`, `0` or `-1`

| Host-table member | Exact result semantics |
| --- | --- |
| `host->docking->ui_aui_pane_set_caption` | Returns `1` after changing the caption, `0` when the manager has no pane for the supplied window handle, and `-1` for a null caption, caption longer than 4096 bytes, invalid manager/window handle, or GUI-thread violation. |
| `host->docking->ui_aui_pane_set_sizes` | Returns `1` after applying best/minimum/maximum sizes, `0` when the manager has no pane for the supplied window handle, and `-1` unless each size pair is `(-1,-1)` or non-negative and the minimum does not exceed the maximum. |
| `host->docking->ui_aui_pane_set_floating_geometry` | Returns `1` after applying floating geometry, `0` when the manager has no pane for the supplied window handle, and `-1` unless width/height are both `(-1,-1)` or both non-negative, or when the manager/window handle is invalid. |
| `host->docking->ui_aui_pane_set_flags` | Returns `1` after applying the selected pane flags, `0` when the manager has no pane for the supplied window handle, and `-1` when the flag mask contains unknown bits, values contain bits outside the mask, or the manager/window handle is invalid. |
| `host->docking->ui_aui_pane_set_dock_location` | Returns 1 after setting the pane's direction/layer/row/position (call ui_aui_update to apply it), 0 when the valid manager has no pane for the supplied window handle, and -1 for a direction outside KUA_AuiDirection, negative layer/row/position values, nonzero layer/row/position for KUA_AUI_CENTER, an invalid manager/window handle, or a GUI-thread violation. |
| `host->docking->ui_aui_maximize_pane` | Returns `1` after maximizing the managed pane and updating the manager, `0` when the valid manager has no pane for the window handle, and `-1` for an invalid manager/window handle or unavailable manager. |
| `host->docking->ui_aui_restore_pane` | Returns `1` after restoring the managed pane and updating the manager, `0` when the valid manager has no pane for the window handle, and `-1` for an invalid manager/window handle or unavailable manager. |
| `host->docking->ui_aui_pane_apply_preset` | Returns `1` after applying the requested preset, `0` when the manager has no pane for the supplied window handle, and `-1` for a preset outside the declared preset range or invalid manager/window handle. |
| `host->docking->ui_aui_load_pane_info` | Returns `1` after validating and applying the pane snapshot, `0` when the valid manager has no pane for the supplied window handle, and `-1` for null/empty/over-16-KiB or structurally incomplete serialized data, invalid manager/window handles, a mismatched native pane/window, an invalid candidate, or a pane-name collision. |
| `host->docking->ui_aui_pane_set_icon` | Returns `1` after copying the RGBA icon into pane state, `0` when the valid manager has no pane for the supplied window handle, and `-1` for null pixels, zero or greater-than-256 dimensions, a byte count other than `width * height * 4`, or invalid manager/window handles. |
| `host->docking->ui_aui_pane_clear_icon` | Returns `1` after clearing the pane icon, `0` when the valid manager has no pane for the supplied window handle, and `-1` when the manager/window pair cannot be resolved. |

## Function index

The examples below use `host-><capability>-><operation>`. Check the capability pointer before use; a non-NULL capability table has the complete fixed v1 layout.


### Host services

Host logging and the only supported cross-thread entry to GUI work.

| Function | Contract |
|---|---|
| `host->core->log` | Write a diagnostic message to the host log. |
| `host->dispatch->post_to_gui` | Queue a callback for the editor GUI thread; returns 1 when queued and 0 when rejected. |

### GAL overlays

Overlays are transient and owned by a native `KIGFX::VIEW`. Coordinates are KiCad world coordinates in internal units (IU), not screen pixels. Overlay handles are tied to the originating editor frame and are removed automatically on frame close. The buildable [C11 GAL overlay and view example](../../examples/c/graphics-overlay-view/README.md) exercises the drawing primitives and the view-state/coordinate APIs in Eeschema and PCB Editor.

| Function | Contract |
|---|---|
| `host->graphics->overlay_create` | Create an overlay for a KUA editor-window handle. The host resolves the registered native canvas and view; extensions do not pass KiCad object pointers. |
| `host->graphics->overlay_destroy` | Remove and release an overlay handle. |
| `host->graphics->overlay_clear` | Remove all geometry from an overlay without destroying it. |
| `host->graphics->overlay_set_style` | Returns `1` after applying the style and refreshing the canvas; returns `-1` for a non-finite colour channel/line width, a negative width, a channel outside `[0,1]`, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_line` | Draw a line between two finite world-coordinate points in IU. |
| `host->graphics->overlay_circle` | Draws a circle from a finite center and finite non-negative radius in IU; returns `1` on success or `-1` for non-finite values, a negative radius, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_rectangle` | Draw a rectangle from two finite world-coordinate corners in IU. |
| `host->graphics->overlay_segment` | Returns `1` after drawing and refreshing; returns `-1` for non-finite coordinates/width, negative width, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_arc` | Returns `1` after drawing and refreshing; returns `-1` for non-finite center/radius/angles, negative radius, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_polygon` | Returns `1` after drawing and refreshing; returns `-1` for a null point array, fewer than 3 or more than 4096 points, non-finite coordinates, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_polyline` | Returns `1` after drawing and refreshing; returns `-1` for a null point array, fewer than 2 or more than 4096 points, non-finite coordinates, or an unresolved overlay/canvas. It never returns `0`. |
| `host->graphics->overlay_bitmap_text` | Returns `1` after drawing and refreshing; returns `-1` for null text, text longer than 4096 bytes, a non-finite angle, non-positive glyph dimensions, or an unresolved overlay/canvas. It never returns `0`. |

### Windows and controls

Window handles are opaque and editor-scoped. `ui_window_get_handle` wraps a borrowed native window belonging to a registered primary editor root or the native Symbol Editor root; `ui_window_create` creates KUA-owned children. Symbol Editor roots support generic window/class/top-level enumeration and lifecycle observation, but not primary document, selection or GAL accessors. Native windows own their child controls; destroying an owner invalidates descendant handles. Child/top-level enumeration returns a count and writes up to the supplied capacity.

| Function | Contract |
|---|---|
| `host->windows->ui_window_get_handle` | Wrap a wxWindow pointer in a frame-scoped opaque handle. This pointer-taking helper is intended for C++ extensions using wxWidgets directly; ordinary C extensions use KUA window handles. |
| `host->windows->ui_window_get_native_window` | Return the borrowed wxWindow represented by a KUA window handle for C++ UI integration. The pointer is valid only while the native window is alive and must not be deleted; C callers must not dereference it. |
| `host->editor->ui_symbol_editor_open` | Open or activate the native Symbol Editor owned by an Eeschema frame and return its stable frame-scoped root handle. Repeated calls reuse the same player; this does not load a library item. |
| `host->windows->ui_window_create` | Create a supported native child window using a `KUA_UiWindowKind`; the returned handle inherits the parent's editor scope. `id == -1` selects `wxID_ANY`. The `style` value is consumed only by dialog, frame and notebook constructors. |
| `host->windows->ui_window_destroy` | Request native destruction and invalidate KUA handles for the destroyed window tree. |
| `host->windows->ui_window_show` | Returns `1` when `wxWindow::Show(show != 0)` returns true, `0` when it returns false (for example, no visibility-state change), and `-1` when the window handle is invalid/stale. |
| `host->windows->ui_window_get_children` | Enumerate direct child windows of a registered parent; returns the total count and writes up to `capacity` opaque handles. The window hierarchy example shows bounded enumeration. |
| `host->windows->ui_window_get_class_name` | Copy the native wxWidgets runtime class name into a bounded UTF-8 buffer; see the [minimal client](../../examples/c/capability_extension.c) and [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |
| `host->windows->ui_window_set_text` | Set a top-level window title or a child window label. |
| `host->windows->ui_window_set_sizer` | Returns `1` after installing the sizer (also when it is already the window's root sizer); returns `-1` for invalid handles, a sizer already parented or owned by another window, a sizer-tree cycle, or a sizer containing a window outside the target window's descendant tree. It never returns `0`. |
| `host->windows->ui_window_layout` | Run native wxWindow layout. |
| `host->windows->ui_window_get_top_level_windows` | Enumerate top-level windows associated with an editor frame; returns the total count and writes up to `capacity` opaque handles. The [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md) demonstrates bounded enumeration. |
| `host->windows->ui_window_observe` | Subscribe to shown/hidden/destroying notifications for windows belonging to one editor frame. |
| `host->windows->ui_window_unobserve` | Remove a window lifecycle observer token. |
| `host->windows->ui_text_ctrl_set_value` | Set the wxTextCtrl text value. |
| `host->windows->ui_text_ctrl_get_value` | Copy the current wxTextCtrl text to a bounded UTF-8 buffer; see the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |
| `host->windows->ui_check_box_set_value` | `checked == 0` clears the checkbox; any nonzero value checks it. |
| `host->windows->ui_check_box_get_value` | Return 1 when checked, 0 when unchecked, and -1 for an invalid handle/type; demonstrated by the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |
| `host->windows->ui_choice_append` | Append an item to a wxChoice; returns 1 on success and -1 on failure. |
| `host->windows->ui_choice_clear` | Remove all items from a wxChoice. |
| `host->windows->ui_choice_get_count` | Return the number of items in the wxChoice (zero when empty); see the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |
| `host->windows->ui_choice_set_selection` | Select an item by index; `-1` (`wxNOT_FOUND`) clears the selection. |
| `host->windows->ui_choice_get_selection` | Return the selected zero-based item index; `-1` means no selection or invalid handle/type. |
| `host->windows->ui_choice_get_string_selection` | Copy the selected item text to a bounded UTF-8 buffer; an empty selection copies an empty string. See the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |
| `host->windows->ui_window_enable` | `enabled == 0` disables the native wxWindow; any nonzero value enables it. |
| `host->windows->ui_window_raise` | Raise the native wxWindow above sibling windows. |
| `host->windows->ui_window_set_focus` | Set native keyboard focus to the wxWindow. |
| `host->windows->ui_window_set_size` | Set the native wxWindow size in pixels; negative dimensions are rejected. |
| `host->windows->ui_window_get_size` | Copy a native wxWindow's width and height in screen pixels into two required output pointers; the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md) logs the copied values. |
| `host->windows->ui_window_set_position` | Move the native wxWindow to the supplied position in its parent's coordinate system. |
| `host->windows->ui_window_get_position` | Copy a native wxWindow's position in its parent's coordinate system, in pixels, into two required output pointers; demonstrated by the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |

### Sizers

Sizer handles are KUA-owned until attached to a window or another sizer. `ui_sizer_add` accepts a window or child sizer; sizer trees are single-parent and cannot contain cycles. `proportion` and `border` must be non-negative. `flags` is a native wxWidgets `wxSizer` flag mask (for example `wxEXPAND`, `wxALIGN_*`, `wxALL` or `wxLEFT`) passed through unchanged. `ui_window_set_sizer` attaches a root sizer; replacing an existing root destroys the old native tree and invalidates all KUA handles registered for it. Window destruction also invalidates handles in its owned sizer tree.

| Function | Contract |
|---|---|
| `host->windows->ui_sizer_create` | Create a box sizer (`KUA_UI_SIZER_BOX`, orientation `wxHORIZONTAL` or `wxVERTICAL`) or flex-grid sizer (`KUA_UI_SIZER_FLEX_GRID`). Flex-grid rows/columns may use zero for one auto-sized dimension, but not both; gaps are non-negative pixels. Invalid kind/orientation/dimensions or off-thread calls return handle `0`. |
| `host->windows->ui_sizer_add` | Returns `1` after attaching the child to the sizer; returns `-1` for invalid sizer/child handles, an unsupported child kind, a window already in a sizer, cross-editor ownership, an already-parented/owned sizer, a cycle, or a call off the GUI thread. It never returns `0`. |

### Notebooks

Notebook page handles are borrowed from the native notebook after lookup. `remove_page` detaches and preserves the page window; `delete_page` destroys the page. A notebook or parent window destruction invalidates page handles.

| Function | Contract |
|---|---|
| `host->windows->ui_notebook_add_page` | Append a live direct child window from the same editor frame to a `wxNotebook`; the page handle remains valid. |
| `host->windows->ui_notebook_insert_page` | Insert a live direct child window from the same editor frame at an index from zero through the current page count. |
| `host->windows->ui_notebook_remove_page` | Detach a page without destroying the native window or invalidating its KUA handle. |
| `host->windows->ui_notebook_get_page_count` | Return the number of notebook pages (zero when empty); see the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |
| `host->windows->ui_notebook_set_selection` | Select a page by index. |
| `host->windows->ui_notebook_get_page_text` | Copy a notebook page label into a bounded UTF-8 buffer; demonstrated by the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |
| `host->windows->ui_notebook_get_page` | Return a borrowed opaque handle for a page window by index. |
| `host->windows->ui_notebook_get_selection` | Return the selected zero-based page index, or `-1` when none is selected; see the [window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md). |
| `host->windows->ui_notebook_set_page_text` | Change a page label. |
| `host->windows->ui_notebook_delete_page` | Delete a page and destroy its native window; the normal window-destroy hook invalidates its KUA handles. |

### Menus and command bindings

KUA-created detached menus are KUA-owned until attached. Appending/inserting transfers menu ownership to the wxMenuBar; removing or replacing a menu returns a detached menu handle to KUA. Submenus transfer to the parent menu. Event bindings are tokenized and removed automatically when the owning frame is destroyed.

| Function | Contract |
|---|---|
| `host->menus->ui_menu_bar_get` | Return the editor's native menu-bar handle. |
| `host->menus->ui_menu_create` | Create a detached KUA-owned wxMenu. |
| `host->menus->ui_menu_append` | Append a normal, check or radio menu item; `id` is assigned to the new item and is not used to look up an existing item. |
| `host->menus->ui_menu_delete` | Delete an existing item resolved by command ID in this menu or its submenu hierarchy; a KUA-owned submenu handle is detached back to the caller when supported. |
| `host->menus->ui_menu_bar_append` | Append a detached menu to a menu bar and transfer ownership to the bar. |
| `host->menus->ui_menu_bar_remove` | Detach a menu from a menu bar and return its handle to caller ownership. |
| `host->menus->ui_menu_bind` | Bind a command ID to `wxEVT_MENU` events routed through this frame and return an unbind token. It does not look up or create a menu item; only one KUA binding per frame/ID is allowed. |
| `host->menus->ui_menu_unbind` | Remove a menu command callback binding. |
| `host->menus->ui_menu_bar_get_menu_count` | Return the number of menus in a menu bar. |
| `host->menus->ui_menu_bar_get_menu` | Return the menu handle at a menu-bar index. |
| `host->menus->ui_menu_bar_insert` | Insert a detached menu into a menu bar and transfer ownership to the bar. |
| `host->menus->ui_menu_bar_set_label` | Change a menu title by index. |
| `host->menus->ui_menu_bar_get_label` | Copy a menu title into a bounded UTF-8 buffer. |
| `host->menus->ui_menu_get_item_count` | Return the number of items in a menu. |
| `host->menus->ui_menu_get_item_details` | Copy an item's command ID, kind, enabled/checked state, submenu presence, label and help text by zero-based position; no native pointer escapes. |
| `host->menus->ui_menu_insert` | Insert a normal, check or radio item at an index; `id` is assigned to the new item and is not used to look up an existing item. |
| `host->menus->ui_menu_append_separator` | Append a separator. |
| `host->menus->ui_menu_insert_separator` | Insert a separator at an index. |
| `host->menus->ui_menu_enable` | Enable/disable an existing item resolved by command ID: `enabled == 0` disables it; any nonzero value enables it. The call fails if no item matches `id`. |
| `host->menus->ui_menu_check` | Set the checked state of an existing checkable item resolved by `id`: `checked == 0` unchecks it; any nonzero value checks it. |
| `host->menus->ui_menu_is_enabled` | Query an existing item resolved by `id`; return 1 when enabled, 0 when disabled, and -1 when the menu/item is invalid or no item matches. |
| `host->menus->ui_menu_is_checked` | Query an existing checkable item resolved by `id`; return 1 when checked, 0 when unchecked, and -1 when the menu is invalid or the item is absent/non-checkable. |
| `host->menus->ui_menu_set_label` | Change the label of an existing item resolved by command ID; the call fails if no item matches `id`. |
| `host->menus->ui_menu_get_label` | Copy the label of an existing item resolved by command ID into a bounded UTF-8 buffer; the call fails if no item matches `id`. |
| `host->menus->ui_menu_destroy` | Destroy a KUA-owned detached menu; attached or borrowed menus are rejected. |
| `host->menus->ui_menu_popup` | Display a KUA-owned detached menu on an editor window; the menu remains KUA-owned after dismissal. |
| `host->menus->ui_menu_append_submenu` | Attach a detached submenu using a new command ID and transfer ownership; `id` must not already occur in the parent menu's child-item hierarchy. |
| `host->menus->ui_menu_insert_submenu` | Insert a detached submenu at an index using a new command ID and transfer ownership; `id` must not already occur in the parent menu's child-item hierarchy. |
| `host->menus->ui_menu_bar_replace` | Replace a menu at an index and return the displaced menu as a detached KUA-owned handle. |

### Native action descriptors

The action list is obtained from the owning editor KIFACE through its existing virtual `GetActions()`
forwarder, not from ACTION_MANAGER registry methods. Enumerate with `ui_action_get_count`, then copy
each entry immediately with `ui_action_get_descriptor`. Null entries are skipped and duplicate native pointers
are emitted once, in first-occurrence order. The index is only an enumeration position and is not stable
across reloads or KiCad builds; use the copied action name as the descriptive key and the copied numeric
IDs only for display/diagnostics in the current build.

The descriptor exposes only copied scalar values from inline `TOOL_ACTION` getters: action/UI IDs,
scope, activation/notification flags, toolbar-state flags, bitmap enum ID, and primary/alternate current
and default hotkeys. The name and optional action-group name are copied into caller buffers. No native
`TOOL_ACTION*`, `ki::any` parameter, translated menu label/description/tooltip, dispatch operation or
toolbar mutation crosses the C ABI. Icon IDs are build-specific metadata, not pixel data or stable IDs.

| Function | Contract |
|---|---|
| `host->editor->ui_action_get_count` | Return the count of actions registered by this editor KIFACE. |
| `host->editor->ui_action_get_descriptor` | Copy one action's scalar metadata, UTF-8 name and optional group name by zero-based index. |

### AUI docking

AUI manager handles are borrowed and tied to the native managed window. Pane-state/details calls return copied snapshots, never pointers into wxAuiManager's mutable pane array. Call `ui_aui_update` after docking/layout mutations. Pane-info strings and perspectives use required-byte-count buffer semantics.

| Function | Contract |
|---|---|
| `host->docking->ui_aui_get_manager` | Return a borrowed AUI manager handle for the managed window. |
| `host->docking->ui_aui_add_pane` | Add an existing window as a pane using a size-versioned options struct. |
| `host->docking->ui_aui_detach_pane` | Detach a pane from the AUI manager. |
| `host->docking->ui_aui_update` | Apply pending AUI layout changes. |
| `host->docking->ui_aui_get_pane_state` | Copy the basic pane state into a size-versioned value struct. |
| `host->docking->ui_aui_insert_pane` | Insert a window relative to another pane at pane/row/dock level. |
| `host->docking->ui_aui_pane_show` | `shown == 0` hides the pane; any nonzero value shows it. Call `ui_aui_update` to apply the pending AUI layout change. |
| `host->docking->ui_aui_save_perspective` | Return required UTF-8 byte length and copy the serialized manager perspective when a buffer is supplied. |
| `host->docking->ui_aui_load_perspective` | Load a serialized manager perspective; `update == 0` passes `false` and any nonzero value passes `true` as the native update argument. |
| `host->docking->ui_aui_get_pane_count` | Return the number of panes currently managed by this AUI manager. |
| `host->docking->ui_aui_get_pane_window` | Return a borrowed window handle for a pane by current manager index. |
| `host->docking->ui_aui_pane_get_details` | Copy extended pane sizing, floating geometry and button/flag state. |
| `host->docking->ui_aui_pane_get_caption` | Return required UTF-8 byte length and copy a truncated caption when a buffer is supplied. |
| `host->docking->ui_aui_pane_set_caption` | Returns `1` after changing the caption, `0` when the manager has no pane for the supplied window handle, and `-1` for a null caption, caption longer than 4096 bytes, invalid manager/window handle, or GUI-thread violation. |
| `host->docking->ui_aui_pane_set_sizes` | Returns `1` after applying best/minimum/maximum sizes, `0` when the manager has no pane for the supplied window handle, and `-1` unless each size pair is `(-1,-1)` or non-negative and the minimum does not exceed the maximum. |
| `host->docking->ui_aui_pane_set_floating_geometry` | Returns `1` after applying floating geometry, `0` when the manager has no pane for the supplied window handle, and `-1` unless width/height are both `(-1,-1)` or both non-negative, or when the manager/window handle is invalid. |
| `host->docking->ui_aui_pane_set_flags` | Returns `1` after applying the selected pane flags, `0` when the manager has no pane for the supplied window handle, and `-1` when the flag mask contains unknown bits, values contain bits outside the mask, or the manager/window handle is invalid. |
| `host->docking->ui_aui_pane_set_dock_location` | Set a pane's native dock direction, layer, row and requested position. Non-floating transitions preserve other pane flags; KUA_AUI_CENTER requires zero layer/row/position inputs. wxAuiManager may assign a different final position according to existing dock topology during ui_aui_update, so query ui_aui_get_pane_state after the update. |
| `host->docking->ui_aui_save_pane_info` | Return required UTF-8 byte length and copy one pane's serialized state. |
| `host->docking->ui_aui_load_pane_info` | Returns `1` after validating and applying the pane snapshot, `0` when the valid manager has no pane for the supplied window handle, and `-1` for null/empty/over-16-KiB or structurally incomplete serialized data, invalid manager/window handles, a mismatched native pane/window, an invalid candidate, or a pane-name collision. |
| `host->docking->ui_aui_maximize_pane` | Returns `1` after maximizing the managed pane and updating the manager, `0` when the valid manager has no pane for the window handle, and `-1` for an invalid manager/window handle or unavailable manager. |
| `host->docking->ui_aui_restore_pane` | Returns `1` after restoring the managed pane and updating the manager, `0` when the valid manager has no pane for the window handle, and `-1` for an invalid manager/window handle or unavailable manager. |
| `host->docking->ui_aui_restore_maximized_pane` | Restore the currently maximized pane. |
| `host->docking->ui_aui_pane_apply_preset` | Returns `1` after applying the requested preset, `0` when the manager has no pane for the supplied window handle, and `-1` for a preset outside the declared preset range or invalid manager/window handle. |
| `host->docking->ui_aui_pane_set_icon` | Returns `1` after copying the RGBA icon into pane state, `0` when the valid manager has no pane for the supplied window handle, and `-1` for null pixels, zero or greater-than-256 dimensions, a byte count other than `width * height * 4`, or invalid manager/window handles. |
| `host->docking->ui_aui_pane_clear_icon` | Returns `1` after clearing the pane icon, `0` when the valid manager has no pane for the supplied window handle, and `-1` when the manager/window pair cannot be resolved. |

### Properties panel and PropertyGrid

The Properties panel and grid are borrowed KiCad-owned windows. Property rows are owned by wxPropertyGrid. Typed setters/getters distinguish an invalid handle/property (`-1`) from a type mismatch (`0`). Event callbacks are synchronous on the GUI thread; callback string pointers are valid only until the callback returns. The vetoable pre-change callback accepts only an exact return value of `1`.

| Function | Contract |
|---|---|
| `host->properties->ui_properties_get_panel` | Return the editor's borrowed native Properties panel handle. |
| `host->properties->ui_properties_get_grid` | Return the borrowed wxPropertyGrid handle contained by a Properties panel. |
| `host->properties->ui_property_grid_append_string` | Append a string property. |
| `host->properties->ui_property_grid_append_bool` | Append a Boolean property. |
| `host->properties->ui_property_grid_append_int` | Append an integer property after checking the native `long` range. |
| `host->properties->ui_property_grid_append_float` | Append a finite floating-point property. |
| `host->properties->ui_property_grid_set_string` | Set a property's string value. |
| `host->properties->ui_property_grid_get_string` | Copy the property's displayed value to a bounded UTF-8 buffer. |
| `host->properties->ui_property_grid_delete` | Delete a property row; returns 0 when the named property is absent. |
| `host->properties->ui_property_grid_set_bool` | Set a Boolean property; returns 0 if the native property type is not Boolean. |
| `host->properties->ui_property_grid_get_bool` | Read a Boolean property; returns 0 if the native property type is not Boolean. |
| `host->properties->ui_property_grid_set_int` | Set an integer property within the native `long` range; returns 0 on type mismatch. |
| `host->properties->ui_property_grid_get_int` | Read an integer property; returns 0 on type mismatch. |
| `host->properties->ui_property_grid_set_float` | Set a finite floating-point property; returns 0 on type mismatch. |
| `host->properties->ui_property_grid_get_float` | Read a floating-point property; returns 0 on type mismatch. |
| `host->properties->ui_property_grid_set_label` | Set a property's display label. |
| `host->properties->ui_property_grid_get_label` | Copy a property's display label to a bounded UTF-8 buffer. |
| `host->properties->ui_property_grid_set_help` | Set a property's help string. |
| `host->properties->ui_property_grid_get_help` | Copy a property's help string to a bounded UTF-8 buffer. |
| `host->properties->ui_property_grid_set_attribute_string` | Set a string-valued wxVariant attribute. |
| `host->properties->ui_property_grid_get_attribute_string` | Read a string-valued attribute; returns 0 when absent or stored as another type. |
| `host->properties->ui_property_grid_set_attribute_bool` | Set a Boolean wxVariant attribute. |
| `host->properties->ui_property_grid_get_attribute_bool` | Read a Boolean attribute; returns 0 when absent or stored as another type. |
| `host->properties->ui_property_grid_set_attribute_int` | Set an integer wxVariant attribute within the native `long` range. |
| `host->properties->ui_property_grid_get_attribute_int` | Read an integer attribute; returns 0 when absent or stored as another type. |
| `host->properties->ui_property_grid_set_attribute_float` | Set a floating-point wxVariant attribute. |
| `host->properties->ui_property_grid_get_attribute_float` | Read a floating-point attribute; returns 0 when absent or stored as another type. |
| `host->properties->ui_property_grid_clear_attribute` | Remove a property attribute. |
| `host->properties->ui_property_grid_append_category` | Returns `1` when the category row is appended and resolves as a category; returns `-1` for a null label, null/empty name, invalid grid handle, duplicate property name, or a result that is not a category. It never returns `0`. |
| `host->properties->ui_property_grid_append_string_in_category` | Returns `1` after appending under the named category; returns `-1` for null/empty category or property name, null label/value, invalid grid, missing/non-category parent, duplicate property name, or a failed native append. It never returns `0`. |
| `host->properties->ui_property_grid_append_bool_in_category` | Returns `1` after appending under the named category; returns `-1` for null/empty category or property name, null label, invalid grid, missing/non-category parent, duplicate property name, or a failed native append. It never returns `0`. |
| `host->properties->ui_property_grid_append_int_in_category` | Returns `1` after appending under the named category; returns `-1` when the value is outside the platform's native `long` range, category/name/label is invalid, the parent is missing/not a category, the property name already exists, or the native append fails. It never returns `0`. |
| `host->properties->ui_property_grid_append_float_in_category` | Returns `1` after appending under the named category; returns `-1` for a non-finite value, invalid category/name/label/grid, missing/non-category parent, duplicate property name, or failed native append. It never returns `0`. |
| `host->properties->ui_property_grid_insert_string_before` | Returns `1` after inserting before the named sibling; returns `-1` for invalid strings/grid, missing anchor, an anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`. |
| `host->properties->ui_property_grid_insert_bool_before` | Returns `1` after inserting before the named sibling; returns `-1` for invalid names/label/grid, missing anchor, an anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`. |
| `host->properties->ui_property_grid_insert_int_before` | Returns `1` after inserting before the named sibling; returns `-1` for an integer outside the platform's native `long` range, invalid names/label/grid, missing anchor, anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`. |
| `host->properties->ui_property_grid_insert_float_before` | Returns `1` after inserting before the named sibling; returns `-1` for a non-finite value, invalid names/label/grid, missing anchor, an anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`. |
| `host->properties->ui_property_grid_get_property_index` | Return a property's current sibling index. |
| `host->properties->ui_property_grid_bind_event` | Subscribe to a supported notification-only wxPropertyGrid event. |
| `host->properties->ui_property_grid_unbind_event` | Remove a PropertyGrid event token; this unbind is allowed on the GUI thread during KIFACE teardown. |
| `host->properties->ui_property_grid_bind_changing_event` | Subscribe to vetoable pre-change events; callback must return exactly 1 to accept. |

### Document and selection snapshots

These are read-only snapshots for the active primary editor frame, not persistent document/object handles. The current-sheet-path query requires one unambiguous active screen path; indexed sheet-path enumeration reconstructs the active root schematic's flattened path snapshot from native `SCH_SCREEN`/`SCH_SHEET` instance records. It follows KiCad's `SCH_SCREEN::GetSheets()` X/Y/UUID child traversal and page-number ordering, preserving repeated paths for a shared screen. KUA does not call `SCHEMATIC::Hierarchy()` or `SCH_SHEET_LIST` methods because they are not exported across the KIFACE boundary. Indexes are snapshot-local and must be queried again after hierarchy edits. PCB item counts are PCB-only. Selection identity includes the item UUID/class, root document UUID and (when unambiguous) sheet path. Selection observers use a frame-scoped wxTimer that samples selected-item UUID/pointer identities and KiCad's native last-added (primary) item every 100 ms while subscriptions are active. A changed snapshot emits one coalesced `KUA_UI_SELECTION_CHANGED` callback on the GUI thread; multiple changes within one interval may coalesce, and a change reverted before the next sample is not reported. This is not a TOOL_MANAGER message subscription: it does not distinguish point-selected, selected, unselected, cleared or selected-item-modified events, and it does not intercept input or mutate selection. Query the count and item-identity snapshot functions during the callback. The dispatcher snapshots observer tokens and rechecks each before invocation, so reentrant removals take effect in the same dispatch pass. The timer stops after the final unsubscription and at the start of the editor frame's close request, before KiCad tears down document selection state. The close request revokes all frame-scoped observer tokens even if a later handler vetoes the close; extensions that keep the frame open must subscribe again. Frame destruction and KIFACE shutdown also stop the timer. Keep `user_data` alive until unobserve or close revocation and any callback already in progress has returned. `ui_document_focus_item` and `ui_document_focus_items` are separate view-only navigation calls: they resolve one or 1–256 item UUIDs in the active document and sheet, fit the native bounds (or their union) into the current GAL viewport, and leave selection and document-modified state unchanged. Multi-item resolution is all-or-nothing; duplicate UUIDs are ignored.

| Function | Contract |
|---|---|
| `host->editor->ui_document_get_path` | Return required UTF-8 path length and copy a truncated active-document path when a buffer is supplied. |
| `host->editor->ui_document_get_identity` | Copy the active root schematic/board UUID even when the editor selection is empty; pair it with the editor-frame handle to distinguish open document contexts. |
| `host->editor->ui_document_is_modified` | Return 1 when the active document is modified and 0 when it is clean. |
| `host->editor->ui_schematic_get_current_sheet_path` | Returns the required UTF-8 byte length excluding NUL; a null buffer with zero capacity is a valid length query. Returns `-1` for invalid buffers/handles, non-schematic editors, missing or ambiguous sheet-instance paths, or a wrong-thread call. |
| `host->editor->ui_schematic_get_sheet_path_count` | Return the count of full Eeschema sheet-instance paths beneath the active root schematic; this is a fresh read-only snapshot and does not switch sheets. |
| `host->editor->ui_schematic_get_sheet_path_at` | Copy one full KIID path by zero-based snapshot index; supports a required-length query and bounded UTF-8 copy, returns 0 without writes for an out-of-range index, and -1 for invalid scope/inputs/thread. |
| `host->editor->ui_board_get_item_counts` | Copy four distinct 64-bit PCB collection counts; Eeschema and invalid calls return -1 without modifying outputs. |
| `host->editor->ui_selection_get_count` | Return the number of selected items (zero when empty; -1 when the active selection context is unavailable). |
| `host->editor->ui_selection_get_item_identity` | Copy the selected item's UUID/class, root document UUID and unambiguous Eeschema sheet path. |
| `host->editor->ui_selection_get_item_bounds` | Copy the selected item's native bounding box in world-space IU; distinguish items without a valid geometry box from a zero-area box through the `has_bounds` output. |
| `host->editor->ui_selection_set_item_selected` | Set or clear one native item using its UUID, root document UUID and (in Eeschema) the full currently active sheet-instance path; on an empty PCB board the root BOARD UUID is also accepted. Update native selected flags, selection-group membership and GAL highlight visibility without dispatching TOOL_MANAGER item-selection events. |
| `host->editor->ui_selection_clear` | Clear native selected flags, selection-group membership and GAL highlight visibility for the matching document and current sheet context; no TOOL_MANAGER cleared-selection event is dispatched. |
| `host->editor->ui_document_focus_item` | Focus a UUID-resolved native item's non-degenerate bounding box in the current GAL viewport. Requires the matching document and active Eeschema sheet path (or an empty PCB sheet path); it does not change selection or mark the document modified. |
| `host->editor->ui_document_focus_items` | Fit the union of 1–256 UUID-resolved native item bounding boxes in the current GAL viewport. All items must belong to the matching document and active Eeschema sheet path (or PCB document); resolution is all-or-nothing, duplicates are ignored, the input array is consumed synchronously on the GUI thread, and no native handles are returned or retained. Selection/document-modified state remain unchanged. |
| `host->editor->ui_document_get_item_class` | Copy the native runtime class name for one UUID-resolved item in the matching document and supplied full Eeschema sheet-instance path beneath the active root (or the PCB board); the sheet need not be currently displayed, and shared-screen paths remain distinct. Uses a bounded UTF-8 output buffer or length query; no item pointer is returned. |
| `host->editor->ui_document_get_item_bounds` | Copy the native bounding box of one UUID-resolved item in the matching document and supplied full Eeschema sheet-instance path beneath the active root (or PCB board), independent of selection. The sheet need not be currently displayed; shared-screen paths remain distinct. Returns 1 with `has_bounds` and world-space IU coordinates, 0 when the UUID is not found on that path, and -1 for invalid arguments, handles, scope, overlapping outputs or wrong-thread calls. |
| `host->editor->ui_selection_observe` | Subscribe to coalesced selected-item/primary-item snapshot changes sampled every 100 ms on the GUI thread; the callback receives `KUA_UI_SELECTION_CHANGED` and the current selection count. It does not classify individual TOOL_MANAGER messages. |
| `host->editor->ui_selection_unobserve` | Remove a selection observer token; frame destruction also removes all tokens associated with that frame. |
| `host->editor->ui_project_get_net_class_count` | Return the explicit project net-class count including the default class. |
| `host->editor->ui_project_get_net_class_name` | Copy one class name or return its required UTF-8 length; a short buffer is not modified. |
| `host->editor->ui_project_get_net_class_properties` | Copy explicit raw PCB routing dimensions into `KUA_NetClassProperties`; no inheritance is computed. |

### GAL view state and transforms

Canvas input subscriptions observe only events targeted at the primary editor's GAL canvas or its native child windows.
They do not intercept window, menu or other editor controls. Pointer events carry desktop screen coordinates, canvas
client pixels and transformed world-space IU coordinates. Keyboard events use the current pointer location for their
coordinate context and include the native key code/modifier state. Callbacks run synchronously before KiCad's normal
canvas handler; returning exactly 1 consumes the event, while any other result preserves normal KiCad selection,
snapping, hotkeys and tool behavior. All matching subscriptions run in token order and the event is consumed if any
callback returns 1. Subscriptions are removed explicitly or automatically when the frame/canvas is destroyed, the
frame begins closing or host shutdown starts. Callbacks must return promptly.

`ui_canvas_query_unique_item_candidate` is a read-only geometry-candidate query, not authoritative pixel-visible or
topmost picking. It uses `VIEW::Query()` for spatial candidates, deduplicates items rendered on multiple layers, and
calls each model item's native `EDA_ITEM::HitTest()` with the requested IU accuracy. It returns `0` for no match, `1`
with copied UUID/class/document/sheet/layer/bounds for one unique geometric candidate, and `2` with only the distinct
candidate count for overlapping candidates. Negative accuracy, non-finite/out-of-range coordinates, invalid handles,
overlapping output ranges or insufficient buffers return `-1` without modifying outputs. For a unique match, the four
string outputs must be distinct writable buffers large enough for each complete UTF-8 value plus its NUL terminator. The
query never returns or retains native pointers and does not change view state, selection, document-modified state, active tools or undo
history. It must not be used as an authoritative hover/selection action: public `VIEW::Query()` does not expose
per-item `HIDDEN` state, and same-layer R-tree order is not guaranteed to match draw priority. A candidate may
therefore be hidden or not be the pixel-visible topmost object. The copied UUID/class/document/sheet tuple is a
moment-in-time snapshot, not a persistent item handle; re-query before acting on a later pointer event. A KiCad-owned
helper is still required for the stronger visible/topmost contract; passive candidate lookup remains separate from
TOOL_MANAGER dispatch.

View handles are resolved through the active editor-frame registry. The GAL view getters and refresh operation below require a live primary Eeschema/PCB frame with a matching view/canvas pair; Symbol Editor contexts have no GAL view. They run on the GUI thread while host callbacks are enabled. The five getters are read-only snapshots and assign their outputs only after all validation succeeds. `to_world` and `to_screen` convert between screen pixels and IU; `absolute=1` transforms points including translation and `absolute=0` transforms direction vectors. Scale setters require positive finite input and camera setters request a native canvas refresh.

The `layer` arguments to `ui_view_set_layer_visible` and `ui_view_set_layer_display_only` are native GAL layer IDs passed unchanged to the active editor's `KIGFX::VIEW`; they are not AUI docking layer indexes. KUA does not export a separate layer-ID enum, so callers must use an ID valid for the active view/build. KiCad silently ignores unknown IDs; KUA still refreshes the canvas and returns `1` when the view is live. Both Boolean flags accept exactly `0` or `1`; other values return `-1`.

| Function | Contract |
|---|---|
| `host->graphics->ui_view_to_world` | Transform finite input `screen_x`/`screen_y` canvas pixels to output `world_x`/`world_y` coordinates in IU. `absolute` must be exactly `1` for a point (translation included) or `0` for a direction vector (translation excluded). |
| `host->graphics->ui_view_to_screen` | Transform finite input `world_x`/`world_y` coordinates in IU to output `screen_x`/`screen_y` canvas pixels. `absolute` must be exactly `1` for a point (translation included) or `0` for a direction vector (translation excluded). |
| `host->graphics->ui_view_get_scale` | Copy the positive finite value returned by `KIGFX::VIEW::GetScale()` to the required `double*`; this is the native GAL zoom scale factor, not a pixel or IU measurement. Returns `1` on success and `-1` for a null output, invalid/unavailable frame/view/canvas, wrong-thread or disabled-callback call, or a non-finite/non-positive native scale. The output is untouched on error; the getter does not mutate or refresh the view. |
| `host->graphics->ui_view_get_center` | Copy `KIGFX::VIEW::GetCenter()` as world-space X/Y coordinates in IU. Both required output pointers must be non-null and distinct; both values are written only after the native coordinates are finite. Returns `1` on success or `-1` for aliased/null outputs, invalid/unavailable frame/view/canvas, wrong-thread or disabled-callback call, or non-finite native coordinates. No output is modified on error. |
| `host->graphics->ui_view_get_screen_pixel_size` | Copy `KIGFX::VIEW::GetScreenPixelSize()` as integer canvas width/height in screen pixels. Required output pointers must be non-null and distinct; zero is valid, negative native dimensions are rejected. Returns `1` after writing both values or `-1` for aliased/null outputs, invalid/unavailable frame/view/canvas, wrong-thread or disabled-callback call, or negative native dimensions. Neither output is modified on error. |
| `host->graphics->ui_view_get_viewport` | Copy `KIGFX::VIEW::GetViewport()` as the left/top/right/bottom bounds of the current viewport in world-space IU. All four required output pointers must be non-null and pairwise distinct; all extents must be finite with `right >= left` and `bottom >= top`. Returns `1` after writing all four values or `-1` for aliased/null outputs, invalid/unavailable frame/view/canvas, wrong-thread or disabled-callback call, non-finite extents or reversed bounds. No output is modified on error. |
| `host->graphics->ui_view_refresh` | Resolve the live primary editor's matching GAL view/canvas pair and call `EDA_DRAW_PANEL_GAL::Refresh(false)` to request repaint without background erasure. Returns `1` after issuing the refresh request or `-1` for an invalid/unavailable frame/view/canvas pair, a wrong-thread call or disabled host callbacks. It does not change camera, layer, document, selection or undo state and never returns `0`. |
| `host->graphics->ui_view_set_layer_visible` | Set visibility for a native GAL layer ID; `visible` must be exactly `0` (hidden) or `1` (visible). The ID is not an AUI docking layer index. |
| `host->graphics->ui_view_set_layer_display_only` | Set native GAL display-only state for a layer ID; `display_only` must be exactly `0` (normal rendering) or `1` (display this layer only). |
| `host->graphics->ui_view_set_scale` | Set a positive finite GAL view scale and refresh. |
| `host->graphics->ui_view_set_center` | Set the GAL view's world-space center in IU and refresh. |
| `host->graphics->ui_view_fit_bounds` | Fit a world-space IU rectangle into the canvas with a per-side margin, then refresh; native VIEW zoom and drawing-boundary clamps still apply. |

| `host->graphics->ui_canvas_input_subscribe` | Subscribe to synchronous pointer and keyboard events targeted at the editor's GAL canvas subtree; callbacks receive copied screen, canvas-client and world-space coordinates, and return exactly 1 to consume or another value to pass through. |
| `host->graphics->ui_canvas_input_unsubscribe` | Remove a canvas input subscription token; editor/canvas destruction and frame close also remove subscriptions. |
| `host->graphics->ui_canvas_query_unique_item_candidate` | Query geometric candidates at a GAL-world point. Returns one unique candidate, no-hit, ambiguity, or an error without exposing native pointers; it is not a pixel-visible/topmost hit test. |

## Structs and enums

The public header also defines:

- `KUA_EditorKind`: `UNKNOWN`, `SCHEMATIC`, `PCB`, `SYMBOL_EDITOR`. Symbol Editor callbacks have null GAL canvas/view fields; primary document/GAL APIs remain limited to schematic/PCB roots.
- `KUA_EditorContext`: host-populated callback value containing `editor_kind` and a borrowed KUA `editor_window` handle. The context pointer is callback-scoped; the handle remains valid until the editor window is destroyed. C++ extensions may obtain a borrowed `wxWindow*` through `host->windows->ui_window_get_native_window(editor_window)`. No KiCad frame, canvas, view, `KIWAY` or `PGM_BASE` pointer is exposed.
- `KUA_AuiPaneOptions`: caller-populated fixed-layout ABI v1 `ui_aui_add_pane` input. Fully initialize the documented fields before calling.
- `KUA_AuiPaneState`: fixed-layout ABI v1 output snapshot. The getter writes every documented field.
- `KUA_AuiPaneDetails`: fixed-layout ABI v1 output snapshot. The getter writes every field, including `is_toolbar` and `has_icon`.
- `KUA_HostApi`: host-populated root descriptor containing the ABI version, host/editor metadata and named capability-table pointers. `abi_version` selects the complete fixed layout. A NULL capability pointer means unavailable; a non-NULL table contains every member defined by ABI v1. `KUA_ExtensionApi` is a fixed-layout extension-populated descriptor.
- `KUA_UiActionDescriptor`: fixed-layout ABI v1 output snapshot. Name and optional group name are returned separately in UTF-8 buffers. Reserved fields are zero.
- `KUA_UiActionScope`, `KUA_UiActionFlags`, and `KUA_UiActionToolbarState`: copied native action metadata enumerations/bit masks. Icon IDs are KiCad build-specific numeric identifiers, not image data.
- `KUA_NetClassProperties`: copied explicit electrical dimensions for one project net class; dimensions are raw IU values and `-1` means unspecified.
- `KUA_UiWindowEventKind`, `KUA_UiCanvasInputEventKind`, `KUA_UiCanvasInputModifier`, `KUA_UiCanvasInputButton`, `KUA_UiCanvasInputEvent`, `KUA_UiCanvasInputCallback`, `KUA_UiPropertyGridEventKind`, `KUA_UiWindowKind`, `KUA_UiSizerKind`, `KUA_UiMenuItemKind`, AUI direction/preset/insert enums and AUI flag constants.

## Known limits

This is a research prototype. It is not a stable KiCad C++ ABI, a public KiCad SDK, or an external IPC/RPC interface. The live production proxy build/editor smoke is currently Linux-only against the pinned KiCad build recorded in the root README and validation history. Windows/macOS CI validates the production KIFACE adapter, C ABI layout, module loader and installer tests; it does not yet prove the proxy against native KiCad production headers or signed installed binaries.

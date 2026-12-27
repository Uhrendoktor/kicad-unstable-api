# C++ Properties and PropertyGrid client

`properties_client.hpp` is a header-only C++ facade over the existing `KUA_PropertiesApi` capability table. It uses typed panel, PropertyGrid and binding-token handles; it does not change the C ABI, expose `wxPropertyGrid*`, or add a separately versioned runtime.

## Lifetime and threading

The client borrows the immutable Properties table from a v1 `KUA_HostApi`; the host descriptor and table must outlive the client. The Properties panel is a semantic alias of `window_handle`, because the host registers it in the native window registry. The contained PropertyGrid uses a separate `property_grid_handle` registry domain.

All methods remain subject to the KUA GUI-thread and editor-context rules. The client does not queue calls or validate stale/foreign tokens itself. Appended values and strings are consumed synchronously; the host does not retain caller string pointers.

Event subscriptions are explicit tokens, not RAII owners. Keep callback `user_data` alive until `unbind_event()` succeeds or the owning grid/frame is destroyed and the host revokes the binding. Notification `property_name` strings are callback-scoped UTF-8 and must be copied if retained. The changing callback executes synchronously before a user edit is committed and must return exactly 1 to accept; every other value vetoes the edit.

## Operations

| C++ method | C ABI member | Result contract |
| --- | --- | --- |
| `panel_for(frame)` | `ui_properties_get_panel` | Optional borrowed window handle. |
| `grid_for(panel)` | `ui_properties_get_grid` | Optional typed PropertyGrid handle. |
| `append_string/bool/int/float(...)` | `ui_property_grid_append_*` | `applied` on success; `error` on invalid input/handle. |
| `set_string(...)` | `ui_property_grid_set_string` | `applied` or `error`. |
| `get_string(..., buffer, capacity)` | `ui_property_grid_get_string` | Writes a NUL-terminated truncated prefix; caller supplies storage. |
| `set_bool/int/float(...)` | `ui_property_grid_set_*` | `applied`, `not_applied` on native type mismatch, or `error`. |
| `get_bool/int/float(...)` | `ui_property_grid_get_*` | `property_read_result<T>`: `value` is set only when status is `applied`; type mismatch leaves it empty. |
| `remove(name)` | `ui_property_grid_delete` | `not_applied` means the valid property name was absent. |
| `property_index(name)` | `ui_property_grid_get_property_index` | Optional zero-based sibling index; index zero is valid. |
| `bind_event(...)` | `ui_property_grid_bind_event` | Optional subscription token. |
| `bind_changing_event(...)` | `ui_property_grid_bind_changing_event` | Optional vetoable subscription token. |
| `unbind_event(token)` | `ui_property_grid_unbind_event` | Explicitly releases a live subscription token. |

`property_operation_result` uses operation-specific mapping. Typed get/set maps 1/0/-1 to `applied`/`not_applied`/`error`, where zero means a native type mismatch; delete uses zero for an absent row. Append, string set/get, and event unbind document only 1/-1, so the wrapper treats any result other than 1—including an unexpected zero—as `error`. For typed reads, never inspect output unless `status == applied`; the wrapper enforces this by leaving the optional value empty.

## Python SDK value client

The generated subinterpreter-safe Python facade exposes synchronous value
and metadata operations as `kua.host.properties()`: panel/grid lookup;
string/Boolean/signed 64-bit integer/floating-point append, set and get;
property label/help set/get; typed string/Boolean/integer/floating-point
wxVariant attribute set/get/clear; row removal; and zero-based property lookup.
Typed value results preserve `Applied`, `NotApplied` (native type mismatch or
absent attribute) and `Error`; index zero remains valid. Returned text and
scalar values are copied into Python-owned storage, and panel/grid handles
remain opaque borrowed tokens.

PropertyGrid event binding and Python callbacks are deliberately not exposed
by this SDK slice. They require the native-to-subinterpreter callback and
revocation lifecycle to be completed first.

## Example

```cpp
#include <kicad_unstable_api/properties_client.hpp>

kua::properties_client properties(host);
auto panel = properties.panel_for(editor_frame);
auto grid = panel ? properties.grid_for(*panel) : std::nullopt;

if (grid) {
    properties.append_string(*grid, "Status", "status", "Ready");
    properties.append_bool(*grid, "Enabled", "enabled", true);
    const auto enabled = properties.get_bool(*grid, "enabled");
    if (enabled.status == kua::property_operation_result::applied && enabled.value && *enabled.value) {
        // The native Boolean value was copied successfully.
    }
}
```

The example keeps panel/grid handles borrowed. Destroying a C++ token wrapper does not destroy the native Properties panel or grid.

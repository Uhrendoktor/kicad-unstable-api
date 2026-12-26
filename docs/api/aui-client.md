# C++ AUI docking client

`aui_client.hpp` is a header-only C++ facade over the existing `KUA_DockingApi` table. It uses typed window and AUI manager tokens and leaves all native `wxAuiManager` state and pointers inside the KUA host.

## Lifetime and threading

The client borrows the immutable Docking capability table from a v1 `KUA_HostApi`; the host descriptor and table must outlive the client. A manager token does not own the native manager or any pane/window. `pane_window()` returns a borrowed host-tracked window handle; detaching a pane does not destroy that window.

All calls remain subject to the KUA GUI-thread and editor-context requirements. The client does not queue work or independently validate stale/foreign tokens. AUI indices describe the current manager topology and may change after docking operations or `update()`.

## Operations

| C++ method | C ABI member | Contract |
| --- | --- | --- |
| `manager_for(window)` | `ui_aui_get_manager` | Returns the manager associated with a managed window, or empty when no manager is available. |
| `pane_count(manager)` | `ui_aui_get_pane_count` | Returns the current non-negative pane count, including zero. |
| `pane_window(manager, index)` | `ui_aui_get_pane_window` | Returns a borrowed window handle for the current pane index. |
| `add_pane(manager, window, options)` | `ui_aui_add_pane` | Uses the caller's fully initialized `KUA_AuiPaneOptions`; native false maps to `not_applied`. |
| `detach_pane(manager, window)` | `ui_aui_detach_pane` | Detaches layout state but leaves the window alive; native false maps to `not_applied`. |
| `show_pane(manager, window, shown)` | `ui_aui_pane_show` | Changes stored visibility state; call `update()` to apply the pending layout. |
| `update(manager)` | `ui_aui_update` | Applies pending layout changes to the native manager. |

`aui_operation_result` maps native result 1 to `applied`, 0 to `not_applied`, and -1 or unexpected values to `error`. `pane_count()` and the handle getters instead use `std::optional` to distinguish a valid zero count from an invalid/missing result.

## Example

```cpp
#include <kicad_unstable_api/aui_client.hpp>

kua::aui_client docking(host);
auto manager = docking.manager_for(editor_window);
if (manager) {
    KUA_AuiPaneOptions options{};
    options.name = "plugin-panel";
    options.caption = "Plugin panel";
    options.direction = KUA_AUI_LEFT;
    options.layer = 0;
    options.row = 0;
    options.position = 0;
    options.best_width = 320;
    options.best_height = 240;
    options.min_width = -1;
    options.min_height = -1;
    options.flags = 0;

    if (docking.add_pane(*manager, plugin_window, options) == kua::aui_operation_result::applied)
        docking.update(*manager);
}
```

The example assumes `plugin_window` is a live KUA window in the same editor and is not already owned by another pane. Keep `options.name` and `options.caption` alive through `add_pane()`; the host consumes them synchronously and retains native string copies.
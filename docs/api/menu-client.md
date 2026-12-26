# C++ menu capability client

`menu_client.hpp` is a header-only C++ facade over the existing `KUA_MenusApi` table. It combines typed KUA handles with popup menu construction and command-event subscriptions. It does not change the C ABI or provide a separately versioned runtime.

## Lifetime, ownership and threading

A `menu_client` borrows the immutable Menus capability table from a v1 `KUA_HostApi`; the host descriptor and table must outlive the client. Menus are KUA-owned detached native `wxMenu` objects until they are attached to a native parent or destroyed explicitly. The facade never owns a native menu and has no destructor side effects.

All methods remain subject to the host's GUI-thread and editor-context checks. The client does not queue operations or validate native object liveness itself. It passes typed nonzero tokens to the host, which remains authoritative for stale/foreign-handle validation.

`popup()` calls `wxWindow::PopupMenu()` synchronously and therefore runs a nested GUI event loop. Do not attach, destroy or otherwise reuse the menu until popup returns. A command callback may be invoked before the call returns.

## Read-only snapshots

The client also exposes borrowed menu-bar/menu handles and copied read-only
snapshots of the native menu state:

| C++ method | C ABI member | Contract |
| --- | --- | --- |
| `get_menu_bar(frame)` | `ui_menu_bar_get` | Returns a borrowed editor-scoped menu-bar handle, or `std::nullopt` when unavailable. |
| `menu_bar_count(menu_bar)` | `ui_menu_bar_get_menu_count` | Returns the current menu count; zero is a valid empty menu bar, while a negative native result becomes `std::nullopt`. |
| `menu_bar_menu_at(menu_bar, index)` | `ui_menu_bar_get_menu` | Returns a borrowed attached-menu handle, or `std::nullopt` for an invalid index/handle. The menu bar retains ownership. |
| `copy_menu_bar_title(menu_bar, index, buffer, capacity)` | `ui_menu_bar_get_label` | Copies a NUL-terminated UTF-8 title into caller-owned bounded storage; maps the strict native `1/-1` result to `applied/error`. There is no length-query form. |
| `item_count(menu)` | `ui_menu_get_item_count` | Returns the number of items, including separators; zero is valid, negative/error becomes `std::nullopt`. |
| `get_item_label(menu, command_id, buffer, capacity)` | `ui_menu_get_label` | Copies a NUL-terminated UTF-8 label into caller-owned bounded storage; maps native `1/-1` to `applied/error`. |
| `item_enabled(menu, command_id)` | `ui_menu_is_enabled` | Maps native `1` to `true`, `0` to `false`, and `-1`/unexpected values to `std::nullopt`. |
| `item_checked(menu, command_id)` | `ui_menu_is_checked` | Maps native `1` to `true`, `0` to `false`, and `-1`/unexpected values to `std::nullopt`. |

These are synchronous GUI-thread snapshots, not live views or subscriptions.
Returned handle wrappers do not own native objects and do not prove liveness.
The host validates editor ownership, thread context and current native state on
every subsequent C ABI operation. For label/title copies, the caller owns the
buffer; the host does not retain it, and output may be truncated to fit while
remaining NUL-terminated.

## Operations

| C++ method | C ABI member | Contract |
| --- | --- | --- |
| `create(frame)` | `ui_menu_create` | Returns an optional KUA-owned detached menu handle; empty means unavailable, invalid frame or native creation failure. |
| `append_item(menu, id, label, help, kind)` | `ui_menu_append` | Appends a normal, check or radio item. `label` is required; `help` may be null. |
| `bind(frame, id, callback, user_data)` | `ui_menu_bind` | Returns a token for the frame-scoped command binding. Duplicate frame/ID pairs and null callbacks are rejected. |
| `unbind(binding)` | `ui_menu_unbind` | Explicitly removes a binding. Keep `user_data` alive until unbind succeeds or the owning frame is destroyed. |
| `popup(window, menu, x, y)` | `ui_menu_popup` | Shows a detached root menu. Coordinates must both be -1 for the native default or both be client coordinates. |
| `destroy_detached(menu)` | `ui_menu_destroy` | Destroys a KUA-owned detached menu. Attached menus, borrowed menus and submenus are rejected. |

`menu_operation_result` maps 1 to `applied`, 0 to `not_applied`, and -1 or unexpected results to `error`. For `append_item`, `unbind` and `destroy_detached`, the C ABI documents only success 1 and failure -1; zero is treated as an unexpected error. For `popup`, zero means the native call declined to display the menu.

## Example

```cpp
#include <kicad_unstable_api/menu_client.hpp>

static void on_command(void* user_data) {
    auto* count = static_cast<unsigned*>(user_data);
    ++*count;
}

kua::menu_client menus(host);
auto popup = menus.create(editor_frame);
if (popup) {
    menus.append_item(*popup, 41001, "Refresh", "Refresh the plugin view", kua::menu_item_kind::normal);
    auto binding = menus.bind(editor_frame, 41001, &on_command, &command_count);
    menus.popup(editor_frame, *popup, -1, -1);
    if (binding)
        menus.unbind(*binding);
    menus.destroy_detached(*popup);
}
```

The example assumes `command_count` remains alive while the callback is registered. Unbinding must occur on the host-permitted GUI thread; after the owning editor frame is destroyed, the host revokes its frame-owned binding. Do not use the token wrapper's destruction as an unbind operation.

For C++ menu callbacks that must not unwind exceptions through the C ABI, see the [exception-contained GUI callback adapter](gui-callback-adapter.md).

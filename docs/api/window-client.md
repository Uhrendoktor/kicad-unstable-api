# C++ window capability client

`window_client.hpp` is a header-only C++ facade over the existing `KUA_WindowsApi` C table. It composes with the strong token types from [typed_handles.hpp](typed-handles.md), without adding a separate runtime or changing the C ABI.

## Lifetime and threading

A `window_client` stores a non-owning pointer to the `KUA_WindowsApi` table borrowed from a v1 `KUA_HostApi`. The host descriptor and its table must outlive the client. A null host, a non-v1 host, or a missing Windows table creates an unavailable client. The client never owns a window or extends its native lifetime.

All methods remain subject to the underlying C ABI's GUI-thread and editor-context rules. The client does not queue work, switch threads, resolve foreign windows, or bypass stale-handle validation. A nonzero `window_handle` is only a stored token, not proof of liveness.

## Child-window snapshots

`children(parent)` calls `ui_window_get_children` to enumerate the parent's
current direct children. It returns an optional vector of copied
`window_handle` values: a present empty vector is a valid zero-child snapshot,
while `std::nullopt` indicates an invalid handle, unavailable function,
wrong thread, malformed zero child token, or a snapshot that kept growing
between the count and bounded-copy calls.

The native client first queries the required count, then copies into storage
sized for that count. If the reported count increases during the copy, the
client resizes and retries once. If the count grows again, the operation fails
rather than returning a truncated list. The handles are non-owning,
editor-scoped tokens; each later use is revalidated by the host. Enumeration is
synchronous and GUI-thread-only.

## Operations

| C++ method | C ABI member | Result contract |
| --- | --- | --- |
| `create(parent, kind, id, text, style)` | `ui_window_create` | `std::optional<window_handle>`; empty when unavailable, invalid parent or native creation failure returns token zero. |
| `show(window, visible)` | `ui_window_show` | `applied` for 1, `not_applied` for 0, `error` for -1 or unavailable/zero handle. |
| `destroy(window)` | `ui_window_destroy` | `applied` for 1, `not_applied` for 0, `error` for -1 or unavailable/zero handle. Host invalidates handles for the destroyed tree. |
| `set_text(window, text)` | `ui_window_set_text` | `applied` for 1; `error` for -1, a null string, unavailable function or zero handle. |

`window_operation_result` maps the operation-specific integer result to `applied`, `not_applied` or `error`. The meaning of `not_applied` depends on the native operation (for example, `Show()` reporting that visibility did not change versus `Destroy()` refusing the request). It is not a global `KUA_Status` contract.

## Example

```cpp
#include <kicad_unstable_api/window_client.hpp>

kua::window_client windows(host);
const auto child = windows.create(parent_handle, KUA_UI_WINDOW_PANEL, -1, "Plugin panel", 0);
if (child && windows.show(*child, true) == kua::window_operation_result::applied)
    windows.set_text(*child, "Ready");
```

Keep the returned handle only while its native owner is live. Use the host API to destroy it; destroying or resetting a C++ handle wrapper does not destroy the native window.
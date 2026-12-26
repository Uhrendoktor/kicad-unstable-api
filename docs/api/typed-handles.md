# C++ typed wrappers for KUA handles

`typed_handles.hpp` provides distinct, zero-overhead C++ value types for the integer tokens used by the C ABI.

## Contract

Every wrapper stores one `uint64_t` token. Default construction stores zero, which is the invalid value. Construction from a raw C ABI result is explicit, and the raw value is retrieved explicitly with `.value()`. Different resource domains are different C++ types, so a `window_handle` cannot be passed where a `menu_handle` is required without an intentional conversion through the raw value. The editor root and Properties panel are semantic aliases of `window_handle`, because both are registered as native window handles by the host; `property_grid_handle` is a distinct registry domain.

These wrappers are non-owning values, not RAII owners:

- They do not call host functions, close resources, unregister callbacks or destroy wxWidgets objects.
- A nonzero token does not prove liveness. The KUA host validates editor ownership, thread context and stale/foreign tokens on each operation.
- Destroying an editor/window or explicitly unbinding a callback can invalidate the token. Wrappers do not keep the native resource alive.
- Token allocation and reuse are host-private. Extensions must not infer identity or liveness from token ordering or assume that a revoked token will never be reused.
- Use the exact resource-specific C API operation to release an owned resource or unsubscribe a callback; do not use wrapper destruction as a release mechanism.

The C ABI remains unchanged: table members still take and return fixed-width integer tokens. The C++ types are a compile-time safety layer over those values; they add no runtime library and do not expose KiCad pointers or object layout.

## Example

```cpp
#include <kicad_unstable_api/typed_handles.hpp>

const kua::window_handle child(host->windows->ui_window_create(parent.value(), kind, id, label, style));
if (child)
    host->windows->ui_window_show(child.value(), 1);
```

The example intentionally unwraps the token only at the C ABI call boundary. The host remains the source of truth for whether the handle is still usable.

For common native-window creation, visibility, destruction and text operations using these tokens, see the [C++ window capability client](window-client.md).


For popup menu creation, command callbacks and unbinding with these tokens, see the [C++ menu capability client](menu-client.md).


For AUI manager lookup, pane enumeration and layout operations using these tokens, see the [C++ AUI docking client](aui-client.md).


For typed PropertyGrid values and explicit notification subscriptions, see the [C++ Properties client](properties-client.md).

For GAL overlay geometry and value-only view transforms using editor and overlay handles, see the [C++ Graphics client](graphics-client.md).

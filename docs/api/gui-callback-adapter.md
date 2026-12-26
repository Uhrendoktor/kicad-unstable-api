# C++ GUI callback exception adapter

`gui_callback_adapter.hpp` adapts a no-argument C++ callable to the KUA `KUA_GuiCallback` C function-pointer signature. Its static `noexcept` trampoline catches every exception before returning to the host, preventing a C++ exception from unwinding through the C ABI callback boundary.

## Lifetime and threading

Create the adapter as a stable object and pass `adapter.callback()` and `adapter.user_data()` to a KUA binding. The adapter is intentionally non-copyable and non-movable because the host retains its address as user data. Keep the object alive until the binding is successfully removed or the owning editor is destroyed and the host revokes the binding.

Callbacks are expected on the GUI thread. The adapter does not add locking and is not safe for concurrent callback invocations or concurrent exception retrieval. It does not own or unbind the host registration.

## Exception behavior

The first exception thrown by the callable is stored as a `std::exception_ptr`. Further callback failures do not replace the first pending failure. `take_exception()` returns and clears it; extension code may then rethrow or translate it from a normal extension call, after the host callback has returned. A null user-data pointer is treated as a no-op.

The adapter only contains exceptions thrown by the extension callable. It does not change host-side exception policy, make arbitrary foreign callbacks safe, or catch failures that occur outside this trampoline.

## Example with a menu binding

```cpp
#include <kicad_unstable_api/gui_callback_adapter.hpp>
#include <kicad_unstable_api/menu_client.hpp>

auto command = kua::make_gui_callback_adapter([&] { refresh_plugin_view(); });
auto binding = menus.bind(editor_frame, 41001, command.callback(), command.user_data());
if (binding) {
    menus.popup(editor_frame, popup_menu, -1, -1);
    if (auto failure = command.take_exception()) {
        try {
            std::rethrow_exception(failure);
        } catch (const std::exception& error) {
            report_extension_error(error.what());
        }
    }
    menus.unbind(*binding);
}
```

The example keeps `command` alive for the entire binding lifetime. In a real extension, also handle binding failure and ensure cleanup occurs on the KUA-permitted GUI thread. Never let a C++ exception escape the C callback trampoline.
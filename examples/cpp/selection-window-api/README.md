@page example_cpp_selection_window_api C++ selection and borrowed window API

# C++ selection mutators and borrowed-window handle example

This C++17 extension demonstrates three operation-level KUA APIs:

- `ui_selection_set_item_selected` uses the first selected item's copied UUID,
  root document UUID and full Eeschema sheet-instance path. The menu command
  deselects and reselects the same item, ending with the original selected
  state while demonstrating both values of the `selected` argument.
- `ui_selection_clear` clears the active selection for that copied document
  and sheet context. Select at least one item before using **Clear current
  selection** so the example can obtain the correct identity values.
- `ui_window_get_handle` converts a pointer to an extension-owned child
  `wxPanel` into an editor-scoped KUA handle. The example immediately resolves
  that handle with `ui_window_get_native_window` and verifies that the
  returned borrowed pointer is the same panel.

The menu commands operate on the active editor selection only when explicitly
invoked by the user. The example does not call the native selection tool,
dispatch `TOOL_MANAGER` selection events, or claim to reproduce tool-specific
selection semantics. Use `ui_selection_observe` when a coalesced selection
snapshot is needed.

The editor root is always borrowed through `kua::editor_window`. The hidden
probe panel is extension-owned and is destroyed during editor reset or module
shutdown. The host revokes KUA registrations before the shutdown callback;
that callback uses wxWidgets only to destroy its own panel and clear local
state. The extension observes the borrowed root only to invalidate local state
when the frame begins destruction; it never destroys or retains ownership of
the root.

The sample uses wxWidgets directly only for its own hidden child panel and the
C++ pointer bridge. It does not include KiCad C++ implementation headers or
link KiCad implementation libraries.

## Build

Export the wxWidgets metadata for the exact target KiCad build as described in
[the C++ example build guide](../../README.md#build-the-cwxwidgets-example).
Then configure `examples/cpp` with that metadata and build the dedicated
target:

```sh
cmake -S examples/cpp -B build/examples-cpp \
  -DKUA_WX_BUILD_CONFIG="$PWD/build/kua-wx-build-config.json"
cmake --build build/examples-cpp --target kua_cpp_selection_window_api \
  --config Release --parallel
```

Install the generated module and copied manifest beside the matching KUA
proxy in a disposable KiCad installation. Open Eeschema or PCB Editor, select
an item, and use **KUA Selection APIs**. Inspect the KiCad log for the
selection results and the borrowed-window pointer/handle round-trip.

This example demonstrates the KUA handle and selection contracts; it does not
claim a native tool-manager selection event or any editor-tool state transition.

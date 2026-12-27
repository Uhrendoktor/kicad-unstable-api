# API source reference

This legacy path is retained for issue and provenance links. It is not a separate API manual. The public contract is authored beside the actual declarations and implementation.

- [C ABI declarations](../../include/kicad_unstable_api/extension_api.h)
- [Typed handles](../../include/kicad_unstable_api/typed_handles.hpp)
- [C++ Editor client](../../include/kicad_unstable_api/editor_client.hpp)
- [C++ window client](../../include/kicad_unstable_api/window_client.hpp)
- [C++ menu client](../../include/kicad_unstable_api/menu_client.hpp)
- [C++ AUI client](../../include/kicad_unstable_api/aui_client.hpp)
- [Embedded Python SDK](../../include/kicad_unstable_api/python_sdk.hpp) — editor-scoped `subscribe_selection()` with move-only listener handles and copied selection snapshots.

For Python plug-ins, call `kua.current_editor.subscribe_selection(callback)` and retain the returned handle for as long as notifications are needed. The callback runs on the editor GUI thread inside that plug-in's own subinterpreter and receives copied `SelectionItem` values. Multiple handles in one editor/plugin share one native observer but remove only their own listener. Exceptions from a listener are logged and contained so other listeners still run. The return value is a uniquely owned Python object; do not copy it. Call `handle.reset()` to stop future delivery; editor reset and plug-in unload revoke any remaining listeners. No KiCad object or native observer token is exposed to Python.
- [C++ Properties client](../../include/kicad_unstable_api/properties_client.hpp)
- [C++ canvas input client](../../include/kicad_unstable_api/canvas_input_client.hpp) — move-only GUI-thread subscription with copied event snapshots and lifetime-safe teardown.
- [C++ selection subscription](../../include/kicad_unstable_api/selection_subscription.hpp) — wxWidgets-independent move-only RAII owner for editor selection observers.
- [C++ callback adapter](../../include/kicad_unstable_api/gui_callback_adapter.hpp)

The generated developer reference is built from these source comments with `doxygen docs/Doxyfile`.
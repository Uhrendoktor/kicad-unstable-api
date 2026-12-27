# API source reference

This legacy path is retained for issue and provenance links. It is not a separate API manual. The public contract is authored beside the actual declarations and implementation.

- [C ABI declarations](../../include/kicad_unstable_api/extension_api.h)
- [Typed handles](../../include/kicad_unstable_api/typed_handles.hpp)
- [C++ Editor client](../../include/kicad_unstable_api/editor_client.hpp)
- [C++ window client](../../include/kicad_unstable_api/window_client.hpp)
- [C++ menu client](../../include/kicad_unstable_api/menu_client.hpp)
- [C++ AUI client](../../include/kicad_unstable_api/aui_client.hpp)
- [Embedded Python SDK](../../include/kicad_unstable_api/python_sdk.hpp) — editor-scoped `subscribe_selection()` with move-only listener handles and copied selection snapshots.
- [C++ Properties client](../../include/kicad_unstable_api/properties_client.hpp)
- [C++ canvas input client](../../include/kicad_unstable_api/canvas_input_client.hpp) — move-only GUI-thread subscription with copied event snapshots and lifetime-safe teardown.
- [C++ selection subscription](../../include/kicad_unstable_api/selection_subscription.hpp) — wxWidgets-independent move-only RAII owner for editor selection observers.
- [C++ callback adapter](../../include/kicad_unstable_api/gui_callback_adapter.hpp)

The generated developer reference is built from these source comments with `doxygen docs/Doxyfile`.
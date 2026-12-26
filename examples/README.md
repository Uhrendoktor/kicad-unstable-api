@page native_extension_examples Native extension examples

# Native extension examples

These projects are buildable examples for the fixed-layout KUA ABI v1. They are intentionally small integration samples, not a complete KiCad plugin framework. Each example owns its plugin behavior and reads or invokes only the KUA capabilities documented for it.

## Example index

### C11 examples

| Example | What it demonstrates | Important boundary |
|---|---|---|
| [Minimal capability client](c/capability_extension.c) | Extension initialization, ABI/capability checks, editor lifecycle callback and native window-class query. | Logs a copied class name; it does not retain KiCad or wxWidgets pointers. |
| [Action inventory](c/action-inventory/README.md) | Read-only enumeration of copied native action descriptors in Eeschema and PCB Editor. | Does not execute actions, mutate toolbars or expose `TOOL_ACTION*`. |
| [Canvas candidate inspector](c/canvas-candidate-inspector/README.md) | Native canvas pointer-move subscription and unique geometric-candidate query. | A geometric candidate is not guaranteed to be the pixel-visible/topmost item or an authoritative hover identity. |
| [GAL overlay and view](c/graphics-overlay-view/README.md) | Draws transient GAL geometry and exercises viewport, camera and coordinate-transform operations in Eeschema and PCB Editor. | Layer visibility changes are opt-in; the sample restores the original camera after its fit/scale demonstration. |
| [Selection framing](c/selection-framing/README.md) | A native menu command that frames the union of selected-item bounds using `ui_document_focus_items`. | Changes the editor view only; it does not change selection, document state, sheet or undo history. |
| [Menu replacement and popup](c/menu-popup-replace/README.md) | C11 ownership round-trip for `ui_menu_bar_replace` and a detached native popup through `ui_menu_popup`. | Replaces only an extension-created menu, and the popup is a detached KUA-owned root menu. |
| [Selection identity inspector](c/selection-identity-inspector/README.md) | Coalesced selection-change observation, copied item/document/sheet identity, document-scoped item-class lookup and bounds. | Snapshot notifications can coalesce changes; identity lookups use copied UUID/path values and expose no native item pointers. |
| [Schematic sheet paths](c/schematic-sheet-paths/README.md) | Enumerating native Eeschema sheet-instance paths, including repeated instances sharing a screen. | Returns a current indexed snapshot; indexes are not durable and the example does not switch sheets. |
| [Native window hierarchy inspector](c/window-hierarchy-inspector/README.md) | Read-only enumeration of editor top-level windows and their direct children, with copied class names and geometry. | Uses bounded output arrays and does not modify, own or retain native windows. |
| [GUI-thread dispatch](c/gui-dispatch/README.md) | Deferred C11 callback delivery through `KUA_DispatchApi.post_to_gui`, with queued-versus-completed diagnostics. | Queue acceptance is not completion; the host does not own `user_data` and may suppress delivery during shutdown. |
| [Native window controls](c/window-controls/README.md) | Creates an editor-parented C11 panel, places text/checkbox/choice controls and reads copied values back. | Uses opaque KUA handles and copied UTF-8 data; owns only its child panel and destroys it during cleanup. |
| [Notebook pages](c/notebook-pages/README.md) | Creates a native notebook, inserts/appends pages, reads and updates labels/selection, detaches and deletes pages. | Page windows must be direct notebook children; removal preserves the page, while deletion destroys it and invalidates its handle. |
| [Native sizer layout](c/sizer-layout/README.md) | Builds a native flex-grid sizer, adds extension-owned controls and attaches/layouts it in an editor-parented panel. | Uses opaque KUA handles and native wxSizer ownership; destroying the panel cleans up the attached sizer tree. |
| [PropertyGrid profile](c/property-grid-profile/README.md) | Builds a typed profile with PropertyGrid categories, values, attributes, row insertion/deletion and vetoable changes. | Uses opaque KUA handles and copied UTF-8 data; owns only its rows and event tokens in the native Properties panel. |
| [AUI pane profile](c/aui-pane-profile/README.md) | Creates two native dockable panes and demonstrates pane state, docking positions, sizes, flags, serialization, presets, icons and cleanup. | Uses the frame's existing AUI manager; persists no pane state and detaches extension-owned windows before destruction. |

The minimal client source is `c/capability_extension.c`; the 14 focused examples are CMake subprojects under `c/`.

### C++ and wxWidgets example

Two C++ projects are built with the exact wxWidgets metadata exported from the target KiCad build:

- [The wxWidgets panel extension](cpp/wx_panel_extension.cpp) demonstrates the borrowed editor parent helper and wxWidgets-owned child dialog/control lifecycle.
- [The selection mutators and borrowed-window handle example](cpp/selection-window-api/README.md) demonstrates document-scoped selection mutators and the C++ wxWindow-pointer-to-KUA-handle round-trip.

The wxWidgets panel extension resolves a borrowed editor `wxWindow*` from a KUA handle and parents an extension-owned dialog to it. The selection/window API example demonstrates the reverse conversion for an extension-owned child window, together with the document-scoped selection mutators.

Both examples leave the editor root borrowed and never destroy it. They do not include KiCad C++ implementation headers or link KiCad implementation libraries. Use the wxWidgets runtime already loaded by KiCad; do not bundle a second copy.

## Build the C11 examples

From the repository root:

```sh
cmake -S examples/c -B build/examples-c -DCMAKE_BUILD_TYPE=Release
cmake --build build/examples-c --config Release --parallel
```

This configures the minimal capability client and all 14 C11 example subprojects. Each standalone subproject can also be configured separately; use the build commands in that example's README.

CMake copies each source `kua-plugin.toml` into the target's build directory and places the native module under its build-tree `native/extensions/` directory. The manifest uses an extensionless module path; the Python manifest reader adds the current platform suffix. The C projects use `kua_add_extension` and generate their plugin identity header from the copied manifest.

## C++ examples

- [wxWidgets panel extension](cpp/wx_panel_extension.cpp) — a borrowed-parent lifecycle sample using the C++ wrapper.
- [Selection mutators and borrowed-window handle bridge](cpp/selection-window-api/README.md) — demonstrates selection state operations and conversion from an extension-owned wxWindow pointer to a KUA handle.

## Build the C++/wxWidgets example

Do not pass hand-picked `wxWidgets_ROOT_DIR`, include or library paths. The CMake project uses `KUA_WX_BUILD_CONFIG`, a machine-local metadata file exported from the exact KiCad build. It records the actual wxWidgets configuration and C++ compiler inputs and rejects mismatches before compiling the extension.

First export the metadata:

```sh
mkdir -p build
python tools/export_wx_build_config.py \
  --wx-config "$(command -v wx-config)" \
  --cmake-cache /path/to/kicad-build/CMakeCache.txt \
  --compile-commands /path/to/kicad-build/compile_commands.json \
  --output "$PWD/build/kua-wx-build-config.json"
```

The `wx-config` executable, CMake cache and compile database must all describe the same KiCad build and wxWidgets installation. Then configure and build the example:

```sh
cmake -S examples/cpp -B build/examples-cpp \
  -DKUA_WX_BUILD_CONFIG="$PWD/build/kua-wx-build-config.json"
cmake --build build/examples-cpp --target kua_cpp_wxwidgets_example kua_cpp_selection_window_api \
  --config Release --parallel
```

See the [native extension developer guide](../docs/api/README.md#c-and-wxwidgets) for the exported metadata contract and the [cross-platform production validation status](../docs/api/validation-scope.md) for platform-specific production-build gaps. If a target toolchain does not provide a matching `wx-config` and compiler/build metadata, do not replace the missing evidence with arbitrary include/library paths.

## Install and exercise

The build produces a native module and manifest beneath its build directory. Install the pair through the normal KUA plugin deployment flow beside the matching proxy. Start the same KiCad build used to compile the module and inspect the KiCad log for the example's output.

Use a disposable KiCad installation while testing. Do not copy an example over KiCad's original KIFACE modules or bundle another wxWidgets runtime. Examples that call Eeschema-only capabilities report their unavailability in PCB Editor rather than guessing another editor's state.

## Validation scope

The standard CI compiles the C11 examples and checks the C++/wxWidgets example against the selected build configuration before live-editor smoke. A successful example compile proves the source/build contract, not every behavior described by the sample. Consult the linked capability documentation and exact-source validation history for runtime acceptance; do not infer native action dispatch, exact topmost hit-testing, sheet switching, undoable move handoff or other explicitly unimplemented operations from these examples.


## Walkthrough pages

Each linked page describes the behavior demonstrated by the sample and its important limits. These pages are included in the generated site navigation.

### C11 walkthroughs

- [Action inventory](c/action-inventory/README.md)
- [Canvas candidate inspector](c/canvas-candidate-inspector/README.md)
- [Graphics overlay and view](c/graphics-overlay-view/README.md)
- [Selection framing](c/selection-framing/README.md)
- [Menu replacement and popup](c/menu-popup-replace/README.md)
- [Selection identity inspector](c/selection-identity-inspector/README.md)
- [Schematic sheet paths](c/schematic-sheet-paths/README.md)
- [Window hierarchy inspector](c/window-hierarchy-inspector/README.md)
- [GUI-thread dispatch](c/gui-dispatch/README.md)
- [Window controls](c/window-controls/README.md)
- [Notebook pages](c/notebook-pages/README.md)
- [Sizer layout](c/sizer-layout/README.md)
- [PropertyGrid profile](c/property-grid-profile/README.md)
- [AUI pane profile](c/aui-pane-profile/README.md)

### C++ and wxWidgets

- [Selection and borrowed-window API](cpp/selection-window-api/README.md)

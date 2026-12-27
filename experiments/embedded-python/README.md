# Embedded CPython and KUA Python SDK experiment

This opt-in experiment proves a first in-process Python SDK slice on top of
KUA's native extension loader. It is not enabled by the normal KUA build and
does not expose KiCad or wxWidgets C++ objects to Python.

## Build and test

Requirements: CMake 3.20+, a C++17 compiler, CPython 3.12+ embedding
development files, pybind11 3.1.0, and the pinned binding generator/parser.
Install the code-generation toolchain before configuring:

```sh
python -m pip install -r experiments/embedded-python/requirements-codegen.txt
```

CMake fetches the exact pybind11 tag when that version is not already installed.
Changed C++ files must pass the repository's pinned clang-format 23.1.5 check.

From the repository root:

```sh
cmake -S experiments/embedded-python -B build/embedded-python -DCMAKE_BUILD_TYPE=Release
cmake --build build/embedded-python --config Release --parallel
ctest --test-dir build/embedded-python -C Release --output-on-failure
```

The CI matrix builds and runs CPython 3.12 and 3.13 on Ubuntu, macOS and
Windows. The probe compiles the existing action-inventory and
schematic-sheet-paths C examples as dual-entry-point shared libraries. Each
binary exports its ordinary `KUA_GetExtension` descriptor and a pybind11
`PyInit_*` entry point. The runtime first opens the binary through the KUA
native loader, then imports the same file in that plugin's own-GIL
subinterpreter.
The runtime probe also parses the generated `kua.pyi` in each subinterpreter
and compares every public SDK class, method name/signature/default, field,
enum member, constructor, and documented method/class docstring against the
live pybind11 module. Generation itself parses the completed stub with
Python's AST parser before publishing it.

## Python API currently exposed

The runtime registers a built-in `kua` module independently in each
subinterpreter. All Python-visible classes, methods, argument names and
docstrings are generated from `include/kua_python_sdk.hpp` by litgen 0.23.0.
CMake generates `generated/kua_python_sdk_bindings.generated.hpp`
and `generated/kua.pyi` in the build tree before compiling the embedded
module. The Python stub is the API reference source: the existing Doxygen
developer-site workflow parses that generated `.pyi` file directly and
publishes the Python classes, signatures, and Doxygen-derived docstrings as
HTML. No custom AST-to-Markdown renderer or second documentation catalogue is
maintained. The parser dependency is pinned to srcml-caller 0.6.1. `kua.API_VERSION` versions the Python binding surface
independently from `kua.HOST_ABI_VERSION`, which identifies the underlying
KUA C host ABI. Additive Python API changes keep the same API version; breaking
Python surface changes require a version increment. The import name remains
`kua` for the supported package line. For a plugin loaded with a valid
`KUA_HostApi`, the runtime injects `kua.host`. Native editor lifecycle code
can publish a copied `KUA_EditorContext` through
`plugin_runtime::set_editor_context`, exposed as `kua.current_editor`.

A Python plugin can then use:

```python
import kua

context = kua.current_editor
window = context.window()  # opaque WindowHandle, never wxWindow*
editor_kind = context.kind()

modified = kua.host.editor().document_is_modified(window)
path_status, path = kua.host.editor().document_path(window)
selection_count = kua.host.editor().selection_count(window)
identity = kua.host.editor().selection_item_at(window, 0)
if identity.status == 1 and identity.has_item:
    print(identity.item.uuid, identity.item.item_class, identity.item.document_uuid, identity.item.sheet_path)
kua.host.core().log(1, f"Document: {path} (status={path_status})")

windows = kua.host.window()
child = windows.create(context.window(), kua.WindowKind.panel, -1, "Plugin panel", 0)
if child.has_window:
    windows.show(child.window, True)
    windows.set_text(child.window, "Updated panel label")
    windows.destroy(child.window)
aui = kua.host.aui()
manager = aui.manager_for(context.window())
if manager.has_manager:
    count = aui.pane_count(manager.manager)
    if count.has_value:
        for index in range(count.count):
            pane = aui.pane_window(manager.manager, index)
            if pane.has_window:
                print("Managed pane", pane.window.value())

menus = kua.host.menus()
menu_bar = menus.menu_bar_for(context.window())
if menu_bar.has_menu_bar:
    count = menus.menu_bar_count(menu_bar.menu_bar)
    if count.has_value:
        for index in range(count.count):
            title = menus.menu_bar_title(menu_bar.menu_bar, index)
            menu = menus.menu_at(menu_bar.menu_bar, index)
            if title.has_text and menu.has_menu:
                print("Native menu", title.text, menus.item_count(menu.menu).count)
```

`EditorContext` and `WindowHandle` are copied value wrappers. A handle is an
opaque editor-scoped token, not a native pointer and not a lifetime guarantee.
Python may construct `WindowHandle()` only as an empty zero-valued sentinel;
constructing a handle from an arbitrary numeric token is not exposed. The host
checks handle liveness whenever a C ABI operation is called.

`kua.host.window()` is a narrow client for KUA-owned child controls. Its
`create()` method accepts only the documented `WindowKind` values and returns
a copied `WindowCreateResult`: `has_window` indicates success, and `window`
contains an opaque `WindowHandle`, never a native pointer. `show()`,
`destroy()` and `set_text()` preserve the native result mapping:
`Applied = 1`, `NotApplied = 0`, and `Error = -1`. A successful destroy
invalidates the handle and its descendant handles through the host's normal
lifecycle registry. These methods are synchronous, GUI-thread-only calls;
they do not automatically dispatch to the GUI thread or extend the native
window's lifetime.

`kua.host.aui()` exposes a read-only view over the existing KUA Docking
capability: `manager_for(window)`, `pane_count(manager)` and
`pane_window(manager, index)`. Manager/window values are opaque, editor-scoped
tokens, not wxAuiManager or wxWindow pointers. `AuiCountResult.has_value`
distinguishes an unavailable/error response from a valid count of zero. Pane
indices are snapshots and must be queried again after layout changes. The
current Python facade does not expose AUI mutation, perspective persistence or
event callbacks.

`kua.host.menus()` exposes read-only queries over the existing KUA Menus
capability: `menu_bar_for(frame)`, `menu_bar_count(menu_bar)`,
`menu_at(menu_bar, index)`, `menu_bar_title(menu_bar, index)`,
`item_count(menu)`, `item_label(menu, command_id)`, `item_enabled(menu, command_id)`
and `item_checked(menu, command_id)`. Menu-bar and menu values are borrowed,
editor-scoped opaque tokens; they are not wxMenuBar/wxMenu pointers or ownership.
Count results distinguish an unavailable/error result from a valid count of
zero. Text is copied into owned Python strings using a bounded 512-byte buffer,
so unusually long UTF-8 titles/labels may be truncated. Menu mutation, popup
loops, and command callback binding are not exposed in this slice.

`kua.host.sizers()` creates and composes native box and flexible-grid
sizers. Use `create_box(SizerOrientation.vertical)` or
`create_flex_grid(rows, cols, vgap, hgap)`; add KUA child windows and nested
sizers with `add_window` and `add_sizer`, then attach the root with
`set_root_sizer(window, sizer)`. A layout call is available as
`kua.host.window().layout(window)`.

Sizer handles are opaque and non-owning. Once a root is attached, the native
window owns the tree. Replacing a root destroys the old native tree and
invalidates its handles. The host rejects cycles, multiple-parent attachment,
cross-editor handles, windows outside the owner's descendant tree, negative
proportions/borders, stale tokens, and calls off the GUI thread. Layout keeps
its native result: `1` applied, `0` valid but no change, `-1` error.

The `flags` argument is passed unchanged to the wxWidgets build used by KiCad;
use `0` for no flags or `0x2000` for `wxEXPAND`. Border values are pixels.
The Python SDK does not expose wxSizer pointers or own/destroy the native tree.

`kua.host.notebooks()` provides the native notebook page lifecycle.
Create the notebook with `kua.host.window().create(..., WindowKind.notebook, ...)`,
then create each page as a direct child of that notebook. `add_page` appends
and `insert_page` inserts at a zero-based index; both take a UTF-8 label and
a selection flag. `page_count` distinguishes a valid zero-page notebook from
an error, while `selection` preserves the native `-1` sentinel for no selected
page or an invalid notebook. `page` returns a borrowed opaque `WindowHandle`,
and `page_text` returns copied UTF-8 text through a bounded 512-byte buffer.

`remove_page` detaches the native page without destroying its window or
invalidating the handle. `delete_page` destroys the page window; the normal
KUA window-destroy path invalidates its handles. All methods are synchronous
GUI-thread-only operations, and the host rejects pages that are not direct
children of the notebook or do not belong to the same editor.

`kua.host.properties()` provides synchronous value and metadata operations over
the native PropertyGrid capability. Resolve the borrowed panel with
`panel_for(editor_frame)` and the typed grid with `grid_for(panel)`; then use
`append_string/bool/int/float`, `set_string/bool/int/float`,
`get_string/bool/int/float`, label/help set/get, typed string/Boolean/integer/
float attributes and attribute clearing, `remove(name)` and
`property_index(name)`. Typed reads preserve `Applied`, `NotApplied`
(type mismatch or absent attribute) and `Error`; `property_index` treats
zero as a valid index. The Python facade returns copied values and opaque
tokens only. PropertyGrid event subscriptions and Python callbacks are not
exposed in this slice.

Return semantics are intentionally preserved:

- `document_is_modified()` returns exactly `1` (modified), `0` (clean), or
  `-1` (invalid handle, wrong thread or unavailable document).
- `document_path()` returns `(required_utf8_bytes, copied_path)`; an error
  retains the C ABI `-1` status rather than becoming an empty/false result.
- `core.log(level, message)` forwards a UTF-8 message to the native host.
- `selection_count(frame)` returns the current selected-item count or the C ABI `-1` error.
- `selection_item_at(frame, index)` returns a generated `SelectionItemResult`.
  A `status == 1` and `has_item == True` means its copied `item` contains
  `uuid`, `item_class`, `document_uuid` and `sheet_path`; errors preserve the
  native `-1` status and set `has_item == False`. The value never contains a
  native item pointer. The current binding
  uses bounded output capacities of 128 bytes for each UUID/class and 1024 bytes
  for the sheet path, matching the existing native example. An identity that
  exceeds those limits is rejected by the C ABI and represented by `status == -1` and `has_item == False`.

Document and GUI operations retain the C ABI's GUI-thread requirements. Call
them from native editor callbacks or dispatch Python work through the native
host's GUI dispatch capability. The prototype does not yet bridge arbitrary
Python callables to native event subscriptions or provide a general async
callback scheduler.

The native `kua::window_client`, `kua::sizer_client`, `kua::notebook_client` and `kua::menu_client` contracts are also
exercised independently of Python by the portable `cpp_sdk_window_client`
and `cpp_sdk_menu_client` CTest cases. They cover direct-child snapshots
(including empty lists, count growth/retry, malformed tokens and invalid
parents), menu-bar/menu handles and counts, valid empty snapshots, bounded
UTF-8 title/label copies and truncation, enabled/checked false versus error,
empty handles and unavailable ABI capabilities. The embedded-Python workflow
builds and runs the native window/sizer/notebook and menu contract tests once per operating system (Ubuntu, macOS
and Windows) on the CPython 3.13 matrix cells, alongside the full six-cell
runtime matrix.

## Safety and scope boundaries

- No `wxWindow*`, KiCad object pointer, or native ownership is exposed.
- The host and editor clients retain only the process-lifetime `KUA_HostApi`
  function table. C ABI status values and thread checks remain authoritative.
- Each subinterpreter owns its own `kua` module, host facade, current editor
  snapshot and Python import cache. No Python object is shared between plugins.
- This is not a security sandbox: native libraries and C/C++ global state are
  still process-shared.
- The current SDK slice covers editor context, opaque window tokens, core
  logging, copied document path/modified-state queries, copied selection
  identity snapshots, native window create/show/destroy/text/child-snapshot
  operations, initial sizer/layout composition, and notebook page lifecycle/query
  operations. Sizer flags still use raw wxWidgets-compatible integers; menu
  mutation, AUI mutation, Properties, graphics, selection subscriptions, event
  callbacks, and editor reset/teardown notifications remain follow-up work.
- The fixture uses mocked KUA host tables. Live KiCad integration and native
  GUI object ownership remain outside this standalone build.

The Python SDK is a thin binding to existing KUA capabilities, not a
replacement UI framework. wxWidgets UI creation and ownership remain in the
plugin's native C++ component. Generated files are build outputs and must never
be edited by hand; change the documented C++ façade and rebuild to regenerate them.

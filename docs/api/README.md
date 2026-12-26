# Developing a KUA native extension

KUA loads native extension modules into the KiCad process through its experimental KIFACE proxy. Extensions use the versioned C ABI by default for KiCad functionality, especially high-churn or internal APIs. A direct KiCad dependency is an exceptional opt-in for a documented, explicitly exported, low-churn public API and requires exact-build coupling. C++ extensions may use wxWidgets directly for their own UI when built against the wxWidgets binary configuration loaded by KiCad; KUA does not provide wxWidgets wrappers.

Start with this guide, then use the [host API reference](reference.md), the [public C header](../../include/kicad_unstable_api/extension_api.h), and the [native extension examples](../../examples/README.md). C++ extensions may include [kua.hpp](../../include/kicad_unstable_api/kua.hpp) for the borrowed wxWindow helper; all wxWidgets functionality is used directly from wxWidgets.

The target architecture for the low-level C boundary, C++ SDK and direct wxWidgets interop is recorded in [ADR 0001](../adr/0001-c11-capability-abi-native-cpp-sdk.md) and tracked in [Issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117). The public header and host adapter on this branch use the fixed-layout capability-table ABI v1. This replaces the unused flat prototype in place.

The public header is the IDE/Doxygen-facing contract; the fixed v1 capability tables expose 188 operations. Every public C and C++ declaration must document its purpose, each argument, exact return behavior, ownership/lifetime, threading/context, relevant side effects, and an example or link to a canonical buildable example. Keep the comments synchronized with the function reference.

The Python test suite runs `tools/validate_public_api_docs.py`. It validates all 188 capability operations for Doxygen briefs, exact parameter names/order and descriptions, return documentation, canonical example paths, and exact coverage of the API-reference function index. It also inventories the public C declarations: 16 structs and 94 fields, 16 named enums plus one anonymous enum and 98 enumerators, seven callback typedefs, four lifecycle callback fields, two plugin registration macros, one ABI-version macro, and one conditional export-visibility macro (Windows `__declspec(dllexport)` and non-Windows `visibility("default")` alternatives sharing one documented contract). These are documentation-coverage checks, not proof of semantic completeness, implementation or live-editor behavior. The C++ borrowed-window SDK header is audited separately by `tools/validate_cpp_sdk_docs.py` and `tests/test_cpp_sdk_documentation.py`, which inventories its public class/callables and verifies signature/documentation association. The broader semantic-depth requirement remains open in [Issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117).

## What this API is — and is not

- In-process native C ABI, not Python bindings.
- Not an out-of-process IPC/RPC server or client.
- Not a stable KiCad C++ ABI. KIFACE, wxWidgets and KiCad internals can change between builds.
- Intended to expose narrow calls into native KiCad/wxWidgets behavior. Plugins retain their own models, workflows and business logic.

A small C11 example of multi-item view framing is available at [selection-framing](../../examples/c/selection-framing/README.md). It adds a native menu command that frames the current selection through `ui_document_focus_items`, without changing the selection or document. The [sheet-path enumerator](../../examples/c/schematic-sheet-paths/README.md) lists the current Eeschema root's full sheet-instance paths, including repeated instances of a shared screen.

The documentation map maintains the [current validation levels and platform support boundaries](../README.md#validation-and-support-boundaries).

## Return values in the current ABI v1

ABI v1 does **not** use one universal operation-status convention. The declared C type alone is not enough to interpret a result: an `int32_t` may carry a status, count, zero-based index, or required UTF-8 byte length, while a handle-producing operation may return a `uint64_t` token. Do not coerce these results to Boolean or use a generic “nonzero means success” wrapper.

| Operation | Meaning of its result |
| --- | --- |
| `ui_window_show` | `1` when the native show call returns true, `0` when it returns false, `-1` for an invalid/stale handle. |
| `ui_selection_get_count` | The current selection count, including `0` for an empty selection; `-1` when the selection context cannot be resolved or the call is invalid. |
| `ui_notebook_get_selection` | The selected zero-based page index; `-1` when no page is selected or the handle is invalid. |
| `ui_document_get_item_class` | Required UTF-8 byte length excluding NUL; `0` when the UUID is not found; `-1` for invalid arguments, document/path mismatch, unavailable frame, or wrong thread. |
| `ui_selection_observe` | A nonzero editor-scoped observer token on success; `0` when registration is rejected. |

Callback return values are separate from host-operation results. For example, a `KUA_UiCanvasInputCallback` consumes the native event only when it returns exactly `1`; every other value lets KiCad process the event.

The public header and the [normative per-function return contracts](reference.md#return-value-conventions) are authoritative. In the current header, no `KUA_Status` type is defined: the fixed-width `KUA_Status` described by [ADR 0001](../adr/0001-c11-capability-abi-native-cpp-sdk.md) is a target-architecture decision, not an implemented ABI-v1 guarantee. Until a deliberate ABI-level standardization is made, preserve each operation's exact documented result rather than assuming a common status enum.

## C examples

The [C11 window hierarchy inspector](../../examples/c/window-hierarchy-inspector/README.md)
uses opaque KUA window handles to inspect primary editor roots. Its opt-in
`KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR=ON` build demonstrates
`ui_symbol_editor_open` in Eeschema and enumerates the returned Symbol Editor
root; it does not load or select a library symbol.

The [C11 action inventory example](../../examples/c/action-inventory/README.md) demonstrates
read-only enumeration of native action descriptors through the Editor capability. It does not
dispatch commands or mutate native toolbars. The [C11 sheet-path example](../../examples/c/schematic-sheet-paths/README.md)
demonstrates count plus indexed path lookup and retains no sheet pointers or durable indexes. The [C11 GAL overlay and view example](../../examples/c/graphics-overlay-view/README.md) demonstrates transient frame-scoped overlays, camera/viewport state, coordinate transforms and drawing primitives. Layer visibility changes are opt-in because the API cannot snapshot and restore arbitrary existing layer state; exact visible/topmost item picking remains a separate capability gap.

The [C11 AUI pane profile example](../../examples/c/aui-pane-profile/README.md) demonstrates how an extension can add and configure its own panes through the editor frame's existing AUI manager. It covers copied pane-state/details snapshots, docking and size changes, same-manager perspective round-trips, native presets and caller-owned icons. AUI layout is shared frame state: do not persist or replay a full manager perspective across unrelated KiCad frames/builds, never uninitialize the borrowed manager, and detach extension-owned panes before destroying their windows.

## C++ and wxWidgets

C++ extensions use the same KUA C capability ABI for KiCad functionality. The
small extension-side C++ helper in
[include/kicad_unstable_api/kua.hpp](../../include/kicad_unstable_api/kua.hpp)
provides a non-owning borrowed_wx_window wrapper. It stores a KUA window handle
and resolves the native wxWindow pointer on each get() call. It does not own,
delete or extend the lifetime of the parent window.

Use wxWidgets directly for dialogs, controls, sizers, events, menus, AUI,
notebooks and drawing. KUA does not provide wxWidgets wrappers. The extension
must use the wxWidgets version, port/toolkit, build options and compiler/runtime
ABI already loaded by KiCad; do not bundle a second runtime. The C++ example
and its CMake project are in examples/cpp.

Export a machine-readable configuration from the matching KiCad build before
configuring the C++ example:

```sh
python tools/export_wx_build_config.py \
  --wx-config "$(command -v wx-config)" \
  --cmake-cache /path/to/kicad-build/CMakeCache.txt \
  --compile-commands /path/to/kicad-build/compile_commands.json \
  --output build/kua-wx-build-config.json

cmake -S . -B build/wx-extension \
  -DKUA_SMOKE_WITH_WX=ON \
  -DKUA_WX_BUILD_CONFIG="$PWD/build/kua-wx-build-config.json"
cmake --build build/wx-extension --target kua_cpp_wxwidgets_example
```

The exporter records wxWidgets version, selected port/toolkit configuration,
Unicode/debug/shared mode, include directories, compile definitions/options,
libraries and link options, plus the exact compiler path, identity/version/target,
build mode and ABI-affecting flags extracted from KiCad's Eeschema compile command. It rejects
a different wxWidgets include tree or C++ compiler. The CMake helper applies
the recorded include paths, compile settings, ABI options and link inputs to each
C++ target, and rejects platform, compiler, architecture, debug-mode and
static-runtime mismatches before compiling the example. The wxWidgets version
is retained for build provenance and status output; the headers and libraries
come from the wx-config selected by the matching KiCad build.
The generated JSON is machine-local build metadata; do not commit it. The
wx-config executable must come from the same wxWidgets installation used by
the target KiCad build.


## C++ capability client headers

KUA also provides optional header-only C++ facades over the same v1 C capability tables. These helpers add compile-time type safety and convenience methods; they do not add a separate runtime, change the C ABI, own native objects, queue work to the GUI thread or extend handle lifetimes. The KUA_HostApi descriptor and its capability tables must outlive each client object. The host remains authoritative for editor context, thread checks and stale/foreign-token validation.

- [Typed handle wrappers](typed-handles.md) — distinct, non-owning token types for windows, menus, property grids and AUI managers.
- [Window client](window-client.md) — common window creation, visibility, destruction and text operations.
- [Menu client](menu-client.md) — detached menu construction, popup display, command subscriptions and explicit unbind/destruction.
- [AUI docking client](aui-client.md) — manager lookup, pane enumeration, pane attach/detach, visibility and layout updates.
- [GUI callback exception adapter](gui-callback-adapter.md) — stable-address C callback trampoline that captures C++ exceptions for later retrieval.

Include only the client header you use. Each guide lists its C ABI mapping, operation-specific result semantics and a minimal C++ example. The resource wrappers are values, not RAII owners: destroying a wrapper does not destroy a window/menu, detach a pane or unsubscribe a callback.

## Python IPC plugin bootstrap

A separate Python IPC add-on can use the companion [Python plugin bootstrap guide](python-plugin-bootstrap.md) to install, update and remove its native extension modules. That guide is the canonical reference for manifest setup, registration, process handling, optional confirmation and restart, platform-specific window closing, and installation-state checks.

Use `register_plugin` and `unregister_plugin` from the package API rather than copying the loader or building a second wrapper script. Registration validates the manifest and target installation, then schedules a detached file transaction. `PluginInstallSchedule.scheduled` means only that the worker was launched; it is not a completion or success state. This repository supplies the bootstrap package, not the downstream IPC add-on: plugin UI, workflows and business logic remain with that add-on.

## Build a C extension

The repository includes a CMake helper that builds the module, generates the
identity header from `kua-plugin.toml`, and selects the platform-native suffix:

A complete C11 example using the canvas input and geometric candidate-query
callbacks is available in the
[C11 canvas candidate inspector](../../examples/c/canvas-candidate-inspector/README.md).
It deliberately reports geometric candidates only; it does not claim exact
visible/topmost hover identity.

A read-only example for coalesced selected-item identity and bounds snapshots is
available in the
[C11 selection identity inspector](../../examples/c/selection-identity-inspector/README.md).
It reports copied UUID/class/document/sheet values and does not expose native item
pointers or individual TOOL_MANAGER selection events.

```cmake
include(/path/to/kicad-unstable-api/cmake/KuaExtension.cmake)
kua_add_extension(example_kua_extension SOURCES example_kua_extension.c)
```

By default, the module is written to `native/extensions/`. The loader searches
for extensions in `kicad-unstable-api/extensions` beside the proxy module.
Write the manifest's `extension-modules` entry without a filename suffix; the
manifest reader appends `.dll` on Windows, `.dylib` on macOS, or `.so` on Linux.
An explicit suffix is preserved and must match the current platform. Only test
against a disposable KiCad installation; KIFACE replacement is experimental
and reversible.

## One plugin identity for Python and C

Keep the plugin ID in `kua-plugin.toml` only. The CMake helper generates
`KUA_PLUGIN_EXTENSION_ID` into the build tree. Include
`<kicad_unstable_api/plugin_metadata.h>`; do not repeat the ID in C or add a
manual header-generation command.

## Minimal extension

The metadata wrapper also supplies the native descriptor and exported
`KUA_GetExtension` entry point. A plugin that does not need a custom
initializer can register with one line:

```c
#include <kicad_unstable_api/plugin_metadata.h>

static void on_editor_window_created(const KUA_EditorContext* context)
{
    /* Build this plugin's editor behavior. */
}

KUA_DEFINE_PLUGIN(on_editor_window_created, 0, 0);
```

The macro supplies a successful default initializer and accepts optional
editor-reset and shutdown callbacks (pass `0` when unused). When initialization
needs the host function table, define your initializer and use:

```c
KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown);
```

The initializer must return nonzero to accept the module. Check `abi_version` and the required non-NULL capability/function pointers, then retain the process-lifetime `KUA_HostApi` pointer. Fixed ABI v1 structures do not require per-field size checks. The example below shows a complete extension that reads the active
document path:

```c
#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>

static const KUA_HostApi* g_host;

static int32_t initialize(const KUA_HostApi* host)
{
    if (host == NULL || host->abi_version != KUA_EXTENSION_ABI_V1 ||
        host->core == NULL || host->editor == NULL || host->windows == NULL ||
        host->editor->ui_document_get_path == NULL)
        return 0;

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    char path[1024];
    int32_t length;

    if (g_host == NULL || context == NULL || context->editor_window == 0)
        return;

    length = g_host->editor->ui_document_get_path(context->editor_window, path, (uint32_t)sizeof(path));
    if (length >= 0)
        g_host->core->log(1, path);
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, 0);
```

The public wrapper is C-compatible and can also be included from C++ modules. C++ extensions use the same capability tables for KiCad functionality and may obtain a borrowed wxWindow through `host->windows->ui_window_get_native_window`.
Use the full [host API reference](reference.md) for function-specific
semantics, GUI-thread requirements and handle ownership.

## Lifecycle

1. **Discovery:** KUA scans the platform extension directory and looks for native modules with the platform suffix.
2. **Entry point:** each module exports `KUA_GetExtension(uint32_t requested_abi)`. It returns a pointer to a static `KUA_ExtensionApi` descriptor for a supported ABI, or `NULL`. The host contains exceptions thrown by this entry point; an exception is logged and treated as a rejected module, which is unloaded.
3. **Initialization:** KUA validates the descriptor, builds one host function table and calls `initialize(host)`. Return zero to reject the module; nonzero accepts it.
4. **Editor ready:** `on_editor_window_created(context)` is called for primary Eeschema and PCB Editor frames, after their initial menu setup. It runs synchronously on the GUI thread. The context structure is callback-scoped.
5. **Editor reset:** `on_editor_reset(editor_kind)` notifies the extension when the proxy observes a native editor reset.
6. **Shutdown:** KUA stops normal queued callbacks, destroys its transient overlays, and calls extension `shutdown` callbacks in reverse load order. Native modules stay mapped until process exit because KiCad may retain code/RTTI references.

Optional lifecycle callbacks may be `NULL`. Do not save the `KUA_EditorContext*` address; copy its editor kind or KUA window handle if needed. The context exposes no KiCad object pointers. C++ extensions may obtain the borrowed editor `wxWindow*` through the Windows capability; it remains valid only until the native window is destroyed. The host descriptor and capability tables are stable for the loaded process lifetime, but normal UI functions are disabled during shutdown. The PropertyGrid unbind function is the documented teardown exception.

## Threading and callbacks

- Treat all functions that create, inspect or mutate wxWidgets/KiCad UI as GUI-thread-only.
- From a worker thread, use `post_to_gui(callback, user_data)`; the callback is deferred with wxWidgets `CallAfter`. It returns 1 when queued and 0 when rejected. A queued callback may be dropped once shutdown starts.
- `post_to_gui` does not copy or own `user_data`; keep it alive until the callback runs or until your shutdown logic has made it irrelevant.
- Window, menu, PropertyGrid and canvas input callbacks are synchronous on the GUI thread. Return promptly; do not block the editor.
- `ui_canvas_input_subscribe` observes only native events targeted at the registered GAL canvas or its child windows. Its borrowed event snapshot includes screen pixels, canvas-client pixels, world-space IU, modifiers and key/wheel data. Return exactly `1` to consume the native event; every other result lets KiCad process it normally. Multiple matching callbacks run in token order, and any one may consume the event.
- `ui_menu_popup(window, menu, x, y)` displays a detached KUA-owned menu using the native wxWidgets popup loop. The call does not return until the menu is dismissed; a bound menu-command callback may run inside that nested loop. Do not destroy, attach or reuse that menu until `ui_menu_popup` returns.
- PropertyGrid and other callback strings are borrowed for the callback duration. Copy them before returning.
- The host catches C++ exceptions from the `KUA_GetExtension` entry point and from lifecycle, menu, window, PropertyGrid and queued-GUI callbacks so they cannot unwind through KiCad or wxWidgets. An entry-point exception rejects and unloads the candidate module. A throwing initialization callback rejects the module; a throwing vetoable PropertyGrid callback rejects the edit. The exception name and message are written to stderr. Extensions should still avoid exceptions for normal control flow and must never rely on exceptions crossing the C ABI.

## Handles, ownership and strings

- A nonzero `uint64_t` is an opaque token, not a native pointer. Do not inspect or synthesize token values.
- Handles are frame/window scoped and are invalidated when the corresponding native owner is destroyed. A stale handle is rejected; reacquire it from a live frame/window after recreating UI.
- `ui_window_get_handle` wraps a borrowed KiCad window. `ui_window_create` creates a KUA-managed child. Native parents own child windows; use sizers to lay them out.
- Menus, sizers, notebook pages and AUI managers have specific transfer/borrow semantics. Read their sections in the [reference](reference.md) before destroying or reparenting them. A popup menu must be a KUA-owned detached root menu; the host retains it across the nested popup loop and releases that guard when the call returns.
- API strings are UTF-8. Input strings are consumed during the call. For output buffers, some operations return the required byte length and truncate/NUL-terminate the supplied buffer, while others return 1/-1 and only provide a truncated NUL-terminated value.
- Selection/document functions return copied snapshots, not durable document or object handles.
- `ui_document_get_item_class` resolves one UUID in the matching active document and sheet, returning only its copied runtime class name through a bounded UTF-8 buffer; it does not expose a native item pointer. `ui_document_get_item_bounds` independently copies one UUID-resolved item's native bounding box in world-space IU, even when the item is not selected; it reports whether a valid native box exists and does not mutate editor state. `ui_document_focus_item` is a view-only navigation operation: it resolves an item UUID in the active document/sheet and fits its bounds without selecting it or marking the document modified.
- Canvas input subscription tokens are frame/canvas scoped; explicitly unsubscribe when finished. The host also revokes them when the canvas or editor frame is destroyed, when the frame begins closing, or when host shutdown starts.
`ui_selection_observe` starts a frame-scoped wxTimer while at least one observer is active. Every 100 ms it samples the selected-item UUID/pointer set and KiCad's native last-added (primary) item. A changed snapshot emits a coalesced `KUA_UI_SELECTION_CHANGED` callback on the GUI thread; several changes in one interval may coalesce, and a change reverted before the next sample is not reported. It does not subscribe to TOOL_MANAGER message categories, classify point-selected/added/removed/cleared/property-modified events, intercept input or mutate selection. Query the existing selection count/identity functions inside the callback. The dispatcher snapshots and rechecks observer tokens so reentrant unsubscriptions take effect in the same pass. Polling stops after the last unsubscription and at the start of the editor frame's close request, before KiCad tears down document selection state. The close request revokes all frame-scoped observer tokens even if a later handler vetoes the close; extensions that keep the frame open must subscribe again. Frame destruction and KIFACE shutdown also stop the timer. Keep `user_data` alive until unobserve or close revocation and any callback already in progress has returned.


## Plugin-owned pages in native Properties dialogs

The Eeschema Symbol Properties dialog
(`DIALOG_SYMBOL_PROPERTIES_BASE`) and PCB Footprint Properties dialog
(`DIALOG_FOOTPRINT_PROPERTIES_BASE`) each contain a native `wxNotebook`.
The corresponding notebook members are protected KiCad implementation details;
extensions must not access them through C++ casts, private member layouts or KiCad
symbols. Discover the native child through the public KUA window API instead.

A typical GUI-thread workflow is:

1. Register `ui_window_observe` for the owning editor frame and handle the
   `KUA_UI_WINDOW_SHOWN` event. The callback's window handle is callback-scoped;
   inspect or wrap it while the callback is running rather than retaining it.
2. Identify the dialog by its runtime class and expected dialog context. Traverse
   its descendants with `ui_window_get_children` (recursively where needed),
   inspect candidates with `ui_window_get_class_name`, and query notebook page
   labels with `ui_notebook_get_page_text`. Confirm that the notebook belongs to
   the Symbol Properties or Footprint Properties dialog you intended to extend.
   Do not assume the first notebook below an arbitrary top-level window is the
   right one.
3. Create the page as a plugin-owned `KUA_UI_WINDOW_PANEL` child of that
   notebook using `ui_window_create`, then attach it with
   `ui_notebook_add_page` or `ui_notebook_insert_page`. Build the controls and
   layout on that page using the normal window and sizer APIs.
4. Remove any observation you registered when it is no longer needed. When the
   native dialog is destroyed, its child page is destroyed with it and the
   dialog-scoped handles become stale; do not reuse them for another dialog.

All discovery, notebook and window operations run on the GUI thread. Use the
window observer's destroy notification or the owning dialog lifecycle to stop
keeping dialog-specific state. The protected KiCad notebook members are not a
public extension ABI, and runtime class names/page labels should be validated
against each supported KiCad build.

### Validation and persistence are plugin responsibilities

A plugin page is an additional UI surface, not an extension of KiCad's built-in
dialog data-transfer contract. KiCad's normal `TransferDataFromWindow` and
built-in apply handlers do not automatically read, validate or persist values
from third-party controls. The built-in page-change handlers commit their own
pending fields; that does not include controls created by an extension.

The plugin must own the page's value model, validation rules, conversion to its
domain data, and persistence. On the plugin's explicit apply/commit path, read
the plugin controls, validate them, update the plugin's model and persist the
result through the consuming plugin's appropriate KiCad object/commit path or
its own storage mechanism. Define what Cancel, dialog close and failed
validation mean for pending plugin edits. Do not rely on changing notebook
pages, closing the dialog or KiCad's built-in `TransferDataFromWindow` call to
save third-party control values.

KUA supplies child-window discovery, notebook insertion and window lifetime
operations only. It does not provide a page registry, plugin data model,
automatic validation, or automatic persistence for these controls.

## Compatibility and struct-size checks

`KUA_EXTENSION_ABI_V1` selects the complete fixed v1 root, capability-table and public-structure layouts. Check `host->abi_version` once during initialization and verify that each required capability pointer and function pointer is non-NULL. Fixed v1 structures such as `KUA_ExtensionApi`, `KUA_AuiPaneOptions`, `KUA_AuiPaneState`, `KUA_AuiPaneDetails`, `KUA_UiActionDescriptor` and `KUA_EditorContext` have no per-instance `struct_size` field. `KUA_EditorContext` is host-populated and callback-scoped; copy its KUA window handle if it must be retained.

## Build and validate the repository

The repository's own test/build instructions are in the [root README](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/README.md). The exact-source production proxy builder reuses a matching KiCad build's `compile_commands.json`; the real-editor smoke must run only against a disposable build tree and restores original KIFACE modules after the test.

To rerun the current Python unit suite, use `python -m unittest discover -s tests -p "test_*.py" -v`. The suite includes the automated 188-operation and public C declaration documentation inventories described above. C++ SDK declaration coverage and semantic-depth validation remain open in [Issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117). The repository's registered native tests are run separately with `ctest --test-dir build --output-on-failure`; there is currently no CTest target named `python_api_documentation` or `python_api_shared_helpers_unit`.

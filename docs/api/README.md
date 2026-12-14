# Developing a KUA native extension

KUA loads native extension modules into the KiCad process through its experimental KIFACE proxy. An extension receives a versioned C function table (`KUA_HostApi`) and calls host functions through that table. It does not link against KUA implementation symbols or KiCad C++ classes.

Start with this guide, then use the [host API reference](reference.md) and the [public C header](../../include/kicad_unstable_api/extension_api.h).

The public header is the IDE/Doxygen-facing contract: every `KUA_HostApi` function pointer and `KUA_ExtensionApi` lifecycle callback has its own Doxygen block with purpose, typical use, parameter meanings and return behavior. Public structs, their fields, callback typedefs, enum types and enum values are documented as well. Keep these comments synchronized with the function reference; CTest checks all 184 host members, parameter lists, lifecycle callbacks, struct fields and enum values for documentation coverage.

The API reference is checked by CTest: every function pointer declared in `KUA_HostApi` must appear exactly once in the function index. Update the reference and its test together whenever the public table changes.

## What this API is — and is not

- In-process native C ABI, not Python bindings.
- Not an out-of-process IPC/RPC server or client.
- Not a stable KiCad C++ ABI. KIFACE, wxWidgets and KiCad internals can change between builds.
- Intended to expose narrow calls into native KiCad/wxWidgets behavior. Plugins retain their own models, workflows and business logic.

The current validation boundary is deliberately conservative: the cross-platform fast matrix covers KIFACE forwarding, C ABI layout, module loading and installer transactions; the pinned Linux production job compiles both complete proxy modules against the exact KiCad source and runs Eeschema/PCB Editor smoke tests. Windows/macOS production-header and installed-module/signing validation remain outstanding.

## Python IPC plugin bootstrap

The native extension ABI remains a C interface, but an IPC Python add-on can use the companion [Python bootstrap package](python-plugin-bootstrap.md) to check the installed KUA version and safely deploy native modules after host exit. The normal Python path uses `register_plugin` and `unregister_plugin`; they discover the manifest, standard KIFACE directory, and visible same-install KiCad processes. The default behavior is non-interactive and requires the add-on to ask the user to close KiCad manually. Set `prompt_for_restart=True` to show a built-in confirmation dialog, request a graceful platform-native close, wait for the captured KiCad processes, perform the transaction, and relaunch the project manager. Automatic close supports Windows, macOS, and Linux X11. On Linux Wayland, KUA supports PID-targeted Sway and Hyprland IPC; other compositors can use `wdotool` only when its active backend advertises PID matching and window-close support. Every Wayland backend requires exactly one verifiable toplevel per recorded process and refuses ambiguous multi-window processes before sending any close request. When native Wayland handling is unavailable, a verified XWayland/X11 fallback may be used; otherwise the user must close KiCad manually. This is not universal Wayland coverage, and the per-compositor runtime matrix remains an explicit validation requirement. A custom launcher can be supplied with `restart_command`.

`KiCadHostAdapter` remains available for custom layouts and explicit process control, while the lower-level `schedule_plugin_install` and `schedule_plugin_uninstall` functions remain available for direct control. The Python package is split by responsibility: `plugin.py` exposes the public API; `_plugin_types.py` defines immutable value types; `_plugin_installation.py` validates on-disk state and owns file transactions; `_plugin_process.py` verifies process identities and waits for all hosts; `_plugin_restart.py` handles consent, graceful close requests, and restart-command discovery; `_plugin_worker.py` validates and runs detached requests; and `modloader.py` provides the one low-level KIFACE file implementation. `PluginInstallSchedule.scheduled` records only that the detached worker was launched; it is not a live completion state. Import the package API rather than copying the loader or building a second wrapper script. This repository does not include the downstream IPC add-on itself.

## Build a C extension

The repository includes a CMake helper that builds the module, generates the
identity header from `kua-plugin.toml`, and selects the platform-native suffix:

```cmake
include(/path/to/kicad-unstable-api/cmake/KuaExtension.cmake)
kua_add_extension(example_kua_extension SOURCES example_kua_extension.c)
```

By default, the module is written to `native/extensions/`. The loader searches
for extensions in `kicad-unstable-api/extensions` beside the proxy module.
Use `.dll` on Windows, `.dylib` on macOS and `.so` on Linux. The manifest's
`extension-modules` entry must point to the built file. Only test against a
disposable KiCad installation; KIFACE replacement is experimental and reversible.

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

The initializer must return nonzero to accept the module. Use it to validate
required host capabilities and retain the process-lifetime `KUA_HostApi`
pointer. The example below shows a complete extension that reads the active
document path:

```c
#include <kicad_unstable_api/plugin_metadata.h>

#include <stddef.h>
#include <stdint.h>

static const KUA_HostApi *g_host;

#define KUA_HAS_HOST_FIELD(host, field) \
    ((host) != NULL && \
     (host)->struct_size >= offsetof(KUA_HostApi, field) + sizeof((host)->field))

static int32_t initialize(const KUA_HostApi *host)
{
    if (host == NULL || host->abi_version != KUA_EXTENSION_ABI_V1 ||
        !KUA_HAS_HOST_FIELD(host, ui_document_get_path) ||
        host->ui_window_get_handle == NULL ||
        host->ui_document_get_path == NULL || host->log == NULL)
        return 0;

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext *context)
{
    uint64_t frame;
    char path[1024];
    int32_t length;

    if (g_host == NULL || context == NULL ||
        context->struct_size < sizeof(KUA_EditorContext))
        return;

    frame = g_host->ui_window_get_handle(context->frame);
    if (frame == 0)
        return;

    length = g_host->ui_document_get_path(frame, path, (uint32_t) sizeof(path));
    if (length >= 0)
        g_host->log(1, path);
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, 0);
```

The public wrapper is C-compatible and can also be included from C++ modules.
Use the full [host API reference](reference.md) for function-specific
semantics, GUI-thread requirements and handle ownership.

## Lifecycle

1. **Discovery:** KUA scans the platform extension directory and looks for native modules with the platform suffix.
2. **Entry point:** each module exports `KUA_GetExtension(uint32_t requested_abi)`. It returns a pointer to a static `KUA_ExtensionApi` descriptor for a supported ABI, or `NULL`. The host contains exceptions thrown by this entry point; an exception is logged and treated as a rejected module, which is unloaded.
3. **Initialization:** KUA validates the descriptor, builds a stable per-extension host function table and calls `initialize(host)`. Each table has an extension-scoped opaque `host->user_data` context for owner-attributed service operations. Return zero to reject the module; nonzero accepts it.
4. **Editor ready:** `on_editor_window_created(context)` is called for primary Eeschema and PCB Editor frames, after their initial menu setup. It runs synchronously on the GUI thread. The context structure is callback-scoped.
5. **Editor reset:** `on_editor_reset(editor_kind)` notifies the extension when the proxy observes a native editor reset.
6. **Shutdown:** KUA stops normal queued callbacks, destroys its transient overlays, and calls extension `shutdown` callbacks in reverse load order. Native modules stay mapped until process exit because KiCad may retain code/RTTI references.

Optional lifecycle callbacks may be `NULL`. Do not save the `KUA_EditorContext*` address. Its native pointer fields are borrowed and must not be dereferenced or retained. The host function-table pointer is stable for the loaded process lifetime, but normal UI functions are disabled during shutdown. The PropertyGrid unbind function is the documented teardown exception.

## Extension services

Native extensions can expose versioned C function tables to other loaded extensions through the host-managed service registry. This is in-process communication; it is not IPC and does not expose KiCad or wxWidgets C++ objects.

A provider publishes a service with `service_register(host->user_data, service_id, version, api, api_size)`. Service identifiers are unique, case-sensitive ASCII strings of at most 127 bytes containing letters, digits, dot, underscore or hyphen. Use reverse-DNS-style names (for example, `org.example.hotkeys`) to avoid collisions between independently maintained extensions. Only one provider can publish a given identifier at a time. The provider owns its API table and must keep it valid until the registration is withdrawn. A consumer using `service_find` without `service_observe` must use the borrowed pointer immediately on the GUI thread and must not retain it across event-loop dispatch.

A consumer subscribes to both the current state and future availability transitions:

```c
static const KUA_HotkeyServiceV1* g_hotkeys;
static uint64_t g_hotkey_subscription;

static void on_hotkey_service(uint32_t event_kind, uint64_t registration,
                              uint32_t service_version, const void* service_api,
                              uint32_t service_api_size, void* user_data)
{
    (void) registration;
    (void) user_data;

    if (event_kind == KUA_EXTENSION_SERVICE_AVAILABLE &&
        service_version == 1 &&
        service_api_size >= sizeof(KUA_HotkeyServiceV1))
        g_hotkeys = (const KUA_HotkeyServiceV1*) service_api;
    else if (event_kind == KUA_EXTENSION_SERVICE_UNAVAILABLE)
        g_hotkeys = NULL;
}

static int32_t initialize(const KUA_HostApi* host)
{
    g_hotkey_subscription = host->service_observe(
        host->user_data, "org.example.hotkeys", 1, 1,
        on_hotkey_service, NULL);
    if (!g_hotkey_subscription)
        return 0;

    /* AVAILABLE may already have run synchronously inside service_observe. */
    return 1;
}
```

`KUA_HotkeyServiceV1` above represents a service-specific C struct defined by the provider, not a KUA built-in type. Service tables should start with a `struct_size` field and define their own versioned, C-compatible function signatures. Consumers must check the reported size before accessing appended service fields and must not pass KiCad/wxWidgets C++ objects through the table. The host rejects service tables larger than 1 MiB.

Service availability callbacks are synchronous on the editor GUI thread. When a compatible provider is already registered, `service_observe` invokes AVAILABLE before returning its subscription token; when no provider is present, a later registration invokes AVAILABLE. In either case, provider withdrawal invokes UNAVAILABLE before releasing provider-owned state. The callback can therefore run before the caller has stored the subscription token. Notification callbacks may be nested: when a service is registered or withdrawn from inside another availability callback, the resulting notifications are dispatched reentrantly before the nested registry operation returns. Callbacks should tolerate nested invocation and avoid assuming a flat dispatch stack. Keep callbacks short and non-blocking; do not hold locks that another extension's service implementation may need. Consumers must clear their borrowed API pointer during UNAVAILABLE. All service-registry host calls and service API calls are GUI-thread-only in this initial implementation.

The host automatically withdraws all services owned by an extension before invoking its `shutdown` callback, then removes that extension's subscriptions after the callback returns. Failed initialization also rolls back registrations and subscriptions. Extensions may explicitly unregister or unobserve earlier. Calls from one extension cannot unregister another extension's registration or subscription.

Service operations are synchronous direct C calls. The registry does not marshal service-specific calls, define the provider's internal threading model, or sandbox native extensions. A provider should document each service function's thread and lifetime contract. Optional service availability is supported; manifest dependency declarations, load ordering and a general event bus are not part of this initial implementation.

## Threading and callbacks

- Treat all functions that create, inspect or mutate wxWidgets/KiCad UI and all extension service-registry operations/service API calls as GUI-thread-only.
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
- Selection/document functions return copied snapshots, not durable document or object handles. `ui_document_focus_item` is a view-only navigation operation: it resolves an item UUID in the active document/sheet and fits its bounds without selecting it or marking the document modified.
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

`KUA_EXTENSION_ABI_V1` is currently the sole ABI version. `KUA_HostApi` is a host-populated, append-only function table: preserve all existing field order and signatures. Before using a field added after the version your extension targets, verify that `host->struct_size` reaches the end of that field and then check the function pointer is non-NULL. `KUA_ExtensionApi` and `KUA_AuiPaneOptions` are caller-populated inputs; set their `struct_size` to the complete current size. `KUA_AuiPaneState` and `KUA_AuiPaneDetails` are caller-sized output snapshots: set `struct_size` before calling the getter, and use only fields covered by the supplied size. The details getter explicitly supports an older prefix; the state getter requires the complete current struct. `KUA_EditorContext` is host-populated and callback-scoped.

## Build and validate the repository

The repository's own test/build instructions are in the [root README](../../README.md). The exact-source production proxy builder reuses a matching KiCad build's `compile_commands.json`; the real-editor smoke must run only against a disposable build tree and restores original KIFACE modules after the test.

To rerun the documentation inventory and shared-helper contract checks after an API edit, use `ctest --test-dir build -R 'python_api_(documentation|shared_helpers)_unit' --output-on-failure`. These tests ensure all public host function pointers have one reference entry and that the shared output-buffer/GUI-thread validation helpers remain the single implementation.

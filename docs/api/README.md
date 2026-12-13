# Developing a KUA native extension

KUA loads native extension modules into the KiCad process through its experimental KIFACE proxy. An extension receives a versioned C function table (`KUA_HostApi`) and calls host functions through that table. It does not link against KUA implementation symbols or KiCad C++ classes.

Start with this guide, then use the [host API reference](reference.md) and the [public C header](../../include/kicad_unstable_api/extension_api.h).

The public header is the IDE/Doxygen-facing contract: every `KUA_HostApi` function pointer and `KUA_ExtensionApi` lifecycle callback has its own Doxygen block with purpose, typical use, parameter meanings and return behavior. Public structs, their fields, callback typedefs, enum types and enum values are documented as well. Keep these comments synchronized with the function reference; CTest checks all 167 host members, parameter lists, lifecycle callbacks, struct fields and enum values for documentation coverage.

The API reference is checked by CTest: every function pointer declared in `KUA_HostApi` must appear exactly once in the function index. Update the reference and its test together whenever the public table changes.

## What this API is — and is not

- In-process native C ABI, not Python bindings.
- Not an out-of-process IPC/RPC server or client.
- Not a stable KiCad C++ ABI. KIFACE, wxWidgets and KiCad internals can change between builds.
- Intended to expose narrow calls into native KiCad/wxWidgets behavior. Plugins retain their own models, workflows and business logic.

The current validation boundary is deliberately conservative: the cross-platform fast matrix covers KIFACE forwarding, C ABI layout, module loading and installer transactions; the pinned Linux production job compiles both complete proxy modules against the exact KiCad source and runs Eeschema/PCB Editor smoke tests. Windows/macOS production-header and installed-module/signing validation remain outstanding.

## Build a C extension

The public header is C-compatible. A minimal CMake module can be built with:

```cmake
cmake_minimum_required(VERSION 3.20)
project(example_kua_extension LANGUAGES C)

add_library(example_kua_extension MODULE example_kua_extension.c)
target_include_directories(example_kua_extension PRIVATE
    /path/to/kicad-unstable-api/include)
set_target_properties(example_kua_extension PROPERTIES
    PREFIX ""
    C_STANDARD 11
    C_STANDARD_REQUIRED ON)
```

The loader searches for extension modules in a directory named `kicad-unstable-api/extensions` beside the proxy module. Use the platform-native module suffix: `.dll` on Windows, `.dylib` on macOS, and `.so` on Linux. Only use a disposable KiCad build/install tree while testing; the installer replaces the editor's KIFACE modules and must be treated as experimental and reversible.

## Minimal extension

This example logs the active document path when a primary editor frame becomes ready. It demonstrates ABI checks, the extension descriptor, borrowed context handling, opaque window handles and bounded UTF-8 output.

```c
#include <kicad_unstable_api/extension_api.h>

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

static const KUA_ExtensionApi g_extension = {
    KUA_EXTENSION_ABI_V1,
    sizeof(KUA_ExtensionApi),
    "org.example.kua-document-path",
    &initialize,
    &on_editor_window_created,
    NULL,
    NULL
};

KUA_EXTENSION_EXPORT
const KUA_ExtensionApi *KUA_GetExtension(uint32_t requested_abi)
{
    return requested_abi == KUA_EXTENSION_ABI_V1 ? &g_extension : NULL;
}
```

A successful `initialize` returns nonzero. The host currently rejects descriptors with the wrong ABI version, a `struct_size` smaller than the complete current `KUA_ExtensionApi`, or a missing `initialize` callback.

## Lifecycle

1. **Discovery:** KUA scans the platform extension directory and looks for native modules with the platform suffix.
2. **Entry point:** each module exports `KUA_GetExtension(uint32_t requested_abi)`. It returns a pointer to a static `KUA_ExtensionApi` descriptor for a supported ABI, or `NULL`. The host contains exceptions thrown by this entry point; an exception is logged and treated as a rejected module, which is unloaded.
3. **Initialization:** KUA validates the descriptor, builds one host function table and calls `initialize(host)`. Return zero to reject the module; nonzero accepts it.
4. **Editor ready:** `on_editor_window_created(context)` is called for primary Eeschema and PCB Editor frames, after their initial menu setup. It runs synchronously on the GUI thread. The context structure is callback-scoped.
5. **Editor reset:** `on_editor_reset(editor_kind)` notifies the extension when the proxy observes a native editor reset.
6. **Shutdown:** KUA stops normal queued callbacks, destroys its transient overlays, and calls extension `shutdown` callbacks in reverse load order. Native modules stay mapped until process exit because KiCad may retain code/RTTI references.

Optional lifecycle callbacks may be `NULL`. Do not save the `KUA_EditorContext*` address. Its native pointer fields are borrowed and must not be dereferenced or retained. The host function-table pointer is stable for the loaded process lifetime, but normal UI functions are disabled during shutdown. The PropertyGrid unbind function is the documented teardown exception.

## Threading and callbacks

- Treat all functions that create, inspect or mutate wxWidgets/KiCad UI as GUI-thread-only.
- From a worker thread, use `post_to_gui(callback, user_data)`; the callback is deferred with wxWidgets `CallAfter`. It returns 1 when queued and 0 when rejected. A queued callback may be dropped once shutdown starts.
- `post_to_gui` does not copy or own `user_data`; keep it alive until the callback runs or until your shutdown logic has made it irrelevant.
- Window, menu and PropertyGrid event callbacks are synchronous on the GUI thread. Return promptly; do not block the editor.
- PropertyGrid and other callback strings are borrowed for the callback duration. Copy them before returning.
- The host catches C++ exceptions from the `KUA_GetExtension` entry point and from lifecycle, menu, window, PropertyGrid and queued-GUI callbacks so they cannot unwind through KiCad or wxWidgets. An entry-point exception rejects and unloads the candidate module. A throwing initialization callback rejects the module; a throwing vetoable PropertyGrid callback rejects the edit. The exception name and message are written to stderr. Extensions should still avoid exceptions for normal control flow and must never rely on exceptions crossing the C ABI.

## Handles, ownership and strings

- A nonzero `uint64_t` is an opaque token, not a native pointer. Do not inspect or synthesize token values.
- Handles are frame/window scoped and are invalidated when the corresponding native owner is destroyed. A stale handle is rejected; reacquire it from a live frame/window after recreating UI.
- `ui_window_get_handle` wraps a borrowed KiCad window. `ui_window_create` creates a KUA-managed child. Native parents own child windows; use sizers to lay them out.
- Menus, sizers, notebook pages and AUI managers have specific transfer/borrow semantics. Read their sections in the [reference](reference.md) before destroying or reparenting them.
- API strings are UTF-8. Input strings are consumed during the call. For output buffers, some operations return the required byte length and truncate/NUL-terminate the supplied buffer, while others return 1/-1 and only provide a truncated NUL-terminated value.
- Selection/document functions return copied snapshots, not durable document or object handles.
`ui_selection_observe` starts a frame-scoped wxTimer while at least one observer is active. Every 100 ms it samples the selected-item UUID/pointer set and KiCad's native last-added (primary) item. A changed snapshot emits a coalesced `KUA_UI_SELECTION_CHANGED` callback on the GUI thread; several changes in one interval may coalesce, and a change reverted before the next sample is not reported. It does not subscribe to TOOL_MANAGER message categories, classify point-selected/added/removed/cleared/property-modified events, intercept input or mutate selection. Query the existing selection count/identity functions inside the callback. The dispatcher snapshots and rechecks observer tokens so reentrant unsubscriptions take effect in the same pass. Polling stops after the last unsubscription and at the start of the editor frame's close request, before KiCad tears down document selection state. The close request revokes all frame-scoped observer tokens even if a later handler vetoes the close; extensions that keep the frame open must subscribe again. Frame destruction and KIFACE shutdown also stop the timer. Keep `user_data` alive until unobserve or close revocation and any callback already in progress has returned.

## Compatibility and struct-size checks

`KUA_EXTENSION_ABI_V1` is currently the sole ABI version. `KUA_HostApi` is a host-populated, append-only function table: preserve all existing field order and signatures. Before using a field added after the version your extension targets, verify that `host->struct_size` reaches the end of that field and then check the function pointer is non-NULL. `KUA_ExtensionApi` and `KUA_AuiPaneOptions` are caller-populated inputs; set their `struct_size` to the complete current size. `KUA_AuiPaneState` and `KUA_AuiPaneDetails` are caller-sized output snapshots: set `struct_size` before calling the getter, and use only fields covered by the supplied size. The details getter explicitly supports an older prefix; the state getter requires the complete current struct. `KUA_EditorContext` is host-populated and callback-scoped.

## Build and validate the repository

The repository's own test/build instructions are in the [root README](../../README.md). The exact-source production proxy builder reuses a matching KiCad build's `compile_commands.json`; the real-editor smoke must run only against a disposable build tree and restores original KIFACE modules after the test.

To rerun the documentation inventory and shared-helper contract checks after an API edit, use `ctest --test-dir build -R 'python_api_(documentation|shared_helpers)_unit' --output-on-failure`. These tests ensure all public host function pointers have one reference entry and that the shared output-buffer/GUI-thread validation helpers remain the single implementation.

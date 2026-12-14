# Developing a KUA native extension

KUA loads native extension modules into the KiCad process through its experimental KIFACE proxy. An extension receives a versioned C function table (`KUA_HostApi`) and calls host functions through that table. It does not link against KUA implementation symbols or KiCad C++ classes.

Start with this guide, then use the [host API reference](reference.md) and the [public C header](../../include/kicad_unstable_api/extension_api.h).

The architectural choices behind the low-level C boundary and the C++17 authoring surface are recorded in [ADR 0001](../adr/0001-c11-abi-cpp17-sdk.md).

The public header is the IDE/Doxygen-facing contract: every `KUA_HostApi` function pointer and `KUA_ExtensionApi` lifecycle callback has its own Doxygen block with purpose, typical use, parameter meanings and return behavior. Public structs, their fields, callback typedefs, enum types and enum values are documented as well. Keep these comments synchronized with the function reference; CTest checks all 183 host members, parameter lists, lifecycle callbacks, struct fields and enum values for documentation coverage.

The API reference is checked by CTest: every function pointer declared in `KUA_HostApi` must appear exactly once in the function index. Update the reference and its test together whenever the public table changes.

## What this API is — and is not

- In-process native C ABI, not Python bindings.
- Not an out-of-process IPC/RPC server or client.
- Not a stable KiCad C++ ABI. KIFACE, wxWidgets and KiCad internals can change between builds.
- Intended to expose narrow calls into native KiCad/wxWidgets behavior. Plugins retain their own models, workflows and business logic.

The current validation boundary is deliberately conservative: the cross-platform fast matrix covers KIFACE forwarding, C ABI layout, module loading and installer transactions; the pinned Linux production job compiles both complete proxy modules against the exact KiCad source and runs Eeschema/PCB Editor smoke tests. Windows/macOS production-header and installed-module/signing validation remain outstanding.

## Python IPC plugin bootstrap

The native extension ABI remains a C interface, but an IPC Python add-on can use the companion [Python bootstrap package](python-plugin-bootstrap.md) to check the installed KUA version and safely deploy native modules after host exit. The normal Python path uses `register_plugin` and `unregister_plugin`; they discover the manifest, standard KIFACE directory, and visible same-install KiCad processes. The default behavior is non-interactive and requires the add-on to ask the user to close KiCad manually. Set `prompt_for_restart=True` to show a built-in confirmation dialog, request a graceful platform-native close, wait for the captured KiCad processes, perform the transaction, and relaunch the project manager. Automatic close supports Windows, macOS, and Linux X11. On Linux Wayland, KUA supports PID-targeted Sway and Hyprland IPC; other compositors can use `wdotool` only when its active backend advertises PID matching and window-close support. Every Wayland backend requires exactly one verifiable toplevel per recorded process and refuses ambiguous multi-window processes before sending any close request. When native Wayland handling is unavailable, a verified XWayland/X11 fallback may be used; otherwise the user must close KiCad manually. This is not universal Wayland coverage, and the per-compositor runtime matrix remains an explicit validation requirement. A custom launcher can be supplied with `restart_command`.

`KiCadHostAdapter` remains available for custom layouts and explicit process control, while the lower-level `schedule_plugin_install` and `schedule_plugin_uninstall` functions remain available for direct control. The Python package is split by responsibility: `plugin.py` exposes the public API; `_plugin_types.py` defines immutable value types; `_plugin_installation.py` owns on-disk state and extension transactions; `_plugin_process.py` verifies process identities and waits for all hosts; `_plugin_restart.py` coordinates consent and restart; `_plugin_linux_window_control.py` owns Linux X11/Wayland targeting; `_plugin_worker.py` validates and runs detached requests; and `modloader.py` owns the canonical KIFACE manifest and low-level file operations. `PluginInstallSchedule.scheduled` records only that the detached worker was launched; it is not a live completion state. Import the package API rather than copying the loader or building a second wrapper script. This repository does not include the downstream IPC add-on itself.

`KiCadHostAdapter` remains available for custom layouts and explicit process control.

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

    length = g_host->ui_document_get_path(frame, path, sizeof(path));
    if (length < 0)
        g_host->log(2, "Could not read the active document path.");
}
```

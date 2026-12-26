@page python_plugin_bootstrap Python IPC plugin bootstrap

# Python IPC plugin bootstrap

KUA is a native extension runtime for KiCad. Keep your plugin's UI, workflows
and business logic in the Python IPC add-on; add a small native module only for
the KiCad calls that need KUA. The bootstrap package handles safe installation
and updates. See the [plugin manifest and CMake helper guide](plugin-manifest.md)
for the canonical extension identity and native build flow, and the
[native extension developer guide](README.md) for ABI/lifecycle behavior.

## The shortest path

### 1. Install the bootstrap package

From a checkout of this repository, in the Python environment used by your
IPC add-on and native build:

```sh
python -m pip install .
```

You can also vendor the `kicad_unstable_api` package with your add-on.

### 2. Add one manifest

Place `kua-plugin.toml` beside your add-on entry point:

```toml
[project]
name = "my-plugin"
version = "1.0.0"

[tool.kicad-unstable-api]
manifest-version = 1
extension-id = "org.example.my-plugin"
kua-version = "0.1.0"
extension-modules = ["native/extensions/my_plugin"]
```

When a module filename has no suffix, the manifest reader appends the current
platform's native suffix: `.dll` on Windows, `.dylib` on macOS, or `.so` on
Linux. An explicitly supplied suffix is preserved and must match the current
platform. Module paths are relative to the manifest and must stay inside the
plugin directory. Keep `extension-id`
stable between releases. The project version is your plugin version;
`kua-version` identifies the separate KUA proxy build that will be installed.

### 3. Write the native callback and register it with one macro

Include the generated-metadata wrapper and define only the callbacks your
plugin needs:

```c
#include <kicad_unstable_api/plugin_metadata.h>

static void on_editor_window_created(const KUA_EditorContext *context)
{
    /* Add this plugin's native editor behavior. */
}

KUA_DEFINE_PLUGIN(on_editor_window_created, 0, 0);
```

`KUA_DEFINE_PLUGIN` supplies the successful default initializer, descriptor
and exported `KUA_GetExtension` entry point. Use
`KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, 0)`
when initialization must inspect or retain the host function table. The full
native API example is in [Developing a KUA native extension](README.md).

### 4. Build with the CMake helper

The helper generates the identity header from the same manifest, builds the
module with the correct platform suffix, and places it in
`native/extensions/` by default:

```cmake
include(/path/to/kicad-unstable-api/cmake/KuaExtension.cmake)
kua_add_extension(my_plugin SOURCES src/my_plugin.c)
```

Use `MANIFEST` to select another TOML file or `OUTPUT_DIRECTORY` to change
the module output directory. The default output matches the example manifest.

### 5. Register from your running IPC add-on

Call the installer once when your add-on is enabled or updated:

```python
from pathlib import Path
from kicad_unstable_api import register_plugin

result = register_plugin(plugin_dir=Path(__file__).resolve().parent)
if result.cancelled:
    logger.info("KUA update cancelled; no files were changed.")
elif result.scheduled:
    logger.warning(result.reason)
else:
    logger.info(result.reason)
```

For a standard KiCad-launched IPC add-on, KUA uses the documented
`KICAD_API_SOCKET` launch environment to verify the parent KiCad process.
It derives the standard KIFACE directory from that executable and discovers
visible KiCad manager/editor processes whose executable paths resolve to the
same installation. Each process identity is checked before scheduling and
again by the detached worker.

The manifest is discovered beside the add-on entry point. The matching KUA
proxy binaries are expected in `native/proxy/`; pass `proxy_dir=` to
`register_plugin` only when your package uses a different location. The
`kua-version` field identifies those proxy binaries, so no separate version
argument is needed.

### Optional confirmation, close, and restart

The default path is non-interactive: it starts a detached worker and returns
instructions for the add-on to ask the user to close KiCad manually. In this mode, keep that KiCad installation closed
until the worker finishes; do not launch another instance while it is changing
KIFACE files. For a built-in confirmation dialog followed by a graceful close
and automatic restart, opt in explicitly:

```python
from pathlib import Path
from kicad_unstable_api import register_plugin

result = register_plugin(
    plugin_dir=Path(__file__).resolve().parent,
    prompt_for_restart=True,
)

if result.cancelled:
    logger.info("The user cancelled the KiCad restart; nothing was changed.")
elif result.scheduled:
    logger.info("KUA installer worker started as PID %s", result.helper_pid)
else:
    logger.info(result.reason)
```

The dialog defaults to Cancel. When the user accepts, the detached worker
requests a normal close of the affected KiCad windows, waits for all recorded
manager/editor processes to exit, applies the file transaction, and starts the
KiCad project manager again. Unsaved-document dialogs remain under the user's
control. If the user cancels a KiCad save/close prompt, the worker continues
waiting and does not change the loaded KIFACE files.

The built-in close request uses `WM_CLOSE` on Windows, sends Command-Q to
each recorded process through macOS System Events, and uses `xdotool` or
`wmctrl` on Linux X11. Linux Wayland support is compositor-aware and
conservative:

- Sway is detected through `SWAYSOCK`. KUA reads the Sway IPC tree, matches
  each recorded process by PID, and skips XWayland windows marked as transient.
- Hyprland is detected through `HYPRLAND_INSTANCE_SIGNATURE`. KUA reads the
  clients JSON and matches the compositor window address to the recorded PID.
- Other compositors may use `wdotool`, but only when its live capabilities
  report advertises window listing, close requests, and PID matching. KUA
  verifies each returned opaque window ID again with `getwindowpid`.

All Wayland backends inventory every recorded process before sending a close
request. The current safe policy requires exactly one remaining toplevel per
KiCad process. A missing, ambiguous, or unverifiable window aborts the whole
request before any window is closed; this prevents an unknown dialog from
being treated as the main frame. Native Wayland dialogs do not expose one
portable parent/transient API across compositors, so a process with multiple
toplevels must use the manual-close flow. This is an intentional safety limit,
not a claim of universal Wayland support. When a Wayland backend cannot be
used and XWayland is available, KUA can fall back only after the X11 path
successfully identifies the recorded PIDs and filters transient dialogs with
`xprop` (usually from `x11-utils`). The X11 path also requires `xdotool` or
`wmctrl`. macOS may ask the user to grant Accessibility permission to System
Events. The confirmation dialog uses the native Windows/macOS dialog and on
Linux prefers `zenity` or `kdialog`, with Tkinter as a fallback.

The Python unit tests cover compositor IPC parsing, PID ownership checks,
ambiguous-window rejection, command construction, and XWayland fallback. CI
also starts a headless Sway compositor and a separate GTK Wayland client; it
checks preflight, PID discovery, and delivery of the compositor close event.
That smoke verifies the Sway IPC round trip, not KiCad's UI behavior or every
compositor integration. Sway is the only Wayland compositor with a live
end-to-end test in this repository. Hyprland and all wdotool-backed compositor
routes are covered by mocked IPC/CLI tests only and need live validation before
being treated as verified on a particular desktop release.

By default, the worker restarts the KiCad project manager from the same
installation after a successful transaction. This opens the manager; it does
not reconstruct previously open editor windows or unsaved document state. For
custom builds, pass an explicit launcher command:

```python
result = register_plugin(
    plugin_dir=Path(__file__).resolve().parent,
    prompt_for_restart=True,
    restart_command=["/opt/kicad/bin/kicad", "--some-option"],
)
```

The command is an argument sequence and is never executed through a shell.
Use `restart_cwd=` only when a custom `restart_command` needs a specific
working directory.

For a custom KiCad build, nonstandard KIFACE location, or a controlled process
list, pass an explicit `KiCadHostAdapter(install_dir=..., host_pids=...)`.
The public IPC API has no generic application-quit request. In prompt mode,
KUA therefore uses the operating system's graceful window/application-close
mechanism; it never kills or suspends a KiCad process. Use manual close mode
when the desktop environment does not support automated window-close requests.

## What registration does

After all supplied KiCad processes have exited, the detached worker:

1. Installs KUA if it is not present, or upgrades it when the requested proxy
   version is newer. It never downgrades a newer installation.
2. Copies your native modules to
   `<KIFACE directory>/kicad-unstable-api/extensions`.
3. Verifies copied hashes and records ownership under `extension-id`.
4. Removes stale files previously owned by this plugin, but refuses to
   overwrite or delete unmanaged files or files modified after installation.

`PluginInstallSchedule` is an immutable result snapshot, not a live worker
status. `scheduled=True` means only that the detached worker was launched;
it does not indicate that installation has completed or succeeded.
`scheduled=False` and `cancelled=False` mean no file changes were needed.
`cancelled=True` means the user declined the confirmation dialog, so no
worker was started and no files were changed.

If no work is needed, KiCad can remain open. No shutdown or restart is
necessary. In manual-close mode, do not reopen KiCad until the detached worker
has completed its transaction; the worker waits only for the process IDs
captured when registration was scheduled.

## Updating

Build the new native module and call `register_plugin` again with the same
manifest identity. Without `prompt_for_restart`, close all KiCad windows using
the target installation normally. With `prompt_for_restart=True`, accept the
confirmation dialog and let the worker request normal window closure. In both
cases, the worker waits for all recorded processes before replacing files owned
by this `extension-id`; it retains the original KIFACE backups and does not
downgrade KUA. In manual-close mode, keep KiCad closed until the worker has
finished and logged its result.

## Uninstalling

Remove this plugin's native files while KiCad is running:

```python
from pathlib import Path
from kicad_unstable_api import unregister_plugin

result = unregister_plugin(
    plugin_dir=Path(__file__).resolve().parent,
    prompt_for_restart=True,
)
if result.cancelled:
    logger.info("Uninstallation cancelled; no files were changed.")
elif result.scheduled:
    logger.info("KUA uninstaller worker started as PID %s", result.helper_pid)
else:
    logger.info(result.reason)
```

KUA remains installed for other plugins by default. Set `uninstall_kua=True`
on `unregister_plugin` only when no other plugin uses it; the worker refuses
to restore the original KIFACE modules while other extension ownership records
remain. Set `prompt_for_restart=True` to show the same confirmation dialog,
request graceful close, remove the owned files after all hosts exit, and restart
the KiCad project manager. Without that option, close KiCad manually and keep
it closed until the worker has finished.

## Check installation state

Inside a KiCad-launched IPC add-on, the KIFACE directory is discovered
automatically. Outside that context, pass the explicit KIFACE directory.

```python
from kicad_unstable_api import get_installation_info

state = get_installation_info()
print("KUA version:", state["version"] if state["installed"] else "not installed")
```

## Safety and compatibility

- Build the proxy modules against the exact KiCad source/build used by the
  target installation. KIFACE and KiCad's C++ ABI are not stable.
- The worker changes files only after all discovered or explicitly supplied
  KiCad hosts exit. The opt-in prompt mode requests normal window closure; the
  default mode requires the user to close KiCad manually. KUA never force-
  terminates a KiCad process.
- The worker writes its outcome to
  `~/.kicad-unstable-api-plugin-installer.log` by default. A returned
  `PluginInstallSchedule` is not updated when the worker finishes; inspect the
  log to diagnose a failed or completed transaction.
- The detached worker runs with the add-on's permissions. It does not show
  UAC, sudo/pkexec or macOS authorization prompts; protected directories need
  suitable permissions. Immutable AppImage/Flatpak layouts are unsupported.
- Use a disposable KiCad installation while testing. The installer is
  reversible and preserves original KIFACE backups, but this remains an
  experimental integration.

For the complete C ABI, threading, handle-lifetime and native UI contracts,
see [Developing a KUA native extension](README.md) and the
[host API reference](reference.md).

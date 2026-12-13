# Python IPC plugin bootstrap

KUA is a native extension runtime for KiCad. Keep your plugin's UI, workflows
and business logic in the Python IPC add-on; add a small native module only for
the KiCad calls that need KUA. The bootstrap package handles safe installation
and updates.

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
extension-modules = ["native/extensions/my_plugin.so"]
```

Use the platform suffix in `extension-modules`: `.dll` on Windows,
`.dylib` on macOS, or `.so` on Linux. Module paths are relative to the
manifest and must stay inside the plugin directory. Keep `extension-id`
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
logger.warning(result.reason)  # Surface this instruction to the user.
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

For a custom KiCad build, nonstandard KIFACE location, or a controlled process
list, pass an explicit `KiCadHostAdapter(install_dir=..., host_pids=...)`.
KUA does not issue a shutdown request: the public IPC client API has no generic
application-quit operation. When installation is scheduled, tell the user to
close all KiCad windows using that installation normally. The detached worker
waits for those processes to exit; it never kills or suspends KiCad.

## What registration does

After all supplied KiCad processes have exited, the detached worker:

1. Installs KUA if it is not present, or upgrades it when the requested proxy
   version is newer. It never downgrades a newer installation.
2. Copies your native modules to
   `<KIFACE directory>/kicad-unstable-api/extensions`.
3. Verifies copied hashes and records ownership under `extension-id`.
4. Removes stale files previously owned by this plugin, but refuses to
   overwrite or delete unmanaged files or files modified after installation.

If `result.scheduled` is false, the proxy and this plugin's native modules are
already current. Do not request a shutdown in that case.

## Updating

Build the new native module and call `register_plugin` again with the same
manifest identity. If it schedules an update, close all KiCad windows using
the target installation normally. The worker replaces only files owned by
this `extension-id`, retains the original KIFACE backups, and does not
downgrade KUA.

## Uninstalling

Remove this plugin's native files while KiCad is running:

```python
from kicad_unstable_api import unregister_plugin

result = unregister_plugin(plugin_dir=plugin_dir)
logger.info(result.reason)
```

KUA remains installed for other plugins. Set `uninstall_kua=True` on
`unregister_plugin` only when no other plugin uses it; the worker refuses to
restore the original KIFACE modules while other extension ownership records
remain. If uninstallation is scheduled, close KiCad normally so the worker
can remove the files.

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
  KiCad hosts exit. KUA never terminates KiCad; close it normally when asked.
- The detached worker runs with the add-on's permissions. It does not show
  UAC, sudo/pkexec or macOS authorization prompts; protected directories need
  suitable permissions. Immutable AppImage/Flatpak layouts are unsupported.
- Use a disposable KiCad installation while testing. The installer is
  reversible and preserves original KIFACE backups, but this remains an
  experimental integration.

For the complete C ABI, threading, handle-lifetime and native UI contracts,
see [Developing a KUA native extension](README.md) and the
[host API reference](reference.md).

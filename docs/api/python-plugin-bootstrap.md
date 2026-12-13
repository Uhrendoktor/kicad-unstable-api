# Python IPC plugin bootstrap

The repository now ships a reusable Python package for IPC add-ons that need KUA's
native KIFACE proxy and one or more native extension modules. Import it as
`kicad_unstable_api`; install the Python helper package with
`python -m pip install .` from this repository, or package the Python package
with the IPC add-on.

This package does not build or download KIFACE proxies. The add-on must provide
proxy binaries built for the exact KiCad headers, compiler ABI and KiCad build
that it supports. A generic proxy cannot safely target arbitrary KiCad builds.

## Install from a running IPC add-on

```python
from pathlib import Path

from kicad_unstable_api import schedule_plugin_install

install = schedule_plugin_install(
    install_dir=Path("/path/to/kicad/plugins"),
    proxy_dir=Path(__file__).parent / "native" / "matching-kicad-build",
    kua_version="0.1.0",
    plugin_id="org.example.my-plugin",
    plugin_version="1.4.0",
    extension_modules={
        "my_plugin.so": Path(__file__).parent / "native" / "my_plugin.so",
    },
    # Supply every KiCad process that may have this installation's KIFACE loaded.
    host_pids=[eeschema_pid, pcbnew_pid],
    # Optional: pin a PID to the exact executable path reported by your IPC host.
    expected_executables={
        eeschema_pid: "/usr/bin/eeschema",
        pcbnew_pid: "/usr/bin/pcbnew",
    },
    # Optional: start KiCad normally after the helper has applied the changes.
    restart_command=["/usr/bin/kicad"],
)

if install.scheduled:
    # Ask KiCad to exit gracefully through the IPC API; do not terminate it.
    request_kicad_shutdown()
```

Use the platform-native suffix for the extension module: `.dll` on Windows,
`.dylib` on macOS, and `.so` on Linux. KIFACE proxy suffixes are `.dll` on
Windows and `.kiface` on Linux/macOS.

The add-on supplies all process IDs that may have the target installation
loaded. The helper verifies that each supplied PID is a recognized KiCad
manager, Eeschema or PCB Editor process, then waits for all of them concurrently.
It does not discover omitted processes; the caller must enumerate every KiCad
process using the installation. Do not schedule a swap and leave another editor
process using the same KIFACE files.

The returned `PluginInstallSchedule` has `scheduled`, `helper_pid` and
`reason` fields. If nothing needs changing, `scheduled` is false and no
restart is requested. Otherwise the add-on should request a normal, graceful
KiCad shutdown. The detached helper waits for process exit, then:

1. Installs KUA when no managed installation exists.
2. Compares the recorded KUA version with the requested version. A lower or
   unknown version is upgraded while preserving the original KIFACE backups;
   an equal or newer version is kept, so plugins do not downgrade KUA.
3. Copies this plugin's native module(s) into the directory actually scanned by
   the proxy: `<KIFACE directory>/kicad-unstable-api/extensions`.
4. Verifies the copied hashes and records plugin-owned files in a per-plugin
   manifest. Unmanaged files and files modified after installation are not
   overwritten or removed.
5. Starts `restart_command`, when supplied, as a normal process with no special
   KiCad startup flags. Without it, the user starts KiCad normally.

The KUA version in the install manifest is the source of truth. Use a dotted
numeric version such as `0.1.0`; this version identifies the proxy distribution,
not the consuming plugin. `plugin_version` is tracked separately.

## Check state and uninstall

```python
from kicad_unstable_api import get_installation_info, schedule_plugin_uninstall

state = get_installation_info("/path/to/kicad/plugins")
# {"installed": True, "version": "0.1.0", ...}

scheduled = schedule_plugin_uninstall(
    install_dir="/path/to/kicad/plugins",
    plugin_id="org.example.my-plugin",
    host_pids=[eeschema_pid, pcbnew_pid],
    uninstall_kua=False,
)
```

Uninstall removes only the calling plugin's extension modules by default;
KUA remains installed for other add-ons. Set `uninstall_kua=True` only when
no other KUA-backed plugin needs it. The helper refuses to restore KIFACE
modules while other per-plugin extension manifests remain.

## Operational constraints

- The add-on must request a normal KiCad shutdown after scheduling. The helper
  never kills, suspends or injects into KiCad.
- PID identity verification protects against accidentally waiting on or
  modifying files while an unrelated process is running. It does not prove that
  the caller supplied every process; pass the full set of users of the target
  installation.
- The helper runs with the caller's permissions. It does not yet provide UAC,
  sudo/pkexec or macOS authorization UI. Protected installation directories
  therefore require the add-on to arrange suitable permissions before
  scheduling; immutable AppImage/Flatpak layouts are not supported by the
  in-place installer.
- KUA replaces editor KIFACE modules and is experimental. Keep the original
  backups and use only proxy binaries built for the matching KiCad ABI.
- This repository does not contain a live IPC add-on to modify. The package is
  the integration surface that downstream IPC plugins can import instead of
  implementing their own staging, waiting, version checks, extension copying
  and rollback rules.

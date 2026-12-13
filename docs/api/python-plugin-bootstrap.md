# Python IPC plugin bootstrap

The <code>kicad_unstable_api</code> package is the supported integration layer
for an IPC Python add-on that needs the KUA KIFACE proxy and one or more native
extension modules. It validates metadata and process identities, stages an
immutable payload, waits for KiCad to close, and performs reversible file
transactions. The downstream add-on remains responsible for its own UI,
workflows, and graceful KiCad shutdown request.

Install the package from a checkout of this repository, or vendor the
<code>kicad_unstable_api</code> package with your IPC add-on:

<pre><code class="language-shell">
python -m pip install .
</code></pre>

## Package structure

The implementation has one owner for each concern. Import the public API from
<code>kicad_unstable_api</code>; internal modules are not separate integration
surfaces.

| Module | Responsibility |
| --- | --- |
| <code>plugin.py</code> | Small public facade: validate arguments, decide whether work is needed, stage a request, and return a schedule result. |
| <code>_plugin_types.py</code> | Immutable value types, version comparison, manifest-to-bundle validation, and common errors. |
| <code>_plugin_installation.py</code> | Typed on-disk manifests, KIFACE upgrade logic, extension ownership, hash checks, and rollback transactions. |
| <code>_plugin_process.py</code> | Platform-specific executable inspection, PID validation, and concurrent waiting for host processes. |
| <code>_plugin_worker.py</code> | Versioned detached-worker request types, staging, subprocess launch, and worker dispatch. |
| <code>manifest.py</code> | Canonical TOML parsing and native C identity-header generation. |
| <code>modloader.py</code> | Low-level reversible KIFACE copy/restore primitives used by the installer. |

There is a single low-level modloader implementation:
<code>kicad_unstable_api/modloader.py</code>. The former
<code>tools/modloader.py</code> compatibility wrapper has been removed. Tests
and repository tools import the package implementation directly.

## Canonical plugin manifest

Use one <code>kua-plugin.toml</code> beside the add-on's native distribution
files. The layout intentionally resembles <code>pyproject.toml</code>:
distribution name and release version are in <code>[project]</code>; KUA-specific
settings are isolated in <code>[tool.kicad-unstable-api]</code>.

<pre><code class="language-toml">
[project]
name = "my-plugin"
version = "1.4.0"

[tool.kicad-unstable-api]
manifest-version = 1
extension-id = "org.example.my-plugin"
extension-modules = ["native/my_plugin.so"]
</code></pre>

Rules:

- <code>manifest-version</code> must be <code>1</code>.
- <code>extension-id</code> is a stable identifier containing 1–128 letters,
  digits, dots, underscores, or hyphens. Keep it unchanged across releases.
- <code>extension-modules</code> is a non-empty array of paths relative to the
  manifest. Paths must remain beneath the manifest directory, and module
  filenames must be unique.
- The native module suffix must match the runtime platform: <code>.dll</code>
  on Windows, <code>.dylib</code> on macOS, and <code>.so</code> on Linux.
- Package a platform-specific manifest and matching binary for each target
  platform. The project version is the add-on release version;
  <code>kua_version</code> in the install call is the separate KUA proxy
  distribution version.

Python 3.11 and newer use the standard-library <code>tomllib</code>. Python
3.10 uses the conditional <code>tomli</code> dependency declared in
<code>pyproject.toml</code>.

## Generate the native C identity

The native extension descriptor must use exactly the same extension ID that
Python reads. Generate the header during the native build rather than
repeating the ID in a C string literal.

Install the package in the native build environment, then add a build step:

<pre><code class="language-cmake">
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(KUA_PLUGIN_METADATA_GENERATOR
    NAMES kua-generate-plugin-metadata REQUIRED)

set(KUA_PLUGIN_MANIFEST "\${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml")
set(KUA_GENERATED_DIR "\${CMAKE_CURRENT_BINARY_DIR}/generated")
set(KUA_PLUGIN_METADATA_HEADER
    "\${KUA_GENERATED_DIR}/kicad_unstable_api/kua_plugin_metadata.h")

add_custom_command(
    OUTPUT "\${KUA_PLUGIN_METADATA_HEADER}"
    COMMAND "\${CMAKE_COMMAND}" -E make_directory
            "\${KUA_GENERATED_DIR}/kicad_unstable_api"
    COMMAND "\${KUA_PLUGIN_METADATA_GENERATOR}"
            --manifest "\${KUA_PLUGIN_MANIFEST}"
            --output "\${KUA_PLUGIN_METADATA_HEADER}"
    DEPENDS "\${KUA_PLUGIN_MANIFEST}"
    VERBATIM)

target_sources(my_plugin PRIVATE "\${KUA_PLUGIN_METADATA_HEADER}")
target_include_directories(my_plugin PRIVATE "\${KUA_GENERATED_DIR}")
</code></pre>

Include the public wrapper in the extension source:

<pre><code class="language-c">
#include &lt;kicad_unstable_api/extension_api.h&gt;
#include &lt;kicad_unstable_api/plugin_metadata.h&gt;

static const KUA_ExtensionApi g_extension = {
    KUA_EXTENSION_ABI_V1,
    sizeof(KUA_ExtensionApi),
    KUA_PLUGIN_EXTENSION_ID,
    /* initialize and optional lifecycle callbacks */
};
</code></pre>

The wrapper header deliberately fails compilation when the generated metadata
header is missing. This makes the shared-manifest build path explicit.

## Install from a running IPC add-on

<code>schedule_plugin_install</code> is the normal integration entry point:

<pre><code class="language-python">
from pathlib import Path

from kicad_unstable_api import schedule_plugin_install

result = schedule_plugin_install(
    install_dir=Path("/path/to/kicad/plugins"),
    proxy_dir=Path(__file__).parent / "native" / "matching-kicad-build",
    kua_version="0.1.0",
    plugin_manifest=Path(__file__).with_name("kua-plugin.toml"),
    # Include every KiCad process using this installation.
    host_pids=[eeschema_pid, pcbnew_pid],
    # Optional: compare each PID with the exact path reported by the IPC host.
    expected_executables={
        eeschema_pid: "/usr/bin/eeschema",
        pcbnew_pid: "/usr/bin/pcbnew",
    },
    # Optional: start KiCad normally after the transaction succeeds.
    restart_command=["/usr/bin/kicad"],
)

if result.scheduled:
    # Ask KiCad to exit gracefully through its IPC API. Do not terminate it.
    request_kicad_shutdown()
else:
    # No restart or shutdown is needed; the installed files are already current.
    logger.info(result.reason)
</code></pre>

### Process-safety contract

The caller must enumerate every KiCad manager, Eeschema, or PCB Editor process
that may have the target installation's KIFACE files loaded. The helper does
not discover omitted processes.

The API verifies every supplied PID before scheduling. The detached worker
parses the staged process set, rechecks every process that is still alive, and
waits for all surviving hosts concurrently. A process that exits before the
worker begins waiting is treated as already stopped. It never kills, suspends,
or injects into KiCad.

When <code>scheduled</code> is true, request a normal shutdown using the IPC
API. The helper changes files only after all supplied processes have exited.
When <code>scheduled</code> is false, there is nothing to apply and no shutdown
is necessary.

### Schedule result

<code>PluginInstallSchedule</code> is an immutable value with three fields:

- <code>scheduled</code>: whether a detached operation was started.
- <code>helper_pid</code>: process ID of the detached worker, or
  <code>None</code> when no work is required.
- <code>reason</code>: a user-readable explanation.

### Optional restart

<code>restart_command</code> is an argument vector, not a shell command. The
worker starts it normally after the transaction succeeds and does not add
special KiCad startup flags. Without it, the user starts KiCad normally.
<code>restart_cwd</code> optionally selects the working directory. The default
worker log is
<code>~/.kicad-unstable-api-plugin-installer.log</code>; pass
<code>log_path</code> to override it.

## What the installer changes

After every supplied KiCad host exits, the worker:

1. Installs KUA when no managed KIFACE installation exists.
2. Upgrades KUA only when the requested version is newer or the installed
   version is unknown. Original KiCad KIFACE backups are preserved across
   upgrades. Equal or newer installed versions are kept, so plugins do not
   downgrade KUA.
3. Copies this add-on's native modules into
   <code>&lt;KIFACE directory&gt;/kicad-unstable-api/extensions</code>.
4. Verifies copied file hashes and records ownership under the manifest's
   extension ID.
5. Removes stale files previously owned by this extension ID, but refuses to
   overwrite or delete unmanaged files, symlinks, or files modified after
   installation.
6. Starts <code>restart_command</code>, when supplied, as a normal KiCad process.

The authored plugin metadata is TOML. The installer also maintains JSON files
internally: the KUA installation manifest, one ownership record per extension
ID, and the detached-worker request. Those are runtime state/protocol files,
not another authored plugin configuration format.

## Check state

Use <code>get_installation_info</code> to inspect the KUA installation. Proxy
and backup files are hash-checked before an installed state is returned.

<pre><code class="language-python">
from kicad_unstable_api import get_installation_info

state = get_installation_info("/path/to/kicad/plugins")
if state["installed"]:
    print("KUA version:", state["version"])
else:
    print("KUA is not installed")
</code></pre>

## Uninstall

Remove this add-on's native modules with the same manifest identity:

<pre><code class="language-python">
from pathlib import Path

from kicad_unstable_api import schedule_plugin_uninstall

result = schedule_plugin_uninstall(
    install_dir=Path("/path/to/kicad/plugins"),
    plugin_manifest=Path(__file__).with_name("kua-plugin.toml"),
    host_pids=[eeschema_pid, pcbnew_pid],
    uninstall_kua=False,
)

if result.scheduled:
    request_kicad_shutdown()
</code></pre>

By default, uninstall removes only this add-on's native files and its
ownership record. KUA remains installed for other add-ons. Set
<code>uninstall_kua=True</code> only when no other KUA-backed add-on requires
the runtime; the worker refuses to restore the original KIFACE modules while
other extension ownership records remain.

## Synchronous and low-level operations

<code>install_plugin_now</code> performs the same high-level installation
synchronously. Call it only after every KiCad process using the target
installation has exited. It does not inspect, discover, or wait for hosts.

<code>kicad_unstable_api.modloader</code> contains the low-level KIFACE
backup/swap/restore primitives. It can be used for controlled offline recovery,
but only when KiCad is fully closed:

<pre><code class="language-shell">
python -m kicad_unstable_api.modloader install \
    --install-dir /path/to/kicad/plugins \
    --proxy-dir /path/to/matching-proxies

python -m kicad_unstable_api.modloader uninstall \
    --install-dir /path/to/kicad/plugins
</code></pre>

The low-level command does not enumerate KiCad processes or validate their
identities. Do not use it as the live IPC add-on integration API. For normal
add-on operation, use <code>schedule_plugin_install</code> and
<code>schedule_plugin_uninstall</code>.

## Errors, permissions, and recovery

The public operations raise <code>PluginInstallError</code> when metadata,
versions, host identity, ownership, or installation state cannot be validated.
Manifest parsing and native-header generation raise
<code>PluginManifestError</code>. Low-level KIFACE operations raise
<code>ModloaderError</code>.

The detached helper runs with the caller's permissions. It does not provide
UAC, sudo/pkexec, or macOS authorization UI. Protected installation directories
therefore require suitable permissions before scheduling; immutable
AppImage/Flatpak layouts are not supported by the in-place installer.

KUA replaces editor KIFACE modules and is experimental. Use proxy binaries
built for the exact target KiCad ABI and test against a disposable KiCad
installation. Preserve backups and inspect the helper log after a failure.
The installer refuses unsafe overwrites and retains backups when cleanup
cannot be completed.

This repository contains the reusable bootstrap library, not a live IPC
add-on. The add-on must supply its complete process list, request graceful
shutdown, and decide how to notify the user about a scheduled operation.

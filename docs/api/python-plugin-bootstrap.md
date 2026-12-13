# Python IPC plugin bootstrap

The reusable package kicad_unstable_api lets an IPC add-on deploy the KUA
KIFACE proxy and its native extension modules safely. Install the helper with
python -m pip install . from this repository, or package
kicad_unstable_api with the IPC add-on.

The extension identity has one source of truth: the add-on's
kua-plugin.toml manifest. It follows the familiar pyproject.toml layout:
package name and release version live in [project], while KUA-specific
metadata lives in [tool.kicad-unstable-api]. Both Python and the native C
build read the same extension-id value. Do not hard-code a second copy of
the ID in C or Python.

## Canonical plugin manifest

Place the manifest beside the add-on's native distribution files. The [project] table follows PEP 621; KUA-specific settings are isolated in the tool table:

<pre><code class="language-toml">
[project]
name = "my-plugin"
version = "1.4.0"

[tool.kicad-unstable-api]
manifest-version = 1
extension-id = "org.example.my-plugin"
extension-modules = ["native/my_plugin.so"]
</code></pre>

All module paths are relative to the manifest directory and must stay within
that directory. Package a platform-specific manifest and matching binary for
each target platform. Use .dll on Windows, .dylib on macOS and .so on Linux.

## Generate the native C identity

Install this Python package in the native build environment. The generator
reads the manifest and creates a header; the generated ID macro must be used
for KUA_ExtensionApi.extension_id.

A CMake build can generate the header as part of the target:

<pre><code class="language-cmake">
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(KUA_PLUGIN_METADATA_GENERATOR
    NAMES kua-generate-plugin-metadata REQUIRED)

set(KUA_PLUGIN_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml")
set(KUA_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(KUA_PLUGIN_METADATA_HEADER
    "${KUA_GENERATED_DIR}/kicad_unstable_api/kua_plugin_metadata.h")

add_custom_command(
    OUTPUT "${KUA_PLUGIN_METADATA_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory
            "${KUA_GENERATED_DIR}/kicad_unstable_api"
    COMMAND "${KUA_PLUGIN_METADATA_GENERATOR}"
            --manifest "${KUA_PLUGIN_MANIFEST}"
            --output "${KUA_PLUGIN_METADATA_HEADER}"
    DEPENDS "${KUA_PLUGIN_MANIFEST}"
    VERBATIM)

target_sources(my_plugin PRIVATE "${KUA_PLUGIN_METADATA_HEADER}")
target_include_directories(my_plugin PRIVATE "${KUA_GENERATED_DIR}")
</code></pre>

Include the KUA wrapper header in the native source:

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

The wrapper intentionally fails compilation when the generated metadata
header is missing. This makes the shared-manifest build path explicit.

## Install from a running IPC add-on

<pre><code class="language-python">
from pathlib import Path

from kicad_unstable_api import schedule_plugin_install

install = schedule_plugin_install(
    install_dir=Path("/path/to/kicad/plugins"),
    proxy_dir=Path(__file__).parent / "native" / "matching-kicad-build",
    kua_version="0.1.0",
    plugin_manifest=Path(__file__).with_name("kua-plugin.toml"),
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
</code></pre>

The add-on supplies all process IDs that may have the target installation
loaded. The helper verifies that each supplied PID is a recognized KiCad
manager, Eeschema or PCB Editor process, then waits for all of them concurrently.
It does not discover omitted processes; the caller must enumerate every KiCad
process using the installation. Do not schedule a swap and leave another editor
process using the same KIFACE files.

The returned PluginInstallSchedule has scheduled, helper_pid and reason
fields. If nothing needs changing, scheduled is false and no restart is
requested. Otherwise the add-on should request a normal, graceful KiCad
shutdown. The detached helper waits for process exit, then:

1. Installs KUA when no managed installation exists.
2. Compares the recorded KUA version with the requested version. A lower or
   unknown version is upgraded while preserving the original KIFACE backups;
   an equal or newer version is kept, so plugins do not downgrade KUA.
3. Copies this add-on's native module(s) into the directory scanned by the
   proxy: <KIFACE directory>/kicad-unstable-api/extensions.
4. Verifies copied hashes and records files under the manifest's
   extension_id. Unmanaged files and files modified after installation are
   not overwritten or removed.
5. Starts restart_command, when supplied, as a normal process with no
   special KiCad startup flags. Without it, the user starts KiCad normally.

The KUA version is supplied separately because it identifies the proxy
distribution, not the consuming plugin. The plugin release version and
extension identity are read from kua-plugin.toml.

## Check state and uninstall

<pre><code class="language-python">
from pathlib import Path

from kicad_unstable_api import get_installation_info, schedule_plugin_uninstall

state = get_installation_info("/path/to/kicad/plugins")
# {"installed": True, "version": "0.1.0", ...}

scheduled = schedule_plugin_uninstall(
    install_dir="/path/to/kicad/plugins",
    plugin_manifest=Path(__file__).with_name("kua-plugin.toml"),
    host_pids=[eeschema_pid, pcbnew_pid],
    uninstall_kua=False,
)
</code></pre>

Uninstall removes only the calling add-on's native modules by reading the same
manifest identity. KUA remains installed for other add-ons by default. Set
uninstall_kua=True only when no other KUA-backed plugin needs it. The helper
refuses to restore KIFACE modules while other per-extension manifests remain.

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

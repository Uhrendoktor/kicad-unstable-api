@page plugin_manifest Plugin manifest and native build

# Plugin manifest and native build

KUA uses one TOML manifest as the identity source for both the native extension and the Python IPC deployment helper. This keeps the extension ID consistent across languages and lets the installer safely identify the files owned by one plugin.

## Minimal manifest

Place `kua-plugin.toml` beside your Python IPC add-on or at the root of your native extension project:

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

| Field | Meaning |
| --- | --- |
| `project.name` | Non-empty distribution/project name. |
| `project.version` | Your plugin's release version. |
| `manifest-version` | Required integer; currently `1`. |
| `extension-id` | Stable identity (1–128 letters, digits, dots, underscores or hyphens). Keep it unchanged between plugin releases. |
| `kua-version` | Dotted numeric version of the KUA proxy expected by the installer. It is optional when generating metadata, but required by `register_plugin`. |
| `extension-modules` | Non-empty array of native module paths relative to the manifest. Each module filename must be unique. |

Module paths must remain inside the plugin directory. Absolute paths, parent traversal, Windows drive paths and backslashes are rejected. A path without a filename suffix gets the current platform suffix: `.dll` on Windows, `.dylib` on macOS, or `.so` on Linux. An explicit suffix is kept and must match the target platform. When the installer reads the manifest, every listed binary must exist.

## Build the extension with CMake

The repository provides `cmake/KuaExtension.cmake`. Include it and call `kua_add_extension`:

```cmake
include(/path/to/kicad-unstable-api/cmake/KuaExtension.cmake)

kua_add_extension(my_plugin
    SOURCES
        src/my_plugin.c
)
```

The helper:
1. Reads `kua-plugin.toml` (or the file passed with `MANIFEST`).
2. Generates `kicad_unstable_api/kua_plugin_metadata.h` in the build tree using the canonical `extension-id`.
3. Builds a native module with the platform suffix.
4. Writes the result to `native/extensions/` by default.

Use `MANIFEST path/to/other.toml` to select a different manifest or `OUTPUT_DIRECTORY path` to change the output directory. Output paths are relative to the CMake binary directory when supplied.

## Define the module entry point

Include the generated-metadata wrapper from your source file and define the lifecycle callbacks you need:

```c
#include <kicad_unstable_api/plugin_metadata.h>

static void on_editor_window_created(const KUA_EditorContext *context)
{
    /* Create this plugin's UI or bind its native behavior here. */
}

KUA_DEFINE_PLUGIN(on_editor_window_created, 0, 0);
```

`KUA_DEFINE_PLUGIN` supplies an initializer that accepts the module by default. Use `KUA_DEFINE_PLUGIN_WITH_INIT` when initialization must inspect host capabilities or reject the module:

```c
static int32_t initialize(const KUA_HostApi *host)
{
    return host && host->windows ? 1 : 0;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, 0);
```

Use one of these macros exactly once in one source file per module. The generated identity header supplies `KUA_PLUGIN_EXTENSION_ID`; do not hand-edit or duplicate that value.

## Build and install

The CMake helper builds the binary but does not replace a loaded KiCad KIFACE module. For Python IPC add-ons, use the [Python plugin bootstrap](python-plugin-bootstrap.md) to stage installation, update and removal. The install helper waits for KiCad to close before changing KIFACE files; do not copy binaries over a running editor installation.

For native extension lifecycle, callbacks, thread rules and API result conventions, continue to the [developer guide](README.md) and [host API reference](reference.md).

## Canonical implementation

The manifest reader and identity-header generator are implemented in `kicad_unstable_api/manifest.py`; the CMake helper is in `cmake/KuaExtension.cmake`. These files are the implementation source of truth for manifest validation and build behavior.

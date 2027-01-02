## @page kua_python_plugin_bootstrap Python IPC plugin bootstrap
# @brief Use the KUA Python helper to register native modules from a Python IPC add-on.
#
# The helper deploys a native module into the KiCad user extension directory;
# the Python add-on keeps its existing UI, settings, document workflows and
# business logic. It does not convert Python calls into in-process callbacks.
# The extension is loaded by the KIFACE proxy and communicates through the
# versioned native C ABI.
#
# Register, update and remove a native module using the manifest as the single
# source of identity:
#
# @code{.python}
# from kicad_unstable_api import register_plugin, unregister_plugin
#
# metadata = register_plugin("path/to/kua-plugin.toml")
# # Later, when the add-on is uninstalled:
# unregister_plugin("org.example.my-plugin")
# @endcode
#
# Registration validates the manifest, module paths, KUA version metadata and
# target platform. Installation is transactional: existing files are backed
# up, replacements are staged, and failures roll back the previous installation.
# Unregistration removes only the files owned by that plugin identity.
#
# Use a disposable KiCad install/build tree for tests; never replace KIFACE
# modules in a production installation for validation.
#
# @section kua_generated_setup Generate a setup-only IPC add-on
#
# On native Windows, macOS and Linux builds, kua_add_extension() and
# kua_add_python_extension() create a separate CMake target for each
# extension. For a target named meter, run
# @code{.sh}
# cmake --build build --target meter_ipc_installer
# @endcode
# The result is pcm/meter.zip under that target's build directory. Ordinary
# builds do not need the packaging tools. Specify a PCM-compatible license
# string in [project]. The optional authors and urls fields populate package
# contacts and resources. By default the action uses the project name and
# appends .setup to the extension ID. Set display-name or ipc-identifier
# in [tool.kicad-unstable-api] to override those defaults, for example when
# the extension ID contains underscores that PCM does not accept.
#
# For mixed extensions, WORKER_REQUIREMENTS requirements.txt alongside
# WORKER bundles wheels solely for that extension's external worker.
# The shared Python host and the import archive are included automatically.
# Native-only targets require neither a Python host nor a worker.
#
# Use native x64 or ARM64 builds with matching KiCad and wxWidgets inputs,
# Python, KUA bootstrap dependencies, uv, jsonschema and pefile on Windows.
# The setup dialog uses KUA_WX_BUILD_CONFIG or the local wxWidgets package.
# KUA_IPC_DIALOG may point to a matching standalone setup dialog executable.
# Configure KUA_IPC_PROXY_DIR with the production proxies, BUILD.txt and
# SHA256SUMS, and KUA_KICAD_SOURCE_DIR with the matching KiCad sources.
# The defaults are build/stock-proxies and .cache/kicad-source in the SDK.
# Export KUA_STOCK_KIFACE_DIR for the two untouched modules and set
# KUA_EESCHEMA_INSTALL_DIR and KUA_PCBNEW_INSTALL_DIR to their common
# installed directory. Verification uses disposable copies of both modules.
#
# To ship one PCM ZIP across several desktops, build each variant from
# the same SDK and plugin revision. On the final host, configure
# KUA_IPC_EXTRA_PACKAGES with a semicolon-separated list of the other
# individual ZIPs (absolute paths or relative to the target build directory).
# @code{.sh}
# cmake -S . -B build "-DKUA_IPC_EXTRA_PACKAGES=/packages/intel.zip;/packages/arm.zip"
# cmake --build build --target meter_ipc_installer
# @endcode
# The launcher selects the OS, processor, Python environment and exact
# hashes of both original editor modules before making changes. Each
# native build needs its own production proxies. The live-tested baseline
# is the pinned Ubuntu 26.04 x64 nightly. Signed macOS bundles cannot be
# modified in place. Protected Windows installs need a system Python in
# Program Files. Elevated operations are limited to the packaged path.
#
# @see kua_plugin_manifest
# @see KUA_ExtensionApi
#
"""Read the canonical TOML manifest shared by Python and native plugin builds.

A manifest follows the familiar pyproject.toml structure::

    [project]
    name = "my-plugin"
    version = "1.4.0"

    [tool.kicad-unstable-api]
    manifest-version = 1
    extension-id = "org.example.my-plugin"
    kua-version = "0.1.0"
    extension-modules = ["native/my_plugin"]
    python-entry = "plugin"  # Required for mixed C++/Python extensions.

Use read_plugin_manifest to validate it, or write_plugin_metadata_header to
generate the C header from the same extension ID. Module paths are relative to
the manifest and cannot escape its directory. A missing filename suffix is
resolved to the native module suffix for the current operating system.
"""
from __future__ import annotations

import argparse
import os
import re
import sys
from dataclasses import dataclass
from pathlib import Path, PurePosixPath, PureWindowsPath

try:
    import tomllib
except ModuleNotFoundError:  # Python 3.10
    import tomli as tomllib


_EXTENSION_ID_PATTERN = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}")


def _platform_extension_suffix(os_name: str, sys_platform: str) -> str:
    """Return the native module suffix for the supplied operating system."""
    if os_name == "nt":
        return ".dll"
    if sys_platform == "darwin":
        return ".dylib"
    return ".so"


def platform_extension_suffix() -> str:
    """Return the native module suffix for the current Python platform."""
    return _platform_extension_suffix(os.name, sys.platform)


class PluginManifestError(ValueError):
    """Raised when a KUA plugin manifest is missing or invalid."""


@dataclass(frozen=True)
class PluginManifest:
    """Validated identity and native-module paths from a plugin manifest.

    Attributes:
        path: Resolved path to the TOML manifest.
        name: Distribution name from project.name.
        extension_id: Canonical KUA extension ID from the tool table.
        plugin_version: Release version from project.version.
        extension_modules: Resolved paths listed in extension-modules.
        kua_version: Optional KUA proxy version; required by register_plugin.
        python_entry: Optional ASCII Python module identifier for mixed-language plugins.
    """

    path: Path
    name: str
    extension_id: str
    plugin_version: str
    extension_modules: tuple[Path, ...]
    kua_version: str | None = None
    python_entry: str | None = None


def read_plugin_manifest(
    manifest_path: os.PathLike[str] | str,
    *,
    require_module_files: bool = True,
) -> PluginManifest:
    """Parse and validate a plugin's canonical TOML manifest.

    Example::

        from kicad_unstable_api import read_plugin_manifest

        metadata = read_plugin_manifest("kua-plugin.toml")
        print(metadata.extension_id, metadata.plugin_version, metadata.kua_version)

    Args:
        manifest_path: Path to the plugin TOML file.
        require_module_files: Require every listed native binary to exist.
            Set false when only generating the native identity header.

    Returns:
        Validated metadata, optional KUA proxy version, and native-module paths.

    Raises:
        PluginManifestError: If TOML, required tables/keys, extension identity,
            module paths, or (when requested) module files are invalid.
    """
    path = Path(manifest_path).expanduser().resolve()
    try:
        payload = tomllib.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, tomllib.TOMLDecodeError) as exc:
        raise PluginManifestError(f"Cannot read TOML plugin manifest at {path}: {exc}") from exc

    if not isinstance(payload, dict):
        raise PluginManifestError(f"Invalid plugin manifest at {path}: expected TOML tables.")

    project = payload.get("project")
    tool_table = payload.get("tool")
    kua_tool = tool_table.get("kicad-unstable-api") if isinstance(tool_table, dict) else None
    if not isinstance(project, dict):
        raise PluginManifestError("Plugin manifest must contain a [project] table.")
    if not isinstance(kua_tool, dict):
        raise PluginManifestError("Plugin manifest must contain a [tool.kicad-unstable-api] table.")
    manifest_version = kua_tool.get("manifest-version")
    if type(manifest_version) is not int or manifest_version != 1:
        raise PluginManifestError(
            "Unsupported or missing manifest-version; expected 1 in [tool.kicad-unstable-api]."
        )

    name = project.get("name")
    if not isinstance(name, str) or not name.strip():
        raise PluginManifestError("[project].name must be a non-empty string.")
    plugin_version = project.get("version")
    if not isinstance(plugin_version, str) or not plugin_version.strip():
        raise PluginManifestError("[project].version must be a non-empty string.")

    kua_version = kua_tool.get("kua-version")
    if kua_version is not None:
        if not isinstance(kua_version, str) or not re.fullmatch(
            r"v?\d+(?:\.\d+)*", kua_version.strip()
        ):
            raise PluginManifestError(
                "[tool.kicad-unstable-api].kua-version must be a dotted numeric version."
            )
        kua_version = kua_version.strip()

    extension_id = kua_tool.get("extension-id")
    if not isinstance(extension_id, str) or not _EXTENSION_ID_PATTERN.fullmatch(extension_id):
        raise PluginManifestError(
            "extension-id must contain 1-128 letters, digits, dots, underscores or hyphens."
        )

    python_entry = kua_tool.get("python-entry")
    if python_entry is not None and (
        not isinstance(python_entry, str) or not python_entry.isascii() or not python_entry.isidentifier()
    ):
        raise PluginManifestError(
            "[tool.kicad-unstable-api].python-entry must be an ASCII module identifier."
        )

    raw_modules = kua_tool.get("extension-modules")
    if not isinstance(raw_modules, list) or not raw_modules:
        raise PluginManifestError("extension-modules must be a non-empty array of relative paths.")

    root = path.parent.resolve()
    modules: list[Path] = []
    names: set[str] = set()
    for raw_module in raw_modules:
        if not isinstance(raw_module, str) or not raw_module.strip() or "\\" in raw_module:
            raise PluginManifestError(
                f"Invalid extension module path in plugin manifest: {raw_module!r}"
            )
        relative = PurePosixPath(raw_module)
        if (
            not relative.parts
            or relative.is_absolute()
            or PureWindowsPath(raw_module).is_absolute()
            or PureWindowsPath(raw_module).drive
            or any(part in {"", ".", ".."} for part in relative.parts)
        ):
            raise PluginManifestError(
                f"Extension module path must stay beneath the manifest directory: {raw_module!r}"
            )
        if not relative.suffix:
            relative = relative.with_suffix(platform_extension_suffix())
        source = (root / Path(*relative.parts)).resolve()
        try:
            source.relative_to(root)
        except ValueError as exc:
            raise PluginManifestError(
                f"Extension module path escapes the manifest directory: {raw_module!r}"
            ) from exc
        filename_key = source.name.casefold()
        if filename_key in names:
            raise PluginManifestError(
                f"Duplicate extension module filename in plugin manifest: {source.name}"
            )
        names.add(filename_key)
        if require_module_files and not source.is_file():
            raise PluginManifestError(f"Extension module does not exist: {source}")
        modules.append(source)

    return PluginManifest(
        path=path,
        name=name,
        extension_id=extension_id,
        plugin_version=plugin_version,
        extension_modules=tuple(modules),
        kua_version=kua_version,
        python_entry=python_entry,
    )


def _c_string_literal(value: str) -> str:
    """Encode UTF-8 bytes as a portable C string literal."""
    if "\0" in value:
        raise PluginManifestError("Plugin manifest strings must not contain NUL characters.")
    pieces = []
    for byte in value.encode("utf-8"):
        if byte == 0x22:
            pieces.append(chr(92) + chr(34))
        elif byte == 0x5C:
            pieces.append(chr(92) * 2)
        elif 0x20 <= byte <= 0x7E:
            pieces.append(chr(byte))
        else:
            pieces.append(chr(92) + f"{byte:03o}")
    return '"' + "".join(pieces) + '"'


def write_plugin_metadata_header(
    manifest_path: os.PathLike[str] | str,
    output_path: os.PathLike[str] | str,
    *,
    expected_module: os.PathLike[str] | str | None = None,
    expected_python_entry: str | None = None,
) -> Path:
    """Generate the C identity header from the canonical TOML manifest.

    The generated header carries the canonical extension ID, distribution
    name and distribution version, plus the optional Python entry point. The
    output is replaced atomically.

    Example::

        write_plugin_metadata_header(
            "kua-plugin.toml",
            "build/generated/kicad_unstable_api/kua_plugin_metadata.h",
        )

    Args:
        manifest_path: Canonical plugin TOML file.
        output_path: Destination for the generated C header.
        expected_module: Optional extensionless path of the staged build target.
            Reject a manifest that would register a different binary.
        expected_python_entry: Optional entry expected by a mixed-language
            native target. When supplied, the manifest must declare the same
            Python entry point.

    Returns:
        The resolved output path.

    Raises:
        PluginManifestError: If the manifest cannot be parsed or validated.
    """
    manifest = read_plugin_manifest(manifest_path, require_module_files=False)
    if expected_module is not None:
        binary = Path(f"{expected_module}{platform_extension_suffix()}").resolve()
        if binary not in manifest.extension_modules:
            raise PluginManifestError(
                f"Staged target {binary.name!r} is missing from extension-modules in {manifest.path}"
            )
    if expected_python_entry is not None:
        if not expected_python_entry.isascii() or not expected_python_entry.isidentifier():
            raise PluginManifestError(
                f"Expected Python entry must be an ASCII module identifier: {expected_python_entry!r}"
            )
        if manifest.python_entry != expected_python_entry:
            raise PluginManifestError(
                "Canonical KUA manifest python-entry "
                f"{manifest.python_entry!r} does not match native ENTRY {expected_python_entry!r}."
            )
    output = Path(output_path).expanduser().resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    contents = (
        "#ifndef KUA_PLUGIN_METADATA_GENERATED_H\n"
        "#define KUA_PLUGIN_METADATA_GENERATED_H\n\n"
        "/* Generated from the canonical KUA plugin TOML manifest. Do not edit. */\n"
        f"#define KUA_PLUGIN_EXTENSION_ID {_c_string_literal(manifest.extension_id)}\n"
        f"#define KUA_PLUGIN_DISTRIBUTION_NAME {_c_string_literal(manifest.name)}\n"
        f"#define KUA_PLUGIN_DISTRIBUTION_VERSION {_c_string_literal(manifest.plugin_version)}\n"
        f"#define KUA_PLUGIN_PYTHON_ENTRY {_c_string_literal(manifest.python_entry or '')}\n\n"
        "#endif /* KUA_PLUGIN_METADATA_GENERATED_H */\n"
    )
    temporary = output.with_name(output.name + ".tmp")
    temporary.write_text(contents, encoding="utf-8", newline="\n")
    os.replace(temporary, output)
    return output


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate the native KUA extension identity header from a plugin TOML manifest."
    )
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--expected-module", type=Path)
    parser.add_argument("--expected-python-entry")
    arguments = parser.parse_args()
    try:
        output = write_plugin_metadata_header(
            arguments.manifest,
            arguments.output,
            expected_module=arguments.expected_module,
            expected_python_entry=arguments.expected_python_entry,
        )
    except PluginManifestError as exc:
        parser.error(str(exc))
    print(output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

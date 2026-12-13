"""Canonical metadata shared by KUA's Python bootstrap and native extensions."""
from __future__ import annotations

import argparse
import json
import os
import re
from dataclasses import dataclass
from pathlib import Path, PurePosixPath, PureWindowsPath


_EXTENSION_ID_PATTERN = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}")


class PluginManifestError(ValueError):
    """Raised when a KUA plugin manifest is missing or invalid."""


@dataclass(frozen=True)
class PluginManifest:
    """Validated metadata and source paths from one IPC plugin manifest."""

    path: Path
    extension_id: str
    plugin_version: str
    extension_modules: tuple[Path, ...]


def read_plugin_manifest(
    manifest_path: os.PathLike[str] | str,
    *,
    require_module_files: bool = True,
) -> PluginManifest:
    """Read the canonical JSON manifest used by both Python and native builds.

    Module paths are relative to the manifest and may not escape its directory.
    Set require_module_files=False when generating the native header before the
    extension binaries have been built, or when only the extension identity is
    needed for uninstall.
    """
    path = Path(manifest_path).expanduser().resolve()
    try:
        payload = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise PluginManifestError(f"Cannot read plugin manifest at {path}: {exc}") from exc

    if not isinstance(payload, dict) or payload.get("schema") != 1:
        raise PluginManifestError(
            f"Invalid plugin manifest at {path}: expected a JSON object with schema 1."
        )

    extension_id = payload.get("extension_id")
    if not isinstance(extension_id, str) or not _EXTENSION_ID_PATTERN.fullmatch(extension_id):
        raise PluginManifestError(
            "extension_id must contain 1-128 letters, digits, dots, underscores or hyphens."
        )

    plugin_version = payload.get("plugin_version")
    if not isinstance(plugin_version, str) or not plugin_version.strip():
        raise PluginManifestError("plugin_version must be a non-empty string.")

    raw_modules = payload.get("extension_modules")
    if not isinstance(raw_modules, list) or not raw_modules:
        raise PluginManifestError("extension_modules must be a non-empty array of relative paths.")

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
        source = (root / Path(*relative.parts)).resolve()
        try:
            source.relative_to(root)
        except ValueError as exc:
            raise PluginManifestError(
                f"Extension module path escapes the manifest directory: {raw_module!r}"
            ) from exc
        if source.name in names:
            raise PluginManifestError(
                f"Duplicate extension module filename in plugin manifest: {source.name}"
            )
        names.add(source.name)
        if require_module_files and not source.is_file():
            raise PluginManifestError(f"Extension module does not exist: {source}")
        modules.append(source)

    return PluginManifest(
        path=path,
        extension_id=extension_id,
        plugin_version=plugin_version,
        extension_modules=tuple(modules),
    )


def write_plugin_metadata_header(
    manifest_path: os.PathLike[str] | str,
    output_path: os.PathLike[str] | str,
) -> Path:
    """Generate the C header consumed by KUA_ExtensionApi from the same manifest."""
    manifest = read_plugin_manifest(manifest_path, require_module_files=False)
    output = Path(output_path).expanduser().resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    contents = (
        "#ifndef KUA_PLUGIN_METADATA_GENERATED_H\n"
        "#define KUA_PLUGIN_METADATA_GENERATED_H\n\n"
        "/* Generated from the canonical KUA plugin manifest. Do not edit. */\n"
        f'#define KUA_PLUGIN_EXTENSION_ID "{manifest.extension_id}"\n\n'
        "#endif /* KUA_PLUGIN_METADATA_GENERATED_H */\n"
    )
    temporary = output.with_name(output.name + ".tmp")
    temporary.write_text(contents, encoding="utf-8", newline="\n")
    os.replace(temporary, output)
    return output


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate the native KUA extension identity header from a plugin manifest."
    )
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    arguments = parser.parse_args()
    try:
        output = write_plugin_metadata_header(arguments.manifest, arguments.output)
    except PluginManifestError as exc:
        parser.error(str(exc))
    print(output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

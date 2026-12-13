"""Small, immutable value types shared by the Python plugin bootstrap."""

from __future__ import annotations

import os
import re
import sys
from dataclasses import dataclass
from pathlib import Path

from .manifest import PluginManifestError, read_plugin_manifest


class PluginInstallError(RuntimeError):
    """Raised when a plugin installation cannot be completed safely."""


@dataclass(frozen=True, slots=True)
class PluginInstallSchedule:
    """Outcome of scheduling a deferred plugin installation or removal.

    scheduled is false when no filesystem changes are needed. When true,
    helper_pid is the detached worker PID. The user should close every affected
    KiCad window normally; the worker applies the operation after those hosts exit.

    Example::

        result = register_plugin(plugin_dir=Path(__file__).parent)
        if result.scheduled:
            print(result.reason)
    """

    scheduled: bool
    helper_pid: int | None = None
    reason: str = ""


@dataclass(frozen=True, order=True, slots=True)
class NumericVersion:
    """Comparable dotted-numeric version such as 1.2.3.

    A leading v is accepted. Trailing zero components are normalized, so
    1.2, 1.2.0 and v1.2.0.0 compare as equal.
    """

    components: tuple[int, ...]

    @classmethod
    def parse(cls, value: str) -> NumericVersion:
        text = value.strip()
        if not re.fullmatch(r"v?\d+(?:\.\d+)*", text):
            raise PluginInstallError(
                f"Unsupported KUA version {value!r}; use a dotted numeric version such as 0.1.0."
            )

        components = [int(part) for part in text.removeprefix("v").split(".")]
        while len(components) > 1 and components[-1] == 0:
            components.pop()
        return cls(tuple(components))


@dataclass(frozen=True, slots=True)
class ExtensionModule:
    """One validated native extension source file."""

    filename: str
    source: Path


@dataclass(frozen=True, slots=True)
class PluginBundle:
    """Validated plugin identity and native extension binaries."""

    name: str
    extension_id: str
    version: str
    manifest_path: Path
    modules: tuple[ExtensionModule, ...]

    @property
    def module_sources(self) -> dict[str, Path]:
        """Return extension files keyed by their destination filename."""
        return {module.filename: module.source for module in self.modules}


def platform_extension_suffix() -> str:
    """Return the native module suffix for the current Python platform."""
    if os.name == "nt":
        return ".dll"
    if sys.platform == "darwin":
        return ".dylib"
    return ".so"


def load_plugin_bundle(
    manifest_path: os.PathLike[str] | str,
    *,
    require_module_files: bool = True,
) -> PluginBundle:
    """Load plugin identity and native sources from the canonical TOML file.

    Module paths are resolved and constrained by read_plugin_manifest. This
    layer additionally checks that each file uses the current platform suffix.
    """
    try:
        manifest = read_plugin_manifest(
            manifest_path,
            require_module_files=require_module_files,
        )
    except PluginManifestError as exc:
        raise PluginInstallError(str(exc)) from exc

    expected_suffix = platform_extension_suffix()
    modules: list[ExtensionModule] = []
    for source in manifest.extension_modules:
        if source.suffix != expected_suffix:
            raise PluginInstallError(
                f"Extension {source.name!r} must use the platform module suffix {expected_suffix}."
            )
        modules.append(ExtensionModule(source.name, source))

    return PluginBundle(
        name=manifest.name,
        extension_id=manifest.extension_id,
        version=manifest.plugin_version,
        manifest_path=manifest.path,
        modules=tuple(modules),
    )


def validate_kiface_modules(modules: tuple[str, ...] | list[str]) -> tuple[str, ...]:
    """Validate and normalize the KIFACE module basenames."""
    normalized = tuple(modules)
    if not normalized:
        raise PluginInstallError("At least one KIFACE module is required.")
    if len(set(normalized)) != len(normalized):
        raise PluginInstallError("The KIFACE module list contains duplicates.")
    unsupported = set(normalized) - {"_eeschema", "_pcbnew"}
    if unsupported:
        raise PluginInstallError(
            "Unsupported KIFACE module name(s): " + ", ".join(sorted(unsupported))
        )
    return normalized


def validate_kiface_suffix(suffix: str | None) -> str:
    """Return a safe KIFACE suffix, using the platform default when omitted."""
    result = suffix or (".dll" if os.name == "nt" else ".kiface")
    if (
        not result.startswith(".")
        or len(result) < 2
        or any(character in result for character in ("/", "\\", "\0"))
    ):
        raise PluginInstallError(f"Invalid KIFACE file suffix: {result!r}")
    return result

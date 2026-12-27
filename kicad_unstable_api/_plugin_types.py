"""Small, immutable value types shared by the Python plugin bootstrap."""

from __future__ import annotations

import os
import re
from dataclasses import dataclass
from pathlib import Path

from .manifest import PluginManifestError, platform_extension_suffix, read_plugin_manifest


PYTHON_HOST_NAME = "kua_python_host" + platform_extension_suffix()


class PluginInstallError(RuntimeError):
    """Raised when a plugin installation cannot be completed safely."""


@dataclass(frozen=True, slots=True)
class PluginInstallSchedule:
    """Result of checking and optionally scheduling a plugin file transaction.

    This is an immutable snapshot, not a live worker-status object.

    Attributes:
        scheduled: True only when a detached worker was successfully launched.
            It does not mean that the worker has finished or that the transaction
            succeeded. False means no worker was launched.
        helper_pid: PID of the detached worker, or None when no worker was launched.
        reason: Human-readable explanation or next step.
        cancelled: True when a requested confirmation dialog was declined.

    A scheduled worker waits until every recorded KiCad process exits, performs
    the transaction, and optionally starts KiCad again. Inspect the worker log
    for its eventual outcome; this object is never updated.

    Example::

        result = register_plugin(plugin_dir=Path(__file__).parent)
        if result.cancelled:
            print("Restart cancelled; no files were changed.")
        elif result.scheduled:
            print(f"Installer worker started as PID {result.helper_pid}.")
        else:
            print(result.reason)
    """

    scheduled: bool
    helper_pid: int | None = None
    reason: str = ""
    cancelled: bool = False


@dataclass(frozen=True, order=True, slots=True)
class NumericVersion:
    """Comparable dotted-numeric version such as 1.2.3.

    A leading v is accepted. Trailing zero components are normalized, so
    1.2, 1.2.0 and v1.2.0.0 compare as equal.
    """

    components: tuple[int, ...]

    @classmethod
    def parse(cls, value: str) -> NumericVersion:
        """Parse and normalize a dotted-numeric KUA version.

        A leading ``v`` and surrounding whitespace are accepted. Trailing zero
        components are removed so equivalent version forms compare equally.

        Args:
            value: Version string such as ``"0.1.0"`` or ``"v1.2"``.

        Returns:
            A comparable version whose components have no redundant trailing
            zero, except that a single zero component is retained.

        Raises:
            PluginInstallError: If value is not a dotted-numeric version.
        """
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
    python_files: tuple[ExtensionModule, ...] = ()

    @property
    def module_sources(self) -> dict[str, Path]:
        """Return extension files keyed by their destination filename."""
        return {module.filename: module.source for module in self.modules + self.python_files}


def load_plugin_bundle(
    manifest_path: os.PathLike[str] | str,
    *,
    require_module_files: bool = True,
) -> PluginBundle:
    """Load plugin identity and native sources from the canonical TOML file.

    Module paths are resolved and constrained by ``read_plugin_manifest``.
    Each native module must also use the current platform library suffix.

    Args:
        manifest_path: Canonical ``kua-plugin.toml`` path.
        require_module_files: Require every listed module to exist. Set false
            only when validating metadata without building or installing files.

    Returns:
        An immutable bundle containing the distribution identity, manifest
        path, and validated module sources keyed by their destination names.

    Raises:
        PluginInstallError: If the manifest is invalid or a module uses a
            suffix that does not match the current platform.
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
    archives: list[ExtensionModule] = []
    for source in manifest.extension_modules:
        if source.suffix != expected_suffix:
            raise PluginInstallError(
                f"Extension {source.name!r} must use the platform module suffix {expected_suffix}."
            )
        if source.name.casefold() == PYTHON_HOST_NAME.casefold():
            raise PluginInstallError(f"Reserved Python host filename: {source}")
        modules.append(ExtensionModule(source.name, source))
        archive = source.with_suffix(".python.zip")
        if archive.is_symlink() or (archive.exists() and not archive.is_file()):
            raise PluginInstallError(f"Unsafe Python archive: {archive}")
        if archive.is_file():
            archives.append(ExtensionModule(archive.name, archive))

    if archives:
        host = archives[0].source.with_name(PYTHON_HOST_NAME)
        if host.is_symlink() or not host.is_file():
            raise PluginInstallError(f"Python host is missing or unsafe: {host}")
        archives.append(ExtensionModule(host.name, host))

    return PluginBundle(
        name=manifest.name,
        extension_id=manifest.extension_id,
        version=manifest.plugin_version,
        manifest_path=manifest.path,
        modules=tuple(modules),
        python_files=tuple(archives),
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

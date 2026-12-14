"""Validated installation state and reversible plugin file transactions.

This module owns on-disk state. It has no process management or subprocess
logic: callers must ensure KiCad is closed before invoking mutating operations.
"""

from __future__ import annotations

import json
import os
import re
import shutil
import tempfile
from dataclasses import dataclass, replace
from pathlib import Path
from typing import Sequence

from . import modloader
from ._plugin_types import (
    NumericVersion,
    PluginBundle,
    PluginInstallError,
    load_plugin_bundle,
    validate_kiface_modules,
    validate_kiface_suffix,
)


_EXTENSION_DIRECTORY = Path("kicad-unstable-api") / "extensions"
_EXTENSION_MANIFEST_PREFIX = ".kua-plugin-"
_EXTENSION_ID_PATTERN = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}")
_SHA256_PATTERN = re.compile(r"[0-9a-f]{64}")


@dataclass(frozen=True, slots=True)
class KuaModuleRecord:
    """One KIFACE proxy and its preserved original."""

    module: str
    target: str
    backup: str
    proxy_source: str
    original_sha256: str
    proxy_sha256: str

    @classmethod
    def from_payload(cls, payload: object) -> KuaModuleRecord:
        if not isinstance(payload, dict):
            raise PluginInstallError("KUA manifest contains an invalid module record.")

        module = _required_string(payload, "module", "KUA module record")
        target = _safe_basename(payload, "target", "KUA module record")
        backup = _safe_basename(payload, "backup", "KUA module record")
        proxy_source = _required_string(payload, "proxy_source", "KUA module record")
        original_hash = _required_hash(payload, "original_sha256", "KUA module record")
        proxy_hash = _required_hash(payload, "proxy_sha256", "KUA module record")

        if module not in {"_eeschema", "_pcbnew"}:
            raise PluginInstallError(f"Unsupported module in KUA manifest: {module!r}")
        return cls(module, target, backup, proxy_source, original_hash, proxy_hash)

    def to_payload(self) -> dict[str, str]:
        return {
            "module": self.module,
            "target": self.target,
            "backup": self.backup,
            "proxy_source": self.proxy_source,
            "original_sha256": self.original_sha256,
            "proxy_sha256": self.proxy_sha256,
        }


@dataclass(frozen=True, slots=True)
class KuaInstallManifest:
    """Typed representation of the KUA installation ownership manifest."""

    schema: int
    suffix: str
    modules: tuple[KuaModuleRecord, ...]
    kua_version: str | None = None

    @classmethod
    def from_payload(cls, payload: object) -> KuaInstallManifest:
        if not isinstance(payload, dict) or payload.get("state") != "installed":
            raise PluginInstallError("KUA installation manifest is not in the installed state.")

        schema = payload.get("schema")
        suffix = payload.get("suffix")
        raw_modules = payload.get("modules")
        version = payload.get("kua_version")

        if not isinstance(schema, int) or isinstance(schema, bool) or schema < 1:
            raise PluginInstallError("KUA installation manifest has an invalid schema version.")
        if not isinstance(suffix, str):
            raise PluginInstallError("KUA installation manifest has no valid KIFACE suffix.")
        validate_kiface_suffix(suffix)
        if not isinstance(raw_modules, list) or not raw_modules:
            raise PluginInstallError("KUA installation manifest has no module records.")
        if version is not None and not isinstance(version, str):
            raise PluginInstallError("KUA installation manifest has an invalid KUA version.")

        modules = tuple(KuaModuleRecord.from_payload(item) for item in raw_modules)
        names = [module.module for module in modules]
        if len(set(names)) != len(names):
            raise PluginInstallError("KUA installation manifest contains duplicate modules.")

        for module in modules:
            if module.target != f"{module.module}{suffix}":
                raise PluginInstallError("KUA manifest target does not match its module and suffix.")
            if module.backup != f"{module.module}.original{suffix}":
                raise PluginInstallError("KUA manifest backup does not match its module and suffix.")

        return cls(schema, suffix, modules, version)

    def to_payload(self) -> dict[str, object]:
        return {
            "schema": self.schema,
            "state": "installed",
            "suffix": self.suffix,
            "modules": [module.to_payload() for module in self.modules],
            "kua_version": self.kua_version,
        }

    @property
    def modules_by_name(self) -> dict[str, KuaModuleRecord]:
        return {module.module: module for module in self.modules}


@dataclass(frozen=True, slots=True)
class ExtensionOwnershipManifest:
    """Typed record of the native files owned by one plugin extension ID."""

    extension_id: str
    plugin_version: str
    files: tuple[tuple[str, str], ...]

    @classmethod
    def from_payload(
        cls,
        payload: object,
        *,
        expected_extension_id: str | None = None,
        source: Path,
    ) -> ExtensionOwnershipManifest:
        if not isinstance(payload, dict) or payload.get("state") != "installed":
            raise PluginInstallError(f"Extension ownership manifest is invalid: {source}")

        extension_id = payload.get("extension_id", payload.get("plugin_id"))
        plugin_version = payload.get("plugin_version")
        raw_files = payload.get("files")

        if not isinstance(extension_id, str) or not _EXTENSION_ID_PATTERN.fullmatch(extension_id):
            raise PluginInstallError(f"Extension ownership manifest has an invalid ID: {source}")
        if expected_extension_id is not None and extension_id != expected_extension_id:
            raise PluginInstallError(f"Extension manifest identity mismatch: {source}")
        if not isinstance(plugin_version, str) or not plugin_version:
            raise PluginInstallError(f"Extension ownership manifest has no plugin version: {source}")
        if not isinstance(raw_files, dict) or not raw_files:
            raise PluginInstallError(f"Extension ownership manifest has no file map: {source}")

        files: list[tuple[str, str]] = []
        for name, digest in raw_files.items():
            _validate_extension_filename(name, source)
            if not isinstance(digest, str) or not _SHA256_PATTERN.fullmatch(digest):
                raise PluginInstallError(
                    f"Extension ownership manifest has an invalid hash for {name!r}: {source}"
                )
            files.append((name, digest))

        return cls(extension_id, plugin_version, tuple(sorted(files)))

    @property
    def file_hashes(self) -> dict[str, str]:
        return dict(self.files)

    def to_payload(self) -> dict[str, object]:
        return {
            "schema": 1,
            "state": "installed",
            "extension_id": self.extension_id,
            "plugin_version": self.plugin_version,
            "files": self.file_hashes,
        }


def _required_string(payload: dict, key: str, description: str) -> str:
    value = payload.get(key)
    if not isinstance(value, str) or not value:
        raise PluginInstallError(f"{description} has an invalid {key!r} field.")
    return value


def _safe_basename(payload: dict, key: str, description: str) -> str:
    value = _required_string(payload, key, description)
    if (
        value in {".", ".."}
        or Path(value).name != value
        or "/" in value
        or "\\" in value
    ):
        raise PluginInstallError(f"{description} contains an unsafe {key!r} path.")
    return value


def _required_hash(payload: dict, key: str, description: str) -> str:
    value = _required_string(payload, key, description)
    if not _SHA256_PATTERN.fullmatch(value):
        raise PluginInstallError(f"{description} has an invalid {key!r} digest.")
    return value


def _validate_extension_filename(name: object, source: Path) -> str:
    if (
        not isinstance(name, str)
        or not name
        or name in {".", ".."}
        or Path(name).name != name
        or "/" in name
        or "\\" in name
        or name.startswith(".")
    ):
        raise PluginInstallError(
            f"Extension ownership manifest contains an unsafe filename {name!r}: {source}"
        )
    return name


def _read_json_object(path: Path, description: str) -> dict:
    try:
        payload = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise PluginInstallError(f"Cannot read {description} at {path}: {exc}") from exc
    if not isinstance(payload, dict):
        raise PluginInstallError(f"Invalid {description} at {path}: expected a JSON object.")
    return payload


def _read_kua_manifest(install_dir: Path) -> KuaInstallManifest | None:
    path = install_dir / modloader.MANIFEST_NAME
    if path.is_symlink():
        raise PluginInstallError(f"Refusing to read a symlinked KUA manifest: {path}")
    if not path.exists():
        return None
    if not path.is_file():
        raise PluginInstallError(f"KUA installation manifest is not a regular file: {path}")
    return KuaInstallManifest.from_payload(
        _read_json_object(path, "KUA installation manifest")
    )


def _verify_kua_manifest(install_dir: Path, manifest: KuaInstallManifest) -> None:
    for record in manifest.modules:
        target = install_dir / record.target
        backup = install_dir / record.backup

        if target.is_symlink() or not target.is_file():
            raise PluginInstallError(f"Installed KUA proxy is missing or unsafe: {target}")
        if modloader.sha256(target) != record.proxy_sha256:
            raise PluginInstallError(f"Installed KUA proxy is missing or modified: {target}")

        if backup.is_symlink() or not backup.is_file():
            raise PluginInstallError(f"Original KiCad KIFACE backup is missing or unsafe: {backup}")
        if modloader.sha256(backup) != record.original_sha256:
            raise PluginInstallError(f"Original KiCad KIFACE backup is missing or modified: {backup}")


def _verify_requested_modules(
    manifest: KuaInstallManifest,
    requested_modules: Sequence[str],
    requested_suffix: str,
) -> None:
    installed = {record.module for record in manifest.modules}
    requested = set(requested_modules)
    if installed != requested:
        raise PluginInstallError(
            "The requested KIFACE module set differs from the managed installation; "
            "restore KUA before changing the module set."
        )
    if manifest.suffix != requested_suffix:
        raise PluginInstallError(
            "The requested KIFACE suffix differs from the managed installation; "
            "restore KUA before changing the target platform or binary format."
        )


def get_installation_info(install_dir: os.PathLike[str] | str) -> dict[str, object]:
    """Return verified KUA installation state and its recorded version."""
    directory = Path(install_dir).expanduser().resolve()
    manifest = _read_kua_manifest(directory)
    if manifest is None:
        return {
            "installed": False,
            "version": None,
            "install_dir": str(directory),
        }

    _verify_kua_manifest(directory, manifest)
    return {
        "installed": True,
        "version": manifest.kua_version,
        "install_dir": str(directory),
        "modules": [record.module for record in manifest.modules],
    }


def installation_needs_update(
    install_dir: Path,
    requested_version: str,
    bundle: PluginBundle,
    modules: Sequence[str],
    suffix: str,
) -> tuple[bool, bool]:
    """Return whether KUA proxies and/or this plugin's extensions need changes."""
    installed = _read_kua_manifest(install_dir)
    if installed is None:
        update_kua = True
    else:
        _verify_kua_manifest(install_dir, installed)
        _verify_requested_modules(installed, modules, suffix)
        current_version = (
            NumericVersion.parse(installed.kua_version)
            if installed.kua_version is not None
            else None
        )
        update_kua = current_version is None or current_version < NumericVersion.parse(
            requested_version
        )

    update_extensions = not extensions_are_current(
        install_dir / _EXTENSION_DIRECTORY,
        bundle,
    )
    return update_kua, update_extensions


def _update_kua_installation(
    install_dir: Path,
    proxy_dir: Path,
    modules: Sequence[str],
    suffix: str,
    kua_version: str,
) -> KuaInstallManifest:
    current = _read_kua_manifest(install_dir)
    if current is None:
        raise PluginInstallError("Cannot update KUA because no managed installation exists.")

    _verify_kua_manifest(install_dir, current)
    old_records = current.modules_by_name
    if set(old_records) != set(modules):
        raise PluginInstallError(
            "The requested KIFACE module set differs from the installed set; "
            "restore KUA before changing the module set."
        )

    snapshots: dict[Path, Path] = {}
    staged_files: list[tuple[Path, Path]] = []
    updated_records: list[KuaModuleRecord] = []

    with tempfile.TemporaryDirectory(
        prefix=".kua-proxy-update-",
        dir=install_dir,
    ) as temporary_name:
        temporary_dir = Path(temporary_name)

        try:
            for module in modules:
                previous = old_records[module]
                target_name = f"{module}{suffix}"
                target = install_dir / target_name
                backup = install_dir / previous.backup
                source = proxy_dir / target_name

                if previous.target != target_name or backup.is_symlink() or not backup.is_file():
                    raise PluginInstallError(
                        f"Expected preserved original backup for {module} at {backup}."
                    )
                if source.is_symlink() or not source.is_file():
                    raise PluginInstallError(f"Expected replacement proxy for {module} at {source}.")
                if target.is_symlink() or not target.is_file():
                    raise PluginInstallError(f"Installed KUA proxy is missing or unsafe: {target}")

                replacement_hash = modloader.sha256(source)
                updated_records.append(
                    replace(
                        previous,
                        target=target_name,
                        proxy_source=str(source.resolve()),
                        proxy_sha256=replacement_hash,
                    )
                )

                snapshot = temporary_dir / f"previous-{target_name}"
                shutil.copy2(target, snapshot)
                snapshots[target] = snapshot

                if modloader.sha256(target) != replacement_hash:
                    staged = temporary_dir / f"replacement-{target_name}"
                    shutil.copy2(source, staged)
                    staged_files.append((staged, target))

            for staged, target in staged_files:
                os.replace(staged, target)

            for record in updated_records:
                target = install_dir / record.target
                if modloader.sha256(target) != record.proxy_sha256:
                    raise PluginInstallError(
                        f"Updated KUA proxy failed hash verification: {target}"
                    )

            updated = KuaInstallManifest(
                schema=max(2, current.schema),
                suffix=suffix,
                modules=tuple(updated_records),
                kua_version=kua_version,
            )
            modloader.write_json_atomic(
                install_dir / modloader.MANIFEST_NAME,
                updated.to_payload(),
            )
            return updated
        except Exception:
            for target, snapshot in snapshots.items():
                if snapshot.is_file():
                    modloader.atomic_copy(snapshot, target)
            raise


def _extension_manifest_path(extension_dir: Path, extension_id: str) -> Path:
    return extension_dir / f"{_EXTENSION_MANIFEST_PREFIX}{extension_id}.json"


def _read_extension_manifest(
    extension_dir: Path,
    extension_id: str,
) -> ExtensionOwnershipManifest | None:
    path = _extension_manifest_path(extension_dir, extension_id)
    if path.is_symlink():
        raise PluginInstallError(f"Refusing to read a symlinked extension manifest: {path}")
    if not path.exists():
        return None
    if not path.is_file():
        raise PluginInstallError(f"Extension manifest is not a regular file: {path}")

    return ExtensionOwnershipManifest.from_payload(
        _read_json_object(path, f"extension manifest for {extension_id}"),
        expected_extension_id=extension_id,
        source=path,
    )


def _read_other_extension_manifests(
    extension_dir: Path,
    current_extension_id: str,
) -> tuple[ExtensionOwnershipManifest, ...]:
    manifests: list[ExtensionOwnershipManifest] = []
    current_path = _extension_manifest_path(extension_dir, current_extension_id)

    for path in sorted(extension_dir.glob(f"{_EXTENSION_MANIFEST_PREFIX}*.json")):
        if path == current_path:
            continue
        if path.is_symlink() or not path.is_file():
            raise PluginInstallError(f"Other plugin ownership record is unsafe: {path}")
        payload = _read_json_object(path, "other plugin extension manifest")
        manifest = ExtensionOwnershipManifest.from_payload(payload, source=path)
        expected_name = f"{_EXTENSION_MANIFEST_PREFIX}{manifest.extension_id}.json"
        if path.name != expected_name:
            raise PluginInstallError(
                f"Extension ownership filename does not match its ID: {path}"
            )
        manifests.append(manifest)

    return tuple(manifests)


def ensure_no_other_extension_owners(
    extension_dir: Path,
    current_extension_id: str,
) -> None:
    """Refuse KUA removal while any other plugin ownership record remains."""
    others = _read_other_extension_manifests(extension_dir, current_extension_id)
    if others:
        names = ", ".join(sorted(manifest.extension_id for manifest in others))
        raise PluginInstallError(
            f"Cannot uninstall KUA while other plugin extension manifests remain: {names}"
        )


def _check_extension_ownership(
    extension_dir: Path,
    bundle: PluginBundle,
    old_manifest: ExtensionOwnershipManifest | None,
) -> None:
    old_files = old_manifest.file_hashes if old_manifest else {}
    desired_names = set(bundle.module_sources)

    for name, expected_hash in old_files.items():
        path = extension_dir / name
        if path.is_symlink():
            raise PluginInstallError(f"Refusing to manage a symlinked extension module: {path}")
        if path.exists() and (
            not path.is_file() or modloader.sha256(path) != expected_hash
        ):
            raise PluginInstallError(
                f"Refusing to overwrite a modified plugin-owned extension: {path}"
            )

    for other in _read_other_extension_manifests(extension_dir, bundle.extension_id):
        conflicts = desired_names.intersection(other.file_hashes)
        if conflicts:
            raise PluginInstallError(
                f"Extension filename is already managed by {other.extension_id}: "
                + ", ".join(sorted(conflicts))
            )

    for name in desired_names:
        target = extension_dir / name
        if target.is_symlink():
            raise PluginInstallError(f"Refusing to replace a symlinked extension module: {target}")
        if target.exists() and name not in old_files:
            raise PluginInstallError(
                f"Refusing to overwrite an extension not owned by {bundle.extension_id}: {target}"
            )


def extensions_are_current(extension_dir: Path, bundle: PluginBundle) -> bool:
    """Check plugin version, ownership hashes, and deployed native file hashes."""
    manifest = _read_extension_manifest(extension_dir, bundle.extension_id)
    if manifest is None:
        return False

    _check_extension_ownership(extension_dir, bundle, manifest)
    expected_hashes = {
        name: modloader.sha256(source)
        for name, source in bundle.module_sources.items()
    }
    if manifest.plugin_version != bundle.version or manifest.file_hashes != expected_hashes:
        return False

    return all(
        (extension_dir / name).is_file()
        and not (extension_dir / name).is_symlink()
        and modloader.sha256(extension_dir / name) == digest
        for name, digest in expected_hashes.items()
    )


def install_extension_modules(
    extension_dir: Path,
    bundle: PluginBundle,
) -> ExtensionOwnershipManifest:
    """Atomically deploy one plugin's native files with ownership verification."""
    extension_dir.mkdir(parents=True, exist_ok=True)
    old_manifest = _read_extension_manifest(extension_dir, bundle.extension_id)
    _check_extension_ownership(extension_dir, bundle, old_manifest)

    old_files = old_manifest.file_hashes if old_manifest else {}
    new_hashes = {
        name: modloader.sha256(source)
        for name, source in bundle.module_sources.items()
    }
    affected_names = set(old_files) | set(new_hashes)

    with tempfile.TemporaryDirectory(
        prefix=f".{bundle.extension_id}-extensions-",
        dir=extension_dir,
    ) as temporary_name:
        temporary_dir = Path(temporary_name)
        snapshots: dict[str, Path] = {}
        staged_files: list[tuple[Path, Path]] = []

        try:
            for name in affected_names:
                target = extension_dir / name
                if target.is_file():
                    snapshot = temporary_dir / f"snapshot-{name}"
                    shutil.copy2(target, snapshot)
                    snapshots[name] = snapshot

            for name, source in bundle.module_sources.items():
                staged = temporary_dir / f"staged-{name}"
                shutil.copy2(source, staged)
                staged_files.append((staged, extension_dir / name))

            for staged, target in staged_files:
                os.replace(staged, target)

            for stale_name in set(old_files) - set(new_hashes):
                (extension_dir / stale_name).unlink(missing_ok=True)

            for name, expected_hash in new_hashes.items():
                target = extension_dir / name
                if not target.is_file() or modloader.sha256(target) != expected_hash:
                    raise PluginInstallError(
                        f"Extension verification failed after install: {target}"
                    )

            manifest = ExtensionOwnershipManifest(
                extension_id=bundle.extension_id,
                plugin_version=bundle.version,
                files=tuple(sorted(new_hashes.items())),
            )
            modloader.write_json_atomic(
                _extension_manifest_path(extension_dir, bundle.extension_id),
                manifest.to_payload(),
            )
            return manifest
        except Exception:
            for name in affected_names:
                target = extension_dir / name
                snapshot = snapshots.get(name)
                if snapshot is not None and snapshot.is_file():
                    modloader.atomic_copy(snapshot, target)
                elif target.exists():
                    target.unlink()
            raise


def uninstall_extension_modules(
    extension_dir: Path,
    extension_id: str,
) -> dict[str, object]:
    """Remove only unmodified native files recorded as owned by extension_id."""
    manifest = _read_extension_manifest(extension_dir, extension_id)
    if manifest is None:
        return {"state": "not-installed", "extension_id": extension_id}

    files = manifest.file_hashes
    for name, expected_hash in files.items():
        target = extension_dir / name
        if target.is_symlink():
            raise PluginInstallError(f"Refusing to remove a symlinked extension module: {target}")
        if target.exists() and (
            not target.is_file() or modloader.sha256(target) != expected_hash
        ):
            raise PluginInstallError(
                f"Refusing to remove a modified plugin-owned extension: {target}"
            )

    with tempfile.TemporaryDirectory(
        prefix=f".{extension_id}-uninstall-",
        dir=extension_dir,
    ) as temporary_name:
        temporary_dir = Path(temporary_name)
        snapshots: dict[str, Path] = {}

        try:
            for name in files:
                target = extension_dir / name
                if target.is_file():
                    snapshot = temporary_dir / f"snapshot-{name}"
                    shutil.copy2(target, snapshot)
                    snapshots[name] = snapshot

            for name in files:
                (extension_dir / name).unlink(missing_ok=True)
            _extension_manifest_path(extension_dir, extension_id).unlink()
        except Exception:
            for name, snapshot in snapshots.items():
                if snapshot.is_file():
                    modloader.atomic_copy(snapshot, extension_dir / name)
            raise

    return {
        "state": "uninstalled",
        "extension_id": extension_id,
        "removed": sorted(files),
    }


def install_plugin_now(
    *,
    install_dir: os.PathLike[str] | str,
    proxy_dir: os.PathLike[str] | str,
    kua_version: str,
    plugin_manifest: os.PathLike[str] | str,
    modules: Sequence[str] = ("_eeschema", "_pcbnew"),
    suffix: str | None = None,
) -> dict[str, object]:
    """Install or upgrade KUA and deploy the plugin's native extension files.

    This synchronous operation is intended for a detached worker or an offline
    installer. Every KiCad process that can load the target KIFACE files must
    already have exited. A live IPC add-on should use schedule_plugin_install.
    """
    bundle = load_plugin_bundle(plugin_manifest, require_module_files=True)
    requested_version = NumericVersion.parse(kua_version)
    install_path = Path(install_dir).expanduser().resolve()
    proxy_path = Path(proxy_dir).expanduser().resolve()
    requested_modules = validate_kiface_modules(tuple(modules))
    module_suffix = validate_kiface_suffix(suffix)

    current = _read_kua_manifest(install_path)
    if current is None:
        initial_payload = modloader.install(
            install_path,
            proxy_path,
            requested_modules,
            module_suffix,
        )
        initial_payload["schema"] = max(2, int(initial_payload.get("schema", 1)))
        initial_payload["kua_version"] = kua_version
        modloader.write_json_atomic(
            install_path / modloader.MANIFEST_NAME,
            initial_payload,
        )
        installed = _read_kua_manifest(install_path)
        if installed is None:
            raise PluginInstallError("KUA install completed without an installation manifest.")
        kua_action = "installed"
    else:
        _verify_kua_manifest(install_path, current)
        _verify_requested_modules(current, requested_modules, module_suffix)
        current_version = (
            NumericVersion.parse(current.kua_version)
            if current.kua_version is not None
            else None
        )

        if current_version is None or current_version < requested_version:
            installed = _update_kua_installation(
                install_path,
                proxy_path,
                requested_modules,
                module_suffix,
                kua_version,
            )
            kua_action = "updated"
        else:
            installed = current
            kua_action = "kept-newer" if current_version > requested_version else "current"

    extension_dir = install_path / _EXTENSION_DIRECTORY
    extension_manifest = install_extension_modules(extension_dir, bundle)

    return {
        "state": "installed",
        "kua_action": kua_action,
        "kua_version": installed.kua_version,
        "extension_id": bundle.extension_id,
        "plugin_version": bundle.version,
        "extension_dir": str(extension_dir),
        "extensions": sorted(extension_manifest.file_hashes),
    }


def uninstall_plugin(
    install_dir: os.PathLike[str] | str,
    extension_id: str,
    *,
    uninstall_kua: bool,
) -> dict[str, object]:
    """Remove one plugin's owned files and optionally restore original KIFACE modules."""
    extension_dir = Path(install_dir).expanduser().resolve() / _EXTENSION_DIRECTORY

    if uninstall_kua:
        ensure_no_other_extension_owners(extension_dir, extension_id)
        kua_manifest = _read_kua_manifest(Path(install_dir).expanduser().resolve())
        if kua_manifest is None:
            raise PluginInstallError("Cannot uninstall KUA because no managed installation exists.")
        _verify_kua_manifest(Path(install_dir).expanduser().resolve(), kua_manifest)

    result = uninstall_extension_modules(extension_dir, extension_id)
    if uninstall_kua:
        result["kua"] = modloader.uninstall(Path(install_dir).expanduser().resolve())
    return result


def has_extension_installation(
    extension_dir: Path,
    extension_id: str,
) -> bool:
    """Return whether a valid ownership manifest exists for one extension ID."""
    return _read_extension_manifest(extension_dir, extension_id) is not None

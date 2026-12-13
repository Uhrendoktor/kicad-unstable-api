"""Safe install/uninstall orchestration for KUA-backed IPC Python plugins.

The public entry point is schedule_plugin_install. It snapshots the plugin's
native files, verifies the supplied KiCad PIDs, and starts a detached helper.
The helper waits for all supplied hosts to exit before touching KIFACE modules
or the native extension directory.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import ctypes
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Mapping, Sequence

try:
    from . import modloader as _modloader
    from .manifest import PluginManifestError, read_plugin_manifest
except ImportError:  # Running the detached helper as a script.
    from kicad_unstable_api import modloader as _modloader
    from kicad_unstable_api.manifest import PluginManifestError, read_plugin_manifest


_EXTENSION_DIRECTORY = Path("kicad-unstable-api") / "extensions"
_PLUGIN_MANIFEST_PREFIX = ".kua-plugin-"
_EXTENSION_ID_PATTERN = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}")
_VERSION_PATTERN = re.compile(r"v?\d+(?:\.\d+)*")
_KICAD_PROCESS_NAMES = {
    "kicad", "kicad.exe", "kicad-nightly", "kicad-nightly.exe",
    "eeschema", "eeschema.exe", "pcbnew", "pcbnew.exe",
}


class PluginInstallError(RuntimeError):
    """Raised when a plugin installation cannot be performed safely."""


@dataclass(frozen=True)
class PluginInstallSchedule:
    """Result of asking the running plugin to arrange an install or update."""

    scheduled: bool
    helper_pid: int | None = None
    reason: str = ""


def _version_key(version: str) -> tuple[int, ...]:
    value = str(version).strip()
    if not _VERSION_PATTERN.fullmatch(value):
        raise PluginInstallError(
            f"Unsupported KUA version {version!r}; use a dotted numeric version such as 0.1.0."
        )
    parts = [int(part) for part in value.lstrip("v").split(".")]
    while len(parts) > 1 and parts[-1] == 0:
        parts.pop()
    return tuple(parts)


def _validate_extension_id(extension_id: str) -> str:
    if not _EXTENSION_ID_PATTERN.fullmatch(extension_id):
        raise PluginInstallError(
            "extension_id must contain only letters, digits, dots, underscores or hyphens."
        )
    return extension_id


def _extension_suffix() -> str:
    if os.name == "nt":
        return ".dll"
    if sys.platform == "darwin":
        return ".dylib"
    return ".so"


def _normalize_extension_modules(
    extension_modules: Mapping[str, os.PathLike[str] | str] | Iterable[os.PathLike[str] | str],
) -> dict[str, Path]:
    if isinstance(extension_modules, Mapping):
        pairs = extension_modules.items()
    else:
        pairs = ((Path(value).name, value) for value in extension_modules)

    normalized: dict[str, Path] = {}
    expected_suffix = _extension_suffix()
    for raw_name, raw_source in pairs:
        name = str(raw_name)
        source = Path(raw_source).expanduser().resolve()
        if (
            not name
            or name in {".", ".."}
            or Path(name).name != name
            or "/" in name
            or "\\" in name
            or name.startswith(".")
        ):
            raise PluginInstallError(f"Invalid extension module filename: {name!r}")
        if Path(name).suffix != expected_suffix:
            raise PluginInstallError(
                f"Extension {name!r} must use the platform module suffix {expected_suffix}."
            )
        if name in normalized:
            raise PluginInstallError(f"Duplicate extension module filename: {name}")
        if not source.is_file():
            raise PluginInstallError(f"Extension module does not exist: {source}")
        normalized[name] = source

    if not normalized:
        raise PluginInstallError("At least one native extension module is required.")
    return normalized

def _load_plugin_bundle(
    manifest_path: os.PathLike[str] | str,
    *,
    require_modules: bool = True,
) -> tuple[str, str, dict[str, Path]]:
    """Resolve deployment identity, version and native files from one manifest."""
    try:
        manifest = read_plugin_manifest(
            manifest_path, require_module_files=require_modules
        )
    except PluginManifestError as exc:
        raise PluginInstallError(str(exc)) from exc

    extension_id = _validate_extension_id(manifest.extension_id)
    desired = (
        _normalize_extension_modules(manifest.extension_modules)
        if require_modules else {}
    )
    return extension_id, manifest.plugin_version, desired



def _plugin_manifest_path(extension_dir: Path, extension_id: str) -> Path:
    return extension_dir / f"{_PLUGIN_MANIFEST_PREFIX}{extension_id}.json"


def _read_json(path: Path, description: str) -> dict:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise PluginInstallError(f"Cannot read {description} at {path}: {exc}") from exc
    if not isinstance(value, dict):
        raise PluginInstallError(f"Invalid {description} at {path}: expected a JSON object.")
    return value


def _write_json_atomic(path: Path, value: dict) -> None:
    _modloader._write_json_atomic(path, value)


def _read_kua_manifest(install_dir: Path) -> dict | None:
    path = install_dir / _modloader.MANIFEST_NAME
    if not path.exists():
        return None
    manifest = _read_json(path, "KUA installation manifest")
    if manifest.get("state") != "installed":
        raise PluginInstallError(f"KUA installation manifest is not installed: {path}")
    if not isinstance(manifest.get("modules"), list) or not manifest["modules"]:
        raise PluginInstallError(f"KUA installation manifest has no module records: {path}")
    return manifest


def _verify_kua_manifest(install_dir: Path, manifest: dict) -> None:
    for item in manifest["modules"]:
        target_name = item.get("target")
        backup_name = item.get("backup")
        if (
            not isinstance(target_name, str)
            or Path(target_name).name != target_name
            or not isinstance(backup_name, str)
            or Path(backup_name).name != backup_name
        ):
            raise PluginInstallError("KUA manifest contains an unsafe module or backup path.")
        target = install_dir / target_name
        backup = install_dir / backup_name
        if not target.is_file() or _modloader.sha256(target) != item.get("proxy_sha256"):
            raise PluginInstallError(f"Installed KUA proxy is missing or modified: {target}")
        if not backup.is_file() or _modloader.sha256(backup) != item.get("original_sha256"):
            raise PluginInstallError(f"Original KiCad KIFACE backup is missing or modified: {backup}")


def _verify_requested_modules(manifest: dict, modules: Sequence[str]) -> None:
    installed = {item.get("module") for item in manifest.get("modules", [])}
    requested = set(modules)
    if installed != requested:
        raise PluginInstallError(
            "The requested KIFACE module set differs from the managed installation; "
            "restore KUA before changing the module set."
        )


def get_installation_info(install_dir: os.PathLike[str] | str) -> dict:
    """Return verified KUA installation state and its recorded KUA version."""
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
        "version": manifest.get("kua_version"),
        "install_dir": str(directory),
        "modules": [item.get("module") for item in manifest["modules"]],
    }


def _update_kua_installation(
    install_dir: Path,
    proxy_dir: Path,
    modules: Sequence[str],
    suffix: str,
    kua_version: str,
) -> dict:
    """Replace a verified installed proxy set while preserving original backups."""
    manifest = _read_kua_manifest(install_dir)
    if manifest is None:
        raise PluginInstallError("Cannot update KUA because no managed installation exists.")
    _verify_kua_manifest(install_dir, manifest)

    old_records = {item.get("module"): item for item in manifest["modules"]}
    if set(old_records) != set(modules):
        raise PluginInstallError(
            "The requested KIFACE module set differs from the installed set; "
            "restore KUA before changing the managed module set."
        )

    staged_records: list[dict] = []
    staged_files: list[tuple[Path, Path]] = []
    rollback_files: list[tuple[Path, Path]] = []
    with tempfile.TemporaryDirectory(prefix=".kua-proxy-update-", dir=install_dir) as temporary_dir:
        temporary_root = Path(temporary_dir)
        try:
            for module in modules:
                old = old_records[module]
                target_name = f"{module}{suffix}"
                target = install_dir / target_name
                backup = install_dir / old["backup"]
                source = proxy_dir / target_name
                if old.get("target") != target_name or not backup.is_file() or not source.is_file():
                    raise PluginInstallError(
                        f"Expected replacement proxy for {module} at {source}."
                    )
                replacement_hash = _modloader.sha256(source)
                record = dict(old)
                record["target"] = target_name
                record["proxy_source"] = str(source.resolve())
                record["proxy_sha256"] = replacement_hash
                staged_records.append(record)

                rollback = temporary_root / f"old-{target_name}"
                shutil.copy2(target, rollback)
                rollback_files.append((rollback, target))

                if _modloader.sha256(target) != replacement_hash:
                    staged = temporary_root / f"new-{target_name}"
                    shutil.copy2(source, staged)
                    staged_files.append((staged, target))

            for staged, target in staged_files:
                os.replace(staged, target)

            for record in staged_records:
                target = install_dir / record["target"]
                if _modloader.sha256(target) != record["proxy_sha256"]:
                    raise PluginInstallError(f"Updated KUA proxy failed hash verification: {target}")

            updated = dict(manifest)
            updated["schema"] = max(2, int(updated.get("schema", 1)))
            updated["kua_version"] = kua_version
            updated["modules"] = staged_records
            _write_json_atomic(install_dir / _modloader.MANIFEST_NAME, updated)
            return updated
        except Exception:
            for rollback, target in rollback_files:
                if rollback.is_file():
                    _modloader._atomic_copy(rollback, target)
            raise


def _read_plugin_extension_manifest(extension_dir: Path, extension_id: str) -> dict | None:
    path = _plugin_manifest_path(extension_dir, extension_id)
    if not path.exists():
        return None
    manifest = _read_json(path, f"extension manifest for {extension_id}")
    if manifest.get("extension_id", manifest.get("plugin_id")) != extension_id or manifest.get("state") != "installed":
        raise PluginInstallError(f"Extension manifest identity/state mismatch: {path}")
    files = manifest.get("files")
    if not isinstance(files, dict):
        raise PluginInstallError(f"Extension manifest has no file map: {path}")
    for name in files:
        if not isinstance(name, str) or Path(name).name != name or name.startswith("."):
            raise PluginInstallError(f"Extension manifest contains an unsafe path: {name!r}")
    return manifest


def _check_extension_ownership(
    extension_dir: Path,
    extension_id: str,
    desired_names: set[str],
    old_manifest: dict | None,
) -> None:
    old_files = old_manifest.get("files", {}) if old_manifest else {}
    for name in old_files:
        path = extension_dir / name
        if path.is_symlink():
            raise PluginInstallError(f"Refusing to manage a symlinked extension module: {path}")
        if path.exists() and (
            not path.is_file() or _modloader.sha256(path) != old_files[name]
        ):
            raise PluginInstallError(f"Refusing to overwrite a modified plugin-owned extension: {path}")

    for other_manifest_path in extension_dir.glob(f"{_PLUGIN_MANIFEST_PREFIX}*.json"):
        if other_manifest_path == _plugin_manifest_path(extension_dir, extension_id):
            continue
        other = _read_json(other_manifest_path, "other plugin extension manifest")
        other_files = other.get("files", {})
        conflicts = desired_names.intersection(other_files if isinstance(other_files, dict) else {})
        if conflicts:
            raise PluginInstallError(
                f"Extension filename is already managed by {other.get('extension_id')}: "
                + ", ".join(sorted(conflicts))
            )

    for name in desired_names:
        target = extension_dir / name
        if target.is_symlink():
            raise PluginInstallError(f"Refusing to replace a symlinked extension module: {target}")
        if target.exists() and name not in old_files:
            raise PluginInstallError(
                f"Refusing to overwrite an extension not owned by {extension_id}: {target}"
            )


def _extensions_are_current(
    extension_dir: Path,
    extension_id: str,
    plugin_version: str,
    desired: Mapping[str, Path],
) -> bool:
    manifest = _read_plugin_extension_manifest(extension_dir, extension_id)
    if manifest is None:
        return False
    _check_extension_ownership(extension_dir, extension_id, set(desired), manifest)
    expected_hashes = {name: _modloader.sha256(source) for name, source in desired.items()}
    if manifest.get("plugin_version") != plugin_version or manifest.get("files") != expected_hashes:
        return False
    return all(
        (extension_dir / name).is_file()
        and _modloader.sha256(extension_dir / name) == digest
        for name, digest in expected_hashes.items()
    )


def _install_extension_modules(
    extension_dir: Path,
    extension_id: str,
    plugin_version: str,
    staged_modules: Mapping[str, Path],
) -> dict:
    extension_dir.mkdir(parents=True, exist_ok=True)
    old_manifest = _read_plugin_extension_manifest(extension_dir, extension_id)
    desired_names = set(staged_modules)
    _check_extension_ownership(extension_dir, extension_id, desired_names, old_manifest)
    old_files = old_manifest.get("files", {}) if old_manifest else {}
    new_hashes = {name: _modloader.sha256(source) for name, source in staged_modules.items()}
    affected_names = set(old_files).union(desired_names)

    with tempfile.TemporaryDirectory(prefix=f".{extension_id}-extensions-", dir=extension_dir) as temp:
        temp_dir = Path(temp)
        snapshots: dict[str, Path] = {}
        staged: list[tuple[Path, Path]] = []
        try:
            for name in affected_names:
                target = extension_dir / name
                if target.is_file():
                    snapshot = temp_dir / f"snapshot-{name}"
                    shutil.copy2(target, snapshot)
                    snapshots[name] = snapshot

            for name, source in staged_modules.items():
                target = extension_dir / name
                staged_path = temp_dir / f"staged-{name}"
                shutil.copy2(source, staged_path)
                staged.append((staged_path, target))

            for staged_path, target in staged:
                os.replace(staged_path, target)

            for stale_name in set(old_files) - desired_names:
                (extension_dir / stale_name).unlink(missing_ok=True)

            for name, digest in new_hashes.items():
                target = extension_dir / name
                if not target.is_file() or _modloader.sha256(target) != digest:
                    raise PluginInstallError(f"Extension verification failed after install: {target}")

            manifest = {
                "schema": 1,
                "state": "installed",
                "extension_id": extension_id,
                "plugin_version": plugin_version,
                "files": new_hashes,
            }
            _write_json_atomic(_plugin_manifest_path(extension_dir, extension_id), manifest)
            return manifest
        except Exception:
            for name in affected_names:
                target = extension_dir / name
                snapshot = snapshots.get(name)
                if snapshot and snapshot.is_file():
                    _modloader._atomic_copy(snapshot, target)
                elif target.exists():
                    target.unlink()
            raise


def _uninstall_extension_modules(extension_dir: Path, extension_id: str) -> dict:
    manifest = _read_plugin_extension_manifest(extension_dir, extension_id)
    if manifest is None:
        return {"state": "not-installed", "extension_id": extension_id}

    files = manifest["files"]
    for name, expected_hash in files.items():
        target = extension_dir / name
        if target.is_symlink():
            raise PluginInstallError(f"Refusing to remove a symlinked extension module: {target}")
        if target.exists() and (
            not target.is_file() or _modloader.sha256(target) != expected_hash
        ):
            raise PluginInstallError(f"Refusing to remove a modified plugin-owned extension: {target}")

    with tempfile.TemporaryDirectory(prefix=f".{extension_id}-uninstall-", dir=extension_dir) as temp:
        temp_dir = Path(temp)
        snapshots: dict[str, Path] = {}
        try:
            for name in files:
                target = extension_dir / name
                if target.is_file():
                    snapshot = temp_dir / f"snapshot-{name}"
                    shutil.copy2(target, snapshot)
                    snapshots[name] = snapshot
            for name in files:
                (extension_dir / name).unlink(missing_ok=True)
            _plugin_manifest_path(extension_dir, extension_id).unlink()
        except Exception:
            for name, snapshot in snapshots.items():
                if snapshot.is_file():
                    _modloader._atomic_copy(snapshot, extension_dir / name)
            raise

    return {"state": "uninstalled", "extension_id": extension_id, "removed": sorted(files)}


def install_plugin_now(
    *,
    install_dir: os.PathLike[str] | str,
    proxy_dir: os.PathLike[str] | str,
    kua_version: str,
    plugin_manifest: os.PathLike[str] | str,
    modules: Sequence[str] = ("_eeschema", "_pcbnew"),
    suffix: str | None = None,
) -> dict:
    """Install/update KUA and this plugin's native modules after KiCad has exited.

    This is the synchronous worker operation. IPC add-ons should normally call
    schedule_plugin_install instead.
    """
    extension_id, plugin_version, desired_extensions = _load_plugin_bundle(plugin_manifest)
    _version_key(kua_version)
    install_path = Path(install_dir).expanduser().resolve()
    proxy_path = Path(proxy_dir).expanduser().resolve()
    module_suffix = suffix or (".dll" if os.name == "nt" else ".kiface")
    extension_dir = install_path / _EXTENSION_DIRECTORY

    current_manifest = _read_kua_manifest(install_path)
    if current_manifest is None:
        result_manifest = _modloader.install(install_path, proxy_path, modules, module_suffix)
        result_manifest["schema"] = max(2, int(result_manifest.get("schema", 1)))
        result_manifest["kua_version"] = kua_version
        _write_json_atomic(install_path / _modloader.MANIFEST_NAME, result_manifest)
        core_action = "installed"
    else:
        _verify_kua_manifest(install_path, current_manifest)
        _verify_requested_modules(current_manifest, modules)
        current_version = current_manifest.get("kua_version")
        if current_version is None or _version_key(current_version) < _version_key(kua_version):
            result_manifest = _update_kua_installation(
                install_path, proxy_path, modules, module_suffix, kua_version
            )
            core_action = "updated"
        else:
            result_manifest = current_manifest
            core_action = (
                "kept-newer"
                if _version_key(current_version) > _version_key(kua_version)
                else "current"
            )

    extension_manifest = _install_extension_modules(
        extension_dir, extension_id, plugin_version, desired_extensions
    )
    return {
        "state": "installed",
        "kua_action": core_action,
        "kua_version": result_manifest.get("kua_version"),
        "extension_id": extension_id,
        "plugin_version": plugin_version,
        "extension_dir": str(extension_dir),
        "extensions": sorted(extension_manifest["files"]),
    }


def _normalize_host_pids(host_pids: int | Iterable[int]) -> list[int]:
    values = [host_pids] if isinstance(host_pids, int) else list(host_pids)
    result: list[int] = []
    for value in values:
        pid = int(value)
        if pid <= 0:
            raise PluginInstallError("KiCad host PIDs must be positive integers.")
        if pid not in result:
            result.append(pid)
    if not result:
        raise PluginInstallError("At least one KiCad host PID is required.")
    return result


def _process_executable(pid: int) -> Path:
    if pid <= 0:
        raise PluginInstallError("PID must be a positive integer.")
    if os.name == "nt":
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        query_limited = 0x1000
        kernel32.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
        kernel32.OpenProcess.restype = ctypes.c_void_p
        kernel32.QueryFullProcessImageNameW.argtypes = [
            ctypes.c_void_p, ctypes.c_uint32, ctypes.c_wchar_p,
            ctypes.POINTER(ctypes.c_uint32),
        ]
        kernel32.QueryFullProcessImageNameW.restype = ctypes.c_int
        kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
        handle = kernel32.OpenProcess(query_limited, 0, pid)
        if not handle:
            error = ctypes.get_last_error()
            raise PluginInstallError(f"Cannot inspect process {pid} (Windows error {error}).")
        try:
            buffer = ctypes.create_unicode_buffer(32768)
            size = ctypes.c_uint32(len(buffer))
            if not kernel32.QueryFullProcessImageNameW(handle, 0, buffer, ctypes.byref(size)):
                error = ctypes.get_last_error()
                raise PluginInstallError(
                    f"Cannot query executable for process {pid} (Windows error {error})."
                )
            return Path(buffer.value)
        finally:
            kernel32.CloseHandle(handle)

    if sys.platform == "darwin":
        result = subprocess.run(
            ["ps", "-p", str(pid), "-o", "comm="],
            check=False, capture_output=True, text=True,
        )
        if result.returncode != 0 or not result.stdout.strip():
            raise PluginInstallError(f"Process {pid} no longer exists.")
        return Path(result.stdout.strip())

    executable_link = Path(f"/proc/{pid}/exe")
    try:
        return executable_link.resolve(strict=True)
    except OSError as exc:
        raise PluginInstallError(f"Cannot inspect executable for process {pid}: {exc}") from exc


def verify_kicad_process(
    pid: int,
    expected_executable: os.PathLike[str] | str | None = None,
) -> Path:
    """Verify that PID belongs to KiCad (manager, Eeschema or PCB Editor)."""
    executable = _process_executable(int(pid))
    if executable.name.lower() not in _KICAD_PROCESS_NAMES:
        raise PluginInstallError(
            f"PID {pid} is {executable}, not a recognized KiCad process."
        )
    if expected_executable is not None:
        expected = os.path.normcase(str(Path(expected_executable).expanduser().resolve()))
        actual = os.path.normcase(str(executable.expanduser().resolve()))
        if expected != actual:
            raise PluginInstallError(
                f"PID {pid} executable mismatch: expected {expected}, found {actual}."
            )
    return executable


def _pid_is_alive(pid: int) -> bool:
    if os.name == "nt":
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel32.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
        kernel32.OpenProcess.restype = ctypes.c_void_p
        kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
        handle = kernel32.OpenProcess(0x1000, 0, pid)
        if handle:
            kernel32.CloseHandle(handle)
            return True
        return ctypes.get_last_error() != 87
    try:
        os.kill(pid, 0)
        return True
    except ProcessLookupError:
        return False
    except PermissionError:
        return True


def _wait_for_hosts(host_pids: Sequence[int], expected_executables: Mapping[str, str]) -> None:
    active: list[tuple[int, str | None]] = []
    for pid in host_pids:
        expected = expected_executables.get(str(pid))
        if not _pid_is_alive(pid):
            continue
        try:
            verify_kicad_process(pid, expected)
        except PluginInstallError:
            if not _pid_is_alive(pid):
                continue
            raise
        active.append((pid, expected))

    def wait_one(entry: tuple[int, str | None]) -> None:
        pid, expected = entry
        if _pid_is_alive(pid):
            try:
                verify_kicad_process(pid, expected)
            except PluginInstallError:
                if not _pid_is_alive(pid):
                    return
                raise
            _modloader.wait_for_process_exit(pid)

    if active:
        with concurrent.futures.ThreadPoolExecutor(max_workers=len(active)) as executor:
            futures = [executor.submit(wait_one, item) for item in active]
            for future in futures:
                future.result()


def _stage_request(
    request: dict,
    proxy_dir: Path | None,
    modules: Sequence[str],
    suffix: str,
    extension_modules: Mapping[str, Path] | None,
) -> Path:
    staging_root = Path(tempfile.mkdtemp(prefix="kua-plugin-request-"))
    try:
        payload = staging_root / "payload"
        payload.mkdir()
        if proxy_dir is not None:
            staged_proxy_dir = payload / "proxies"
            staged_proxy_dir.mkdir()
            for module in modules:
                source = proxy_dir / f"{module}{suffix}"
                if not source.is_file():
                    raise PluginInstallError(f"KUA proxy is missing: {source}")
                shutil.copy2(source, staged_proxy_dir / source.name)
            request["proxy_dir"] = str(staged_proxy_dir)
        if extension_modules is not None:
            staged_extensions = payload / "extensions"
            staged_extensions.mkdir()
            staged_map: dict[str, str] = {}
            for name, source in extension_modules.items():
                destination = staged_extensions / name
                shutil.copy2(source, destination)
                staged_map[name] = str(destination)
            staged_manifest = payload / "kua-plugin.toml"
            module_entries = ",\n".join(
                f"    {json.dumps('extensions/' + name)}" for name in sorted(staged_map)
            )
            staged_manifest.write_text(
                "[project]\n"
                'name = "kua-plugin-staged"\n'
                f"version = {json.dumps(request['plugin_version'])}\n\n"
                "[tool.kicad-unstable-api]\n"
                "manifest-version = 1\n"
                f"extension-id = {json.dumps(request['extension_id'])}\n"
                "extension-modules = [\n"
                f"{module_entries}\n"
                "]\n",
                encoding="utf-8",
            )
            request["plugin_manifest"] = str(staged_manifest)
        request["staging_root"] = str(staging_root)
        request_path = staging_root / "request.json"
        request_path.write_text(json.dumps(request, indent=2), encoding="utf-8")
        return request_path
    except Exception:
        shutil.rmtree(staging_root, ignore_errors=True)
        raise


def _spawn_helper(request_path: Path, log_path: Path | None) -> int:
    log_file = log_path or (Path.home() / ".kicad-unstable-api-plugin-installer.log")
    log_file.parent.mkdir(parents=True, exist_ok=True)
    stream = log_file.open("a", encoding="utf-8")
    package_root = str(Path(__file__).resolve().parents[1])
    environment = os.environ.copy()
    existing_pythonpath = environment.get("PYTHONPATH")
    environment["PYTHONPATH"] = (
        package_root if not existing_pythonpath
        else package_root + os.pathsep + existing_pythonpath
    )
    command = [sys.executable, str(Path(__file__).resolve()), "--request", str(request_path)]
    options = {
        "stdin": subprocess.DEVNULL,
        "stdout": stream,
        "stderr": subprocess.STDOUT,
        "close_fds": True,
        "env": environment,
    }
    if os.name == "nt":
        options["creationflags"] = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
    else:
        options["start_new_session"] = True
    try:
        process = subprocess.Popen(command, **options)
    except Exception:
        stream.close()
        shutil.rmtree(request_path.parent, ignore_errors=True)
        raise
    stream.close()
    return process.pid


def _prepare_host_expectations(
    host_pids: Sequence[int],
    expected_executables: Mapping[int, os.PathLike[str] | str] | None,
    verify_pids: bool,
) -> dict[str, str]:
    expected = {
        str(pid): str(Path(path).expanduser().resolve())
        for pid, path in (expected_executables or {}).items()
    }
    if verify_pids:
        for pid in host_pids:
            verify_kicad_process(pid, expected.get(str(pid)))
    return expected


def schedule_plugin_install(
    *,
    install_dir: os.PathLike[str] | str,
    proxy_dir: os.PathLike[str] | str,
    kua_version: str,
    plugin_manifest: os.PathLike[str] | str,
    host_pids: int | Iterable[int],
    modules: Sequence[str] = ("_eeschema", "_pcbnew"),
    suffix: str | None = None,
    expected_executables: Mapping[int, os.PathLike[str] | str] | None = None,
    restart_command: Sequence[str] | None = None,
    restart_cwd: os.PathLike[str] | str | None = None,
    log_path: os.PathLike[str] | str | None = None,
    verify_pids: bool = True,
) -> PluginInstallSchedule:
    """Arrange KUA install/update and plugin extension deployment from a live IPC add-on.

    The caller must pass every KiCad process that may have this installation's
    KIFACE modules loaded. After this function returns with scheduled=True,
    request a graceful KiCad exit through the IPC API. The detached helper waits
    for all supplied processes before replacing any loaded native module.
    """
    extension_id, plugin_version, desired_extensions = _load_plugin_bundle(plugin_manifest)
    _version_key(kua_version)
    pids = _normalize_host_pids(host_pids)
    expected = _prepare_host_expectations(pids, expected_executables, verify_pids)
    install_path = Path(install_dir).expanduser().resolve()
    proxy_path = Path(proxy_dir).expanduser().resolve()
    module_suffix = suffix or (".dll" if os.name == "nt" else ".kiface")
    extension_dir = install_path / _EXTENSION_DIRECTORY

    manifest = _read_kua_manifest(install_path)
    if manifest is None:
        needs_core = True
    else:
        _verify_kua_manifest(install_path, manifest)
        _verify_requested_modules(manifest, modules)
        installed_version = manifest.get("kua_version")
        needs_core = (
            installed_version is None
            or _version_key(installed_version) < _version_key(kua_version)
        )
    needs_extensions = not _extensions_are_current(
        extension_dir, extension_id, plugin_version, desired_extensions
    )
    if not needs_core and not needs_extensions:
        return PluginInstallSchedule(
            False, None, "KUA and this plugin's native modules are already up to date."
        )

    request = {
        "action": "install",
        "install_dir": str(install_path),
        "kua_version": kua_version,
        "extension_id": extension_id,
        "plugin_version": plugin_version,
        "modules": list(modules),
        "suffix": module_suffix,
        "host_pids": pids,
        "expected_executables": expected,
        "restart_command": [str(argument) for argument in restart_command] if restart_command else None,
        "restart_cwd": str(Path(restart_cwd).expanduser().resolve()) if restart_cwd else None,
    }
    request_path = _stage_request(
        request, proxy_path if needs_core else None, modules, module_suffix, desired_extensions
    )
    helper_pid = _spawn_helper(
        request_path, Path(log_path).expanduser().resolve() if log_path else None
    )
    return PluginInstallSchedule(True, helper_pid, "Install/update scheduled after KiCad exits.")


def schedule_plugin_uninstall(
    *,
    install_dir: os.PathLike[str] | str,
    plugin_manifest: os.PathLike[str] | str,
    host_pids: int | Iterable[int],
    uninstall_kua: bool = False,
    expected_executables: Mapping[int, os.PathLike[str] | str] | None = None,
    restart_command: Sequence[str] | None = None,
    restart_cwd: os.PathLike[str] | str | None = None,
    log_path: os.PathLike[str] | str | None = None,
    verify_pids: bool = True,
) -> PluginInstallSchedule:
    """Remove this plugin's native modules after KiCad exits.

    KUA itself is retained by default because other plugins may depend on it.
    Set uninstall_kua=True only when no other KUA-backed plugin needs it.
    """
    extension_id, _, _ = _load_plugin_bundle(plugin_manifest, require_modules=False)
    pids = _normalize_host_pids(host_pids)
    expected = _prepare_host_expectations(pids, expected_executables, verify_pids)
    install_path = Path(install_dir).expanduser().resolve()
    extension_dir = install_path / _EXTENSION_DIRECTORY
    manifest_path = _plugin_manifest_path(extension_dir, extension_id)
    if not manifest_path.is_file() and not uninstall_kua:
        return PluginInstallSchedule(False, None, "This plugin has no managed native extensions.")

    if uninstall_kua:
        manifest = _read_kua_manifest(install_path)
        if manifest is None:
            raise PluginInstallError("Cannot uninstall KUA because no managed installation exists.")
        _verify_kua_manifest(install_path, manifest)
        other_manifests = [
            path for path in extension_dir.glob(f"{_PLUGIN_MANIFEST_PREFIX}*.json")
            if path != manifest_path
        ]
        if other_manifests:
            raise PluginInstallError(
                "Cannot uninstall KUA while other plugin extension manifests remain: "
                + ", ".join(path.name for path in other_manifests)
            )

    request = {
        "action": "uninstall",
        "install_dir": str(install_path),
        "extension_id": extension_id,
        "uninstall_kua": bool(uninstall_kua),
        "host_pids": pids,
        "expected_executables": expected,
        "restart_command": [str(argument) for argument in restart_command] if restart_command else None,
        "restart_cwd": str(Path(restart_cwd).expanduser().resolve()) if restart_cwd else None,
    }
    request_path = _stage_request(request, None, (), "", None)
    helper_pid = _spawn_helper(
        request_path, Path(log_path).expanduser().resolve() if log_path else None
    )
    return PluginInstallSchedule(True, helper_pid, "Uninstall scheduled after KiCad exits.")


def apply_scheduled_request(request_path: os.PathLike[str] | str) -> dict:
    """Worker entry point used by the detached helper after it starts."""
    request_file = Path(request_path).expanduser().resolve()
    request = _read_json(request_file, "deferred plugin install request")
    host_pids = _normalize_host_pids(request.get("host_pids", []))
    expected = request.get("expected_executables", {})
    if not isinstance(expected, dict):
        raise PluginInstallError("Deferred request contains invalid expected executable data.")

    try:
        _wait_for_hosts(host_pids, expected)
        action = request.get("action")
        install_path = Path(request["install_dir"])
        if action == "install":
            result = install_plugin_now(
                install_dir=install_path,
                proxy_dir=request.get("proxy_dir") or install_path,
                kua_version=request["kua_version"],
                plugin_manifest=request["plugin_manifest"],
                modules=request.get("modules", ("_eeschema", "_pcbnew")),
                suffix=request.get("suffix"),
            )
        elif action == "uninstall":
            extension_dir = install_path / _EXTENSION_DIRECTORY
            if request.get("uninstall_kua"):
                other_manifests = [
                    path for path in extension_dir.glob(f"{_PLUGIN_MANIFEST_PREFIX}*.json")
                    if path.is_file()
                    and path != _plugin_manifest_path(extension_dir, request["extension_id"])
                ]
                if other_manifests:
                    raise PluginInstallError(
                        "Cannot uninstall KUA while other plugin extension manifests remain: "
                        + ", ".join(path.name for path in other_manifests)
                    )
            result = _uninstall_extension_modules(extension_dir, request["extension_id"])
            if request.get("uninstall_kua"):
                result["kua"] = _modloader.uninstall(install_path)
        else:
            raise PluginInstallError(f"Unknown deferred action: {action!r}")

        restart_command = request.get("restart_command")
        if restart_command:
            if not isinstance(restart_command, list) or not restart_command:
                raise PluginInstallError("restart_command must be a non-empty argument list.")
            options = {
                "stdin": subprocess.DEVNULL,
                "stdout": subprocess.DEVNULL,
                "stderr": subprocess.DEVNULL,
                "close_fds": True,
            }
            if os.name == "nt":
                options["creationflags"] = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
            else:
                options["start_new_session"] = True
            if request.get("restart_cwd"):
                options["cwd"] = request["restart_cwd"]
            subprocess.Popen(restart_command, **options)
            result["restart_started"] = True
        else:
            result["restart_started"] = False
        return result
    finally:
        staging_root = request.get("staging_root")
        if staging_root:
            shutil.rmtree(staging_root, ignore_errors=True)


def _main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--request", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = apply_scheduled_request(args.request)
    except Exception as exc:
        print(f"kua-plugin-installer: {exc}", file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(_main())

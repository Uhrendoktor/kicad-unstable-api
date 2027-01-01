"""Low-level, reversible KIFACE file operations.

This module is the single implementation of the backup, staged replacement,
hash verification, rollback and restoration primitives used by the higher-
level KUA plugin bootstrap.

Do not call install or uninstall while KiCad has the target KIFACE modules
loaded. A live IPC add-on should use schedule_plugin_install or
schedule_plugin_uninstall from the package API. This module has no detached
scheduler; it exposes only closed-process file operations and a single-PID
wait primitive for controlled callers.

Controlled offline use::

    python -m kicad_unstable_api.modloader install \
        --install-dir /path/to/kicad/plugins \
        --proxy-dir /path/to/matching-proxies

    python -m kicad_unstable_api.modloader uninstall \
        --install-dir /path/to/kicad/plugins
"""
from __future__ import annotations

import argparse
import ctypes
import hashlib
import json
import os
import shutil
import sys
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

MANIFEST_NAME = ".kicad-unstable-api-install.json"


class ModloaderError(RuntimeError):
    """Raised when a KIFACE file transaction cannot be completed safely."""


class ManifestError(ValueError):
    """Raised when a KIFACE installation manifest is malformed."""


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
    def from_payload(cls, payload: object) -> "KuaModuleRecord":
        if not isinstance(payload, dict):
            raise ManifestError("KUA manifest contains an invalid module record.")

        def required_string(key: str) -> str:
            value = payload.get(key)
            if not isinstance(value, str) or not value:
                raise ManifestError(f"KUA module record has an invalid {key!r} field.")
            return value

        module = required_string("module")
        target = required_string("target")
        backup = required_string("backup")
        proxy_source = required_string("proxy_source")
        original_hash = required_string("original_sha256")
        proxy_hash = required_string("proxy_sha256")

        if module not in {"_eeschema", "_pcbnew"}:
            raise ManifestError(f"Unsupported module in KUA manifest: {module!r}")
        for key, value in (("original_sha256", original_hash), ("proxy_sha256", proxy_hash)):
            if len(value) != 64 or any(character not in "0123456789abcdef" for character in value):
                raise ManifestError(f"KUA module record has an invalid {key!r} digest.")
        if not Path(proxy_source).is_absolute() or chr(0) in proxy_source:
            raise ManifestError("KUA module record has an invalid proxy source.")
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
    """Canonical validated representation of the KUA KIFACE installation manifest."""

    schema: int
    suffix: str
    modules: tuple[KuaModuleRecord, ...]
    kua_version: str | None = None

    @classmethod
    def from_payload(cls, payload: object) -> "KuaInstallManifest":
        if not isinstance(payload, dict) or payload.get("state") != "installed":
            raise ManifestError("KUA installation manifest is not in the installed state.")

        schema = payload.get("schema")
        suffix = payload.get("suffix")
        raw_modules = payload.get("modules")
        version = payload.get("kua_version")
        if type(schema) is not int or schema not in {1, 2}:
            raise ManifestError("Unsupported KUA installation manifest schema.")
        if (
            not isinstance(suffix, str)
            or not suffix.startswith(".")
            or len(suffix) < 2
            or any(character in suffix for character in ("/", chr(92), chr(0)))
        ):
            raise ManifestError("KUA installation manifest has an invalid suffix.")
        if not isinstance(raw_modules, list) or not raw_modules:
            raise ManifestError("KUA installation manifest has no module records.")
        if version is not None and (not isinstance(version, str) or not version):
            raise ManifestError("KUA installation manifest has an invalid KUA version.")

        modules = tuple(KuaModuleRecord.from_payload(item) for item in raw_modules)
        names = [module.module for module in modules]
        if len(set(names)) != len(names):
            raise ManifestError("KUA installation manifest contains duplicate modules.")
        for module in modules:
            if module.target != f"{module.module}{suffix}":
                raise ManifestError("KUA manifest target does not match its module and suffix.")
            if module.backup != f"{module.module}.original{suffix}":
                raise ManifestError("KUA manifest backup does not match its module and suffix.")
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


def sha256(path: Path) -> str:
    """Return a file's SHA-256 digest without loading it into memory."""
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def atomic_copy(source: Path, destination: Path) -> None:
    """Copy one file through a temporary sibling and atomic replacement.

    Example::

        atomic_copy(Path("proxy.kiface"), Path("install/_eeschema.kiface"))
    """
    destination.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=f".{destination.name}.", suffix=".staged", dir=destination.parent
    )
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "wb") as output, source.open("rb") as input_stream:
            shutil.copyfileobj(input_stream, output)
            output.flush()
            os.fsync(output.fileno())
        shutil.copystat(source, temporary, follow_symlinks=True)
        os.replace(temporary, destination)
    finally:
        temporary.unlink(missing_ok=True)


def write_json_atomic(path: Path, value: dict) -> None:
    """Write an internal JSON state file through an atomic sibling file."""
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=f".{path.name}.", suffix=".json", dir=path.parent
    )
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8") as stream:
            json.dump(value, stream, indent=2, sort_keys=True)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def _module_paths(
    install_dir: Path, proxy_dir: Path, modules: Iterable[str], suffix: str
) -> list[tuple[str, Path, Path, Path]]:
    result = []
    for module in modules:
        if module not in {"_eeschema", "_pcbnew"}:
            raise ModloaderError(f"Unsupported KIFACE module name: {module}")
        target = install_dir / f"{module}{suffix}"
        proxy = proxy_dir / f"{module}{suffix}"
        backup = install_dir / f"{module}.original{suffix}"
        result.append((module, target, proxy, backup))
    return result


def _read_install_manifest(path: Path) -> dict:
    """Read a JSON object from the low-level KIFACE installation state file."""
    if path.is_symlink():
        raise ModloaderError(f"Refusing to read a symlinked KUA installation manifest: {path}")
    try:
        payload = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise ModloaderError(f"Cannot read KUA installation manifest at {path}: {exc}") from exc
    if not isinstance(payload, dict):
        raise ModloaderError(
            f"Invalid KUA installation manifest at {path}: expected a JSON object."
        )
    return payload


def _validate_install_manifest(payload: dict, path: Path) -> dict:
    """Validate state records while preserving the original serialized payload."""
    try:
        KuaInstallManifest.from_payload(payload)
        return payload
    except ManifestError as exc:
        raise ModloaderError(f"Invalid KUA installation manifest at {path}: {exc}") from exc

def install(
    install_dir: Path,
    proxy_dir: Path,
    modules: Iterable[str] = ("_eeschema", "_pcbnew"),
    suffix: str = ".kiface",
) -> dict:
    """Install proxy modules after every process using them has exited.

    Original modules are backed up before any target is replaced. Replacements
    are staged beside their targets, atomically moved into place, and verified
    against SHA-256 hashes. Failed transactions restore any target for which
    an original backup exists.

    Example::

        from pathlib import Path
        from kicad_unstable_api.modloader import install

        result = install(
            Path("/path/to/kicad/plugins"),
            Path("/path/to/matching-proxies"),
        )
        print(result["state"])

    Args:
        install_dir: Directory containing original KIFACE files.
        proxy_dir: Directory containing matching proxy KIFACE files.
        modules: KIFACE basenames; only _eeschema and _pcbnew are supported.
        suffix: KIFACE file suffix, normally .kiface or .dll.

    Returns:
        The JSON-compatible KUA installation manifest.

    Raises:
        ModloaderError: If paths, backups, installation state, or hashes are
            invalid.
        OSError: If a filesystem operation fails.
    """
    install_dir = install_dir.resolve()
    proxy_dir = proxy_dir.resolve()
    manifest_path = install_dir / MANIFEST_NAME
    if manifest_path.exists():
        manifest = _validate_install_manifest(
            _read_install_manifest(manifest_path), manifest_path
        )
        for item in manifest["modules"]:
            target = install_dir / item["target"]
            if not target.exists() or sha256(target) != item["proxy_sha256"]:
                raise ModloaderError("An installation exists but a proxy hash no longer matches.")
        return manifest

    paths = _module_paths(install_dir, proxy_dir, modules, suffix)
    for module, target, proxy, backup in paths:
        if not target.is_file():
            raise ModloaderError(f"Original KiCad module does not exist: {target}")
        if not proxy.is_file():
            raise ModloaderError(f"KUA proxy module does not exist: {proxy}")
        if backup.exists():
            raise ModloaderError(f"Refusing to overwrite existing backup: {backup}")

    records = []
    staged: list[tuple[Path, Path]] = []
    try:
        # Preserve all originals before replacing any target.
        for module, target, proxy, backup in paths:
            atomic_copy(target, backup)
            records.append(
                {
                    "module": module,
                    "target": target.name,
                    "backup": backup.name,
                    "proxy_source": str(proxy),
                    "original_sha256": sha256(backup),
                    "proxy_sha256": sha256(proxy),
                }
            )

        # Stage every replacement before the first atomic rename.
        for (_, target, proxy, _) in paths:
            descriptor, temporary_name = tempfile.mkstemp(
                prefix=f".{target.name}.", suffix=".proxy", dir=install_dir
            )
            os.close(descriptor)
            temporary = Path(temporary_name)
            shutil.copy2(proxy, temporary)
            staged.append((temporary, target))

        for temporary, target in staged:
            os.replace(temporary, target)

        for record in records:
            target = install_dir / record["target"]
            if sha256(target) != record["proxy_sha256"]:
                raise ModloaderError(f"Installed proxy verification failed: {target}")

        manifest = {
            "schema": 1,
            "state": "installed",
            "suffix": suffix,
            "modules": records,
        }
        write_json_atomic(manifest_path, manifest)
        return manifest
    except Exception:
        for _, target, _, backup in paths:
            if backup.exists():
                atomic_copy(backup, target)
        raise
    finally:
        for temporary, _ in staged:
            temporary.unlink(missing_ok=True)


def uninstall(install_dir: Path) -> dict:
    """Restore the preserved original KIFACE files from a managed install.

    The installed proxy and original backup hashes are verified before any
    replacement occurs. A modified proxy or missing/corrupt backup is never
    overwritten. Verified proxy snapshots are staged beside the installed files
    for rollback, independently of the original proxy bundle; a failed rollback
    retains those snapshots for manual recovery.

    Example::

        from pathlib import Path
        from kicad_unstable_api.modloader import uninstall

        result = uninstall(Path("/path/to/kicad/plugins"))
        print(result["restored"])

    Args:
        install_dir: Directory containing the managed KIFACE installation.

    Returns:
        A summary of restored files and backups that could not be cleaned up.

    Raises:
        ModloaderError: If the recorded proxy or backup state does not match.
        OSError: If a restore or manifest operation fails.
    """
    install_dir = install_dir.resolve()
    manifest_path = install_dir / MANIFEST_NAME
    if not manifest_path.is_file():
        raise ModloaderError(f"No KUA installation manifest at {manifest_path}")
    manifest = _validate_install_manifest(
        _read_install_manifest(manifest_path), manifest_path
    )

    for item in manifest.get("modules", []):
        target = install_dir / item["target"]
        backup = install_dir / item["backup"]
        if not target.is_file() or sha256(target) != item["proxy_sha256"]:
            raise ModloaderError(f"Refusing to overwrite a modified or missing proxy: {target}")
        if not backup.is_file() or sha256(backup) != item["original_sha256"]:
            raise ModloaderError(f"Original backup is missing or corrupt: {backup}")

    restored = []
    rollback_dir = Path(tempfile.mkdtemp(prefix=".kua-uninstall-", dir=install_dir))
    snapshots: dict[Path, tuple[Path, str]] = {}
    attempted: list[Path] = []
    keep_snapshots = False
    try:
        # The source bundle may have been moved, deleted, or replaced since
        # installation. Preserve the verified installed bytes, not its path.
        for item in manifest["modules"]:
            target = install_dir / item["target"]
            snapshot = rollback_dir / item["target"]
            shutil.copy2(target, snapshot)
            expected_hash = item["proxy_sha256"]
            if sha256(snapshot) != expected_hash:
                raise ModloaderError(f"Installed proxy snapshot failed hash verification: {target}")
            snapshots[target] = (snapshot, expected_hash)

        try:
            for item in manifest["modules"]:
                target = install_dir / item["target"]
                backup = install_dir / item["backup"]
                attempted.append(target)
                atomic_copy(backup, target)
                if sha256(target) != item["original_sha256"]:
                    raise ModloaderError(f"Restored original failed hash verification: {target}")
                restored.append(target)

            # Removing the manifest is the uninstall commit point. Keep backups if
            # cleanup subsequently fails; the installed files are already restored.
            manifest_path.unlink()
        except Exception:
            rollback_errors: list[Exception] = []
            for target in reversed(attempted):
                snapshot, expected_hash = snapshots[target]
                try:
                    atomic_copy(snapshot, target)
                    if sha256(target) != expected_hash:
                        raise ModloaderError(f"Rollback proxy failed hash verification: {target}")
                except (OSError, ModloaderError) as exc:
                    rollback_errors.append(exc)
            if rollback_errors:
                keep_snapshots = True
                raise ModloaderError(
                    "KUA uninstall failed and rollback could not restore every proxy; "
                    f"verified proxy snapshots retained at {rollback_dir}."
                ) from rollback_errors[0]
            raise
    finally:
        if not keep_snapshots:
            shutil.rmtree(rollback_dir, ignore_errors=True)

    leftovers = []
    for item in manifest["modules"]:
        backup = install_dir / item["backup"]
        try:
            backup.unlink(missing_ok=True)
        except OSError:
            leftovers.append(str(backup))

    return {
        "state": "uninstalled",
        "restored": [str(path) for path in restored],
        "backup_cleanup_pending": leftovers,
    }


def wait_for_process_exit(pid: int, poll_seconds: float = 0.25) -> None:
    """Wait for one process to exit without terminating or suspending it.

    This primitive waits for exactly one PID. It does not identify the process
    or discover other KiCad instances; callers must perform those checks.

    Example::

        wait_for_process_exit(kicad_pid)

    Args:
        pid: Positive process ID.
        poll_seconds: POSIX polling interval; Windows uses a process-handle wait.

    Raises:
        ModloaderError: If pid is not positive.
        OSError: If the operating system cannot wait for the process.
    """
    if pid <= 0:
        raise ModloaderError("Host PID must be a positive integer.")

    if os.name == "nt":
        synchronize = 0x00100000
        infinite = 0xFFFFFFFF
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel32.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
        kernel32.OpenProcess.restype = ctypes.c_void_p
        kernel32.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
        kernel32.WaitForSingleObject.restype = ctypes.c_uint32
        kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
        handle = kernel32.OpenProcess(synchronize, 0, pid)
        if not handle:
            error = ctypes.get_last_error()
            if error == 87:  # ERROR_INVALID_PARAMETER: PID no longer exists.
                return
            raise OSError(error, "OpenProcess(SYNCHRONIZE) failed")
        try:
            result = kernel32.WaitForSingleObject(handle, infinite)
            if result != 0:
                raise OSError(ctypes.get_last_error(), "WaitForSingleObject failed")
        finally:
            kernel32.CloseHandle(handle)
        return

    while True:
        # On POSIX, a detached helper spawned by this process can become a
        # zombie after exiting. kill(pid, 0) still succeeds for a zombie, so
        # reap our own child before falling back to the generic PID check.
        try:
            waited_pid, _ = os.waitpid(pid, os.WNOHANG)
            if waited_pid == pid:
                return
        except ChildProcessError:
            pass  # Not our child; use the portable existence check below.

        try:
            os.kill(pid, 0)
        except ProcessLookupError:
            return
        except PermissionError:
            pass  # Process exists but is owned by another user.
        time.sleep(poll_seconds)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)
    install_parser = subparsers.add_parser("install")
    install_parser.add_argument("--install-dir", type=Path, required=True)
    install_parser.add_argument("--proxy-dir", type=Path, required=True)
    install_parser.add_argument("--suffix", default=".kiface")
    install_parser.add_argument("--modules", nargs="+", default=["_eeschema", "_pcbnew"])
    uninstall_parser = subparsers.add_parser("uninstall")
    uninstall_parser.add_argument("--install-dir", type=Path, required=True)
    args = parser.parse_args()

    try:
        if args.command == "install":
            result = install(args.install_dir, args.proxy_dir, args.modules, args.suffix)
        else:
            result = uninstall(args.install_dir)
    except (ModloaderError, OSError, ValueError, KeyError) as exc:
        print(f"modloader: {exc}", file=sys.stderr)
        return 2

    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

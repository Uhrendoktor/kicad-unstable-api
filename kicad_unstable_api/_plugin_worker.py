"""Typed detached-worker protocol for plugin installation operations.

The public plugin API writes one versioned JSON request and a private staging
directory. This module validates that request, waits for all declared KiCad
hosts, executes one operation, and removes the staging directory.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from contextlib import contextmanager
from dataclasses import dataclass
from pathlib import Path
from typing import TypeAlias

import portalocker

from . import modloader
from ._plugin_installation import install_plugin_now, uninstall_plugin
from ._plugin_process import HostProcessSet, wait_for_hosts
from ._plugin_restart import request_kicad_close
from ._plugin_types import (
    ExtensionModule,
    NumericVersion,
    PluginBundle,
    PluginInstallError,
    validate_kiface_modules,
    validate_kiface_suffix,
)


_EXTENSION_ID_PATTERN = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}")
_DEFAULT_LOG = Path.home() / ".kicad-unstable-api-plugin-installer.log"


@contextmanager
def _installation_lock(install_dir: Path):
    """Refuse overlapping workers targeting the same KiCad installation."""
    if not install_dir.is_dir():
        raise PluginInstallError(f"KiCad installation directory does not exist: {install_dir}")
    lock_path = install_dir / ".kicad-unstable-api-plugin.lock"
    if lock_path.is_symlink():
        raise PluginInstallError(f"Refusing a symlinked installer lock: {lock_path}")
    try:
        with portalocker.Lock(str(lock_path), mode="a", timeout=0):
            if lock_path.is_symlink():
                raise PluginInstallError(f"Refusing a symlinked installer lock: {lock_path}")
            yield
    except portalocker.exceptions.LockException as exc:
        raise PluginInstallError(
            "Another KUA install or uninstall is already running for "
            f"{install_dir}. Retry after it finishes."
        ) from exc


@dataclass(frozen=True, slots=True)
class RestartOptions:
    """Optional normal KiCad restart command."""

    command: tuple[str, ...] | None = None
    cwd: Path | None = None

    @classmethod
    def from_payload(cls, payload: dict) -> RestartOptions:
        raw_command = payload.get("restart_command")
        raw_cwd = payload.get("restart_cwd")

        if raw_command is None:
            if raw_cwd is not None:
                raise PluginInstallError("A restart working directory requires restart_command.")
            return cls()

        if (
            not isinstance(raw_command, list)
            or not raw_command
            or any(not isinstance(argument, str) or not argument for argument in raw_command)
        ):
            raise PluginInstallError("restart_command must be a non-empty argument list.")

        if raw_cwd is not None and not isinstance(raw_cwd, str):
            raise PluginInstallError("restart_cwd must be a filesystem path or null.")

        return cls(
            command=tuple(raw_command),
            cwd=Path(raw_cwd).expanduser().resolve() if raw_cwd else None,
        )

    def to_payload(self) -> dict[str, object]:
        return {
            "restart_command": list(self.command) if self.command else None,
            "restart_cwd": str(self.cwd) if self.cwd else None,
        }


@dataclass(frozen=True, slots=True)
class InstallRequest:
    """Validated request to install/update KUA and one plugin."""

    staging_root: Path
    install_dir: Path
    proxy_dir: Path
    plugin_manifest: Path
    kua_version: str
    modules: tuple[str, ...]
    suffix: str
    hosts: HostProcessSet
    close_kicad: bool
    restart: RestartOptions

    def to_payload(self) -> dict[str, object]:
        return {
            "schema": 2,
            "action": "install",
            "staging_root": str(self.staging_root),
            "install_dir": str(self.install_dir),
            "proxy_dir": str(self.proxy_dir),
            "plugin_manifest": str(self.plugin_manifest),
            "kua_version": self.kua_version,
            "modules": list(self.modules),
            "suffix": self.suffix,
            "close_kicad": self.close_kicad,
            **self.hosts.to_payload(),
            **self.restart.to_payload(),
        }


@dataclass(frozen=True, slots=True)
class UninstallRequest:
    """Validated request to remove one plugin and optionally KUA itself."""

    staging_root: Path
    install_dir: Path
    extension_id: str
    uninstall_kua: bool
    hosts: HostProcessSet
    close_kicad: bool
    restart: RestartOptions

    def to_payload(self) -> dict[str, object]:
        return {
            "schema": 2,
            "action": "uninstall",
            "staging_root": str(self.staging_root),
            "install_dir": str(self.install_dir),
            "extension_id": self.extension_id,
            "uninstall_kua": self.uninstall_kua,
            "close_kicad": self.close_kicad,
            **self.hosts.to_payload(),
            **self.restart.to_payload(),
        }


DeferredRequest: TypeAlias = InstallRequest | UninstallRequest


def _read_request(path: Path) -> dict:
    try:
        payload = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise PluginInstallError(f"Cannot read deferred install request at {path}: {exc}") from exc
    if not isinstance(payload, dict):
        raise PluginInstallError("Deferred install request must be a JSON object.")
    schema_version = payload.get("schema")
    if type(schema_version) is not int or schema_version != 2:
        raise PluginInstallError("Unsupported deferred install request schema.")
    return payload


def _required_path(payload: dict, key: str) -> Path:
    value = payload.get(key)
    if not isinstance(value, str) or not value:
        raise PluginInstallError(f"Deferred request has no valid {key} path.")
    return Path(value).expanduser().resolve()


def _staging_root(payload: dict, request_path: Path) -> Path:
    root = _required_path(payload, "staging_root")
    if root != request_path.parent.resolve() or request_path.name != "request.json":
        raise PluginInstallError("Deferred request staging directory does not match its location.")
    if not root.name.startswith("kua-plugin-request-"):
        raise PluginInstallError("Deferred request is outside a KUA-owned staging directory.")
    return root


def decode_request(payload: dict, request_path: Path) -> DeferredRequest:
    """Decode JSON into one of the two validated operation variants."""
    staging_root = _staging_root(payload, request_path)
    install_dir = _required_path(payload, "install_dir")
    hosts = HostProcessSet.from_payload(payload)
    raw_close_kicad = payload.get("close_kicad", False)
    if not isinstance(raw_close_kicad, bool):
        raise PluginInstallError("Deferred request has an invalid close_kicad flag.")
    restart = RestartOptions.from_payload(payload)

    action = payload.get("action")
    if action == "install":
        proxy_dir_value = payload.get("proxy_dir")
        if not isinstance(proxy_dir_value, str) or not proxy_dir_value:
            raise PluginInstallError("Deferred install request has no staged proxy directory.")
        proxy_dir = Path(proxy_dir_value).expanduser().resolve()
        plugin_manifest = _required_path(payload, "plugin_manifest")
        kua_version = payload.get("kua_version")
        raw_modules = payload.get("modules")
        suffix = payload.get("suffix")

        if not isinstance(kua_version, str):
            raise PluginInstallError("Deferred install request has no KUA version.")
        NumericVersion.parse(kua_version)
        if not isinstance(raw_modules, list) or any(
            not isinstance(module, str) for module in raw_modules
        ):
            raise PluginInstallError("Deferred install request has an invalid KIFACE module list.")
        modules = validate_kiface_modules(tuple(raw_modules))
        if not isinstance(suffix, str):
            raise PluginInstallError("Deferred install request has no KIFACE suffix.")
        suffix = validate_kiface_suffix(suffix)

        for staged_path in (plugin_manifest, proxy_dir):
            if not staged_path.is_relative_to(staging_root):
                raise PluginInstallError("Deferred install request references files outside staging.")

        return InstallRequest(
            staging_root=staging_root,
            install_dir=install_dir,
            proxy_dir=proxy_dir,
            plugin_manifest=plugin_manifest,
            kua_version=kua_version,
            modules=modules,
            suffix=suffix,
            hosts=hosts,
            close_kicad=raw_close_kicad,
            restart=restart,
        )

    if action == "uninstall":
        extension_id = payload.get("extension_id")
        uninstall_kua = payload.get("uninstall_kua")
        if (
            not isinstance(extension_id, str)
            or not _EXTENSION_ID_PATTERN.fullmatch(extension_id)
        ):
            raise PluginInstallError("Deferred uninstall request has an invalid extension ID.")
        if not isinstance(uninstall_kua, bool):
            raise PluginInstallError("Deferred uninstall request has an invalid uninstall_kua flag.")
        return UninstallRequest(
            staging_root=staging_root,
            install_dir=install_dir,
            extension_id=extension_id,
            uninstall_kua=uninstall_kua,
            hosts=hosts,
            close_kicad=raw_close_kicad,
            restart=restart,
        )

    raise PluginInstallError(f"Unknown deferred install operation: {action!r}")


def _toml_string(value: str) -> str:
    # JSON basic strings are valid TOML basic strings for the values used here.
    return json.dumps(value, ensure_ascii=True)


def _write_staged_manifest(
    path: Path,
    bundle: PluginBundle,
) -> None:
    entries = ",\n".join(
        f"    {_toml_string('extensions/' + module.filename)}"
        for module in bundle.modules
    )
    contents = (
        "[project]\n"
        f"name = {_toml_string(bundle.name)}\n"
        f"version = {_toml_string(bundle.version)}\n\n"
        "[tool.kicad-unstable-api]\n"
        "manifest-version = 1\n"
        f"extension-id = {_toml_string(bundle.extension_id)}\n"
        "extension-modules = [\n"
        f"{entries}\n"
        "]\n"
    )
    path.write_text(contents, encoding="utf-8")


def stage_install_request(
    *,
    install_dir: Path,
    proxy_dir: Path,
    kua_version: str,
    bundle: PluginBundle,
    modules: tuple[str, ...],
    suffix: str,
    hosts: HostProcessSet,
    close_kicad: bool,
    restart: RestartOptions,
) -> Path:
    """Create an immutable worker payload and return its request-file path."""
    root = Path(tempfile.mkdtemp(prefix="kua-plugin-request-"))
    try:
        payload_dir = root / "payload"
        payload_dir.mkdir()

        staged_proxy_dir = payload_dir / "proxies"
        staged_proxy_dir.mkdir()
        for module in modules:
            filename = f"{module}{suffix}"
            source = proxy_dir / filename
            if source.is_symlink() or not source.is_file():
                raise PluginInstallError(f"KUA proxy is missing or unsafe: {source}")
            shutil.copy2(source, staged_proxy_dir / filename)

        staged_extensions = payload_dir / "extensions"
        staged_extensions.mkdir()
        for module in bundle.modules + bundle.python_archives:
            if module.source.is_symlink() or not module.source.is_file():
                raise PluginInstallError(
                    f"Plugin extension is missing or unsafe: {module.source}"
                )
            shutil.copy2(module.source, staged_extensions / module.filename)

        manifest_path = payload_dir / "kua-plugin.toml"
        staged_bundle = PluginBundle(
            name=bundle.name,
            extension_id=bundle.extension_id,
            version=bundle.version,
            manifest_path=manifest_path,
            modules=tuple(
                ExtensionModule(module.filename, staged_extensions / module.filename)
                for module in bundle.modules
            ),
        )
        _write_staged_manifest(manifest_path, staged_bundle)

        request = InstallRequest(
            staging_root=root,
            install_dir=install_dir,
            proxy_dir=staged_proxy_dir,
            plugin_manifest=manifest_path,
            kua_version=kua_version,
            modules=modules,
            suffix=suffix,
            hosts=hosts,
            close_kicad=close_kicad,
            restart=restart,
        )
        request_path = root / "request.json"
        modloader.write_json_atomic(request_path, request.to_payload())
        return request_path
    except Exception:
        shutil.rmtree(root, ignore_errors=True)
        raise


def stage_uninstall_request(
    *,
    install_dir: Path,
    extension_id: str,
    uninstall_kua: bool,
    hosts: HostProcessSet,
    close_kicad: bool,
    restart: RestartOptions,
) -> Path:
    """Create a worker request for removal of a plugin's managed native files."""
    root = Path(tempfile.mkdtemp(prefix="kua-plugin-request-"))
    try:
        request = UninstallRequest(
            staging_root=root,
            install_dir=install_dir,
            extension_id=extension_id,
            uninstall_kua=uninstall_kua,
            hosts=hosts,
            close_kicad=close_kicad,
            restart=restart,
        )
        request_path = root / "request.json"
        modloader.write_json_atomic(request_path, request.to_payload())
        return request_path
    except Exception:
        shutil.rmtree(root, ignore_errors=True)
        raise


def _detached_process_options() -> dict[str, object]:
    options: dict[str, object] = {
        "stdin": subprocess.DEVNULL,
        "close_fds": True,
    }
    if os.name == "nt":
        options["creationflags"] = (
            subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
        )
    else:
        options["start_new_session"] = True
    return options


def spawn_worker(
    request_path: Path,
    log_path: Path | None = None,
) -> int:
    """Launch the detached worker; remove its staged request if launch fails."""
    log_file = log_path or _DEFAULT_LOG

    environment = os.environ.copy()
    package_root = str(Path(__file__).resolve().parents[1])
    existing_pythonpath = environment.get("PYTHONPATH")
    environment["PYTHONPATH"] = (
        package_root
        if not existing_pythonpath
        else package_root + os.pathsep + existing_pythonpath
    )

    command = [
        sys.executable,
        "-m",
        "kicad_unstable_api._plugin_worker",
        "--request",
        str(request_path),
    ]
    try:
        log_file.parent.mkdir(parents=True, exist_ok=True)
        with log_file.open("a", encoding="utf-8") as log_stream:
            process = subprocess.Popen(
                command,
                stdout=log_stream,
                stderr=subprocess.STDOUT,
                env=environment,
                **_detached_process_options(),
            )
    except OSError:
        shutil.rmtree(request_path.parent, ignore_errors=True)
        raise
    return process.pid


def _start_kicad(restart: RestartOptions) -> bool:
    if restart.command is None:
        return False

    environment = os.environ.copy()
    # Remove the temporary import path added only for this worker process.
    package_root = str(Path(__file__).resolve().parents[1])
    python_path = environment.get("PYTHONPATH")
    if python_path:
        components = python_path.split(os.pathsep)
        if components and components[0] == package_root:
            components.pop(0)
        if components:
            environment["PYTHONPATH"] = os.pathsep.join(components)
        else:
            environment.pop("PYTHONPATH", None)
    # Do not let the relaunched manager inherit the IPC endpoint/token belonging
    # to the KiCad instance that has just exited.
    environment.pop("KICAD_API_SOCKET", None)
    environment.pop("KICAD_API_TOKEN", None)
    subprocess.Popen(
        restart.command,
        cwd=restart.cwd,
        env=environment,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        stdin=subprocess.DEVNULL,
        **_detached_process_options(),
    )
    return True


def apply_request(request_path: Path) -> dict[str, object]:
    """Validate, wait for hosts, perform the transaction, then optionally restart."""
    request_file = request_path.expanduser().resolve()
    request: DeferredRequest | None = None

    try:
        payload = _read_request(request_file)
        request = decode_request(payload, request_file)
        with _installation_lock(request.install_dir):
            if request.close_kicad:
                # Let the IPC action return before closing its parent KiCad process.
                time.sleep(1.0)
                request_kicad_close(request.hosts)
            wait_for_hosts(request.hosts)

            if isinstance(request, InstallRequest):
                result = install_plugin_now(
                    install_dir=request.install_dir,
                    proxy_dir=request.proxy_dir,
                    kua_version=request.kua_version,
                    plugin_manifest=request.plugin_manifest,
                    modules=request.modules,
                    suffix=request.suffix,
                )
            else:
                result = uninstall_plugin(
                    request.install_dir,
                    request.extension_id,
                    uninstall_kua=request.uninstall_kua,
                )

            result["restart_started"] = _start_kicad(request.restart)
            return result
    finally:
        # Only remove a staging directory after its request has been validated.
        # A malformed or unrelated request path must never trigger directory
        # deletion merely because its parent happens to use our temp prefix.
        if request is not None:
            shutil.rmtree(request.staging_root, ignore_errors=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--request", type=Path, required=True)
    arguments = parser.parse_args()

    try:
        result = apply_request(arguments.request)
    except (PluginInstallError, OSError, ValueError, TypeError, KeyError) as exc:
        print(f"kua-plugin-installer: {exc}", file=sys.stderr)
        return 2

    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

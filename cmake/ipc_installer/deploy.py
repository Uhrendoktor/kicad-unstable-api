"""Offline KUA deployment for the selected native desktop build."""

from __future__ import annotations

import hashlib
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

import psutil

from kicad_unstable_api import install_plugin_now, read_plugin_manifest
from kicad_unstable_api._ipc_device import compatible, device
from kicad_unstable_api._plugin_installation import uninstall_plugin
from kicad_unstable_api._plugin_process import (
    HostProcessSet,
    _is_kicad_process_name,
    _kiface_directory_for_executable,
    wait_for_hosts,
)
from kicad_unstable_api._plugin_types import validate_kiface_suffix
from kicad_unstable_api._plugin_worker import _installation_lock
from kicad_unstable_api.modloader import MANIFEST_NAME

ROOT = Path(__file__).resolve().parent
KIFACE = validate_kiface_suffix(None)


def build():
    return json.loads((ROOT / "build.json").read_text())


def manifest():
    return read_plugin_manifest(ROOT / "kua-plugin.toml")


def show(mode, message, *args):
    helper = ROOT / ("dialog.exe" if os.name == "nt" else "dialog")
    if os.name != "nt":
        helper.chmod(0o700)
    code = subprocess.run([helper, mode, message, build()["display_name"], *args], check=False).returncode
    if code not in (0, 10, 11):
        raise RuntimeError("Setup could not display its window.")
    return code


def target(folder=None):
    """Allow discovered writable installs. Elevated operations use only the packaged path."""
    metadata = build()
    folder = Path(folder or metadata["install_dir"])
    if not folder.is_absolute() or folder.resolve() != folder:
        raise ValueError("Invalid editor installation path.")
    if not compatible(metadata, device()):
        raise ValueError(f"The package requires {metadata['device']} and {metadata.get('runtime', {})}.")
    if sys.platform == "darwin" and (folder.parent / "_CodeSignature/CodeResources").is_file():
        raise ValueError("Replacing modules would invalidate this signed app. Use a matching KUA-enabled build.")
    for package, version in metadata["packages"].items():
        result = subprocess.run(
            ["/usr/bin/dpkg-query", "-W", "-f=${Version}", package],
            capture_output=True, text=True, check=False,
        )
        if result.returncode or result.stdout != version:
            raise ValueError(f"Requires {package} {version}.\nFound {result.stdout or 'no installation'}.")
    return folder


def registration(folder):
    return folder / "kicad-unstable-api" / "extensions" / f".kua-plugin-{manifest().extension_id}.json"


def discover(folder, hosts):
    folder = target(folder)
    verify_originals(folder, build()["originals"])
    info = manifest()
    status = ""
    if registration(folder).exists():
        try:
            status = json.loads(registration(folder).read_text())["plugin_version"]
        except PermissionError:
            status = "Installed"
    choice = show("choose", info.plugin_version, status, str(folder))
    if choice == 0:
        return None
    return {"action": "install" if choice == 10 else "remove", "hosts": hosts.to_payload(), "folder": str(folder)}


def require_closed(folder):
    # Also refuse editors opened since the initial IPC action.
    for proc in psutil.process_iter(["name"]):
        if not _is_kicad_process_name(proc.info["name"] or ""):
            continue
        try:
            if _kiface_directory_for_executable(proc.exe()) == folder:
                raise RuntimeError("Close all KiCad windows and run Setup again.")
        except psutil.NoSuchProcess:
            continue
        except psutil.AccessDenied as error:
            raise RuntimeError("Cannot check whether KiCad has closed.") from error


def original_hashes(folder):
    backup = ".original" if (folder / MANIFEST_NAME).exists() else ""
    hashes = {}
    for editor in ("eeschema", "pcbnew"):
        path = folder / f"_{editor}{backup}{KIFACE}"
        if path.is_symlink() or not path.is_file():
            raise ValueError(f"Missing or unsafe editor module {path.name}.")
        hashes[editor] = hashlib.sha256(path.read_bytes()).hexdigest()
    return hashes


def verify_originals(folder, expected):
    if original_hashes(folder) != expected:
        raise ValueError("Editor modules do not match the supported stock KiCad build.")


def worker_dir(folder):
    return folder / "kicad-unstable-api" / f"{manifest().extension_id}.worker"


def check_runtime(directory):
    if not directory.exists():
        return
    marker = directory / "kua-worker.json"
    if not marker.is_file() or marker.is_symlink():
        raise ValueError(f"Unmanaged worker directory {directory}.")
    expected = json.loads(marker.read_text())
    actual = {}
    for item in directory.rglob("*"):
        if item.is_symlink():
            raise ValueError(f"Unsafe runtime link {item}.")
        if item.is_file() and item != marker:
            actual[item.relative_to(directory).as_posix()] = hashlib.sha256(item.read_bytes()).hexdigest()
    if expected != actual:
        raise ValueError("The installed worker files were modified. Check the installation before continuing.")


def transact(folder, action):
    with _installation_lock(folder):
        require_closed(folder)
        runtime = worker_dir(folder)
        for directory in (runtime.parent, registration(folder).parent, runtime):
            if directory.is_symlink():
                raise ValueError(f"Refusing a linked installation directory {directory}.")
        if action not in {"install", "remove"}:
            raise ValueError("Unknown setup action.")
        info = manifest()
        if action == "remove" and not registration(folder).is_file():
            raise ValueError(f"{info.name} is not registered with KUA.")
        verify_originals(folder, build()["originals"])
        check_runtime(runtime)
        # Swap optional worker wheels on the same filesystem as the native
        # files. Restore them if KUA refuses an update or removal.
        with TemporaryDirectory(dir=folder, prefix=".kua-setup-") as work:
            stage, old = Path(work) / "new", Path(work) / "old"
            if action == "install" and (ROOT / "worker").is_dir():
                shutil.copytree(ROOT / "worker", stage)
                check_runtime(stage)
                runtime.parent.mkdir(exist_ok=True)
            if runtime.exists():
                runtime.rename(old)
            try:
                if action == "remove":
                    return uninstall_plugin(folder, info.extension_id, uninstall_kua=False)
                if stage.exists():
                    stage.rename(runtime)
                return install_plugin_now(
                    install_dir=folder, proxy_dir=ROOT / "native/proxy",
                    kua_version=info.kua_version, plugin_manifest=info.path,
                )
            except Exception:
                if runtime.exists():
                    runtime.rename(stage)
                if old.exists():
                    old.rename(runtime)
                raise


def apply(action):
    transact(target(), action)


# Keep the already verified launcher in memory across the authorization prompt.
# Never ask an elevated interpreter to reopen a user-writable Python script.
VERIFIED_APPLY = """
import hashlib, io, os, sys, tempfile, zipfile
from pathlib import Path
action, payload, expected = sys.argv[1:]
data = Path(payload).read_bytes()
if hashlib.sha256(data).hexdigest() != expected:
    raise ValueError("The setup package changed. Please run Setup again.")
os.umask(0o022)
with tempfile.TemporaryDirectory(prefix="kua-install-", ignore_cleanup_errors=os.name == "nt") as root:
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        archive.extractall(root)
    sys.path.insert(0, root)
    from deploy import apply
    apply(action)
"""


def elevate(archive, digest, action):
    # No target path in the elevated command. Only the authenticated build
    # record can supply it. Do not execute a user-installed Python as admin.
    args = ["-I", "-B", "-S", "-c", VERIFIED_APPLY, action, str(archive), digest]
    if sys.platform == "win32":
        from kicad_unstable_api._ipc_windows import run_elevated

        run_elevated(args)
        return
    if sys.platform != "linux" or not Path("/usr/bin/pkexec").is_file():
        raise RuntimeError("This KiCad installation is protected. Use a writable matching installation.")
    result = subprocess.run(
        ["/usr/bin/pkexec", "/usr/bin/python3", *args],
        text=True, capture_output=True, check=False, cwd="/",
    )
    if result.returncode:
        if result.returncode in (126, 127):
            raise RuntimeError("Installation was not authorized.")
        raise RuntimeError(result.stderr.strip().splitlines()[-1] if result.stderr.strip()
                           else "Unable to update the extension.")


def finish(archive, request, digest):
    operation = json.loads(request)
    wait_for_hosts(HostProcessSet.from_payload(operation["hosts"]))
    folder = target(operation["folder"])
    require_closed(folder)
    verify_originals(folder, build()["originals"])
    action = operation["action"]
    try:
        # os.access() alone does not check Windows ACLs.
        with TemporaryDirectory(dir=folder, prefix=".kua-access-"):
            pass
    except PermissionError:
        if folder != target():
            raise RuntimeError("Administrator access is limited to the packaged KiCad installation path.")
        elevate(archive, digest, action)
    else:
        transact(folder, action)
    name = build()["display_name"]
    show("info", f"{name} was removed. Shared KUA files were retained." if action == "remove"
         else f"{name} is ready. Reopen KiCad to use the extension.")

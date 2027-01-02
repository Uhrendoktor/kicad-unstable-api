"""Standard-library-only entry point. Select and verify a native payload before importing it."""

import hashlib
import io
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from zipfile import ZipFile

from kicad_unstable_api._ipc_device import compatible, device

TARGETS = {}  # generated at packaging time


def candidates(targets, current):
    matches = [name for name, record in targets.items() if compatible(record, current)]
    if not matches:
        raise RuntimeError(f"No matching installer for {current['system']} {current['machine']} "
                           f"with Python {'.'.join(map(str, current['python']))}.")
    return matches


def extract(payload, destination):
    data = payload.read_bytes()
    if hashlib.sha256(data).hexdigest() != TARGETS[payload.name]["sha256"]:
        raise ValueError("The setup package is damaged. Reinstall it from the original PCM ZIP.")
    with ZipFile(io.BytesIO(data)) as archive:
        archive.extractall(destination)


def main():
    launcher = Path(__file__).resolve()
    # POSIX exec preserves the launching editor PID. A Windows exec would
    # create a new parent process and break IPC host discovery.
    if os.name != "nt" and not sys.flags.isolated:
        python = sys.executable
        if sys.platform == "linux" and Path("/usr/bin/python3").is_file():
            if not any(compatible(record, device()) for record in TARGETS.values()):
                python = "/usr/bin/python3"
        os.execv(python, [python, "-I", "-B", str(launcher), *sys.argv[1:]])
    if hasattr(os, "geteuid") and os.geteuid() == 0:
        raise RuntimeError("Run Setup from KiCad as your desktop user.")
    sys.dont_write_bytecode = True
    matches = candidates(TARGETS, device())
    waiting = len(sys.argv) == 4 and sys.argv[1] == "--wait"
    if waiting:
        if sys.argv[2] not in matches:
            raise ValueError("The requested setup payload is not available on this device.")
        matches = [sys.argv[2]]
    elif len(sys.argv) != 1:
        raise ValueError("Unexpected setup arguments.")

    # psutil may keep its loaded .pyd open until process exit on Windows.
    with tempfile.TemporaryDirectory(prefix="kua-setup-", ignore_cleanup_errors=os.name == "nt") as work:
        root = Path(work)
        archive = launcher.with_name(matches[0])
        extract(archive, root)
        sys.path.insert(0, work)
        import deploy

        from kicad_unstable_api._plugin_process import discover_kicad_host

        try:
            if waiting:
                deploy.finish(archive, sys.argv[3], TARGETS[archive.name]["sha256"])
                return
            folder, hosts = discover_kicad_host()
            originals = deploy.original_hashes(folder)
            selected = [name for name in matches if TARGETS[name]["originals"] == originals]
            if len(selected) != 1:
                raise ValueError("This installer has no unique match for the two installed KiCad editor modules.")
            name, = selected
            if name != archive.name:
                deploy.ROOT = root / "selected"
                extract(launcher.with_name(name), deploy.ROOT)
            request = deploy.discover(folder, hosts)
            if request:
                options = ({"creationflags": subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP}
                           if os.name == "nt" else {"start_new_session": True})
                subprocess.Popen(
                    [sys.executable, "-I", "-B", str(launcher), "--wait", name, json.dumps(request)],
                    stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **options,
                )
        except (RuntimeError, ValueError, OSError, subprocess.SubprocessError) as error:
            deploy.show("error", str(error))


if __name__ == "__main__":
    main()

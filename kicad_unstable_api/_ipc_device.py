"""Device identity used by the build, IPC launcher and deployment process."""

import platform
import sys
import sysconfig


def device():
    system = {"linux": "linux", "win32": "windows", "darwin": "macos"}.get(sys.platform)
    # Windows on ARM can run an x64 interpreter. Select the interpreter ABI.
    machine = sysconfig.get_platform().split("-")[-1] if system == "windows" else platform.machine()
    machine = {"amd64": "x86_64", "arm64": "aarch64"}.get(machine.lower(), machine.lower())
    if not system or machine not in ("x86_64", "aarch64") or sys.maxsize <= 2**32:
        raise RuntimeError(f"Unsupported KiCad desktop {sys.platform} {machine}.")
    return {"system": system, "machine": machine, "python": list(sys.version_info[:2])}


def compatible(record, current):
    """Mixed archives may impose additional constraints beyond the interpreter ABI."""
    if record["device"] != current:
        return False
    runtime = {
        "python_full_version": platform.python_version(),
        "platform_release": platform.release(),
        "platform_version": platform.version(),
    }
    return all(runtime.get(key) == value for key, value in record.get("runtime", {}).items())

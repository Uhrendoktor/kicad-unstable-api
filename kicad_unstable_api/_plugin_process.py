"""KiCad process identity checks and wait coordination.

The high-level installer verifies process identity before scheduling and again
immediately before waiting. Waiting is concurrent so editor windows can close
independently without serially delaying the file transaction.
"""

from __future__ import annotations

import concurrent.futures
import ctypes
import os
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Mapping

from . import modloader
from ._plugin_types import PluginInstallError


_KICAD_EXECUTABLES = {
    "kicad",
    "kicad.exe",
    "kicad-nightly",
    "kicad-nightly.exe",
    "eeschema",
    "eeschema.exe",
    "pcbnew",
    "pcbnew.exe",
}


@dataclass(frozen=True, slots=True)
class HostProcessSet:
    """The complete set of KiCad processes that may have KIFACE modules loaded."""

    pids: tuple[int, ...]
    expected_executables: tuple[tuple[int, Path], ...] = ()

    @classmethod
    def verify(
        cls,
        host_pids: int | Iterable[int],
        expected_executables: Mapping[int, os.PathLike[str] | str] | None = None,
    ) -> HostProcessSet:
        pids = normalize_host_pids(host_pids)
        expected = {
            int(pid): Path(path).expanduser().resolve()
            for pid, path in (expected_executables or {}).items()
        }

        unknown = set(expected) - set(pids)
        if unknown:
            raise PluginInstallError(
                "Expected executable paths were supplied for unknown PID(s): "
                + ", ".join(str(pid) for pid in sorted(unknown))
            )

        for pid in pids:
            verify_kicad_process(pid, expected.get(pid))

        return cls(
            pids=pids,
            expected_executables=tuple(sorted(expected.items())),
        )

    @property
    def expected_by_pid(self) -> dict[int, Path]:
        return dict(self.expected_executables)

    def to_payload(self) -> dict[str, object]:
        return {
            "host_pids": list(self.pids),
            "expected_executables": {
                str(pid): str(path) for pid, path in self.expected_executables
            },
        }

    @classmethod
    def from_payload(cls, payload: object) -> HostProcessSet:
        if not isinstance(payload, dict):
            raise PluginInstallError("Deferred request has no valid host process data.")

        raw_pids = payload.get("host_pids")
        raw_expected = payload.get("expected_executables", {})
        if not isinstance(raw_pids, list) or not isinstance(raw_expected, dict):
            raise PluginInstallError("Deferred request contains invalid host process data.")
        if any(not isinstance(pid, int) or isinstance(pid, bool) for pid in raw_pids):
            raise PluginInstallError("Deferred request contains a non-integer host PID.")
        if any(
            not isinstance(pid, str) or not pid.isdecimal() or not isinstance(path, str)
            for pid, path in raw_expected.items()
        ):
            raise PluginInstallError("Deferred request contains invalid executable identities.")

        pids = normalize_host_pids(raw_pids)
        expected = {}
        for raw_pid, raw_path in raw_expected.items():
            if not raw_path:
                raise PluginInstallError(
                    "Deferred request contains an empty expected executable path."
                )
            expected[int(raw_pid)] = Path(raw_path).expanduser().resolve()

        unknown = set(expected) - set(pids)
        if unknown:
            raise PluginInstallError(
                "Expected executable paths were supplied for unknown PID(s): "
                + ", ".join(str(pid) for pid in sorted(unknown))
            )
        return cls(pids, tuple(sorted(expected.items())))


def normalize_host_pids(host_pids: int | Iterable[int]) -> tuple[int, ...]:
    """Normalize one PID or an iterable while rejecting invalid and duplicate values."""
    values = (host_pids,) if isinstance(host_pids, int) else tuple(host_pids)
    result: list[int] = []

    for value in values:
        if not isinstance(value, int) or isinstance(value, bool) or value <= 0:
            raise PluginInstallError("KiCad host PIDs must be positive integers.")
        if value not in result:
            result.append(value)

    if not result:
        raise PluginInstallError("At least one KiCad host PID is required.")
    return tuple(result)


def _windows_process_executable(pid: int) -> Path:
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    query_limited_information = 0x1000

    kernel32.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
    kernel32.OpenProcess.restype = ctypes.c_void_p
    kernel32.QueryFullProcessImageNameW.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint32,
        ctypes.c_wchar_p,
        ctypes.POINTER(ctypes.c_uint32),
    ]
    kernel32.QueryFullProcessImageNameW.restype = ctypes.c_int
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]

    handle = kernel32.OpenProcess(query_limited_information, 0, pid)
    if not handle:
        error = ctypes.get_last_error()
        raise PluginInstallError(
            f"Cannot inspect process {pid} (Windows error {error})."
        )

    try:
        buffer = ctypes.create_unicode_buffer(32768)
        size = ctypes.c_uint32(len(buffer))
        if not kernel32.QueryFullProcessImageNameW(
            handle, 0, buffer, ctypes.byref(size)
        ):
            error = ctypes.get_last_error()
            raise PluginInstallError(
                f"Cannot query executable for process {pid} (Windows error {error})."
            )
        return Path(buffer.value)
    finally:
        kernel32.CloseHandle(handle)


def _macos_process_executable(pid: int) -> Path:
    result = subprocess.run(
        ["ps", "-p", str(pid), "-o", "comm="],
        check=False,
        capture_output=True,
        text=True,
    )
    executable = result.stdout.strip()
    if result.returncode != 0 or not executable:
        raise PluginInstallError(f"Process {pid} no longer exists.")
    return Path(executable)


def _linux_process_executable(pid: int) -> Path:
    try:
        return Path(f"/proc/{pid}/exe").resolve(strict=True)
    except OSError as exc:
        raise PluginInstallError(
            f"Cannot inspect executable for process {pid}: {exc}"
        ) from exc


def _process_executable(pid: int) -> Path:
    """Return the executable path for a PID using the host OS process API."""
    if pid <= 0:
        raise PluginInstallError("PID must be a positive integer.")
    if os.name == "nt":
        return _windows_process_executable(pid)
    if sys.platform == "darwin":
        return _macos_process_executable(pid)
    return _linux_process_executable(pid)


def verify_kicad_process(
    pid: int,
    expected_executable: os.PathLike[str] | str | None = None,
) -> Path:
    """Verify that a PID belongs to KiCad and optionally matches an exact path.

    Recognized process names are the KiCad manager, Eeschema, and PCB Editor.
    The returned path is resolved from the operating system rather than
    inferred from the caller's PID list.
    """
    executable = _process_executable(pid)
    if executable.name.casefold() not in _KICAD_EXECUTABLES:
        raise PluginInstallError(
            f"PID {pid} is {executable}, not a recognized KiCad process."
        )

    if expected_executable is not None:
        expected = os.path.normcase(
            str(Path(expected_executable).expanduser().resolve())
        )
        actual = os.path.normcase(str(executable.expanduser().resolve()))
        if expected != actual:
            raise PluginInstallError(
                f"PID {pid} executable mismatch: expected {expected}, found {actual}."
            )

    return executable


def _pid_is_alive(pid: int) -> bool:
    """Return whether a PID still exists, treating access denial as alive."""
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
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


def wait_for_hosts(hosts: HostProcessSet) -> None:
    """Revalidate and wait for every listed KiCad process to exit.

    Processes which exited before the helper began are already safe to ignore.
    Each remaining PID is checked again before the wait begins.
    """
    expected = hosts.expected_by_pid
    active: list[tuple[int, Path | None]] = []

    for pid in hosts.pids:
        if not _pid_is_alive(pid):
            continue
        try:
            verify_kicad_process(pid, expected.get(pid))
        except PluginInstallError:
            if not _pid_is_alive(pid):
                continue
            raise
        active.append((pid, expected.get(pid)))

    def wait_for_one(entry: tuple[int, Path | None]) -> None:
        pid, expected_executable = entry
        if not _pid_is_alive(pid):
            return
        try:
            verify_kicad_process(pid, expected_executable)
        except PluginInstallError:
            if not _pid_is_alive(pid):
                return
            raise
        modloader.wait_for_process_exit(pid)

    if not active:
        return

    with concurrent.futures.ThreadPoolExecutor(max_workers=len(active)) as pool:
        futures = [pool.submit(wait_for_one, process) for process in active]
        for future in futures:
            future.result()

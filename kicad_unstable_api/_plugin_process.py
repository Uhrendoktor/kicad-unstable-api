"""KiCad process identity and exit coordination."""

from __future__ import annotations

import math
import os
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Mapping

import psutil

from ._plugin_types import PluginInstallError


_KICAD_EXECUTABLES = {
    "kicad", "kicad.exe",
    "kicad-nightly", "kicad-nightly.exe",
    "eeschema", "eeschema.exe",
    "eeschema-nightly", "eeschema-nightly.exe",
    "pcbnew", "pcbnew.exe",
    "pcbnew-nightly", "pcbnew-nightly.exe",
}
_PROCESS_START_TOLERANCE = 0.01


@dataclass(frozen=True, slots=True)
class HostProcessSet:
    """The KiCad processes that may have this installation's KIFACE modules loaded."""

    pids: tuple[int, ...]
    expected_executables: tuple[tuple[int, Path], ...] = ()
    process_start_times: tuple[tuple[int, float], ...] = ()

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

        start_times = {}
        for pid in pids:
            _, executable, started = _process_snapshot(pid)
            _validate_kicad_executable(pid, executable, expected.get(pid))
            start_times[pid] = started
        return cls(pids, tuple(sorted(expected.items())), tuple(sorted(start_times.items())))

    @property
    def expected_by_pid(self) -> dict[int, Path]:
        return dict(self.expected_executables)

    @property
    def start_times_by_pid(self) -> dict[int, float]:
        return dict(self.process_start_times)

    def to_payload(self) -> dict[str, object]:
        return {
            "host_pids": list(self.pids),
            "expected_executables": {
                str(pid): str(path) for pid, path in self.expected_executables
            },
            "process_start_times": {
                str(pid): started for pid, started in self.process_start_times
            },
        }

    @classmethod
    def from_payload(cls, payload: object) -> HostProcessSet:
        if not isinstance(payload, dict):
            raise PluginInstallError("Deferred request has no valid host process data.")

        raw_pids = payload.get("host_pids")
        raw_expected = payload.get("expected_executables", {})
        raw_start_times = payload.get("process_start_times")
        if not isinstance(raw_pids, list) or not isinstance(raw_expected, dict) or not isinstance(raw_start_times, dict):
            raise PluginInstallError("Deferred request contains invalid host process data.")
        if any(not isinstance(pid, int) or isinstance(pid, bool) for pid in raw_pids):
            raise PluginInstallError("Deferred request contains a non-integer host PID.")
        if any(
            not isinstance(pid, str) or not pid.isdecimal()
            or not isinstance(path, str) or not path
            for pid, path in raw_expected.items()
        ):
            raise PluginInstallError("Deferred request contains invalid executable identities.")

        start_times = {}
        for raw_pid, raw_started in raw_start_times.items():
            try:
                started = float(raw_started)
            except (TypeError, ValueError, OverflowError) as exc:
                raise PluginInstallError("Deferred request contains invalid process start times.") from exc
            if (
                not isinstance(raw_pid, str) or not raw_pid.isdecimal()
                or isinstance(raw_started, bool)
                or not isinstance(raw_started, (int, float))
                or not math.isfinite(started) or started <= 0
            ):
                raise PluginInstallError("Deferred request contains invalid process start times.")
            start_times[int(raw_pid)] = started

        pids = normalize_host_pids(raw_pids)
        if set(start_times) != set(pids):
            raise PluginInstallError("Deferred request must record a start time for every host PID.")

        expected = {
            int(raw_pid): Path(raw_path).expanduser().resolve()
            for raw_pid, raw_path in raw_expected.items()
        }
        unknown = set(expected) - set(pids)
        if unknown:
            raise PluginInstallError(
                "Expected executable paths were supplied for unknown PID(s): "
                + ", ".join(str(pid) for pid in sorted(unknown))
            )
        return cls(pids, tuple(sorted(expected.items())), tuple(sorted(start_times.items())))


def normalize_host_pids(host_pids: int | Iterable[int]) -> tuple[int, ...]:
    """Normalize one PID or an iterable while rejecting invalid and duplicate values."""
    values = (host_pids,) if isinstance(host_pids, int) else tuple(host_pids)
    result = []
    seen = set()
    for value in values:
        if not isinstance(value, int) or isinstance(value, bool) or value <= 0:
            raise PluginInstallError("KiCad host PIDs must be positive integers.")
        if value not in seen:
            result.append(value)
            seen.add(value)
    if not result:
        raise PluginInstallError("At least one KiCad host PID is required.")
    return tuple(result)


def _process_snapshot(pid: int) -> tuple[psutil.Process, Path, float]:
    """Read executable and creation time from the same PID-guarded process object."""
    if not isinstance(pid, int) or isinstance(pid, bool) or pid <= 0:
        raise PluginInstallError("PID must be a positive integer.")
    try:
        process = psutil.Process(pid)
        with process.oneshot():
            started = process.create_time()
            executable = process.exe()
    except psutil.NoSuchProcess as exc:
        raise PluginInstallError(f"Process {pid} no longer exists.") from exc
    except psutil.AccessDenied as exc:
        raise PluginInstallError(f"Cannot inspect process {pid}: access denied.") from exc
    except psutil.Error as exc:
        raise PluginInstallError(f"Cannot inspect process {pid}: {exc}") from exc
    if not executable or not math.isfinite(started):
        raise PluginInstallError(f"Process {pid} returned an invalid identity.")
    return process, Path(executable), float(started)


def _validate_kicad_executable(
    pid: int,
    executable: Path,
    expected_executable: os.PathLike[str] | str | None = None,
) -> None:
    if executable.name.casefold() not in _KICAD_EXECUTABLES:
        raise PluginInstallError(f"PID {pid} is {executable}, not a recognized KiCad process.")
    if expected_executable is not None:
        expected = os.path.normcase(str(Path(expected_executable).expanduser().resolve()))
        actual = os.path.normcase(str(executable.expanduser().resolve()))
        if expected != actual:
            raise PluginInstallError(f"PID {pid} executable mismatch: expected {expected}, found {actual}.")


def verify_kicad_process(
    pid: int,
    expected_executable: os.PathLike[str] | str | None = None,
) -> Path:
    """Verify a PID belongs to KiCad and optionally matches an exact executable path."""
    _, executable, _ = _process_snapshot(pid)
    _validate_kicad_executable(pid, executable, expected_executable)
    return executable


def _pid_is_alive(pid: int) -> bool:
    """Return whether a PID exists; access denial is treated as alive."""
    try:
        return psutil.Process(pid).is_running()
    except psutil.NoSuchProcess:
        return False
    except psutil.AccessDenied:
        return True
    except psutil.Error as exc:
        raise PluginInstallError(f"Cannot inspect process {pid}: {exc}") from exc


def _host_is_alive(hosts: HostProcessSet, pid: int) -> bool:
    """Check that the PID still belongs to the original KiCad process."""
    expected_start = hosts.start_times_by_pid.get(pid)
    if expected_start is None:
        return _pid_is_alive(pid)
    try:
        return math.isclose(
            psutil.Process(pid).create_time(),
            expected_start,
            rel_tol=0.0,
            abs_tol=_PROCESS_START_TOLERANCE,
        )
    except psutil.NoSuchProcess:
        return False
    except psutil.AccessDenied as exc:
        raise PluginInstallError(f"Cannot verify the identity of KiCad process {pid}: access denied.") from exc
    except psutil.Error as exc:
        raise PluginInstallError(f"Cannot verify the identity of KiCad process {pid}: {exc}") from exc


def _is_kicad_process_name(name: str) -> bool:
    basename = Path(name.strip().strip('"')).name.casefold()
    if basename in _KICAD_EXECUTABLES:
        return True
    return len(basename) == 15 and any(
        executable.startswith(basename) for executable in _KICAD_EXECUTABLES
    )


def _enumerate_kicad_pids() -> tuple[int, ...]:
    """Find visible KiCad processes using psutil on every supported platform."""
    pids = set()
    try:
        for process in psutil.process_iter(["pid", "name"]):
            try:
                info = process.info
            except psutil.NoSuchProcess:
                continue
            except psutil.AccessDenied as exc:
                raise PluginInstallError("Cannot complete the KiCad process scan: access denied.") from exc
            name = info.get("name") if isinstance(info, dict) else None
            pid = info.get("pid") if isinstance(info, dict) else None
            if not isinstance(name, str):
                raise PluginInstallError("Cannot complete the KiCad process scan: a process name is unavailable.")
            if isinstance(pid, int) and pid > 0 and _is_kicad_process_name(name):
                pids.add(pid)
    except psutil.Error as exc:
        raise PluginInstallError(f"Cannot enumerate KiCad processes: {exc}") from exc
    return tuple(sorted(pids))


def _contains_kiface_modules(directory: Path) -> bool:
    suffix = ".dll" if os.name == "nt" else ".kiface"
    return all(
        (directory / f"{module}{suffix}").is_file()
        and not (directory / f"{module}{suffix}").is_symlink()
        for module in ("_eeschema", "_pcbnew")
    )


def _kiface_directory_for_executable(executable: os.PathLike[str] | str) -> Path:
    """Resolve the standard KIFACE directory for an installed KiCad executable."""
    path = Path(executable).expanduser().resolve()
    if sys.platform == "darwin":
        for ancestor in path.parents:
            if ancestor.name.casefold() == "contents":
                candidate = ancestor / "PlugIns"
                if _contains_kiface_modules(candidate):
                    return candidate.resolve()
        raise PluginInstallError(
            f"Cannot find the KiCad KIFACE bundle beside executable {path}; "
            "supply an explicit KiCadHostAdapter for custom layouts."
        )
    candidate = path.parent
    if not _contains_kiface_modules(candidate):
        raise PluginInstallError(
            f"Expected _eeschema and _pcbnew KIFACE modules beside {path}, "
            "but they were not found. Supply an explicit KiCadHostAdapter for custom layouts."
        )
    return candidate.resolve()


def discover_kicad_host() -> tuple[Path, HostProcessSet]:
    """Discover the KiCad installation and all visible processes using its KIFACE modules."""
    if not os.environ.get("KICAD_API_SOCKET"):
        raise PluginInstallError(
            "Automatic host discovery requires KICAD_API_SOCKET. Launch this "
            "add-on from KiCad or pass an explicit KiCadHostAdapter."
        )

    parent_pid = os.getppid()
    parent_executable = verify_kicad_process(parent_pid)
    install_dir = _kiface_directory_for_executable(parent_executable)
    candidates = set(_enumerate_kicad_pids())
    candidates.add(parent_pid)

    pids = []
    expected = {}
    for pid in sorted(candidates):
        try:
            executable = verify_kicad_process(pid)
        except PluginInstallError:
            if not _pid_is_alive(pid):
                continue
            raise
        try:
            process_install_dir = _kiface_directory_for_executable(executable)
        except PluginInstallError:
            if pid == parent_pid:
                raise
            continue
        if process_install_dir == install_dir:
            pids.append(pid)
            expected[pid] = executable

    if parent_pid not in pids:
        raise PluginInstallError(
            "The KiCad process that launched this IPC add-on was not present in the discovered host set."
        )
    return install_dir, HostProcessSet.verify(pids, expected)


def wait_for_hosts(hosts: HostProcessSet) -> None:
    """Revalidate each recorded process and wait until all original hosts exit."""
    processes = []
    expected = hosts.expected_by_pid
    start_times = hosts.start_times_by_pid
    for pid in hosts.pids:
        if not _host_is_alive(hosts, pid):
            continue
        try:
            process, executable, started = _process_snapshot(pid)
            _validate_kicad_executable(pid, executable, expected.get(pid))
            original_start = start_times.get(pid)
            if original_start is not None and not math.isclose(
                started, original_start, rel_tol=0.0, abs_tol=_PROCESS_START_TOLERANCE
            ):
                raise PluginInstallError(f"PID {pid} no longer identifies the original KiCad process.")
        except PluginInstallError:
            if not _host_is_alive(hosts, pid):
                continue
            raise
        processes.append(process)
    if processes:
        psutil.wait_procs(processes)

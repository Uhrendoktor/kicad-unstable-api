"""Linux X11 and Wayland window targeting for graceful KiCad shutdown.

This module contains compositor/window-manager discovery and PID verification.
The restart orchestrator decides when to use a backend and when to fall back.
"""

from __future__ import annotations

import json
import os
import shutil
import subprocess

from ._plugin_process import HostProcessSet, _host_is_alive
from ._plugin_types import PluginInstallError


def _filter_linux_transient_windows(
    windows_by_pid: dict[int, list[str]],
) -> dict[int, list[str]]:
    """Exclude X11 transient dialogs so a pending save prompt is not closed."""
    xprop = shutil.which("xprop")
    if xprop is None:
        raise PluginInstallError(
            "Cannot safely request KiCad close because xprop is unavailable; "
            "install x11-utils or close KiCad manually."
        )

    main_windows: dict[int, list[str]] = {}
    for pid, window_ids in windows_by_pid.items():
        main_windows[pid] = []
        for window_id in window_ids:
            try:
                result = subprocess.run(
                    [xprop, "-id", window_id, "WM_TRANSIENT_FOR"],
                    check=False,
                    capture_output=True,
                    text=True,
                )
            except OSError as exc:
                raise PluginInstallError(
                    f"Cannot inspect X11 window {window_id}: {exc}"
                ) from exc
            if result.returncode != 0:
                details = result.stderr.strip()
                raise PluginInstallError(
                    f"Cannot inspect X11 window {window_id} with xprop"
                    + (f": {details}" if details else ".")
                )

            property_text = result.stdout.casefold()
            if "not found" in property_text or "window id # 0x0" in property_text:
                main_windows[pid].append(window_id)
            elif "window id #" not in property_text:
                raise PluginInstallError(
                    f"Cannot determine whether X11 window {window_id} is a modal dialog."
                )
            # A nonzero WM_TRANSIENT_FOR means the window is owned by another
            # window. Leave it untouched so KiCad's save/close prompts survive.
    missing = [str(pid) for pid, entries in main_windows.items() if not entries]
    if missing:
        raise PluginInstallError(
            "Cannot find a non-modal KiCad window for PID(s): "
            + ", ".join(missing)
            + ". No close requests were sent."
        )
    return main_windows


def _linux_windows_by_pid(hosts: HostProcessSet) -> tuple[str, dict[int, list[str]]]:
    """Collect X11 window IDs, including minimized windows, by recorded KiCad PID."""
    xdotool = shutil.which("xdotool")
    wmctrl = shutil.which("wmctrl")
    live_pids = [pid for pid in hosts.pids if _host_is_alive(hosts, pid)]
    windows = {pid: [] for pid in live_pids}

    if xdotool:
        for pid in live_pids:
            result = subprocess.run(
                [xdotool, "search", "--pid", str(pid)],
                check=False,
                capture_output=True,
                text=True,
            )
            if result.returncode not in (0, 1):
                raise PluginInstallError(
                    f"Cannot locate KiCad windows for PID {pid}: {result.stderr.strip()}"
                )
            if result.returncode == 0:
                windows[pid].extend(line.strip() for line in result.stdout.splitlines() if line.strip())
        if all(windows.values()):
            return "xdotool", _filter_linux_transient_windows(windows)

    if wmctrl:
        # xdotool may have returned a partial set. Rebuild the map from wmctrl
        # rather than extending it, otherwise those windows can receive two
        # close requests and potentially repeat a pending save prompt.
        windows = {pid: [] for pid in live_pids}
        try:
            result = subprocess.run(
                [wmctrl, "-lp"],
                check=False,
                capture_output=True,
                text=True,
            )
        except OSError as exc:
            raise PluginInstallError(f"Cannot enumerate KiCad X11 windows: {exc}") from exc
        if result.returncode != 0:
            details = result.stderr.strip()
            raise PluginInstallError(
                "wmctrl could not enumerate KiCad X11 windows"
                + (f": {details}" if details else ".")
            )
        for line in result.stdout.splitlines():
            fields = line.split(maxsplit=3)
            if len(fields) >= 3 and fields[2].isdecimal():
                pid = int(fields[2])
                if pid in windows:
                    windows[pid].append(fields[0])
        if all(windows.values()):
            return "wmctrl", _filter_linux_transient_windows(windows)

    missing = [str(pid) for pid, entries in windows.items() if not entries]
    if not live_pids:
        return "none", windows
    raise PluginInstallError(
        "Cannot find an X11 window for every KiCad process "
        f"(missing PID(s): {', '.join(missing)}). No close requests were sent."
    )


def _run_wayland_command(
    command: list[str],
    *,
    action: str,
) -> subprocess.CompletedProcess[str]:
    """Run a bounded compositor IPC query/action and normalize failures."""
    try:
        result = subprocess.run(
            command,
            check=False,
            capture_output=True,
            text=True,
            timeout=10,
        )
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise PluginInstallError(f"Cannot {action}: {exc}") from exc
    if result.returncode != 0:
        details = result.stderr.strip() or result.stdout.strip()
        suffix = f": {details}" if details else f" (exit code {result.returncode})."
        raise PluginInstallError(f"{action[:1].upper() + action[1:]}{suffix}")
    return result


def _live_wayland_pids(hosts: HostProcessSet) -> list[int]:
    """Return recorded host PIDs that are still running."""
    return [pid for pid in hosts.pids if _host_is_alive(hosts, pid)]


def _validate_wayland_window_counts(
    windows: dict[int, list[str]],
) -> dict[int, list[str]]:
    """Require one unambiguous toplevel per process before any close request."""
    missing = [str(pid) for pid, entries in windows.items() if not entries]
    if missing:
        raise PluginInstallError(
            "Cannot find a Wayland window for every KiCad process "
            f"(missing PID(s): {', '.join(missing)}). No close requests were sent."
        )
    ambiguous = [
        f"{pid} ({len(entries)} windows)"
        for pid, entries in windows.items()
        if len(entries) != 1
    ]
    if ambiguous:
        raise PluginInstallError(
            "Cannot safely close Wayland windows because a KiCad process has "
            "multiple toplevels and this compositor backend cannot reliably "
            "distinguish its main frame from modal dialogs: "
            + ", ".join(ambiguous)
            + ". Close KiCad manually (or close the extra dialogs first); "
            "no close requests were sent."
        )
    return windows


def _linux_sway_windows_by_pid(
    hosts: HostProcessSet,
    *,
    executable: str | None = None,
) -> dict[int, list[str]]:
    """Find Sway containers by PID and ignore XWayland transient dialogs.

    Sway exposes process IDs in its IPC tree. Native Wayland dialogs have no
    portable transient marker in this interface, so multiple windows from one
    process are rejected by the common one-window safety check.
    """
    swaymsg = executable or shutil.which("swaymsg")
    if swaymsg is None:
        raise PluginInstallError("Sway IPC is unavailable because swaymsg was not found.")
    live_pids = _live_wayland_pids(hosts)
    windows: dict[int, list[str]] = {pid: [] for pid in live_pids}
    if not live_pids:
        return windows

    result = _run_wayland_command(
        [swaymsg, "-t", "get_tree"],
        action="query the Sway window tree",
    )
    try:
        tree = json.loads(result.stdout)
    except (TypeError, ValueError) as exc:
        raise PluginInstallError("Sway returned invalid JSON for its window tree.") from exc
    if not isinstance(tree, dict):
        raise PluginInstallError("Sway returned an invalid window tree object.")

    def visit(node: object) -> None:
        if not isinstance(node, dict):
            return
        pid = node.get("pid")
        is_kicad_window = (
            type(pid) is int
            and pid in windows
            and node.get("type") in {"con", "floating_con"}
        )
        if is_kicad_window:
            properties = node.get("window_properties")
            transient_for = (
                properties.get("transient_for")
                if isinstance(properties, dict)
                else None
            )
            # Leave XWayland dialogs alone; native dialogs are covered by the
            # one-toplevel-per-process check below.
            if transient_for in (None, 0, "0", "0x0", "0x00000000"):
                container_id = node.get("id")
                if type(container_id) is int and container_id > 0:
                    windows[pid].append(str(container_id))
        for key in ("nodes", "floating_nodes"):
            children = node.get(key)
            if isinstance(children, list):
                for child in children:
                    visit(child)

    visit(tree)
    return _validate_wayland_window_counts(windows)


def _linux_hyprland_windows_by_pid(
    hosts: HostProcessSet,
    *,
    executable: str | None = None,
) -> dict[int, list[str]]:
    """Find Hyprland client addresses by PID.

    Hyprland exposes process ownership through its clients JSON, but not a
    portable parent/transient relation. Multiple windows for one process are
    therefore rejected rather than closing an ambiguous modal dialog.
    """
    hyprctl = executable or shutil.which("hyprctl")
    if hyprctl is None:
        raise PluginInstallError(
            "Hyprland IPC is unavailable because hyprctl was not found."
        )
    live_pids = _live_wayland_pids(hosts)
    windows: dict[int, list[str]] = {pid: [] for pid in live_pids}
    if not live_pids:
        return windows

    result = _run_wayland_command(
        [hyprctl, "-j", "clients"],
        action="query Hyprland clients",
    )
    try:
        clients = json.loads(result.stdout)
    except (TypeError, ValueError) as exc:
        raise PluginInstallError("Hyprland returned invalid JSON for its clients.") from exc
    if not isinstance(clients, list):
        raise PluginInstallError("Hyprland returned an invalid clients list.")

    for client in clients:
        if not isinstance(client, dict):
            continue
        pid = client.get("pid")
        address = client.get("address")
        if type(pid) is int and pid in windows and isinstance(address, str):
            address = address.strip()
            if address and not any(character.isspace() for character in address):
                windows[pid].append(address)
    return _validate_wayland_window_counts(windows)


def _linux_wdotool_windows_by_pid(
    hosts: HostProcessSet,
    *,
    executable: str,
) -> dict[int, list[str]]:
    """Use wdotool only when its selected backend advertises verifiable PID support."""
    live_pids = _live_wayland_pids(hosts)
    windows: dict[int, list[str]] = {pid: [] for pid in live_pids}
    if not live_pids:
        return windows

    report_result = _run_wayland_command(
        [executable, "capabilities"],
        action="inspect wdotool backend capabilities",
    )
    try:
        report = json.loads(report_result.stdout)
    except (TypeError, ValueError) as exc:
        raise PluginInstallError(
            "wdotool did not return valid JSON capabilities; update wdotool to "
            "a release that supports the capabilities schema."
        ) from exc

    backend = report.get("backend") if isinstance(report, dict) else None
    window = report.get("window") if isinstance(report, dict) else None
    match_by = window.get("match_by") if isinstance(window, dict) else None
    valid_report = (
        isinstance(report, dict)
        and type(report.get("schema_version")) is int
        and report.get("schema_version") == 1
        and isinstance(backend, dict)
        and isinstance(backend.get("selected"), str)
        and bool(backend.get("selected"))
        and isinstance(window, dict)
        and window.get("list") is True
        and window.get("close") is True
        and isinstance(match_by, list)
        and "pid" in match_by
    )
    if not valid_report:
        selected = backend.get("selected") if isinstance(backend, dict) else "unknown"
        raise PluginInstallError(
            f"wdotool backend {selected!r} does not advertise window listing, "
            "window close, and PID matching. This backend cannot safely target "
            "KiCad processes; use a supported compositor IPC or close KiCad manually."
        )

    for pid in live_pids:
        try:
            search = subprocess.run(
                [executable, "search", "--pid", str(pid)],
                check=False,
                capture_output=True,
                text=True,
                timeout=10,
            )
        except (OSError, subprocess.TimeoutExpired) as exc:
            raise PluginInstallError(
                f"Cannot enumerate Wayland windows for KiCad process {pid}: {exc}"
            ) from exc
        if search.returncode not in (0, 1):
            details = search.stderr.strip() or search.stdout.strip()
            raise PluginInstallError(
                f"wdotool could not enumerate Wayland windows for KiCad process {pid}"
                + (f": {details}" if details else ".")
            )
        if search.returncode == 0:
            windows[pid] = list(
                dict.fromkeys(
                    line.strip()
                    for line in search.stdout.splitlines()
                    if line.strip()
                )
            )

    _validate_wayland_window_counts(windows)

    # Independently confirm each opaque toplevel ID resolves back to the
    # recorded process before any close request is issued.
    for pid, entries in windows.items():
        window_id = entries[0]
        result = _run_wayland_command(
            [executable, "getwindowpid", window_id],
            action=f"verify ownership of Wayland window {window_id}",
        )
        try:
            reported_pid = int(result.stdout.strip(), 10)
        except ValueError as exc:
            raise PluginInstallError(
                f"wdotool returned an invalid PID for Wayland window {window_id}."
            ) from exc
        if reported_pid != pid:
            raise PluginInstallError(
                f"wdotool matched Wayland window {window_id} to PID {reported_pid}, "
                f"not the recorded KiCad PID {pid}; no close requests were sent."
            )
    return windows


def _linux_wayland_window_inventory(
    hosts: HostProcessSet,
) -> tuple[str, str, dict[int, list[str]]]:
    """Select and validate the active compositor's Wayland window backend."""
    environment = getattr(os, "environ", {})
    if environment.get("SWAYSOCK"):
        executable = shutil.which("swaymsg")
        if executable is None:
            raise PluginInstallError("Sway IPC is unavailable because swaymsg was not found.")
        return (
            "sway",
            executable,
            _linux_sway_windows_by_pid(hosts, executable=executable),
        )
    if environment.get("HYPRLAND_INSTANCE_SIGNATURE"):
        executable = shutil.which("hyprctl")
        if executable is None:
            raise PluginInstallError(
                "Hyprland IPC is unavailable because hyprctl was not found."
            )
        return (
            "hyprland",
            executable,
            _linux_hyprland_windows_by_pid(hosts, executable=executable),
        )

    executable = shutil.which("wdotool")
    if executable is None:
        raise PluginInstallError(
            "Automatic KiCad close on this Wayland compositor requires Sway IPC, "
            "Hyprland IPC, or a wdotool backend with verified PID and close support. "
            "Close KiCad manually and use restart_command to relaunch it."
        )
    return (
        "wdotool",
        executable,
        _linux_wdotool_windows_by_pid(hosts, executable=executable),
    )


def _request_linux_wayland_close(
    hosts: HostProcessSet,
    *,
    backend: str,
    executable: str,
    windows: dict[int, list[str]],
) -> None:
    """Send compositor-mediated close requests using a validated inventory."""
    # Complete discovery and ownership validation for all PIDs before sending
    # the first request. Native multi-window processes are rejected upstream.
    for pid, window_ids in windows.items():
        for window_id in window_ids:
            if backend == "sway":
                command = [executable, f"[con_id={window_id}] kill"]
                action = f"request a graceful Sway close for KiCad process {pid}"
            elif backend == "hyprland":
                command = [
                    executable,
                    "dispatch",
                    "closewindow",
                    f"address:{window_id}",
                ]
                action = f"request a graceful Hyprland close for KiCad process {pid}"
            else:
                command = [executable, "windowclose", window_id]
                action = f"request a graceful Wayland close for KiCad process {pid}"
            try:
                _run_wayland_command(command, action=action)
            except PluginInstallError:
                if _host_is_alive(hosts, pid):
                    raise

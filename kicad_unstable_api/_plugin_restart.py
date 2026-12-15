"""User confirmation, graceful KiCad window closure, and restart discovery.

The public KiCad IPC API does not expose an application-quit request. This
module therefore uses platform window/application APIs to request a graceful
close through the operating system or active window compositor. It never
terminates a KiCad process.
"""

from __future__ import annotations

import ctypes
import os
import shutil
import subprocess
import sys
from pathlib import Path

from ._plugin_process import HostProcessSet, _host_is_alive, verify_kicad_process
from ._plugin_types import PluginInstallError
from ._plugin_linux_window_control import (
    _filter_linux_transient_windows,
    _linux_hyprland_windows_by_pid,
    _linux_sway_windows_by_pid,
    _linux_wayland_window_inventory,
    _linux_wdotool_windows_by_pid,
    _linux_windows_by_pid,
    _request_linux_wayland_close,
)


_RESTART_TITLE = "Restart KiCad"


def _run_dialog_command(command: list[str], *, title: str) -> bool:
    """Run a desktop confirmation command and return whether the user accepted."""
    try:
        result = subprocess.run(
            command,
            check=False,
            capture_output=True,
            text=True,
        )
    except OSError as exc:
        raise PluginInstallError(f"Cannot display the KiCad restart confirmation: {exc}") from exc

    if result.returncode == 0:
        return True
    if result.returncode == 1:
        return False

    details = result.stderr.strip() or result.stdout.strip()
    suffix = f" ({details})" if details else ""
    raise PluginInstallError(
        f"The {title} confirmation dialog failed with exit code {result.returncode}{suffix}."
    )


def _confirm_with_tkinter(title: str, message: str) -> bool:
    """Fallback confirmation dialog for Linux desktops without zenity/kdialog."""
    try:
        import tkinter
        from tkinter import messagebox

        root = tkinter.Tk()
        root.withdraw()
        root.attributes("-topmost", True)
        try:
            return bool(
                messagebox.askyesno(
                    title,
                    message,
                    parent=root,
                    default=messagebox.NO,
                )
            )
        finally:
            root.destroy()
    except Exception as exc:
        raise PluginInstallError(
            "No supported graphical confirmation dialog is available. "
            "Install zenity or kdialog, or use prompt_for_restart=False and "
            "close KiCad manually."
        ) from exc


def confirm_kicad_restart(operation: str) -> bool:
    """Ask the user before requesting a normal close and restarting KiCad.

    The default button is Cancel on every supported desktop. A declined prompt
    leaves KiCad running and does not create a worker request.
    """
    message = (
        f"{operation} requires KiCad to close and restart.\n\n"
        "Save your work. If you continue, KUA will request a normal close of "
        "all KiCad windows from this installation. KiCad's own save prompts "
        "will remain available. After every affected KiCad process exits and "
        "the file update succeeds, KUA will restart the KiCad project manager.\n\n"
        "Restart KiCad now?"
    )
    if os.name == "nt":
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        user32.MessageBoxW.argtypes = [
            ctypes.c_void_p,
            ctypes.c_wchar_p,
            ctypes.c_wchar_p,
            ctypes.c_uint,
        ]
        user32.MessageBoxW.restype = ctypes.c_int
        # MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2; default to No.
        response = user32.MessageBoxW(None, message, _RESTART_TITLE, 0x00000004 | 0x00000020 | 0x00000100 | 0x00010000 | 0x00040000)
        return response == 6  # IDYES

    if sys.platform == "darwin":
        script = (
            "on run argv\n"
            "  set promptText to item 1 of argv\n"
            "  try\n"
            "    set answer to display dialog promptText with title "
            '"Restart KiCad" buttons {"Cancel", "Restart KiCad"} '
            'default button "Cancel" cancel button "Cancel"\n'
            '    return button returned of answer\n'
            "  on error number -128\n"
            '    return "Cancel"\n'
            "  end try\n"
            "end run"
        )
        try:
            result = subprocess.run(
                ["osascript", "-e", script, message],
                check=False,
                capture_output=True,
                text=True,
            )
        except OSError as exc:
            raise PluginInstallError(f"Cannot display the KiCad restart confirmation: {exc}") from exc
        if result.returncode != 0:
            details = result.stderr.strip()
            raise PluginInstallError(
                "The macOS restart confirmation dialog failed"
                + (f": {details}" if details else ".")
            )
        return result.stdout.strip() == "Restart KiCad"

    zenity = shutil.which("zenity")
    if zenity:
        return _run_dialog_command(
            [
                zenity,
                "--question",
                "--title=Restart KiCad",
                "--text=" + message,
                "--ok-label=Restart KiCad",
                "--cancel-label=Cancel",
                "--default-cancel",
            ],
            title="zenity",
        )

    kdialog = shutil.which("kdialog")
    if kdialog:
        return _run_dialog_command(
            [kdialog, "--title", _RESTART_TITLE, "--defaultno", "--yesno", message],
            title="kdialog",
        )

    return _confirm_with_tkinter(_RESTART_TITLE, message)


def _is_wayland_session() -> bool:
    """Return whether this process was launched in a Wayland desktop session."""
    environment = getattr(os, "environ", {})
    return bool(environment.get("WAYLAND_DISPLAY")) or (
        environment.get("XDG_SESSION_TYPE", "").casefold() == "wayland"
    )


def ensure_graceful_close_supported(hosts: HostProcessSet) -> None:
    """Verify that the current desktop can safely target every recorded KiCad process.

    Wayland support is compositor-specific. Native Sway and Hyprland IPC expose
    process ownership directly. Other desktops may use wdotool only when its
    selected backend advertises PID filtering and close support. All Wayland
    paths require one unambiguous toplevel per process and fail before prompting
    when a process has multiple windows.
    """
    if os.name == "nt":
        return
    if sys.platform == "darwin":
        if shutil.which("osascript") is None:
            raise PluginInstallError("Automatic KiCad close requires macOS osascript.")
        return
    if sys.platform.startswith("linux"):
        environment = getattr(os, "environ", {})
        if _is_wayland_session():
            try:
                _linux_wayland_window_inventory(hosts)
                return
            except PluginInstallError as wayland_error:
                # A Wayland login may also expose XWayland. Use it only when
                # its separate PID/transient-window checks succeed.
                if not environment.get("DISPLAY"):
                    raise
                try:
                    _linux_windows_by_pid(hosts)
                    return
                except PluginInstallError as xwayland_error:
                    raise PluginInstallError(
                        f"{wayland_error} XWayland fallback is also unavailable: "
                        f"{xwayland_error}"
                    ) from xwayland_error

        if not environment.get("DISPLAY"):
            raise PluginInstallError(
                "Automatic KiCad close currently requires an X11 or supported "
                "Wayland session. Close KiCad manually and use restart_command "
                "to relaunch it after the worker finishes."
            )
        if shutil.which("xdotool") is None and shutil.which("wmctrl") is None:
            raise PluginInstallError(
                "Automatic KiCad close on Linux X11 requires xdotool or wmctrl. "
                "Install a supported tool, or close KiCad manually and use "
                "restart_command to relaunch it after the worker finishes."
            )
        if shutil.which("xprop") is None:
            raise PluginInstallError(
                "Automatic KiCad close on Linux X11 requires xprop "
                "(usually provided by x11-utils) so existing modal save dialogs "
                "can be left alone."
            )
        return
    raise PluginInstallError(
        f"Automatic graceful KiCad close is unsupported on {sys.platform!r}."
    )


def _windows_windows_by_pid(hosts: HostProcessSet) -> dict[int, list[int]]:
    """Collect top-level Windows GUI handles for each still-running host PID."""
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    hwnd_type = ctypes.c_void_p
    pid_type = ctypes.c_uint32
    callback_type = ctypes.WINFUNCTYPE(ctypes.c_int, hwnd_type, ctypes.c_void_p)

    user32.EnumWindows.argtypes = [callback_type, ctypes.c_void_p]
    user32.EnumWindows.restype = ctypes.c_bool
    user32.GetWindowThreadProcessId.argtypes = [hwnd_type, ctypes.POINTER(pid_type)]
    user32.GetWindowThreadProcessId.restype = ctypes.c_uint32
    user32.IsWindowVisible.argtypes = [hwnd_type]
    user32.IsWindowVisible.restype = ctypes.c_int
    user32.GetWindow.argtypes = [hwnd_type, ctypes.c_uint]
    user32.GetWindow.restype = hwnd_type

    wanted = {pid for pid in hosts.pids if _host_is_alive(hosts, pid)}
    windows = {pid: [] for pid in wanted}

    @callback_type
    def collect(hwnd: int, _parameter: int) -> bool:
        if not user32.IsWindowVisible(hwnd) or user32.GetWindow(hwnd, 4):
            # Ignore owned dialogs so an already-open save prompt is not
            # dismissed by the restart request. The main KiCad frame receives
            # WM_CLOSE and can present its normal save prompts itself.
            return True
        owner_pid = pid_type()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner_pid))
        if owner_pid.value in windows:
            windows[owner_pid.value].append(int(hwnd))
        return True

    if not user32.EnumWindows(collect, None):
        error = ctypes.get_last_error()
        raise PluginInstallError(f"Cannot enumerate KiCad windows (Windows error {error}).")
    return windows


def request_kicad_close(hosts: HostProcessSet) -> None:
    """Request a normal GUI close for every recorded KiCad process.

    Windows receives WM_CLOSE, macOS receives Command-Q through System Events,
    and Linux X11 receives a window-manager close request. Wayland uses native
    Sway/Hyprland IPC or a wdotool backend that advertises PID filtering and
    close support. Each process must map to exactly one unambiguous toplevel;
    otherwise no close request is sent. Requests are graceful and never force
    process termination, so KiCad handles any close/save confirmation itself.
    """
    expected = hosts.expected_by_pid
    live_pids: list[int] = []
    for pid in hosts.pids:
        if not _host_is_alive(hosts, pid):
            continue
        verify_kicad_process(pid, expected.get(pid))
        live_pids.append(pid)
    if not live_pids:
        return

    if os.name == "nt":
        windows = _windows_windows_by_pid(hosts)
        missing = [
            str(pid) for pid in live_pids
            if _host_is_alive(hosts, pid) and not windows.get(pid)
        ]
        if missing:
            raise PluginInstallError(
                "Cannot find a visible KiCad window for PID(s): "
                + ", ".join(missing)
                + ". No close requests were sent."
            )
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        user32.PostMessageW.argtypes = [
            ctypes.c_void_p,
            ctypes.c_uint,
            ctypes.c_size_t,
            ctypes.c_ssize_t,
        ]
        user32.PostMessageW.restype = ctypes.c_int
        for pid, handles in windows.items():
            for hwnd in handles:
                if not user32.PostMessageW(hwnd, 0x0010, 0, 0):  # WM_CLOSE
                    if _host_is_alive(hosts, pid):
                        error = ctypes.get_last_error()
                        raise PluginInstallError(
                            f"Cannot request KiCad window close for PID {pid} "
                            f"(Windows error {error})."
                        )
        return

    if sys.platform == "darwin":
        script = (
            "on run argv\n"
            "  tell application \"System Events\"\n"
            "    repeat with rawPid in argv\n"
            "      set targetPid to rawPid as integer\n"
            "      try\n"
            "        set targetProcess to first application process whose unix id is targetPid\n"
            "        set frontmost of targetProcess to true\n"
            "        tell targetProcess to keystroke \"q\" using {command down}\n"
            "      on error errorMessage number errorNumber\n"
            "        if errorNumber is not -1728 then\n"
            "          error errorMessage number errorNumber\n"
            "        end if\n"
            "      end try\n"
            "    end repeat\n"
            "  end tell\n"
            "end run"
        )
        result = subprocess.run(
            ["osascript", "-e", script, *[str(pid) for pid in live_pids]],
            check=False,
            capture_output=True,
            text=True,
        )
        if result.returncode != 0:
            details = result.stderr.strip()
            raise PluginInstallError(
                "macOS could not request a graceful KiCad quit"
                + (f": {details}" if details else ".")
            )
        return

    if sys.platform.startswith("linux"):
        if _is_wayland_session():
            try:
                backend, executable, wayland_windows = _linux_wayland_window_inventory(hosts)
            except PluginInstallError as wayland_error:
                if not getattr(os, "environ", {}).get("DISPLAY"):
                    raise
                try:
                    command, windows = _linux_windows_by_pid(hosts)
                except PluginInstallError as xwayland_error:
                    raise PluginInstallError(
                        f"{wayland_error} XWayland fallback is also unavailable: "
                        f"{xwayland_error}"
                    ) from xwayland_error
            else:
                _request_linux_wayland_close(
                    hosts,
                    backend=backend,
                    executable=executable,
                    windows=wayland_windows,
                )
                return
        else:
            command, windows = _linux_windows_by_pid(hosts)
        if command == "none":
            return
        if command == "xdotool":
            executable = shutil.which("xdotool")
            assert executable is not None
            for pid, entries in windows.items():
                for window_id in entries:
                    result = subprocess.run(
                        [executable, "windowquit", window_id],
                        check=False,
                        capture_output=True,
                        text=True,
                    )
                    if result.returncode != 0 and _host_is_alive(hosts, pid):
                        raise PluginInstallError(
                            "xdotool could not request a KiCad window close: "
                            + result.stderr.strip()
                        )
        else:
            executable = shutil.which("wmctrl")
            assert executable is not None
            for pid, entries in windows.items():
                for window_id in entries:
                    result = subprocess.run(
                        [executable, "-ic", window_id],
                        check=False,
                        capture_output=True,
                        text=True,
                    )
                    if result.returncode != 0 and _host_is_alive(hosts, pid):
                        raise PluginInstallError(
                            "wmctrl could not request a KiCad window close: "
                            + result.stderr.strip()
                        )
        return

    raise PluginInstallError(
        f"Automatic graceful KiCad close is unsupported on {sys.platform!r}."
    )


def discover_kicad_restart_command(
    install_dir: os.PathLike[str] | str,
    hosts: HostProcessSet | None = None,
) -> tuple[str, ...]:
    """Find the KiCad project-manager launcher associated with a KIFACE directory.

    Use restart_command explicitly for custom builds or installations where the
    manager executable cannot be inferred safely.
    """
    root = Path(install_dir).expanduser().resolve()

    if sys.platform == "darwin":
        for ancestor in (root, *root.parents):
            if ancestor.suffix.casefold() == ".app":
                if (ancestor / "Contents" / "MacOS" / "kicad").is_file():
                    opener = shutil.which("open")
                    if opener:
                        return (opener, "-a", str(ancestor))
        raise PluginInstallError(
            "Cannot locate the KiCad.app bundle for automatic restart; "
            "pass restart_command explicitly."
        )

    executable_names = (
        ("kicad.exe", "kicad-nightly.exe")
        if os.name == "nt"
        else ("kicad", "kicad-nightly")
    )
    if hosts is not None:
        for executable in hosts.expected_by_pid.values():
            if executable.name.casefold() in executable_names:
                return (str(executable),)

    candidates = tuple(
        parent / name
        for parent in (
            root,
            root.parent,
            root.parent / "kicad",
            root.parent.parent / "kicad",
        )
        for name in executable_names
    )
    for candidate in candidates:
        if candidate.is_file() and (os.name == "nt" or os.access(candidate, os.X_OK)):
            return (str(candidate.resolve()),)

    expected_launcher_names = " or ".join(executable_names)
    raise PluginInstallError(
        f"Cannot locate {expected_launcher_names} beside the KIFACE installation "
        f"at {root}; pass restart_command explicitly."
    )

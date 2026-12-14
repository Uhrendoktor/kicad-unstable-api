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

from ._plugin_process import HostProcessSet, _pid_is_alive, verify_kicad_process
from ._plugin_types import PluginInstallError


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


def ensure_graceful_close_supported() -> None:
    """Fail before prompting if this platform cannot request normal window close."""
    if os.name == "nt":
        return
    if sys.platform == "darwin":
        if shutil.which("osascript") is None:
            raise PluginInstallError("Automatic KiCad close requires macOS osascript.")
        return
    if sys.platform.startswith("linux"):
        # Prefer the compositor's Wayland window-control backend. A Wayland
        # session can also expose XWayland, so retain the X11 path as a
        # compatibility fallback for KiCad processes using XWayland.
        if _is_wayland_session() and shutil.which("wdotool") is not None:
            return

        if not getattr(os, "environ", {}).get("DISPLAY"):
            if _is_wayland_session():
                raise PluginInstallError(
                    "Automatic KiCad close on Linux Wayland requires wdotool with "
                    "a backend supported by the active compositor. Install wdotool, "
                    "or close KiCad manually and use restart_command to relaunch it "
                    "after the worker finishes."
                )
            raise PluginInstallError(
                "Automatic KiCad close currently requires an X11 display. "
                "Close KiCad manually and use restart_command to relaunch it "
                "after the worker finishes."
            )
        if shutil.which("xdotool") is None and shutil.which("wmctrl") is None:
            raise PluginInstallError(
                "Automatic KiCad close on Linux requires wdotool for Wayland, or "
                "xdotool/wmctrl for X11 and XWayland. Install a supported tool, "
                "or close KiCad manually and use restart_command to relaunch it "
                "after the worker finishes."
            )
        if shutil.which("xprop") is None:
            raise PluginInstallError(
                "Automatic KiCad close on Linux X11/XWayland requires xprop "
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

    wanted = {pid for pid in hosts.pids if _pid_is_alive(pid)}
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
    live_pids = [pid for pid in hosts.pids if _pid_is_alive(pid)]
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


def _linux_wayland_windows_by_pid(
    hosts: HostProcessSet,
    *,
    executable: str | None = None,
) -> dict[int, list[str]]:
    """Collect Wayland toplevel IDs for each recorded KiCad process using wdotool.

    The compositor-specific backend is responsible for resolving native
    Wayland windows. X11 window IDs are not valid inputs to this function.
    """
    wdotool = executable or shutil.which("wdotool")
    if wdotool is None:
        raise PluginInstallError(
            "Automatic KiCad close on Wayland requires wdotool; close KiCad "
            "manually and use restart_command to relaunch it after the worker finishes."
        )

    live_pids = [pid for pid in hosts.pids if _pid_is_alive(pid)]
    windows: dict[int, list[str]] = {pid: [] for pid in live_pids}
    for pid in live_pids:
        try:
            result = subprocess.run(
                [wdotool, "search", "--pid", str(pid)],
                check=False,
                capture_output=True,
                text=True,
            )
        except OSError as exc:
            raise PluginInstallError(
                f"Cannot enumerate Wayland windows for KiCad process {pid}: {exc}"
            ) from exc

        if result.returncode not in (0, 1):
            details = result.stderr.strip() or result.stdout.strip()
            raise PluginInstallError(
                f"wdotool could not enumerate Wayland windows for KiCad process {pid}"
                + (f": {details}" if details else ".")
            )
        if result.returncode == 0:
            # Search results are compositor-owned opaque IDs. Pass them back
            # unchanged; unlike X11, they are not hexadecimal window handles.
            windows[pid] = list(
                dict.fromkeys(
                    line.strip()
                    for line in result.stdout.splitlines()
                    if line.strip()
                )
            )

    missing = [str(pid) for pid, entries in windows.items() if not entries]
    if missing:
        raise PluginInstallError(
            "Cannot find a Wayland window for every KiCad process "
            f"(missing PID(s): {', '.join(missing)}). No close requests were sent."
        )

    return windows


def _request_linux_wayland_close(hosts: HostProcessSet, executable: str) -> None:
    """Send compositor-mediated graceful close requests to recorded KiCad windows."""
    windows = _linux_wayland_windows_by_pid(hosts, executable=executable)
    # Complete discovery for every PID before sending the first request. This
    # avoids a partial close if a process cannot be resolved by the compositor.
    for pid, window_ids in windows.items():
        for window_id in window_ids:
            result = subprocess.run(
                [executable, "windowclose", window_id],
                check=False,
                capture_output=True,
                text=True,
            )
            if result.returncode != 0 and _pid_is_alive(pid):
                details = result.stderr.strip() or result.stdout.strip()
                raise PluginInstallError(
                    f"wdotool could not request a graceful close for KiCad process {pid}"
                    + (f": {details}" if details else ".")
                )


def request_kicad_close(hosts: HostProcessSet) -> None:
    """Request a normal GUI close for every recorded KiCad process.

    Windows receives WM_CLOSE, macOS receives Command-Q through System Events,
    Linux X11 receives a window-manager close request, and Linux Wayland uses
    compositor-mediated close requests through wdotool. The X11 path filters
    WM_TRANSIENT_FOR dialogs; Wayland backends may also report application
    dialogs as toplevels. Every request is a normal close request, never a
    forced process termination, and KiCad handles any close/save confirmation
    it presents in response.
    """
    expected = hosts.expected_by_pid
    live_pids: list[int] = []
    for pid in hosts.pids:
        if not _pid_is_alive(pid):
            continue
        verify_kicad_process(pid, expected.get(pid))
        live_pids.append(pid)
    if not live_pids:
        return

    if os.name == "nt":
        windows = _windows_windows_by_pid(hosts)
        missing = [
            str(pid) for pid in live_pids
            if _pid_is_alive(pid) and not windows.get(pid)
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
                    if _pid_is_alive(pid):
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
            wdotool = shutil.which("wdotool")
            if wdotool is not None:
                _request_linux_wayland_close(hosts, wdotool)
                return
            if not getattr(os, "environ", {}).get("DISPLAY"):
                raise PluginInstallError(
                    "Automatic KiCad close on this Wayland session requires wdotool. "
                    "No close requests were sent; close KiCad manually and use "
                    "restart_command to relaunch it after the worker finishes."
                )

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
                    if result.returncode != 0 and _pid_is_alive(pid):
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
                    if result.returncode != 0 and _pid_is_alive(pid):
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

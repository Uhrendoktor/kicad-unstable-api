from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from kicad_unstable_api import _plugin_linux_window_control, _plugin_restart
from kicad_unstable_api._plugin_process import HostProcessSet


def _run_window_fixture(marker: Path) -> int:
    try:
        import gi

        gi.require_version("Gtk", "3.0")
        from gi.repository import Gtk
    except Exception as exc:
        raise SystemExit(f"GTK 3 Wayland fixture is unavailable: {exc}") from exc

    window = Gtk.Window(title="KUA Sway close integration fixture")

    def on_delete(_window: object, _event: object) -> bool:
        marker.write_text("compositor close request received\n", encoding="utf-8")
        Gtk.main_quit()
        return False

    window.connect("delete-event", on_delete)
    window.show_all()
    Gtk.main()
    return 0 if marker.is_file() else 1


def _run_integration() -> None:
    if not os.environ.get("SWAYSOCK"):
        raise RuntimeError("SWAYSOCK is not set; the Sway compositor is not ready.")
    if not os.environ.get("WAYLAND_DISPLAY"):
        raise RuntimeError("WAYLAND_DISPLAY is not set; this is not a Wayland session.")

    swaymsg = shutil.which("swaymsg")
    if swaymsg is None:
        raise RuntimeError("swaymsg is missing from PATH.")

    with tempfile.TemporaryDirectory(prefix="kua-sway-smoke-") as temporary:
        marker = Path(temporary) / "close-requested.txt"
        environment = os.environ.copy()
        environment["GDK_BACKEND"] = "wayland"
        child = subprocess.Popen(
            [sys.executable, str(Path(__file__).resolve()), "--window", str(marker)],
            env=environment,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        try:
            hosts = HostProcessSet((child.pid,))
            windows: dict[int, list[str]] | None = None
            deadline = time.monotonic() + 15
            last_error: Exception | None = None
            while time.monotonic() < deadline:
                if child.poll() is not None:
                    stdout, stderr = child.communicate()
                    raise RuntimeError(
                        "GTK fixture exited before creating a Sway toplevel. "
                        f"stdout={stdout!r}; stderr={stderr!r}"
                    )
                try:
                    windows = _plugin_linux_window_control._linux_sway_windows_by_pid(
                        hosts,
                        executable=swaymsg,
                    )
                    break
                except _plugin_restart.PluginInstallError as exc:
                    last_error = exc
                    time.sleep(0.1)

            if windows is None:
                raise RuntimeError(
                    "Sway did not report the GTK fixture window before timeout: "
                    f"{last_error}"
                )

            # The process is a test GTK client, not KiCad. Stub only executable
            # identity verification; exercise the real public close dispatcher,
            # Sway IPC query, PID matching, and compositor close command.
            with mock.patch.object(_plugin_restart, "verify_kicad_process"):
                _plugin_restart.ensure_graceful_close_supported(hosts)
                _plugin_restart.request_kicad_close(hosts)

            try:
                return_code = child.wait(timeout=10)
            except subprocess.TimeoutExpired as exc:
                raise RuntimeError(
                    "Sway did not deliver the close request to the Wayland client."
                ) from exc
            stdout, stderr = child.communicate()
            if return_code != 0:
                raise RuntimeError(
                    f"GTK fixture exited with {return_code}; stdout={stdout!r}; "
                    f"stderr={stderr!r}"
                )
            if not marker.is_file():
                raise RuntimeError("GTK fixture exited without receiving delete-event.")
            print("Sway IPC located the GTK process by PID and delivered a graceful close.")
        finally:
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait(timeout=3)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--window":
        raise SystemExit(_run_window_fixture(Path(sys.argv[2])))
    _run_integration()

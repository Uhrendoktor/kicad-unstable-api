from __future__ import annotations

import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

from kicad_unstable_api import _plugin_restart
from kicad_unstable_api._plugin_process import HostProcessSet


class PluginRestartTests(unittest.TestCase):
    def test_linux_discovery_finds_manager_next_to_build_kiface_directory(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            build_root = Path(temporary)
            install_dir = build_root / "eeschema"
            install_dir.mkdir()
            manager_dir = build_root / "kicad"
            manager_dir.mkdir()
            manager = manager_dir / "kicad"
            manager.write_text("test launcher", encoding="utf-8")
            manager.chmod(0o755)

            fake_os = SimpleNamespace(name="posix", access=os.access, X_OK=os.X_OK)
            with (
                mock.patch.object(_plugin_restart, "os", fake_os),
                mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            ):
                command = _plugin_restart.discover_kicad_restart_command(install_dir)

        self.assertEqual(command, (str(manager.resolve()),))

    def test_manager_process_path_is_preferred_for_nightly_installation(self) -> None:
        manager = Path("/opt/kicad-nightly/bin/kicad-nightly")
        hosts = HostProcessSet((123,), ((123, manager),))
        fake_os = SimpleNamespace(name="posix", access=os.access, X_OK=os.X_OK)
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
        ):
            command = _plugin_restart.discover_kicad_restart_command(
                manager.parent,
                hosts,
            )
        self.assertEqual(command, (str(manager),))

    def test_zenity_cancel_is_a_negative_confirmation(self) -> None:
        fake_os = SimpleNamespace(name="posix")
        completed = subprocess.CompletedProcess(["zenity"], 1, stdout="", stderr="")
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart.shutil, "which", return_value="/usr/bin/zenity"),
            mock.patch.object(_plugin_restart.subprocess, "run", return_value=completed) as run,
        ):
            accepted = _plugin_restart.confirm_kicad_restart("install or update")

        self.assertFalse(accepted)
        self.assertIn("--default-cancel", run.call_args.args[0])

    def test_linux_wmctrl_fallback_replaces_partial_xdotool_results(self) -> None:
        hosts = HostProcessSet((1234, 5678))
        fake_os = SimpleNamespace(name="posix")
        xdotool_pid_1 = subprocess.CompletedProcess(
            ["xdotool"], 0, stdout="0x100000\n", stderr=""
        )
        xdotool_pid_2 = subprocess.CompletedProcess(
            ["xdotool"], 1, stdout="", stderr=""
        )
        wmctrl_result = subprocess.CompletedProcess(
            ["wmctrl"],
            0,
            stdout=(
                "0x100000  0  1234  KiCad Manager\n"
                "0x200000  0  5678  PCB Editor\n"
            ),
            stderr="",
        )
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart, "sys") as system,
            mock.patch.object(_plugin_restart, "_pid_is_alive", return_value=True),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: f"/usr/bin/{name}",
            ),
            mock.patch.object(
                _plugin_restart.subprocess,
                "run",
                side_effect=[xdotool_pid_1, xdotool_pid_2, wmctrl_result],
            ) as run,
            mock.patch.object(
                _plugin_restart,
                "_filter_linux_transient_windows",
                side_effect=lambda windows: windows,
            ),
        ):
            system.platform = "linux"
            command, windows = _plugin_restart._linux_windows_by_pid(hosts)

        self.assertEqual(command, "wmctrl")
        self.assertEqual(
            windows,
            {1234: ["0x100000"], 5678: ["0x200000"]},
        )
        self.assertEqual(run.call_count, 3)

    def test_restart_discovery_failure_raises_plugin_error(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            install_dir = Path(temporary)
            fake_os = SimpleNamespace(name="posix", access=os.access, X_OK=os.X_OK)
            with (
                mock.patch.object(_plugin_restart, "os", fake_os),
                mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            ):
                with self.assertRaisesRegex(
                    _plugin_restart.PluginInstallError,
                    "Cannot locate kicad or kicad-nightly",
                ):
                    _plugin_restart.discover_kicad_restart_command(install_dir)

    def test_macos_close_sends_command_q_to_each_recorded_process(self) -> None:
        hosts = HostProcessSet(
            (1234, 5678),
            (
                (1234, Path("/Applications/KiCad.app/Contents/MacOS/kicad")),
                (5678, Path("/Applications/KiCad.app/Contents/MacOS/pcbnew")),
            ),
        )
        fake_os = SimpleNamespace(name="posix")
        completed = subprocess.CompletedProcess(["osascript"], 0, stdout="", stderr="")
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "darwin"),
            mock.patch.object(_plugin_restart, "_pid_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(_plugin_restart.subprocess, "run", return_value=completed) as run,
        ):
            _plugin_restart.request_kicad_close(hosts)

        command = run.call_args.args[0]
        self.assertEqual(command[0:2], ["osascript", "-e"])
        self.assertIn('keystroke "q" using {command down}', command[2])
        self.assertEqual(command[3:], ["1234", "5678"])

    def test_linux_filters_owned_modal_dialogs_before_requesting_close(self) -> None:
        fake_os = SimpleNamespace(name="posix")
        main = subprocess.CompletedProcess(
            ["xprop"], 0, stdout="WM_TRANSIENT_FOR:  not found.\n", stderr=""
        )
        dialog = subprocess.CompletedProcess(
            ["xprop"], 0, stdout="WM_TRANSIENT_FOR(WINDOW): window id # 0x100001\n", stderr=""
        )
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.shutil, "which", return_value="/usr/bin/xprop"),
            mock.patch.object(
                _plugin_restart.subprocess,
                "run",
                side_effect=[main, dialog],
            ),
        ):
            result = _plugin_restart._filter_linux_transient_windows(
                {1234: ["0x100000", "0x100001"]}
            )

        self.assertEqual(result, {1234: ["0x100000"]})

    def test_wayland_preflight_accepts_wdotool_without_x11(self) -> None:
        fake_os = SimpleNamespace(name="posix", environ={})
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
        ):
            _plugin_restart.ensure_graceful_close_supported()

    def test_wayland_preflight_requires_wdotool_without_xwayland(self) -> None:
        fake_os = SimpleNamespace(name="posix", environ={})
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart.shutil, "which", return_value=None),
        ):
            with self.assertRaisesRegex(
                _plugin_restart.PluginInstallError,
                "Wayland requires wdotool",
            ):
                _plugin_restart.ensure_graceful_close_supported()

    def test_wayland_close_uses_wdotool_for_every_recorded_process(self) -> None:
        hosts = HostProcessSet((1234, 5678))
        fake_os = SimpleNamespace(name="posix", environ={})
        results = [
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "1234"],
                0,
                stdout="wayland-window-a\nwayland-window-b\n",
                stderr="",
            ),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "5678"],
                0,
                stdout="wayland-window-c\n",
                stderr="",
            ),
            subprocess.CompletedProcess(
                ["wdotool", "windowclose", "wayland-window-a"], 0, stdout="", stderr=""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "windowclose", "wayland-window-b"], 0, stdout="", stderr=""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "windowclose", "wayland-window-c"], 0, stdout="", stderr=""
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_pid_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
            mock.patch.object(
                _plugin_restart.subprocess, "run", side_effect=results
            ) as run,
        ):
            _plugin_restart.request_kicad_close(hosts)

        self.assertEqual(
            [call.args[0] for call in run.call_args_list],
            [
                ["/usr/bin/wdotool", "search", "--pid", "1234"],
                ["/usr/bin/wdotool", "search", "--pid", "5678"],
                ["/usr/bin/wdotool", "windowclose", "wayland-window-a"],
                ["/usr/bin/wdotool", "windowclose", "wayland-window-b"],
                ["/usr/bin/wdotool", "windowclose", "wayland-window-c"],
            ],
        )
        self.assertTrue(all(call.kwargs == {
            "check": False,
            "capture_output": True,
            "text": True,
        } for call in run.call_args_list))

    def test_wayland_missing_process_window_sends_no_close_requests(self) -> None:
        hosts = HostProcessSet((1234, 5678))
        fake_os = SimpleNamespace(name="posix", environ={})
        results = [
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "1234"],
                0,
                stdout="wayland-window-a\n",
                stderr="",
            ),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "5678"],
                1,
                stdout="",
                stderr="",
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_pid_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
            mock.patch.object(
                _plugin_restart.subprocess, "run", side_effect=results
            ) as run,
        ):
            with self.assertRaisesRegex(
                _plugin_restart.PluginInstallError,
                r"missing PID\(s\): 5678",
            ):
                _plugin_restart.request_kicad_close(hosts)

        self.assertEqual(run.call_count, 2)
        self.assertTrue(
            all(call.args[0][1] == "search" for call in run.call_args_list)
        )

    def test_wayland_session_can_fall_back_to_xwayland_tools(self) -> None:
        hosts = HostProcessSet((1234,), ((1234, Path("/usr/bin/pcbnew")),))
        fake_os = SimpleNamespace(name="posix", environ={"DISPLAY": ":0"})
        completed = subprocess.CompletedProcess(
            ["xdotool", "windowquit", "0x100001"], 0, stdout="", stderr=""
        )
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_pid_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: {
                    "wdotool": None,
                    "xdotool": "/usr/bin/xdotool",
                }.get(name),
            ),
            mock.patch.object(
                _plugin_restart,
                "_linux_windows_by_pid",
                return_value=("xdotool", {1234: ["0x100001"]}),
            ),
            mock.patch.object(
                _plugin_restart.subprocess, "run", return_value=completed
            ) as run,
        ):
            _plugin_restart.request_kicad_close(hosts)

        run.assert_called_once_with(
            ["/usr/bin/xdotool", "windowquit", "0x100001"],
            check=False,
            capture_output=True,
            text=True,
        )

    def test_linux_close_sends_window_manager_close_requests(self) -> None:
        hosts = HostProcessSet((1234,), ((1234, Path("/usr/bin/pcbnew")),))
        fake_os = SimpleNamespace(name="posix")
        completed = subprocess.CompletedProcess(["xdotool"], 0, stdout="", stderr="")
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_pid_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart,
                "_linux_windows_by_pid",
                return_value=("xdotool", {1234: ["0x100001"]}),
            ),
            mock.patch.object(_plugin_restart.shutil, "which", return_value="/usr/bin/xdotool"),
            mock.patch.object(_plugin_restart.subprocess, "run", return_value=completed) as run,
        ):
            _plugin_restart.request_kicad_close(hosts)

        run.assert_called_once_with(
            ["/usr/bin/xdotool", "windowquit", "0x100001"],
            check=False,
            capture_output=True,
            text=True,
        )


if __name__ == "__main__":
    unittest.main()

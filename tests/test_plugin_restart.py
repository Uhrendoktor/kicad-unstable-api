from __future__ import annotations

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

from kicad_unstable_api import _plugin_restart
from kicad_unstable_api import _plugin_linux_window_control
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
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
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
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
        ):
            command = _plugin_restart.discover_kicad_restart_command(
                manager.parent,
                hosts,
            )
        self.assertEqual(command, (str(manager),))

    def test_missing_native_confirmation_cannot_authorize_restart(self) -> None:
        with (
            mock.patch.object(_plugin_restart, "os", SimpleNamespace(name="posix")),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart.shutil, "which", return_value=None),
            mock.patch.object(_plugin_restart.subprocess, "run") as run,
            self.assertRaisesRegex(_plugin_restart.PluginInstallError, "close KiCad manually"),
        ):
            _plugin_restart.confirm_kicad_restart("install")
        run.assert_not_called()

    def test_zenity_cancel_is_a_negative_confirmation(self) -> None:
        fake_os = SimpleNamespace(name="posix")
        completed = subprocess.CompletedProcess(["zenity"], 1, stdout="", stderr="")
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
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
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart, "sys") as system,
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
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
                _plugin_linux_window_control,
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
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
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
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "darwin"),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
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
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.shutil, "which", return_value="/usr/bin/xprop"),
            mock.patch.object(
                _plugin_restart.subprocess,
                "run",
                side_effect=[main, dialog],
            ),
        ):
            result = _plugin_linux_window_control._filter_linux_transient_windows(
                {1234: ["0x100000", "0x100001"]}
            )

        self.assertEqual(result, {1234: ["0x100000"]})

    @staticmethod
    def _wdotool_capabilities(match_by: list[str] | None = None) -> subprocess.CompletedProcess[str]:
        report = {
            "schema_version": 1,
            "backend": {"selected": "kde", "kind": "direct"},
            "window": {
                "list": True,
                "close": True,
                "match_by": match_by if match_by is not None else ["title", "pid"],
            },
        }
        return subprocess.CompletedProcess(
            ["wdotool", "capabilities"],
            0,
            stdout=json.dumps(report),
            stderr="",
        )

    def test_wayland_preflight_verifies_wdotool_pid_and_close_capabilities(self) -> None:
        hosts = HostProcessSet((1234,))
        fake_os = SimpleNamespace(name="posix", environ={})
        results = [
            self._wdotool_capabilities(),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "1234"],
                0,
                stdout="wayland-window-a\n",
                stderr="",
            ),
            subprocess.CompletedProcess(
                ["wdotool", "getwindowpid", "wayland-window-a"],
                0,
                stdout="1234\n",
                stderr="",
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", side_effect=results) as run,
        ):
            _plugin_restart.ensure_graceful_close_supported(hosts)

        self.assertEqual(
            [call.args[0][1] for call in run.call_args_list],
            ["capabilities", "search", "getwindowpid"],
        )
        self.assertTrue(all(call.kwargs.get("timeout") == 10 for call in run.call_args_list))

    def test_wayland_rejects_wdotool_backend_without_pid_matching(self) -> None:
        hosts = HostProcessSet((1234,))
        fake_os = SimpleNamespace(name="posix", environ={})
        results = [self._wdotool_capabilities(["title", "app_id"])]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", side_effect=results) as run,
        ):
            with self.assertRaisesRegex(
                _plugin_restart.PluginInstallError,
                "PID matching",
            ):
                _plugin_restart.ensure_graceful_close_supported(hosts)

        self.assertEqual(run.call_count, 1)
        self.assertEqual(run.call_args.args[0], ["/usr/bin/wdotool", "capabilities"])

    def test_wdotool_close_validates_each_pid_before_sending_requests(self) -> None:
        hosts = HostProcessSet((1234, 5678))
        fake_os = SimpleNamespace(name="posix", environ={})
        results = [
            self._wdotool_capabilities(),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "1234"], 0, "window-a\n", ""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "5678"], 0, "window-b\n", ""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "getwindowpid", "window-a"], 0, "1234\n", ""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "getwindowpid", "window-b"], 0, "5678\n", ""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "windowclose", "window-a"], 0, "", ""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "windowclose", "window-b"], 0, "", ""
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", side_effect=results) as run,
        ):
            _plugin_restart.request_kicad_close(hosts)

        self.assertEqual(
            [call.args[0] for call in run.call_args_list],
            [
                ["/usr/bin/wdotool", "capabilities"],
                ["/usr/bin/wdotool", "search", "--pid", "1234"],
                ["/usr/bin/wdotool", "search", "--pid", "5678"],
                ["/usr/bin/wdotool", "getwindowpid", "window-a"],
                ["/usr/bin/wdotool", "getwindowpid", "window-b"],
                ["/usr/bin/wdotool", "windowclose", "window-a"],
                ["/usr/bin/wdotool", "windowclose", "window-b"],
            ],
        )
        self.assertTrue(all(call.kwargs.get("timeout") == 10 for call in run.call_args_list))

    def test_wdotool_multiple_toplevels_fail_before_any_close_request(self) -> None:
        hosts = HostProcessSet((1234,))
        fake_os = SimpleNamespace(name="posix", environ={})
        results = [
            self._wdotool_capabilities(),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "1234"],
                0,
                "main-window\nsave-dialog\n",
                "",
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", side_effect=results) as run,
        ):
            with self.assertRaisesRegex(
                _plugin_restart.PluginInstallError,
                "multiple toplevels",
            ):
                _plugin_restart.request_kicad_close(hosts)

        self.assertFalse(any(call.args[0][1] == "windowclose" for call in run.call_args_list))

    def test_wdotool_pid_mismatch_fails_before_any_close_request(self) -> None:
        hosts = HostProcessSet((1234,))
        fake_os = SimpleNamespace(name="posix", environ={})
        results = [
            self._wdotool_capabilities(),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "1234"], 0, "window-a\n", ""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "getwindowpid", "window-a"], 0, "9999\n", ""
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", side_effect=results) as run,
        ):
            with self.assertRaisesRegex(
                _plugin_restart.PluginInstallError,
                "not the recorded KiCad PID",
            ):
                _plugin_restart.request_kicad_close(hosts)

        self.assertFalse(any(call.args[0][1] == "windowclose" for call in run.call_args_list))

    def test_wdotool_missing_process_window_sends_no_close_requests(self) -> None:
        hosts = HostProcessSet((1234, 5678))
        fake_os = SimpleNamespace(name="posix", environ={})
        results = [
            self._wdotool_capabilities(),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "1234"], 0, "window-a\n", ""
            ),
            subprocess.CompletedProcess(
                ["wdotool", "search", "--pid", "5678"], 1, "", ""
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/wdotool" if name == "wdotool" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", side_effect=results) as run,
        ):
            with self.assertRaisesRegex(
                _plugin_restart.PluginInstallError,
                r"missing PID\(s\): 5678",
            ):
                _plugin_restart.request_kicad_close(hosts)

        self.assertEqual(run.call_count, 3)
        self.assertFalse(any(call.args[0][1] == "windowclose" for call in run.call_args_list))

    def test_sway_tree_filters_xwayland_transients_by_pid(self) -> None:
        hosts = HostProcessSet((1234,))
        fake_os = SimpleNamespace(name="posix", environ={})
        tree = {
            "type": "root",
            "nodes": [
                {
                    "type": "workspace",
                    "nodes": [
                        {"type": "con", "id": 42, "pid": 1234},
                        {
                            "type": "con",
                            "id": 43,
                            "pid": 1234,
                            "window_properties": {"transient_for": 42},
                        },
                    ],
                    "floating_nodes": [],
                }
            ],
            "floating_nodes": [],
        }
        completed = subprocess.CompletedProcess(
            ["swaymsg", "-t", "get_tree"], 0, json.dumps(tree), ""
        )
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_restart.subprocess, "run", return_value=completed),
        ):
            result = _plugin_linux_window_control._linux_sway_windows_by_pid(
                hosts,
                executable="/usr/bin/swaymsg",
            )

        self.assertEqual(result, {1234: ["42"]})

    def test_sway_close_uses_targeted_compositor_close_command(self) -> None:
        hosts = HostProcessSet((1234,))
        fake_os = SimpleNamespace(name="posix", environ={"SWAYSOCK": "/tmp/sway-ipc.sock"})
        tree = {
            "type": "root",
            "nodes": [
                {"type": "workspace", "nodes": [{"type": "con", "id": 42, "pid": 1234}]}
            ],
            "floating_nodes": [],
        }
        results = [
            subprocess.CompletedProcess(
                ["swaymsg", "-t", "get_tree"], 0, json.dumps(tree), ""
            ),
            subprocess.CompletedProcess(
                ["swaymsg", "[con_id=42] kill"], 0, "", ""
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/swaymsg" if name == "swaymsg" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", side_effect=results) as run,
        ):
            _plugin_restart.request_kicad_close(hosts)

        self.assertEqual(
            [call.args[0] for call in run.call_args_list],
            [
                ["/usr/bin/swaymsg", "-t", "get_tree"],
                ["/usr/bin/swaymsg", "[con_id=42] kill"],
            ],
        )

    def test_hyprland_close_targets_the_client_owned_by_recorded_pid(self) -> None:
        hosts = HostProcessSet((1234,))
        fake_os = SimpleNamespace(
            name="posix",
            environ={"HYPRLAND_INSTANCE_SIGNATURE": "test-instance"},
        )
        clients = [{"pid": 1234, "address": "0xabc"}]
        results = [
            subprocess.CompletedProcess(
                ["hyprctl", "-j", "clients"], 0, json.dumps(clients), ""
            ),
            subprocess.CompletedProcess(
                ["hyprctl", "dispatch", "closewindow", "address:0xabc"], 0, "ok", ""
            ),
        ]
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/hyprctl" if name == "hyprctl" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", side_effect=results) as run,
        ):
            _plugin_restart.request_kicad_close(hosts)

        self.assertEqual(
            [call.args[0] for call in run.call_args_list],
            [
                ["/usr/bin/hyprctl", "-j", "clients"],
                [
                    "/usr/bin/hyprctl",
                    "dispatch",
                    "closewindow",
                    "address:0xabc",
                ],
            ],
        )

    def test_hyprland_ambiguous_multiple_windows_fail_closed(self) -> None:
        hosts = HostProcessSet((1234,))
        fake_os = SimpleNamespace(
            name="posix",
            environ={"HYPRLAND_INSTANCE_SIGNATURE": "test-instance"},
        )
        clients = [
            {"pid": 1234, "address": "0xabc"},
            {"pid": 1234, "address": "0xdef"},
        ]
        completed = subprocess.CompletedProcess(
            ["hyprctl", "-j", "clients"], 0, json.dumps(clients), ""
        )
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_restart, "verify_kicad_process"),
            mock.patch.object(
                _plugin_restart.shutil,
                "which",
                side_effect=lambda name: "/usr/bin/hyprctl" if name == "hyprctl" else None,
            ),
            mock.patch.object(_plugin_restart.subprocess, "run", return_value=completed) as run,
        ):
            with self.assertRaisesRegex(
                _plugin_restart.PluginInstallError,
                "multiple toplevels",
            ):
                _plugin_restart.request_kicad_close(hosts)

        self.assertEqual(run.call_count, 1)

    def test_wayland_session_can_fall_back_to_xwayland_tools(self) -> None:
        hosts = HostProcessSet((1234,), ((1234, Path("/usr/bin/pcbnew")),))
        fake_os = SimpleNamespace(name="posix", environ={"DISPLAY": ":0"})
        completed = subprocess.CompletedProcess(
            ["xdotool", "windowquit", "0x100001"], 0, stdout="", stderr=""
        )
        with (
            mock.patch.object(_plugin_restart, "os", fake_os),
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_is_wayland_session", return_value=True),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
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
            mock.patch.object(_plugin_linux_window_control, "os", fake_os),
            mock.patch.object(_plugin_restart.sys, "platform", "linux"),
            mock.patch.object(_plugin_restart, "_host_is_alive", return_value=True),
            mock.patch.object(_plugin_linux_window_control, "_host_is_alive", return_value=True),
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

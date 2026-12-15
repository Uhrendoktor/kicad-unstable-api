from __future__ import annotations

import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from kicad_unstable_api import (
    KiCadHostAdapter,
    PluginInstallError,
    PluginInstallSchedule,
    register_plugin,
    unregister_plugin,
)
from kicad_unstable_api import _plugin_worker, plugin
from kicad_unstable_api._plugin_process import HostProcessSet
from kicad_unstable_api._plugin_types import platform_extension_suffix


class PluginRegistrationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.plugin_dir = self.root / "example-plugin"
        self.proxy_dir = self.plugin_dir / "native" / "proxy"
        self.extension_dir = self.plugin_dir / "native" / "extensions"
        self.install_dir = self.root / "kicad" / "plugins"
        self.proxy_dir.mkdir(parents=True)
        self.extension_dir.mkdir(parents=True)
        self.install_dir.mkdir(parents=True)

        self.kiface_suffix = ".dll" if os.name == "nt" else ".kiface"
        self.extension_suffix = platform_extension_suffix()
        self.extension_name = f"example{self.extension_suffix}"
        self.extension_path = self.extension_dir / self.extension_name
        self.extension_path.write_bytes(b"native-extension-v1")
        self.proxy_path = self.proxy_dir / f"_eeschema{self.kiface_suffix}"
        self.proxy_path.write_bytes(b"kua-proxy-v1")
        (self.install_dir / f"_eeschema{self.kiface_suffix}").write_bytes(b"original-kiface")

        self.manifest_path = self.plugin_dir / "kua-plugin.toml"
        self.write_manifest()
        self.host = KiCadHostAdapter(
            install_dir=self.install_dir,
            host_pids=(4567, 8910),
            expected_executables={4567: "/opt/kicad/bin/eeschema"},
        )

    def tearDown(self) -> None:
        self.temp.cleanup()

    def write_manifest(self, *, include_kua_version: bool = True) -> None:
        version_line = 'kua-version = "0.1.0"\n' if include_kua_version else ""
        self.manifest_path.write_text(
            "[project]\n"
            'name = "example-plugin"\n'
            'version = "1.2.3"\n\n'
            "[tool.kicad-unstable-api]\n"
            "manifest-version = 1\n"
            'extension-id = "org.example.plugin"\n'
            + version_line
            + f'extension-modules = ["native/extensions/{self.extension_name}"]\n',
            encoding="utf-8",
        )

    def test_register_discovers_manifest_and_conventional_proxy_directory(self) -> None:
        scheduled = PluginInstallSchedule(True, 4321, "Install/update scheduled. Close every KiCad manager/editor window.")
        with mock.patch.object(plugin, "schedule_plugin_install", return_value=scheduled) as install:
            result = register_plugin(plugin_dir=self.plugin_dir, host=self.host)

        self.assertTrue(result.scheduled)
        self.assertIn("Close every KiCad", result.reason)
        install.assert_called_once()
        arguments = install.call_args.kwargs
        self.assertEqual(arguments["install_dir"], self.install_dir)
        self.assertEqual(arguments["proxy_dir"], self.proxy_dir.resolve())
        self.assertEqual(arguments["kua_version"], "0.1.0")
        self.assertEqual(arguments["plugin_manifest"], self.manifest_path.resolve())
        self.assertEqual(arguments["host_pids"], self.host.host_pids)
        self.assertEqual(arguments["expected_executables"], self.host.expected_executables)

    def test_register_reports_no_work_when_everything_is_current(self) -> None:
        current = PluginInstallSchedule(False, None, "Already current.")
        with mock.patch.object(plugin, "schedule_plugin_install", return_value=current):
            result = register_plugin(plugin_dir=self.plugin_dir, host=self.host)

        self.assertFalse(result.scheduled)
        self.assertFalse(result.cancelled)

    def test_register_opt_in_prompt_requests_close_and_restart(self) -> None:
        scheduled = PluginInstallSchedule(True, 4321, "Restart scheduled.")
        with (
            mock.patch.object(plugin, "schedule_plugin_install", return_value=scheduled) as install,
            mock.patch.object(plugin, "confirm_kicad_restart", return_value=True) as confirm,
        ):
            result = register_plugin(
                plugin_dir=self.plugin_dir,
                host=self.host,
                prompt_for_restart=True,
                restart_command=["/custom/kicad"],
            )
            self.assertTrue(install.call_args.kwargs["confirm_restart"]())

        self.assertTrue(result.scheduled)
        self.assertTrue(install.call_args.kwargs["close_kicad"])
        self.assertEqual(install.call_args.kwargs["restart_command"], ["/custom/kicad"])
        confirm.assert_called_once_with(
            "Installing or updating KUA and this add-on's native modules"
        )

    def test_register_declined_prompt_returns_cancelled_result(self) -> None:
        cancelled = PluginInstallSchedule(
            scheduled=False,
            reason="Restart declined by the user; no files were changed.",
            cancelled=True,
        )
        with mock.patch.object(plugin, "schedule_plugin_install", return_value=cancelled):
            result = register_plugin(
                plugin_dir=self.plugin_dir,
                host=self.host,
                prompt_for_restart=True,
            )

        self.assertFalse(result.scheduled)
        self.assertTrue(result.cancelled)

    def test_register_requires_proxy_version_in_manifest(self) -> None:
        self.write_manifest(include_kua_version=False)
        with mock.patch.object(plugin, "schedule_plugin_install") as install:
            with self.assertRaisesRegex(PluginInstallError, "kua-version"):
                register_plugin(plugin_dir=self.plugin_dir, host=self.host)
        install.assert_not_called()

    def test_unregister_discovers_manifest_without_requiring_removed_binaries(self) -> None:
        self.extension_path.unlink()
        scheduled = PluginInstallSchedule(True, 9876, "Uninstall scheduled. Close every KiCad manager/editor window.")
        with mock.patch.object(plugin, "schedule_plugin_uninstall", return_value=scheduled) as uninstall:
            result = unregister_plugin(
                plugin_dir=self.plugin_dir,
                host=self.host,
                uninstall_kua=False,
            )

        self.assertTrue(result.scheduled)
        self.assertEqual(result.helper_pid, scheduled.helper_pid)
        self.assertIn("Close every KiCad", result.reason)
        uninstall.assert_called_once_with(
            install_dir=self.install_dir,
            plugin_manifest=self.manifest_path.resolve(),
            host_pids=self.host.host_pids,
            uninstall_kua=False,
            expected_executables=self.host.expected_executables,
            restart_command=None,
            restart_cwd=None,
            confirm_restart=None,
            close_kicad=False,
        )

    def test_unregister_opt_in_prompt_requests_close_and_restart(self) -> None:
        self.extension_path.unlink()
        scheduled = PluginInstallSchedule(True, 9876, "Uninstall scheduled.")
        with (
            mock.patch.object(plugin, "schedule_plugin_uninstall", return_value=scheduled) as uninstall,
            mock.patch.object(plugin, "confirm_kicad_restart", return_value=True) as confirm,
        ):
            result = unregister_plugin(
                plugin_dir=self.plugin_dir,
                host=self.host,
                prompt_for_restart=True,
                restart_command=["/custom/kicad"],
            )
            self.assertTrue(uninstall.call_args.kwargs["confirm_restart"]())

        self.assertTrue(result.scheduled)
        self.assertTrue(uninstall.call_args.kwargs["close_kicad"])
        self.assertEqual(uninstall.call_args.kwargs["restart_command"], ["/custom/kicad"])
        confirm.assert_called_once_with("Removing this add-on's native modules")

    def test_get_installation_info_discovers_installation_when_path_is_omitted(self) -> None:
        expected = {"installed": False, "version": None, "install_dir": str(self.install_dir)}
        with (
            mock.patch.object(
                plugin,
                "discover_kicad_host",
                return_value=(self.install_dir, HostProcessSet((4567,))),
            ) as discover,
            mock.patch.object(plugin, "_get_installation_info", return_value=expected) as inspect,
        ):
            result = plugin.get_installation_info()

        self.assertEqual(result, expected)
        discover.assert_called_once_with()
        inspect.assert_called_once_with(self.install_dir)

    def test_default_registration_discovers_host_without_author_supplied_adapter(self) -> None:
        scheduled = PluginInstallSchedule(True, 4321, "Install/update scheduled. Close every KiCad manager/editor window.")
        with (
            mock.patch.object(
                plugin.KiCadHostAdapter,
                "from_current_process",
                return_value=self.host,
            ) as discover,
            mock.patch.object(plugin, "schedule_plugin_install", return_value=scheduled) as install,
        ):
            result = register_plugin(plugin_dir=self.plugin_dir)

        discover.assert_called_once_with()
        self.assertTrue(result.scheduled)
        self.assertIn("Close every KiCad", result.reason)
        self.assertEqual(install.call_args.kwargs["install_dir"], self.install_dir)
        self.assertEqual(install.call_args.kwargs["host_pids"], self.host.host_pids)

    def test_scheduled_install_and_uninstall_complete_through_detached_worker_protocol(self) -> None:
        hosts = HostProcessSet(
            (4567, 8910),
            ((4567, Path("/opt/kicad/bin/eeschema")),),
            ((4567, 123.0), (8910, 124.0)),
        )
        staged_requests: list[Path] = []

        def capture_worker(request_path: Path, _log_path: Path | None = None) -> int:
            staged_requests.append(request_path)
            return 12345

        with (
            mock.patch.object(HostProcessSet, "verify", return_value=hosts),
            mock.patch.object(plugin, "ensure_graceful_close_supported"),
            mock.patch.object(plugin, "spawn_worker", side_effect=capture_worker),
        ):
            install_result = plugin.schedule_plugin_install(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=self.manifest_path,
                host_pids=self.host.host_pids,
                modules=("_eeschema",),
                suffix=self.kiface_suffix,
                expected_executables=self.host.expected_executables,
                restart_command=["/usr/bin/kicad"],
                confirm_restart=lambda: True,
                close_kicad=True,
            )

        self.assertTrue(install_result.scheduled)
        self.assertEqual(install_result.helper_pid, 12345)
        install_request = staged_requests.pop()
        payload = json.loads(install_request.read_text(encoding="utf-8"))
        self.assertEqual(payload["action"], "install")
        self.assertEqual(payload["host_pids"], [4567, 8910])
        self.assertTrue(payload["close_kicad"])
        events: list[str] = []

        def request_close(_hosts: HostProcessSet) -> None:
            events.append("close")

        def wait_for_exit(_hosts: HostProcessSet) -> None:
            events.append("wait")

        with (
            mock.patch.object(_plugin_worker, "request_kicad_close", side_effect=request_close),
            mock.patch.object(_plugin_worker, "wait_for_hosts", side_effect=wait_for_exit),
            mock.patch.object(_plugin_worker, "_start_kicad", return_value=True),
            mock.patch.object(_plugin_worker.time, "sleep"),
        ):
            install_applied = _plugin_worker.apply_request(install_request)

        self.assertEqual(events, ["close", "wait"])

        installed_extensions = self.install_dir / "kicad-unstable-api" / "extensions"
        self.assertEqual(
            (self.install_dir / f"_eeschema{self.kiface_suffix}").read_bytes(),
            b"kua-proxy-v1",
        )
        self.assertEqual(
            (installed_extensions / self.extension_name).read_bytes(),
            b"native-extension-v1",
        )
        self.assertEqual(install_applied["extension_id"], "org.example.plugin")
        self.assertFalse(install_request.parent.exists())

        with (
            mock.patch.object(HostProcessSet, "verify", return_value=hosts),
            mock.patch.object(plugin, "spawn_worker", side_effect=capture_worker),
        ):
            uninstall_result = plugin.schedule_plugin_uninstall(
                install_dir=self.install_dir,
                plugin_manifest=self.manifest_path,
                host_pids=self.host.host_pids,
                uninstall_kua=False,
                expected_executables=self.host.expected_executables,
            )

        self.assertTrue(uninstall_result.scheduled)
        uninstall_request = staged_requests.pop()
        uninstall_payload = json.loads(uninstall_request.read_text(encoding="utf-8"))
        self.assertEqual(uninstall_payload["action"], "uninstall")
        with mock.patch.object(_plugin_worker, "wait_for_hosts"):
            uninstall_applied = _plugin_worker.apply_request(uninstall_request)

        self.assertEqual(uninstall_applied["state"], "uninstalled")
        self.assertFalse((installed_extensions / self.extension_name).exists())
        self.assertFalse((installed_extensions / ".kua-plugin-org.example.plugin.json").exists())
        self.assertTrue((self.install_dir / f"_eeschema{self.kiface_suffix}").is_file())
        self.assertFalse(uninstall_request.parent.exists())


if __name__ == "__main__":
    unittest.main()

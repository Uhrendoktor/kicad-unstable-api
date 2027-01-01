from __future__ import annotations

import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from kicad_unstable_api import (
    PluginInstallError,
    get_installation_info,
    install_plugin_now,
    read_plugin_manifest,
    schedule_plugin_install,
    verify_kicad_process,
    write_plugin_metadata_header,
)
from kicad_unstable_api import plugin
from kicad_unstable_api import _plugin_process, _plugin_installation
from kicad_unstable_api._plugin_process import HostProcessSet, wait_for_hosts
from kicad_unstable_api._plugin_installation import (
    _read_json_object,
    uninstall_extension_modules,
    uninstall_plugin,
)
from kicad_unstable_api._plugin_types import NumericVersion, load_plugin_bundle, platform_extension_suffix


class PluginInstallerTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.install_dir = self.root / "kicad" / "plugins"
        self.distribution_dir = self.root / "distribution"
        self.proxy_dir = self.distribution_dir / "proxies"
        self.extensions_source = self.distribution_dir / "extensions"
        self.plugin_manifest = self.distribution_dir / "kua-plugin.toml"
        self.install_dir.mkdir(parents=True)
        self.proxy_dir.mkdir(parents=True)
        self.extensions_source.mkdir(parents=True)
        self.suffix = ".dll" if os.name == "nt" else ".kiface"
        self.extension_suffix = platform_extension_suffix()
        self.modules = ("_eeschema",)
        self.write_proxy("proxy-v1")
        self.extension_path = self.extensions_source / f"example{self.extension_suffix}"
        self.extension_path.write_bytes(b"extension-v1")
        self.write_plugin_manifest()

    def tearDown(self) -> None:
        self.temp.cleanup()

    def write_proxy(self, contents: str) -> None:
        (self.install_dir / f"_eeschema{self.suffix}").write_bytes(b"original")
        (self.proxy_dir / f"_eeschema{self.suffix}").write_text(contents, encoding="utf-8")

    def write_plugin_manifest(
        self,
        plugin_version: str = "1.0.0",
        extension_id: str = "org.example.demo",
        module_paths: list[str] | None = None,
        filename: str = "kua-plugin.toml",
    ) -> Path:
        path = self.distribution_dir / filename
        module_entries = ",\n".join(
            f"    {json.dumps(module_path)}"
            for module_path in (module_paths or [f"extensions/{self.extension_path.name}"])
        )
        path.write_text(
            "[project]\n"
            'name = "demo-plugin"\n'
            f"version = {json.dumps(plugin_version)}\n\n"
            "[tool.kicad-unstable-api]\n"
            "manifest-version = 1\n"
            f"extension-id = {json.dumps(extension_id)}\n"
            "extension-modules = [\n"
            f"{module_entries}\n"
            "]\n",
            encoding="utf-8",
        )
        return path

    def install(self, kua_version: str = "0.1.0", plugin_version: str = "1.0.0") -> dict:
        self.write_plugin_manifest(plugin_version)
        return install_plugin_now(
            install_dir=self.install_dir,
            proxy_dir=self.proxy_dir,
            kua_version=kua_version,
            plugin_manifest=self.plugin_manifest,
            modules=self.modules,
            suffix=self.suffix,
        )

    def test_shared_python_host_must_match_and_survives_until_last_uninstall(self) -> None:
        host = self.extensions_source / ("kua_python_host" + self.extension_suffix)
        host.write_bytes(b"runtime")
        self.extension_path.with_suffix(".python.zip").write_bytes(b"first")
        self.install()
        other = self.extensions_source / ("second" + self.extension_suffix)
        other.write_bytes(b"second module")
        other.with_suffix(".python.zip").write_bytes(b"second")
        self.write_plugin_manifest(extension_id="org.example.second", module_paths=["extensions/" + other.name])
        directory = self.install_dir / "kicad-unstable-api" / "extensions"
        from kicad_unstable_api._plugin_installation import install_extension_modules
        bundle = load_plugin_bundle(self.plugin_manifest)
        host.write_bytes(b"incompatible")
        with self.assertRaisesRegex(PluginInstallError, "Incompatible Python host"):
            install_extension_modules(directory, bundle)
        self.assertFalse((directory / other.name).exists())
        host.write_bytes(b"runtime")
        install_extension_modules(directory, bundle)
        uninstall_extension_modules(directory, "org.example.demo")
        self.assertEqual((directory / host.name).read_bytes(), b"runtime")
        uninstall_extension_modules(directory, "org.example.second")
        self.assertFalse((directory / host.name).exists())

    def test_python_archive_install_transaction_rolls_back_after_later_file_failure(self) -> None:
        host = self.extensions_source / ("kua_python_host" + self.extension_suffix)
        archive = self.extension_path.with_suffix(".python.zip")
        host.write_bytes(b"host-v1")
        archive.write_bytes(b"dependency-v1")
        self.install()

        directory = (self.install_dir / "kicad-unstable-api" / "extensions").resolve()
        installed_extension = directory / self.extension_path.name
        installed_archive = directory / archive.name
        installed_host = directory / host.name
        ownership_manifest = directory / ".kua-plugin-org.example.demo.json"
        previous_manifest = json.loads(ownership_manifest.read_text(encoding="utf-8"))
        self.assertEqual(installed_archive.read_bytes(), b"dependency-v1")
        self.assertEqual(installed_host.read_bytes(), b"host-v1")

        self.extension_path.write_bytes(b"extension-v2")
        archive.write_bytes(b"dependency-v2")
        host.write_bytes(b"host-v2")
        original_replace = _plugin_installation.os.replace
        failed = False

        def fail_once(source: os.PathLike[str] | str, target: os.PathLike[str] | str) -> None:
            nonlocal failed
            if Path(target).resolve() == ownership_manifest.resolve() and not failed:
                self.assertEqual(installed_extension.read_bytes(), b"extension-v2")
                self.assertEqual(installed_archive.read_bytes(), b"dependency-v2")
                failed = True
                raise OSError("injected final ownership-manifest commit failure")
            original_replace(source, target)

        with mock.patch.object(_plugin_installation.os, "replace", side_effect=fail_once):
            with self.assertRaisesRegex(OSError, "injected final ownership-manifest commit failure"):
                self.install(plugin_version="1.1.0")

        self.assertTrue(failed)
        self.assertEqual(installed_extension.read_bytes(), b"extension-v1")
        self.assertEqual(installed_archive.read_bytes(), b"dependency-v1")
        self.assertEqual(installed_host.read_bytes(), b"host-v1")
        current_manifest = json.loads(ownership_manifest.read_text(encoding="utf-8"))
        self.assertEqual(current_manifest, previous_manifest)
        self.assertEqual(current_manifest["plugin_version"], "1.0.0")

    def test_python_archive_tracks_module_through_upgrade_and_uninstall(self) -> None:
        archive = self.extension_path.with_suffix(".python.zip")
        (self.extensions_source / ("kua_python_host" + self.extension_suffix)).write_bytes(b"host")
        archive.write_bytes(b"private package")
        self.install()
        directory = self.install_dir / "kicad-unstable-api" / "extensions"
        self.assertEqual((directory / archive.name).read_bytes(), archive.read_bytes())
        archive.unlink()
        self.install(plugin_version="1.1.0")
        self.assertFalse((directory / archive.name).exists())
        archive.write_bytes(b"new package")
        self.install(plugin_version="1.2.0")
        uninstall_extension_modules(directory, "org.example.demo")
        self.assertFalse((directory / archive.name).exists())

    def test_first_install_places_proxy_and_plugin_library_in_runtime_locations(self) -> None:
        result = self.install()
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        self.assertEqual(result["kua_action"], "installed")
        self.assertEqual(result["extension_id"], "org.example.demo")
        self.assertEqual(get_installation_info(self.install_dir)["version"], "0.1.0")
        self.assertEqual(
            (self.install_dir / f"_eeschema{self.suffix}").read_text(encoding="utf-8"),
            "proxy-v1",
        )
        self.assertEqual(
            (extension_dir / self.extension_path.name).read_bytes(),
            b"extension-v1",
        )
        installed_manifest = extension_dir / ".kua-plugin-org.example.demo.json"
        self.assertTrue(installed_manifest.is_file())
        installed_data = json.loads(installed_manifest.read_text(encoding="utf-8"))
        self.assertEqual(installed_data["extension_id"], "org.example.demo")
        self.assertNotIn("plugin_id", installed_data)

    def test_native_header_and_python_installer_derive_the_same_extension_id(self) -> None:
        generated_header = self.root / "generated" / "kicad_unstable_api" / "kua_plugin_metadata.h"
        write_plugin_metadata_header(self.plugin_manifest, generated_header)
        header_text = generated_header.read_text(encoding="utf-8")
        self.assertIn('#define KUA_PLUGIN_EXTENSION_ID "org.example.demo"', header_text)

        self.install()
        installed_manifest = (
            self.install_dir / "kicad-unstable-api" / "extensions" / ".kua-plugin-org.example.demo.json"
        )
        data = json.loads(installed_manifest.read_text(encoding="utf-8"))
        self.assertEqual(data["extension_id"], "org.example.demo")

    def test_upgrade_replaces_proxy_but_keeps_original_backup(self) -> None:
        self.install("0.1.0")
        (self.proxy_dir / f"_eeschema{self.suffix}").write_text("proxy-v2", encoding="utf-8")
        result = self.install("0.2.0")
        self.assertEqual(result["kua_action"], "updated")
        self.assertEqual(get_installation_info(self.install_dir)["version"], "0.2.0")
        self.assertEqual(
            (self.install_dir / f"_eeschema{self.suffix}").read_text(encoding="utf-8"),
            "proxy-v2",
        )
        self.assertEqual(
            (self.install_dir / f"_eeschema.original{self.suffix}").read_bytes(),
            b"original",
        )

    def test_stock_preview_manifest_upgrades_both_legacy_proxies(self) -> None:
        self.modules = ("_eeschema", "_pcbnew")
        (self.install_dir / f"_pcbnew{self.suffix}").write_bytes(b"original pcb")
        (self.proxy_dir / f"_pcbnew{self.suffix}").write_bytes(b"old pcb proxy")
        self.install("0.1.3")
        manifest = Path(__file__).resolve().parents[1] / "examples/cpp/native-previews/kua-plugin.toml"
        required = read_plugin_manifest(manifest, require_module_files=False).kua_version
        self.assertIsNotNone(required)
        for name in self.modules:
            (self.proxy_dir / f"{name}{self.suffix}").write_bytes(f"new {name}".encode())
        self.assertEqual(self.install(required)["kua_action"], "updated")
        for name, original in zip(self.modules, (b"original", b"original pcb")):
            self.assertEqual((self.install_dir / f"{name}{self.suffix}").read_bytes(), f"new {name}".encode())
            self.assertEqual((self.install_dir / f"{name}.original{self.suffix}").read_bytes(), original)

    def test_newer_installed_kua_is_not_downgraded(self) -> None:
        self.install("0.3.0")
        (self.proxy_dir / f"_eeschema{self.suffix}").write_text("older-proxy", encoding="utf-8")
        result = self.install("0.2.0")
        self.assertEqual(result["kua_action"], "kept-newer")
        self.assertEqual(
            (self.install_dir / f"_eeschema{self.suffix}").read_text(encoding="utf-8"),
            "proxy-v1",
        )

    def test_equal_kua_version_updates_plugin_library_without_swapping_proxy(self) -> None:
        self.install("0.1.0", "1.0.0")
        (self.proxy_dir / f"_eeschema{self.suffix}").write_text("unexpected-proxy", encoding="utf-8")
        self.extension_path.write_bytes(b"extension-v2")
        result = self.install("0.1.0", "1.1.0")
        self.assertEqual(result["kua_action"], "current")
        self.assertEqual(
            (self.install_dir / f"_eeschema{self.suffix}").read_text(encoding="utf-8"),
            "proxy-v1",
        )
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        self.assertEqual((extension_dir / self.extension_path.name).read_bytes(), b"extension-v2")

    def test_refuses_to_overwrite_unmanaged_extension_file(self) -> None:
        self.install()
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        foreign_name = f"unmanaged{self.extension_suffix}"
        (extension_dir / foreign_name).write_bytes(b"foreign")
        foreign = self.extensions_source / foreign_name
        foreign.write_bytes(b"plugin")
        other_manifest = self.write_plugin_manifest(
            extension_id="org.example.other",
            module_paths=[f"extensions/{foreign_name}"],
            filename="other-plugin.toml",
        )
        with self.assertRaises(PluginInstallError):
            install_plugin_now(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=other_manifest,
                modules=self.modules,
                suffix=self.suffix,
            )

    def test_refuses_to_remove_modified_plugin_owned_extension(self) -> None:
        self.install()
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        installed_extension = extension_dir / self.extension_path.name
        installed_extension.write_bytes(b"user-modified")
        with self.assertRaises(PluginInstallError):
            uninstall_extension_modules(extension_dir, "org.example.demo")
        self.assertEqual(installed_extension.read_bytes(), b"user-modified")

    def test_schedule_reports_no_work_when_versions_and_hashes_match(self) -> None:
        self.install()
        hosts = HostProcessSet(
            (os.getpid(),), process_start_times=((os.getpid(), 123.0),)
        )
        with mock.patch.object(HostProcessSet, "verify", return_value=hosts):
            result = schedule_plugin_install(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=self.plugin_manifest,
                host_pids=[os.getpid()],
                modules=self.modules,
                suffix=self.suffix,
            )
        self.assertFalse(result.scheduled)
        self.assertIsNone(result.helper_pid)

    def test_confirmation_callback_is_not_called_when_installation_is_current(self) -> None:
        self.install()
        confirm = mock.Mock(return_value=False)
        hosts = HostProcessSet(
            (os.getpid(),), process_start_times=((os.getpid(), 123.0),)
        )
        with mock.patch.object(HostProcessSet, "verify", return_value=hosts):
            result = schedule_plugin_install(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=self.plugin_manifest,
                host_pids=[os.getpid()],
                modules=self.modules,
                suffix=self.suffix,
                confirm_restart=confirm,
            )
        self.assertFalse(result.scheduled)
        self.assertFalse(result.cancelled)
        confirm.assert_not_called()

    def test_declined_confirmation_does_not_start_a_worker(self) -> None:
        confirm = mock.Mock(return_value=False)
        hosts = HostProcessSet((os.getpid(),))
        with (
            mock.patch.object(HostProcessSet, "verify", return_value=hosts),
            mock.patch.object(plugin, "spawn_worker") as spawn,
        ):
            result = schedule_plugin_install(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=self.plugin_manifest,
                host_pids=[os.getpid()],
                modules=self.modules,
                suffix=self.suffix,
                confirm_restart=confirm,
            )
        self.assertFalse(result.scheduled)
        self.assertTrue(result.cancelled)
        self.assertIsNone(result.helper_pid)
        confirm.assert_called_once_with()
        spawn.assert_not_called()

    def test_automatic_close_requires_an_explicit_confirmation_callback(self) -> None:
        self.install()
        self.extension_path.write_bytes(b"extension-v2")
        hosts = HostProcessSet((os.getpid(),))
        with mock.patch.object(HostProcessSet, "verify", return_value=hosts):
            with self.assertRaisesRegex(PluginInstallError, "requires a confirmation callback"):
                schedule_plugin_install(
                    install_dir=self.install_dir,
                    proxy_dir=self.proxy_dir,
                    kua_version="0.1.0",
                    plugin_manifest=self.plugin_manifest,
                    host_pids=[os.getpid()],
                    modules=self.modules,
                    suffix=self.suffix,
                    close_kicad=True,
                )

    def test_automatic_uninstall_close_requires_an_explicit_confirmation_callback(self) -> None:
        self.install()
        hosts = HostProcessSet((os.getpid(),))
        with mock.patch.object(HostProcessSet, "verify", return_value=hosts):
            with self.assertRaisesRegex(PluginInstallError, "requires a confirmation callback"):
                plugin.schedule_plugin_uninstall(
                    install_dir=self.install_dir,
                    plugin_manifest=self.plugin_manifest,
                    host_pids=[os.getpid()],
                    close_kicad=True,
                )

    def test_worker_lock_fails_fast_when_an_installation_is_busy(self) -> None:
        from kicad_unstable_api import _plugin_worker

        busy = _plugin_worker.portalocker.exceptions.LockException("locked")
        with mock.patch.object(_plugin_worker.portalocker, "Lock", side_effect=busy):
            with self.assertRaisesRegex(PluginInstallError, "already running"):
                with _plugin_worker._installation_lock(self.install_dir):
                    self.fail("A busy installation lock must not be entered.")

    def test_trailing_zero_version_components_are_equivalent(self) -> None:
        self.assertEqual(NumericVersion.parse("v1.2.0"), NumericVersion.parse("1.2"))
        self.assertEqual(NumericVersion.parse("1.2.0.0"), NumericVersion.parse("1.2"))

    def test_refuses_to_change_kiface_suffix_for_managed_install(self) -> None:
        self.install()
        other_suffix = ".dll" if self.suffix != ".dll" else ".kiface"
        with self.assertRaises(PluginInstallError):
            install_plugin_now(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=self.plugin_manifest,
                modules=self.modules,
                suffix=other_suffix,
            )

    def test_worker_accepts_hosts_that_exit_before_waiting_begins(self) -> None:
        hosts = HostProcessSet.from_payload({
            "host_pids": [123456],
            "expected_executables": {},
            "process_start_times": {"123456": 123.0},
        })
        with mock.patch.object(_plugin_process, "_host_is_alive", return_value=False):
            with mock.patch.object(_plugin_process, "verify_kicad_process") as verify:
                wait_for_hosts(hosts)
        verify.assert_not_called()

    def test_rejects_changed_kiface_module_set(self) -> None:
        self.install()
        with self.assertRaises(PluginInstallError):
            install_plugin_now(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=self.plugin_manifest,
                modules=("_eeschema", "_pcbnew"),
                suffix=self.suffix,
            )

    def test_uninstall_kua_restores_original_modules_from_schema_two_manifest(self) -> None:
        self.install()
        manifest_path = self.install_dir / ".kicad-unstable-api-install.json"
        payload = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(payload["schema"], 2)

        result = uninstall_plugin(
            self.install_dir,
            "org.example.demo",
            uninstall_kua=True,
        )

        self.assertEqual(result["state"], "uninstalled")
        self.assertEqual(result["kua"]["state"], "uninstalled")
        self.assertEqual(
            (self.install_dir / f"_eeschema{self.suffix}").read_bytes(),
            b"original",
        )
        self.assertFalse((self.install_dir / f"_eeschema.original{self.suffix}").exists())
        self.assertFalse(manifest_path.exists())
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        self.assertFalse((extension_dir / f"example{self.extension_suffix}").exists())
        self.assertFalse((extension_dir / ".kua-plugin-org.example.demo.json").exists())

    def test_uninstall_kua_after_proxy_upgrade_restores_original_modules(self) -> None:
        self.install()
        (self.proxy_dir / f"_eeschema{self.suffix}").write_text("proxy-v2", encoding="utf-8")
        self.install(kua_version="0.2.0")

        uninstall_plugin(
            self.install_dir,
            "org.example.demo",
            uninstall_kua=True,
        )

        self.assertEqual(
            (self.install_dir / f"_eeschema{self.suffix}").read_bytes(),
            b"original",
        )
        self.assertFalse((self.install_dir / ".kicad-unstable-api-install.json").exists())

    def test_uninstall_kua_checks_other_plugins_before_removing_this_one(self) -> None:
        self.install()
        other_extension = self.extensions_source / f"other{self.extension_suffix}"
        other_extension.write_bytes(b"other-plugin")
        other_manifest = self.write_plugin_manifest(
            extension_id="org.example.other",
            module_paths=[f"extensions/{other_extension.name}"],
            filename="other-plugin.toml",
        )
        install_plugin_now(
            install_dir=self.install_dir,
            proxy_dir=self.proxy_dir,
            kua_version="0.1.0",
            plugin_manifest=other_manifest,
            modules=self.modules,
            suffix=self.suffix,
        )
        with mock.patch.object(
            _plugin_process, "verify_kicad_process", return_value=Path("/usr/bin/pcbnew")
        ):
            with self.assertRaises(PluginInstallError):
                plugin.schedule_plugin_uninstall(
                    install_dir=self.install_dir,
                    plugin_manifest=self.plugin_manifest,
                    host_pids=[os.getpid()],
                    uninstall_kua=True,
                )
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        self.assertTrue((extension_dir / self.extension_path.name).is_file())
        self.assertTrue((extension_dir / ".kua-plugin-org.example.demo.json").is_file())

    def test_extension_suffix_must_match_runtime_case(self) -> None:
        uppercase = self.extensions_source / f"wrong{self.extension_suffix.upper()}"
        uppercase.write_bytes(b"library")
        invalid_manifest = self.write_plugin_manifest(
            module_paths=[f"extensions/{uppercase.name}"],
            filename="wrong-suffix.toml",
        )
        with self.assertRaises(PluginInstallError):
            load_plugin_bundle(invalid_manifest)

    def test_manifest_rejects_module_paths_that_escape_the_plugin_directory(self) -> None:
        invalid_manifest = self.write_plugin_manifest(
            module_paths=["../outside.so"],
            filename="invalid-plugin.toml",
        )
        with self.assertRaises(PluginInstallError):
            install_plugin_now(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=invalid_manifest,
                modules=self.modules,
                suffix=self.suffix,
            )

    def test_manifest_rejects_invalid_toml(self) -> None:
        invalid_manifest = self.distribution_dir / "invalid-plugin.toml"
        invalid_manifest.write_text("[project\nname = 'broken'\n", encoding="utf-8")
        with self.assertRaises(PluginInstallError):
            install_plugin_now(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=invalid_manifest,
                modules=self.modules,
                suffix=self.suffix,
            )

    def test_manifest_rejects_invalid_extension_identity(self) -> None:
        invalid_manifest = self.write_plugin_manifest(
            extension_id="../other",
            filename="invalid-plugin.toml",
        )
        with self.assertRaises(PluginInstallError):
            install_plugin_now(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_manifest=invalid_manifest,
                modules=self.modules,
                suffix=self.suffix,
            )

    def test_invalid_utf8_installation_state_uses_plugin_install_error(self) -> None:
        state_path = self.install_dir / "invalid-state.json"
        state_path.write_bytes(bytes((0xFF,)))

        with self.assertRaises(PluginInstallError):
            _read_json_object(state_path, "test installation state")

    def test_process_identity_requires_a_kicad_executable(self) -> None:
        with mock.patch.object(
            _plugin_process,
            "_process_snapshot",
            return_value=(object(), Path("/usr/bin/pcbnew"), 123.0),
        ):
            self.assertEqual(verify_kicad_process(123).name, "pcbnew")
        with mock.patch.object(
            _plugin_process,
            "_process_snapshot",
            return_value=(object(), Path("/usr/bin/python3"), 123.0),
        ):
            with self.assertRaises(PluginInstallError):
                verify_kicad_process(123)


if __name__ == "__main__":
    unittest.main()

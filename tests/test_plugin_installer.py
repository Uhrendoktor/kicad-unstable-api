from __future__ import annotations

import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from kicad_unstable_api import (
    PluginInstallError,
    get_installation_info,
    install_plugin_now,
    schedule_plugin_install,
    verify_kicad_process,
)
from kicad_unstable_api import plugin


class PluginInstallerTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.install_dir = self.root / "kicad" / "plugins"
        self.proxy_dir = self.root / "distribution" / "proxies"
        self.extensions_source = self.root / "distribution" / "extensions"
        self.install_dir.mkdir(parents=True)
        self.proxy_dir.mkdir(parents=True)
        self.extensions_source.mkdir(parents=True)
        self.suffix = ".dll" if os.name == "nt" else ".kiface"
        self.extension_suffix = plugin._extension_suffix()
        self.modules = ("_eeschema",)
        self.write_proxy("proxy-v1")
        self.extension_path = self.extensions_source / f"example{self.extension_suffix}"
        self.extension_path.write_bytes(b"extension-v1")

    def tearDown(self) -> None:
        self.temp.cleanup()

    def write_proxy(self, contents: str) -> None:
        (self.install_dir / f"_eeschema{self.suffix}").write_bytes(b"original")
        (self.proxy_dir / f"_eeschema{self.suffix}").write_text(contents, encoding="utf-8")

    def install(self, kua_version: str = "0.1.0", plugin_version: str = "1.0.0") -> dict:
        return install_plugin_now(
            install_dir=self.install_dir,
            proxy_dir=self.proxy_dir,
            kua_version=kua_version,
            plugin_id="org.example.demo",
            plugin_version=plugin_version,
            extension_modules={self.extension_path.name: self.extension_path},
            modules=self.modules,
            suffix=self.suffix,
        )

    def test_first_install_places_proxy_and_plugin_library_in_runtime_locations(self) -> None:
        result = self.install()
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        self.assertEqual(result["kua_action"], "installed")
        self.assertEqual(get_installation_info(self.install_dir)["version"], "0.1.0")
        self.assertEqual(
            (self.install_dir / f"_eeschema{self.suffix}").read_text(encoding="utf-8"),
            "proxy-v1",
        )
        self.assertEqual(
            (extension_dir / self.extension_path.name).read_bytes(),
            b"extension-v1",
        )
        self.assertTrue((extension_dir / ".kua-plugin-org.example.demo.json").is_file())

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
        with self.assertRaises(PluginInstallError):
            install_plugin_now(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_id="org.example.other",
                plugin_version="1.0.0",
                extension_modules={foreign.name: foreign},
                modules=self.modules,
                suffix=self.suffix,
            )

    def test_refuses_to_remove_modified_plugin_owned_extension(self) -> None:
        self.install()
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        installed_extension = extension_dir / self.extension_path.name
        installed_extension.write_bytes(b"user-modified")
        with self.assertRaises(PluginInstallError):
            plugin._uninstall_extension_modules(extension_dir, "org.example.demo")
        self.assertEqual(installed_extension.read_bytes(), b"user-modified")

    def test_schedule_reports_no_work_when_versions_and_hashes_match(self) -> None:
        self.install()
        result = schedule_plugin_install(
            install_dir=self.install_dir,
            proxy_dir=self.proxy_dir,
            kua_version="0.1.0",
            plugin_id="org.example.demo",
            plugin_version="1.0.0",
            extension_modules={self.extension_path.name: self.extension_path},
            host_pids=[os.getpid()],
            modules=self.modules,
            suffix=self.suffix,
            verify_pids=False,
        )
        self.assertFalse(result.scheduled)
        self.assertIsNone(result.helper_pid)

    def test_trailing_zero_version_components_are_equivalent(self) -> None:
        self.assertEqual(plugin._version_key("v1.2.0"), plugin._version_key("1.2"))
        self.assertEqual(plugin._version_key("1.2.0.0"), plugin._version_key("1.2"))

    def test_rejects_changed_kiface_module_set(self) -> None:
        self.install()
        with self.assertRaises(PluginInstallError):
            install_plugin_now(
                install_dir=self.install_dir,
                proxy_dir=self.proxy_dir,
                kua_version="0.1.0",
                plugin_id="org.example.demo",
                plugin_version="1.0.0",
                extension_modules={self.extension_path.name: self.extension_path},
                modules=("_eeschema", "_pcbnew"),
                suffix=self.suffix,
            )

    def test_uninstall_kua_checks_other_plugins_before_removing_this_one(self) -> None:
        self.install()
        other_extension = self.extensions_source / f"other{self.extension_suffix}"
        other_extension.write_bytes(b"other-plugin")
        install_plugin_now(
            install_dir=self.install_dir,
            proxy_dir=self.proxy_dir,
            kua_version="0.1.0",
            plugin_id="org.example.other",
            plugin_version="1.0.0",
            extension_modules={other_extension.name: other_extension},
            modules=self.modules,
            suffix=self.suffix,
        )
        with self.assertRaises(PluginInstallError):
            plugin.schedule_plugin_uninstall(
                install_dir=self.install_dir,
                plugin_id="org.example.demo",
                host_pids=[os.getpid()],
                uninstall_kua=True,
                verify_pids=False,
            )
        extension_dir = self.install_dir / "kicad-unstable-api" / "extensions"
        self.assertTrue((extension_dir / self.extension_path.name).is_file())
        self.assertTrue((extension_dir / ".kua-plugin-org.example.demo.json").is_file())

    def test_extension_suffix_must_match_runtime_case(self) -> None:
        uppercase = self.extensions_source / f"wrong{self.extension_suffix.upper()}"
        uppercase.write_bytes(b"library")
        with self.assertRaises(PluginInstallError):
            plugin._normalize_extension_modules({uppercase.name: uppercase})

    def test_process_identity_requires_a_kicad_executable(self) -> None:
        with mock.patch.object(plugin, "_process_executable", return_value=Path("/usr/bin/pcbnew")):
            self.assertEqual(verify_kicad_process(123).name, "pcbnew")
        with mock.patch.object(plugin, "_process_executable", return_value=Path("/usr/bin/python3")):
            with self.assertRaises(PluginInstallError):
                verify_kicad_process(123)


if __name__ == "__main__":
    unittest.main()

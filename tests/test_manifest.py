from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from kicad_unstable_api import PluginManifestError, read_plugin_manifest


class PluginManifestValidationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.manifest_path = self.root / "kua-plugin.toml"

    def tearDown(self) -> None:
        self.temp.cleanup()

    def write_manifest(
        self,
        *,
        manifest_version: str = "1",
        modules: str = '["native/plugin.so"]',
        kua_version: str = '" 0.1.0 "',
    ) -> None:
        self.manifest_path.write_text(
            "[project]\n"
            'name = "example-plugin"\n'
            'version = "1.0.0"\n\n'
            "[tool.kicad-unstable-api]\n"
            f"manifest-version = {manifest_version}\n"
            'extension-id = "org.example.plugin"\n'
            f"kua-version = {kua_version}\n"
            f"extension-modules = {modules}\n",
            encoding="utf-8",
        )

    def test_accepts_integer_manifest_version_and_normalizes_kua_version(self) -> None:
        self.write_manifest()

        manifest = read_plugin_manifest(self.manifest_path, require_module_files=False)

        self.assertEqual(manifest.extension_id, "org.example.plugin")
        self.assertEqual(manifest.kua_version, "0.1.0")

    def test_rejects_non_integer_or_boolean_manifest_versions(self) -> None:
        for encoded_version in ("true", "1.0", '"1"'):
            with self.subTest(manifest_version=encoded_version):
                self.write_manifest(manifest_version=encoded_version)
                with self.assertRaises(PluginManifestError):
                    read_plugin_manifest(self.manifest_path, require_module_files=False)

    def test_invalid_utf8_is_reported_as_a_manifest_error(self) -> None:
        self.manifest_path.write_bytes(bytes((0xFF,)))

        with self.assertRaises(PluginManifestError):
            read_plugin_manifest(self.manifest_path)

    def test_rejects_module_filenames_that_collide_without_case(self) -> None:
        self.write_manifest(
            modules='["native/Plugin.so", "native/plugin.so"]',
            kua_version='"0.1.0"',
        )

        with self.assertRaises(PluginManifestError):
            read_plugin_manifest(self.manifest_path, require_module_files=False)


if __name__ == "__main__":
    unittest.main()

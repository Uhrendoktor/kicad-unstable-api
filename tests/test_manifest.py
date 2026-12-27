from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from kicad_unstable_api import PluginManifestError, read_plugin_manifest
from kicad_unstable_api.manifest import _platform_extension_suffix, platform_extension_suffix, write_plugin_metadata_header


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
        python_entry: str | None = None,
    ) -> None:
        python_entry_line = f'python-entry = "{python_entry}"\n' if python_entry is not None else ""
        self.manifest_path.write_text(
            "[project]\n"
            'name = "example-plugin"\n'
            'version = "1.0.0"\n\n'
            "[tool.kicad-unstable-api]\n"
            f"manifest-version = {manifest_version}\n"
            'extension-id = "org.example.plugin"\n'
            f"kua-version = {kua_version}\n"
            f"extension-modules = {modules}\n"
            f"{python_entry_line}",
            encoding="utf-8",
        )

    def test_accepts_integer_manifest_version_and_normalizes_kua_version(self) -> None:
        self.write_manifest()

        manifest = read_plugin_manifest(self.manifest_path, require_module_files=False)

        self.assertEqual(manifest.extension_id, "org.example.plugin")
        self.assertEqual(manifest.kua_version, "0.1.0")

    def test_python_entry_is_optional_but_validated_when_present(self) -> None:
        self.write_manifest(python_entry="blocks")
        manifest = read_plugin_manifest(self.manifest_path, require_module_files=False)
        self.assertEqual(manifest.python_entry, "blocks")

        for encoded_entry in ('"not-a-module"', "17", "true", '"blöcks"'):
            with self.subTest(python_entry=encoded_entry):
                self.write_manifest()
                content = self.manifest_path.read_text(encoding="utf-8")
                self.manifest_path.write_text(content + f"python-entry = {encoded_entry}\n", encoding="utf-8")
                with self.assertRaisesRegex(PluginManifestError, "python-entry"):
                    read_plugin_manifest(self.manifest_path, require_module_files=False)

    def test_resolves_extensionless_module_using_current_platform_suffix(self) -> None:
        module = self.root / "native" / f"plugin{platform_extension_suffix()}"
        module.parent.mkdir(parents=True)
        module.write_bytes(b"native module")
        self.write_manifest(modules='["native/plugin"]')

        manifest = read_plugin_manifest(self.manifest_path)

        self.assertEqual(manifest.extension_modules, (module.resolve(),))

    def test_preserves_an_explicit_module_suffix(self) -> None:
        self.write_manifest(modules='["native/plugin.custom"]')

        manifest = read_plugin_manifest(self.manifest_path, require_module_files=False)

        self.assertEqual(manifest.extension_modules[0].name, "plugin.custom")

    def test_platform_suffix_mapping(self) -> None:
        cases = (
            ("nt", "win32", ".dll"),
            ("posix", "darwin", ".dylib"),
            ("posix", "linux", ".so"),
        )
        for os_name, sys_platform, expected in cases:
            with self.subTest(os_name=os_name, sys_platform=sys_platform):
                self.assertEqual(_platform_extension_suffix(os_name, sys_platform), expected)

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

    def test_staged_target_must_match_manifest_directory_and_filename(self) -> None:
        self.write_manifest(modules='["native/extensions/a", "native/extensions/b"]')
        output = self.root / "metadata.h"
        target = self.root / "native" / "extensions" / "b"
        for wrong in (target.with_name("c"), self.root / "b"):
            with self.subTest(wrong=wrong), self.assertRaisesRegex(PluginManifestError, "extension-modules"):
                write_plugin_metadata_header(self.manifest_path, output, expected_module=wrong)
            self.assertFalse(output.exists())
        write_plugin_metadata_header(self.manifest_path, output, expected_module=target)
        self.assertIn("org.example.plugin", output.read_text(encoding="utf-8"))

    def test_native_header_rejects_a_mismatched_expected_python_entry(self) -> None:
        self.write_manifest(python_entry="blocks")
        output = self.root / "metadata.h"
        with self.assertRaisesRegex(PluginManifestError, "does not match native ENTRY"):
            write_plugin_metadata_header(
                self.manifest_path, output, expected_python_entry="other"
            )
        self.assertFalse(output.exists())

    def test_standalone_generator_cli_writes_the_native_identity_header(self) -> None:
        self.write_manifest(kua_version='"0.1.0"', python_entry="blocks")
        output = self.root / "generated" / "kicad_unstable_api" / "kua_plugin_metadata.h"
        script = Path(__file__).resolve().parents[1] / "kicad_unstable_api" / "manifest.py"

        result = subprocess.run(
            [
                sys.executable,
                str(script),
                "--manifest",
                str(self.manifest_path),
                "--output",
                str(output),
                "--expected-python-entry",
                "blocks",
            ],
            capture_output=True,
            text=True,
            check=False,
            timeout=10,
        )

        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), str(output.resolve()))
        generated = output.read_text(encoding="utf-8")
        self.assertIn('#define KUA_PLUGIN_EXTENSION_ID "org.example.plugin"', generated)
        self.assertIn('#define KUA_PLUGIN_DISTRIBUTION_NAME "example-plugin"', generated)
        self.assertIn('#define KUA_PLUGIN_DISTRIBUTION_VERSION "1.0.0"', generated)
        self.assertIn('#define KUA_PLUGIN_PYTHON_ENTRY "blocks"', generated)


if __name__ == "__main__":
    unittest.main()

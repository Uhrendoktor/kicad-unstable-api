"""Contract tests tying a Python dependency archive to its canonical KUA manifest."""

from __future__ import annotations

import json
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile


BUILDER = runpy.run_path(str(Path(__file__).resolve().parents[1] / "cmake" / "package_python.py"))
package = BUILDER["package"]


class PythonPluginManifestTests(unittest.TestCase):
    def setUp(self) -> None:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.entry = self.root / "blocks.py"
        self.entry.write_text("READY = True\n", encoding="utf-8")
        self.manifest = self.root / "kua-plugin.toml"
        self.project = self.root / "pyproject.toml"
        (self.root / "uv.lock").write_text("version = 1\nrevision = 5\n", encoding="utf-8")
        self.output = self.root / "native" / "extensions" / "kua_block_selection.python.zip"
        self.write_manifest()
        self.write_project()

    def write_manifest(
        self,
        *,
        name: str = "kua-block-selection",
        version: str = "0.1.0",
        extension_id: str = "org.kicad-unstable-api.block-selection",
        native_target: str = "kua_block_selection",
        python_entry: str = "blocks",
    ) -> None:
        self.manifest.write_text(
            "[project]\n"
            f"name = {json.dumps(name)}\n"
            f"version = {json.dumps(version)}\n\n"
            "[tool.kicad-unstable-api]\n"
            "manifest-version = 1\n"
            f"extension-id = {json.dumps(extension_id)}\n"
            'kua-version = "0.1.0"\n'
            f'extension-modules = ["native/extensions/{native_target}"]\n'
            f'python-entry = {json.dumps(python_entry)}\n',
            encoding="utf-8",
        )

    def write_project(self, *, name: str = "KUA_Block.Selection", version: str = "0.1.0") -> None:
        self.project.write_text(
            "[project]\n"
            f"name = {json.dumps(name)}\n"
            f"version = {json.dumps(version)}\n"
            'requires-python = ">=3.12"\n'
            "[tool.kua]\n"
            "api-version = 1\n"
            'python-entry = "blocks"\n',
            encoding="utf-8",
        )

    @staticmethod
    def locked_dependencies(project: Path, extras: list[str], work: Path) -> Path:
        target = work / "mock-dependencies"
        target.mkdir(parents=True)
        return target

    def build(self) -> dict:
        with patch.dict(package.__globals__, {"locked_dependencies": self.locked_dependencies}):
            package(
                self.output,
                [self.entry],
                plugin_project=self.project,
                entry="blocks",
                manifest=self.manifest,
                native_module="kua_block_selection",
            )
        with ZipFile(self.output) as archive:
            return json.loads(archive.read("__kua__/plugin.json"))

    def test_archive_uses_canonical_manifest_identity(self) -> None:
        metadata = self.build()

        self.assertEqual(metadata["format_version"], 3)
        self.assertEqual(metadata["manifest_version"], 1)
        self.assertEqual(metadata["extension_id"], "org.kicad-unstable-api.block-selection")
        self.assertEqual(metadata["native_module"], "kua_block_selection")
        # PEP 503 normalizes case and ._ - separators when comparing names.
        self.assertEqual(metadata["distribution_name"], "kua-block-selection")
        self.assertEqual(metadata["distribution_version"], "0.1.0")
        self.assertEqual(metadata["python_entry"], "blocks")
        self.assertEqual(metadata["requires_python"], ">=3.12")

    def test_manifest_python_entry_must_match_cmake_entry_before_packaging(self) -> None:
        metadata = self.build()
        original_archive = self.output.read_bytes()
        self.write_manifest(python_entry="forged_entry")

        with patch.dict(package.__globals__, {"locked_dependencies": self.locked_dependencies}):
            with self.assertRaisesRegex(ValueError, "does not match native ENTRY"):
                package(
                    self.output,
                    [self.entry],
                    plugin_project=self.project,
                    entry="blocks",
                    manifest=self.manifest,
                    native_module="kua_block_selection",
                )

        self.assertEqual(self.output.read_bytes(), original_archive)
        self.assertEqual(metadata["python_entry"], "blocks")

    def test_non_ascii_python_entry_is_rejected_before_packaging(self) -> None:
        self.write_manifest(python_entry="blöcks")
        with patch.dict(package.__globals__, {"locked_dependencies": self.locked_dependencies}):
            with self.assertRaisesRegex(ValueError, "python-entry"):
                package(
                    self.output,
                    [self.entry],
                    plugin_project=self.project,
                    entry="blocks",
                    manifest=self.manifest,
                    native_module="kua_block_selection",
                )
        self.assertFalse(self.output.exists())

    def test_manifest_python_entry_is_required_for_mixed_extensions(self) -> None:
        self.manifest.write_text(
            self.manifest.read_text(encoding="utf-8").replace('python-entry = "blocks"\n', ""),
            encoding="utf-8",
        )
        with patch.dict(package.__globals__, {"locked_dependencies": self.locked_dependencies}):
            with self.assertRaisesRegex(ValueError, "python-entry"):
                package(
                    self.output,
                    [self.entry],
                    plugin_project=self.project,
                    entry="blocks",
                    manifest=self.manifest,
                    native_module="kua_block_selection",
                )
        self.assertFalse(self.output.exists())

    def test_manifest_distribution_version_must_match_plugin_project(self) -> None:
        self.write_manifest(version="0.1.1")
        with patch.dict(package.__globals__, {"locked_dependencies": self.locked_dependencies}):
            with self.assertRaisesRegex(ValueError, "version does not match"):
                package(
                    self.output,
                    [self.entry],
                    plugin_project=self.project,
                    entry="blocks",
                    manifest=self.manifest,
                    native_module="kua_block_selection",
                )
        self.assertFalse(self.output.exists())

    def test_manifest_distribution_name_must_match_plugin_project(self) -> None:
        self.write_project(name="different-distribution")
        with patch.dict(package.__globals__, {"locked_dependencies": self.locked_dependencies}):
            with self.assertRaisesRegex(ValueError, "name does not match"):
                package(
                    self.output,
                    [self.entry],
                    plugin_project=self.project,
                    entry="blocks",
                    manifest=self.manifest,
                    native_module="kua_block_selection",
                )
        self.assertFalse(self.output.exists())

    def test_native_target_must_be_named_in_manifest(self) -> None:
        with patch.dict(package.__globals__, {"locked_dependencies": self.locked_dependencies}):
            with self.assertRaisesRegex(ValueError, "extension-modules"):
                package(
                    self.output,
                    [self.entry],
                    plugin_project=self.project,
                    entry="blocks",
                    manifest=self.manifest,
                    native_module="different_native_target",
                )
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()

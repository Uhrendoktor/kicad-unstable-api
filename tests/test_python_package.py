"""Contract tests for the mixed-extension archive builder."""

import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

_builder = runpy.run_path(str(Path(__file__).parents[1] / "cmake" / "package_python.py"))
UV_VERSION, package = _builder["UV_VERSION"], _builder["package"]


class PythonPackageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.entry = self.root / "blocks.py"
        self.entry.write_text("import catalog\n", encoding="utf-8")
        self.output = self.root / "extension.python.zip"

    def test_reproducible_package_preserves_last_good_archive(self):
        catalog = self.root / "catalog"
        catalog.mkdir()
        (catalog / "__init__.py").write_text("value = 7\n", encoding="utf-8")
        (catalog / "unrelated.txt").write_text("ignore")
        package(self.output, [self.entry, catalog])
        previous = self.output.read_bytes()
        with ZipFile(self.output) as archive:
            self.assertEqual(archive.namelist(), ["blocks.py", "catalog/__init__.py"])
        package(self.output, [catalog, self.entry])
        self.assertEqual(self.output.read_bytes(), previous)
        self.entry.write_text("not valid python content")
        with self.assertRaises(SyntaxError):
            package(self.output, [self.entry, catalog])
        self.assertEqual(self.output.read_bytes(), previous)

    def test_worker_runs_from_archive_and_preserves_arguments(self):
        worker = self.root / "ipc.py"
        worker.write_text("import sys, catalog; print(catalog.value, repr(sys.argv[1:]))", encoding="utf-8")
        catalog = self.root / "catalog.py"
        catalog.write_text("value = 7", encoding="utf-8")
        package(self.output, [self.entry, catalog], worker=worker)
        result = subprocess.check_output(
            [sys.executable, "-I", str(self.output), "two words", ""], text=True)
        self.assertEqual(result.strip(), "7 ['two words', '']")
        with ZipFile(self.output) as archive:
            self.assertNotIn("ipc.py", archive.namelist())
        conflict = self.root / "__main__.py"
        conflict.write_text("")
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            package(self.output, [conflict], worker=worker)

    def test_rejects_reserved_duplicate_and_unlocked_imports(self):
        for name in ("kua.py", "extension.py"):
            path = self.root / name
            path.write_text("")
            with self.assertRaisesRegex(ValueError, "reserved"):
                package(self.output, [path])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            package(self.output, [self.entry, self.entry])
        with self.assertRaisesRegex(ValueError, "uv.lock"):
            package(self.output, [self.entry], self.root / "pyproject.toml")

    @patch.dict(os.environ, UV_OFFLINE="1", UV_LINK_MODE="copy")
    def test_locked_extra_is_importable_offline_and_native_wheel_is_rejected(self):
        uv = shutil.which("uv")
        if not uv or subprocess.check_output([uv, "--version"], text=True).split()[1] != UV_VERSION:
            self.skipTest(f"requires uv=={UV_VERSION}")
        project = self.root / "pyproject.toml"
        wheel = self.root / "catalog-1.0-py3-none-any.whl"
        project.write_text(
            '[project]\nname = "app"\nversion = "1"\nrequires-python = ">=3.10"\n'
            '[project.optional-dependencies]\nblocks = ["catalog==1.0"]\n'
            f'[tool.uv.sources]\ncatalog = {{path = "{wheel.name}"}}\n'
        )
        for pure in ("true", "false"):
            with ZipFile(wheel, "w") as archive:
                archive.writestr("catalog/__init__.py", "value = 7")
                archive.writestr("catalog-1.0.dist-info/METADATA",
                                 "Metadata-Version: 2.1\nName: catalog\nVersion: 1.0\n")
                archive.writestr("catalog-1.0.dist-info/WHEEL",
                                 f"Wheel-Version: 1.0\nRoot-Is-Purelib: {pure}\nTag: py3-none-any\n")
                archive.writestr("catalog-1.0.dist-info/RECORD", "")
            project.with_name("uv.lock").unlink(missing_ok=True)
            subprocess.run([uv, "lock", "--python", sys.executable], cwd=self.root, check=True)
            if pure == "false":
                with self.assertRaisesRegex(ValueError, "Native wheel"):
                    package(self.output, [self.entry], project, ["blocks"])
            else:
                package(self.output, [self.entry], project, ["blocks"])
        subprocess.run(
            [sys.executable, "-I", "-S", "-c",
             "import sys;sys.path.insert(0,sys.argv[1]);import blocks;assert blocks.catalog.value==7",
             str(self.output)], check=True,
        )

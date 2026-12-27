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

try:
    import _xxsubinterpreters as subinterpreters
except ImportError:  # pragma: no cover - guarded for non-CPython test hosts
    subinterpreters = None

_builder = runpy.run_path(str(Path(__file__).parents[1] / "cmake" / "package_python.py"))
UV_VERSION = _builder["UV_VERSION"]
package = _builder["package"]
validate_plugin_project = _builder["validate_plugin_project"]


class PythonPackageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.entry = self.root / "blocks.py"
        self.entry.write_text("import catalog\n", encoding="utf-8")
        self.output = self.root / "extension.python.zip"

    def test_uv_executable_parses_build_metadata_in_version_output(self):
        with patch.object(_builder["shutil"], "which", return_value="/usr/bin/uv"):
            with patch.object(
                _builder["subprocess"],
                "check_output",
                return_value="uv 0.13.15 (build abc123)",
            ):
                self.assertEqual(_builder["_uv_executable"](), "/usr/bin/uv")
            with patch.object(
                _builder["subprocess"],
                "check_output",
                return_value="uv 0.14.0 (build def456)",
            ):
                with self.assertRaisesRegex(ValueError, "requires uv==0.13.15; found 0.14.0"):
                    _builder["_uv_executable"]()
            with patch.object(
                _builder["subprocess"],
                "check_output",
                return_value="unrecognized tool output",
            ):
                with self.assertRaisesRegex(ValueError, "requires uv==0.13.15; found unknown"):
                    _builder["_uv_executable"]()

    def test_kua_project_metadata_is_additive_and_validated(self):
        project = self.root / "pyproject.toml"
        (self.root / "uv.lock").write_text("version = 1\nrevision = 5\n", encoding="utf-8")
        project.write_text(
            '[project]\nname = "blocks-plugin"\nversion = "1.2.3"\nrequires-python = ">=3.12"\n'
            '[project.optional-dependencies]\nui = ["example-ui>=1"]\n'
            '[tool.kua]\napi-version = 1\npython-entry = "blocks"\n',
            encoding="utf-8",
        )
        self.assertEqual(
            validate_plugin_project(project, "blocks", ["ui"]),
            {
                "name": "blocks-plugin",
                "version": "1.2.3",
                "python_entry": "blocks",
                "requires_python": ">=3.12",
            },
        )
        with self.assertRaisesRegex(ValueError, "python-entry"):
            validate_plugin_project(project, "other_entry", ["ui"])
        with self.assertRaisesRegex(ValueError, "Unknown plugin dependency extras"):
            validate_plugin_project(project, "blocks", ["missing"])

        project.write_text(
            '[project]\nname = "blocks-plugin"\nversion = "1.2.3"\nrequires-python = ">=3.12"\n'
            '[tool.kua]\napi-version = 2\npython-entry = "blocks"\n',
            encoding="utf-8",
        )
        with self.assertRaisesRegex(ValueError, "Unsupported KUA Python API version"):
            validate_plugin_project(project, "blocks", [])

        project.write_text(
            '[project]\nname = "blocks-plugin"\nversion = "1.2.3"\nrequires-python = ">=3.12"\n'
            '[tool.kua]\napi-version = 1\npython-entry = "blocks"\nunknown = true\n',
            encoding="utf-8",
        )
        with self.assertRaisesRegex(ValueError, "Unsupported \\[tool.kua\\] keys"):
            validate_plugin_project(project, "blocks", [])

    @unittest.skipUnless(subinterpreters is not None, "requires CPython subinterpreters")
    def test_plugin_archives_isolate_conflicting_pure_python_versions(self):
        entry = self.root / "blocks.py"
        entry.write_text("import dependency_probe\nVERSION = dependency_probe.VERSION\n", encoding="utf-8")
        archives = []
        for version in ("1.0.0", "2.0.0"):
            package_root = self.root / f"plugin-{version}"
            dependency = package_root / "dependency_probe"
            dependency.mkdir(parents=True)
            (dependency / "__init__.py").write_text(f"VERSION = {version!r}\n", encoding="utf-8")
            output = self.root / f"plugin-{version}.python.zip"
            package(output, [entry, dependency], entry="blocks")
            archives.append((output, version))

        first = subinterpreters.create()
        second = subinterpreters.create()
        try:
            for interpreter, (archive, version) in zip((first, second), archives):
                code = (
                    "import sys; "
                    f"sys.path.insert(0, {str(archive)!r}); "
                    "import json, zipfile; "
                    "metadata = json.loads(zipfile.ZipFile(sys.path[0]).read('__kua__/plugin.json')); "
                    f"assert metadata['format_version'] == 2 and metadata['api_version'] == 1; "
                    f"assert metadata['python_entry'] == 'blocks'; "
                    "target = metadata['target_environment']; "
                    "import os, platform, struct; "
                    "implementation = sys.implementation; "
                    "version = implementation.version; "
                    "implementation_version = (f'{version.major}.{version.minor}.{version.micro}' + "
                    "('' if version.releaselevel == 'final' else version.releaselevel[0] + str(version.serial))); "
                    "assert target['implementation_name'] == implementation.name; "
                    "assert target['implementation_version'] == implementation_version; "
                    "assert target['os_name'] == os.name; "
                    "assert target['platform_machine'] == platform.machine(); "
                    "assert target['platform_python_implementation'] == platform.python_implementation(); "
                    "assert target['platform_release'] == platform.release(); "
                    "assert target['platform_system'] == platform.system(); "
                    "assert target['platform_version'] == platform.version(); "
                    "assert target['python_full_version'] == platform.python_version(); "
                    "assert target['python_version'] == '.'.join(platform.python_version_tuple()[:2]); "
                    "assert target['sys_platform'] == sys.platform; "
                    "assert target['python_cache_tag'] == implementation.cache_tag; "
                    "assert target['pointer_bits'] == struct.calcsize('P') * 8; "
                    "import blocks; "
                    f"assert blocks.VERSION == {version!r}, blocks.VERSION"
                )
                subinterpreters.run_string(interpreter, code)
            for interpreter, (archive, version) in zip((second, first), reversed(archives)):
                code = (
                    "import sys; "
                    f"sys.path.insert(0, {str(archive)!r}); "
                    "import blocks; "
                    f"assert blocks.VERSION == {version!r}, blocks.VERSION"
                )
                subinterpreters.run_string(interpreter, code)
        finally:
            subinterpreters.destroy(first)
            subinterpreters.destroy(second)

    def test_platform_specific_wheels_are_rejected_even_when_marked_purelib(self):
        validate = _builder["validate_pure_python_wheels"]
        target = self.root / "packages"
        info = target / "example-1.0.dist-info"
        info.mkdir(parents=True)
        (info / "WHEEL").write_text(
            "Wheel-Version: 1.0\nRoot-Is-Purelib: true\nTag: cp312-cp312-win_amd64\n",
            encoding="utf-8",
        )
        with self.assertRaisesRegex(ValueError, "Platform-specific wheel"):
            validate(target)

    def test_reserved_metadata_namespace_and_native_files_cannot_be_packaged(self):
        reserved = self.root / "__kua__"
        reserved.mkdir()
        (reserved / "__init__.py").write_text("", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "reserved"):
            package(self.output, [self.entry, reserved], entry="blocks")

        native = self.root / "native_probe.so"
        native.write_bytes(b"not a loadable module")
        with self.assertRaisesRegex(ValueError, "Unsupported native dependency"):
            package(self.output, [self.entry, native], entry="blocks")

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
    @patch.dict(os.environ, UV_OFFLINE="1", UV_LINK_MODE="copy")
    def test_incompatible_requires_python_is_rejected_without_replacing_archive(self):
        uv = shutil.which("uv")
        if not uv or subprocess.check_output([uv, "--version"], text=True).split()[1] != UV_VERSION:
            self.skipTest(f"requires uv=={UV_VERSION}")

        project = self.root / "pyproject.toml"
        project.write_text(
            '[project]\nname = "blocks-plugin"\nversion = "1.2.3"\nrequires-python = ">=99.0"\n'
            '[tool.kua]\napi-version = 1\npython-entry = "blocks"\n',
            encoding="utf-8",
        )
        (self.root / "uv.lock").write_text(
            'version = 1\nrevision = 5\nrequires-python = ">=99.0"\n\n'
            '[[package]]\nname = "blocks-plugin"\nversion = "1.2.3"\n'
            'source = { virtual = "." }\n',
            encoding="utf-8",
        )

        package(self.output, [self.entry], entry="blocks")
        previous = self.output.read_bytes()
        with self.assertRaises(subprocess.CalledProcessError):
            package(self.output, [self.entry], plugin_project=project, entry="blocks")
        self.assertEqual(self.output.read_bytes(), previous)

    def test_plugin_extras_respect_pep508_platform_markers(self):
        try:
            uv = _builder["_uv_executable"]()
        except ValueError as error:
            self.skipTest(str(error))

        def write_wheel(distribution: str, package_name: str, value: str) -> Path:
            wheel_path = self.root / f"{distribution.replace('-', '_')}-1.0-py3-none-any.whl"
            dist_info = f"{distribution.replace('-', '_')}-1.0.dist-info"
            with ZipFile(wheel_path, "w") as archive:
                archive.writestr(
                    f"{package_name}/__init__.py",
                    f"VALUE = {value!r}\n",
                )
                archive.writestr(
                    f"{dist_info}/METADATA",
                    f"Metadata-Version: 2.1\nName: {distribution}\nVersion: 1.0\n",
                )
                archive.writestr(
                    f"{dist_info}/WHEEL",
                    "Wheel-Version: 1.0\nRoot-Is-Purelib: true\nTag: py3-none-any\n",
                )
                archive.writestr(f"{dist_info}/RECORD", "")
            return wheel_path

        windows_wheel = write_wheel("marker-win", "marker_probe_win", "windows")
        unix_wheel = write_wheel("marker-unix", "marker_probe_unix", "non-windows")
        project = self.root / "pyproject.toml"
        project.write_text(
            '[project]\nname = "marker-app"\nversion = "1.0.0"\nrequires-python = ">=3.12"\n'
            '[project.optional-dependencies]\nplatform = ['
            '"marker-win==1.0; sys_platform == \'win32\'", '
            '"marker-unix==1.0; sys_platform != \'win32\'"]\n'
            '[tool.kua]\napi-version = 1\npython-entry = "blocks"\n'
            '[tool.uv.sources]\n'
            f'marker-win = {{ path = "{windows_wheel.name}" }}\n'
            f'marker-unix = {{ path = "{unix_wheel.name}" }}\n',
            encoding="utf-8",
        )
        entry = self.root / "blocks.py"
        entry.write_text("READY = True\n", encoding="utf-8")
        subprocess.run(
            [uv, "lock", "--python", sys.executable],
            cwd=self.root,
            check=True,
        )
        package(
            self.output,
            [entry],
            plugin_project=project,
            plugin_extras=["platform"],
            entry="blocks",
        )

        is_windows = sys.platform == "win32"
        selected = "marker_probe_win" if is_windows else "marker_probe_unix"
        rejected = "marker_probe_unix" if is_windows else "marker_probe_win"
        expected = "windows" if is_windows else "non-windows"
        with ZipFile(self.output) as archive:
            names = archive.namelist()
            self.assertIn(f"{selected}/__init__.py", names)
            self.assertNotIn(f"{rejected}/__init__.py", names)
        subprocess.run(
            [
                sys.executable,
                "-I",
                "-S",
                "-c",
                "import sys;sys.path.insert(0,sys.argv[1]);"
                f"import {selected};assert {selected}.VALUE == {expected!r}",
                str(self.output),
            ],
            check=True,
        )

    @patch.dict(os.environ, UV_OFFLINE="1", UV_LINK_MODE="copy")
    def test_locked_extra_is_importable_offline_and_native_wheel_is_rejected(self):
        uv = shutil.which("uv")
        if not uv or subprocess.check_output([uv, "--version"], text=True).split()[1] != UV_VERSION:
            self.skipTest(f"requires uv=={UV_VERSION}")
        project = self.root / "pyproject.toml"
        wheel = self.root / "catalog-1.0-py3-none-any.whl"
        project.write_text(
            '[project]\nname = "app"\nversion = "1"\nrequires-python = ">=3.12"\n'
            '[project.optional-dependencies]\nblocks = ["catalog==1.0"]\n'
            '[tool.kua]\napi-version = 1\npython-entry = "blocks"\n'
            f'[tool.uv.sources]\ncatalog = {{path = "{wheel.name}"}}\n'
        )
        for pure, native_member in (("true", False), ("false", False), ("true", True)):
            with ZipFile(wheel, "w") as archive:
                archive.writestr("catalog/__init__.py", "value = 7")
                if native_member:
                    archive.writestr("catalog/_native_probe.so", b"not a loadable module")
                archive.writestr("catalog-1.0.dist-info/METADATA",
                                 "Metadata-Version: 2.1\nName: catalog\nVersion: 1.0\n")
                archive.writestr("catalog-1.0.dist-info/WHEEL",
                                 f"Wheel-Version: 1.0\nRoot-Is-Purelib: {pure}\nTag: py3-none-any\n")
                archive.writestr("catalog-1.0.dist-info/RECORD", "")
            project.with_name("uv.lock").unlink(missing_ok=True)
            subprocess.run([uv, "lock", "--python", sys.executable], cwd=self.root, check=True)
            if pure == "false":
                with self.assertRaisesRegex(ValueError, "Native wheel"):
                    package(self.output, [self.entry], plugin_project=project, plugin_extras=["blocks"], entry="blocks")
            elif native_member:
                with self.assertRaisesRegex(ValueError, "Unsupported native dependency"):
                    package(self.output, [self.entry], plugin_project=project, plugin_extras=["blocks"], entry="blocks")
            else:
                package(self.output, [self.entry], plugin_project=project, plugin_extras=["blocks"], entry="blocks")
        subprocess.run(
            [sys.executable, "-I", "-S", "-c",
             "import sys;sys.path.insert(0,sys.argv[1]);import blocks;assert blocks.catalog.value==7",
             str(self.output)], check=True,
        )

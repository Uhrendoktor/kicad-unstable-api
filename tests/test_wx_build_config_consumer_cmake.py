"""Exercise the real wxWidgets metadata consumer through CMake, compile and link."""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools import export_wx_build_config as exporter


ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "tests" / "fixtures" / "wx_config_consumer"


class WxBuildConfigConsumerCMakeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.cmake = shutil.which("cmake")
        cls.ctest = shutil.which("ctest")
        if not cls.cmake or not cls.ctest:
            raise unittest.SkipTest("CMake and CTest are required for the native consumer contract test")

    def configure(self, build_dir: Path, metadata_file: Path | None = None) -> subprocess.CompletedProcess[str]:
        command = [
            self.cmake,
            "-S",
            str(PROJECT),
            "-B",
            str(build_dir),
            f"-DKUA_SOURCE_ROOT={ROOT}",
            "-DCMAKE_BUILD_TYPE=Release",
        ]
        if metadata_file is not None:
            command.append(f"-DKUA_WX_METADATA_FILE={metadata_file}")
        return subprocess.run(
            command,
            check=False,
            capture_output=True,
            text=True,
            timeout=120,
        )

    @staticmethod
    def write_metadata_fixture(build_dir: Path, failure: str = "") -> Path:
        cache = exporter.read_cmake_cache(build_dir / "CMakeCache.txt", require_compiler=False)

        def list_value(name: str) -> list[str]:
            value = cache.get(name, "")
            return [item for item in value.split(";") if item]

        metadata = {
            "schema_version": 1,
            "toolchain": {
                "compiler_id": cache["KUA_TEST_COMPILER_ID"],
                "compiler_version": cache["KUA_TEST_COMPILER_VERSION"],
                "system": cache["KUA_TEST_SYSTEM"],
                "processor": cache["KUA_TEST_PROCESSOR"],
                "build_type": cache["KUA_TEST_BUILD_TYPE"],
                "compiler": cache["KUA_TEST_COMPILER"],
                "compiler_target": cache.get("KUA_TEST_COMPILER_TARGET", ""),
                "runtime_abi_definitions": ["KUA_WX_RUNTIME_ABI=17"],
                "runtime_abi_options": list_value("KUA_TEST_RUNTIME_ABI_OPTIONS"),
            },
            "wxwidgets": {
                "version": "3.4.0",
                "port": cache["KUA_TEST_WX_PORT"],
                "debug": False,
                "shared": True,
                "include_dirs": [cache["KUA_TEST_WX_INCLUDE_DIR"]],
                "compile_definitions": ["KUA_WX_METADATA_SHARED=1"],
                "compile_options": list_value("KUA_TEST_WX_COMPILE_OPTIONS"),
                "library_dirs": [cache["KUA_TEST_WX_LIBRARY_DIR"]],
                "libraries": ["kua_wx_metadata_runtime"],
                "link_options": list_value("KUA_TEST_WX_LINK_OPTIONS"),
            },
        }

        if failure == "schema":
            metadata["schema_version"] = 99
        elif failure == "compiler_id":
            metadata["toolchain"]["compiler_id"] = "KUA_INVALID_COMPILER_ID"
        elif failure == "compiler_path":
            metadata["toolchain"]["compiler"] += ".not-the-active-compiler"
        elif failure == "system":
            metadata["toolchain"]["system"] = "KUA_INVALID_SYSTEM"
        elif failure == "processor":
            metadata["toolchain"]["processor"] = "mips64"
        elif failure == "port":
            metadata["wxwidgets"]["port"] = "unsupported-port"
        elif failure == "static":
            metadata["wxwidgets"]["shared"] = False
        elif failure == "missing_include":
            metadata["wxwidgets"]["include_dirs"] = [str(build_dir / "fake-wx" / "missing-include")]
        elif failure == "no_include_dirs":
            metadata["wxwidgets"]["include_dirs"] = []
        elif failure == "no_libraries":
            metadata["wxwidgets"]["libraries"] = []

        metadata_file = build_dir / "kua-wx-build-config.json"
        metadata_file.write_text(json.dumps(metadata, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        return metadata_file

    def configure_with_metadata(
        self,
        build_dir: Path,
        failure: str = "",
    ) -> subprocess.CompletedProcess[str]:
        discovered = self.configure(build_dir)
        if discovered.returncode != 0:
            return discovered
        metadata_file = self.write_metadata_fixture(build_dir, failure)
        return self.configure(build_dir, metadata_file)

    def test_metadata_is_consumed_by_a_real_compile_link_and_ctest(self) -> None:
        with tempfile.TemporaryDirectory(prefix="kua-wx-consumer-") as temporary:
            build_dir = Path(temporary) / "build"
            configured = self.configure_with_metadata(build_dir)
            self.assertEqual(configured.returncode, 0, configured.stdout + configured.stderr)

            built = subprocess.run(
                [self.cmake, "--build", str(build_dir), "--config", "Release", "--parallel", "2"],
                check=False,
                capture_output=True,
                text=True,
                timeout=180,
            )
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)

            tested = subprocess.run(
                [self.ctest, "--test-dir", str(build_dir), "-C", "Release", "--output-on-failure"],
                check=False,
                capture_output=True,
                text=True,
                timeout=60,
            )
            self.assertEqual(tested.returncode, 0, tested.stdout + tested.stderr)
            self.assertIn("100% tests passed", tested.stdout)

    def test_consumer_rejects_incompatible_or_incomplete_metadata(self) -> None:
        failures = {
            "schema": "Unsupported or invalid KUA wxWidgets metadata schema",
            "compiler_id": "wxWidgets compiler mismatch",
            "compiler_path": "wxWidgets compiler path mismatch",
            "system": "wxWidgets platform mismatch",
            "processor": "wxWidgets architecture mismatch",
            "port": "Unsupported wxWidgets port",
            "static": "static wxWidgets is unsupported",
            "missing_include": "wxWidgets metadata references a missing directory",
            "no_include_dirs": "must contain include directories and libraries",
            "no_libraries": "must contain include directories and libraries",
        }
        with tempfile.TemporaryDirectory(prefix="kua-wx-consumer-invalid-") as temporary:
            root = Path(temporary)
            for failure, expected_message in failures.items():
                with self.subTest(failure=failure):
                    configured = self.configure_with_metadata(root / failure, failure)
                    output = " ".join((configured.stdout + configured.stderr).split())
                    self.assertNotEqual(configured.returncode, 0, output)
                    self.assertIn(expected_message, output)


if __name__ == "__main__":
    unittest.main()

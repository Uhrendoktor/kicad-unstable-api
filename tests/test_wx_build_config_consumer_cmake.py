"""Exercise the real wxWidgets metadata consumer through CMake, compile and link."""

from __future__ import annotations

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "tests" / "fixtures" / "wx_config_consumer"


class WxBuildConfigConsumerCMakeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.cmake = shutil.which("cmake")
        cls.ctest = shutil.which("ctest")
        if not cls.cmake or not cls.ctest:
            raise unittest.SkipTest("CMake and CTest are required for the native consumer contract test")

    def configure(self, build_dir: Path, failure: str = "") -> subprocess.CompletedProcess[str]:
        command = [
            self.cmake,
            "-S",
            str(PROJECT),
            "-B",
            str(build_dir),
            f"-DKUA_SOURCE_ROOT={ROOT}",
            "-DCMAKE_BUILD_TYPE=Release",
        ]
        if failure:
            command.append(f"-DKUA_WX_TEST_FAILURE={failure}")
        return subprocess.run(
            command,
            check=False,
            capture_output=True,
            text=True,
            timeout=120,
        )

    def test_metadata_is_consumed_by_a_real_compile_link_and_ctest(self) -> None:
        with tempfile.TemporaryDirectory(prefix="kua-wx-consumer-") as temporary:
            build_dir = Path(temporary) / "build"
            configured = self.configure(build_dir)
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
                    configured = self.configure(root / failure, failure)
                    output = " ".join((configured.stdout + configured.stderr).split())
                    self.assertNotEqual(configured.returncode, 0, output)
                    self.assertIn(expected_message, output)


if __name__ == "__main__":
    unittest.main()

from __future__ import annotations

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
NATIVE_TEST = ROOT / "tests" / "native" / "test_utf8_buffer.cpp"
WX_FIXTURE_INCLUDE = ROOT / "tests" / "fixtures" / "utf8_buffer_wx"


class Utf8BufferContractTests(unittest.TestCase):
    def test_native_helpers_obey_output_buffer_contracts(self) -> None:
        cmake = shutil.which("cmake")
        ctest = shutil.which("ctest")
        if cmake is None or ctest is None:
            self.skipTest("CMake and CTest are required to compile the native buffer contract test")

        with tempfile.TemporaryDirectory(prefix="kua-utf8-buffer-") as directory:
            temporary_root = Path(directory)
            project = temporary_root / "project"
            build = temporary_root / "build"
            project.mkdir()

            cmake_source = (
                "cmake_minimum_required(VERSION 3.20)\n"
                "project(kua_utf8_buffer_contract LANGUAGES CXX)\n"
                "enable_testing()\n"
                "add_executable(kua_utf8_buffer_contract "
                f'"{NATIVE_TEST.as_posix()}"'
                ")\n"
                "target_compile_features(kua_utf8_buffer_contract PRIVATE cxx_std_17)\n"
                "target_include_directories(kua_utf8_buffer_contract PRIVATE\n"
                f'    "{(ROOT / "src").as_posix()}"\n'
                f'    "{WX_FIXTURE_INCLUDE.as_posix()}"\n'
                ")\n"
                "if(MSVC)\n"
                "    target_compile_options(kua_utf8_buffer_contract PRIVATE /W4 /permissive-)\n"
                "else()\n"
                "    target_compile_options(kua_utf8_buffer_contract PRIVATE -Wall -Wextra -Wpedantic)\n"
                "endif()\n"
                "if((CMAKE_SYSTEM_NAME STREQUAL \"Linux\" OR APPLE) AND CMAKE_CXX_COMPILER_ID MATCHES \"GNU|Clang\")\n"
                "    target_compile_options(kua_utf8_buffer_contract PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)\n"
                "    target_link_options(kua_utf8_buffer_contract PRIVATE -fsanitize=address,undefined)\n"
                "endif()\n"
                "add_test(NAME utf8_buffer_contract COMMAND kua_utf8_buffer_contract)\n"
            )
            (project / "CMakeLists.txt").write_text(cmake_source, encoding="utf-8")

            configure = subprocess.run(
                [cmake, "-S", str(project), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release"],
                capture_output=True,
                text=True,
                check=False,
                timeout=60,
            )
            self.assertEqual(
                configure.returncode,
                0,
                f"CMake configure failed:\n{configure.stdout}\n{configure.stderr}",
            )

            compile_result = subprocess.run(
                [cmake, "--build", str(build), "--config", "Release", "--parallel", "2"],
                capture_output=True,
                text=True,
                check=False,
                timeout=90,
            )
            self.assertEqual(
                compile_result.returncode,
                0,
                f"Native contract test build failed:\n{compile_result.stdout}\n{compile_result.stderr}",
            )

            run_result = subprocess.run(
                [ctest, "--test-dir", str(build), "-C", "Release", "--output-on-failure"],
                capture_output=True,
                text=True,
                check=False,
                timeout=30,
            )
            self.assertEqual(
                run_result.returncode,
                0,
                f"Native contract test failed:\n{run_result.stdout}\n{run_result.stderr}",
            )


if __name__ == "__main__":
    unittest.main()

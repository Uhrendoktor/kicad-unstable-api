"""Unit tests for changed-file selection in the ClangFormat CI gate."""

from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

REPOSITORY_ROOT = Path(__file__).resolve().parents[1]
if str(REPOSITORY_ROOT) not in sys.path:
    sys.path.insert(0, str(REPOSITORY_ROOT))

from tools.check_clang_format import (
    FormatCheckError,
    _clang_format_executable,
    changed_cpp_files,
    is_cpp_source,
    resolve_diff_base,
)


class ClangFormatGateTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp_dir = tempfile.TemporaryDirectory()
        self.repository_root = Path(self.temp_dir.name)

    def tearDown(self) -> None:
        self.temp_dir.cleanup()

    def test_recognizes_c_and_cpp_source_extensions_case_insensitively(self) -> None:
        for path in ("src/main.cpp", "include/api.H", "tests/native/test.CXX"):
            with self.subTest(path=path):
                self.assertTrue(is_cpp_source(path))

        for path in ("README.md", "tools/build.py", "image.png", "CMakeLists.txt"):
            with self.subTest(path=path):
                self.assertFalse(is_cpp_source(path))

    @patch("tools.check_clang_format.subprocess.run")
    def test_changed_cpp_files_filters_documentation_and_python(self, run) -> None:
        run.return_value.returncode = 0
        run.return_value.stdout = (
            b"src/editor.cpp\0include/api.h\0docs/catalog.md\0tools/check.py\0"
        )
        run.return_value.stderr = b""

        changed = changed_cpp_files("base-sha", "head-sha", self.repository_root)

        self.assertEqual(changed, [Path("include/api.h"), Path("src/editor.cpp")])
        self.assertEqual(run.call_args.args[0][-1], "base-sha...head-sha")

    @patch("tools.check_clang_format.subprocess.run")
    def test_zero_sha_uses_head_parent_for_first_push_comparison(self, run) -> None:
        run.return_value.returncode = 0
        run.return_value.stdout = b"parent-sha\n"
        run.return_value.stderr = b""

        base = resolve_diff_base("0" * 40, "head-sha", self.repository_root)

        self.assertEqual(base, "parent-sha")
        self.assertEqual(run.call_args.args[0][-1], "head-sha^")

    @patch("tools.check_clang_format.subprocess.run")
    def test_initial_commit_with_no_parent_has_no_changed_files(self, run) -> None:
        run.return_value.returncode = 128
        run.return_value.stdout = b""
        run.return_value.stderr = b"fatal: ambiguous argument 'head-sha^'"

        self.assertEqual(
            changed_cpp_files("0" * 40, "head-sha", self.repository_root),
            [],
        )

    def test_user_scripts_directory_precedes_system_path(self) -> None:
        executable_name = "clang-format.exe" if os.name == "nt" else "clang-format"
        user_scheme = "nt_user" if os.name == "nt" else "posix_user"
        formatter = self.repository_root / executable_name
        formatter.write_text("pinned formatter", encoding="utf-8")

        with (
            patch(
                "tools.check_clang_format.sysconfig.get_path",
                side_effect=lambda name, scheme=None: str(self.repository_root),
            ),
            patch("tools.check_clang_format.shutil.which", return_value="system-clang-format"),
        ):
            self.assertEqual(_clang_format_executable(), str(formatter))

    @patch("tools.check_clang_format.subprocess.run")
    def test_git_diff_failure_is_reported(self, run) -> None:
        run.return_value.returncode = 128
        run.return_value.stdout = b""
        run.return_value.stderr = b"fatal: bad revision"

        with self.assertRaises(FormatCheckError):
            changed_cpp_files("base-sha", "head-sha", self.repository_root)


if __name__ == "__main__":
    unittest.main()

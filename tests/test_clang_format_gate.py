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
    changed_cpp_line_ranges,
    check_files,
    is_cpp_source,
    resolve_diff_base,
    resolve_diff_head,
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

    @patch("tools.check_clang_format._git_output")
    def test_changed_cpp_line_ranges_returns_only_added_and_modified_hunks(self, git_output) -> None:
        source = self.repository_root / "src" / "proxy.cpp"
        source.parent.mkdir(parents=True)
        source.write_text(
            "\n".join(f"line {index}" for index in range(1, 121)),
            encoding="utf-8",
        )

        git_output.return_value = (
            b"diff --git a/src/proxy.cpp b/src/proxy.cpp\n"
            b"--- a/src/proxy.cpp\n"
            b"+++ b/src/proxy.cpp\n"
            b"@@ -10,3 +10,5 @@\n"
            b"@@ -30 +32,2 @@\n"
            b"diff --git a/docs/catalog.md b/docs/catalog.md\n"
            b"--- a/docs/catalog.md\n"
            b"+++ b/docs/catalog.md\n"
            b"@@ -2 +2 @@\n"
            b"diff --git a/src/deleted.cpp b/src/deleted.cpp\n"
            b"--- a/src/deleted.cpp\n"
            b"+++ b/src/deleted.cpp\n"
            b"@@ -7,2 +0,0 @@\n"
        )

        changed = changed_cpp_line_ranges("base-sha", "head-sha", self.repository_root)

        self.assertEqual(changed, {Path("src/proxy.cpp"): [(10, 14), (32, 33)]})
        self.assertEqual(
            git_output.call_args.args[0],
            ["diff", "--no-ext-diff", "--no-color", "--unified=0", "--no-renames", "base-sha...head-sha"],
        )

    @patch("tools.check_clang_format._git_output")
    def test_changed_line_ranges_merge_adjacent_hunks_without_expanding_context(self, git_output) -> None:
        git_output.return_value = (
            b"diff --git a/src/proxy.cpp b/src/proxy.cpp\n"
            b"--- a/src/proxy.cpp\n"
            b"+++ b/src/proxy.cpp\n"
            b"@@ -40 +40,1 @@\n"
            b"@@ -70 +70,1 @@\n"
        )
        source = self.repository_root / "src" / "proxy.cpp"
        source.parent.mkdir(parents=True)
        source.write_text("\n".join(f"line {index}" for index in range(1, 120)), encoding="utf-8")

        changed = changed_cpp_line_ranges("base-sha", "head-sha", self.repository_root)

        self.assertEqual(changed, {Path("src/proxy.cpp"): [(40, 40), (70, 70)]})

    @patch("tools.check_clang_format.subprocess.run")
    def test_check_files_passes_only_changed_line_ranges_to_clang_format(self, run) -> None:
        run.return_value.returncode = 0
        run.return_value.stdout = ""
        run.return_value.stderr = ""

        failed = check_files(
            "clang-format",
            {Path("src/proxy.cpp"): [(4, 8), (20, 22)]},
            self.repository_root,
        )

        self.assertEqual(failed, [])
        command = run.call_args.args[0]
        self.assertIn("--lines=4:8", command)
        self.assertIn("--lines=20:22", command)
        self.assertEqual(Path(command[-1]).as_posix(), "src/proxy.cpp")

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
            changed_cpp_line_ranges("0" * 40, "head-sha", self.repository_root),
            [],
        )


    @patch("tools.check_clang_format._git_output")
    def test_resolves_local_head_when_no_explicit_head_is_supplied(self, git_output) -> None:
        git_output.return_value = b"resolved-head\n"

        self.assertEqual(resolve_diff_head("", self.repository_root), "resolved-head")
        git_output.assert_called_once_with(["rev-parse", "HEAD"], self.repository_root)

    @patch("tools.check_clang_format._git_output")
    def test_explicit_head_does_not_invoke_git(self, git_output) -> None:
        self.assertEqual(resolve_diff_head(" supplied-head ", self.repository_root), "supplied-head")
        git_output.assert_not_called()

    @patch("tools.check_clang_format._git_output", side_effect=FormatCheckError("not a repository"))
    def test_local_head_resolution_failure_is_reported_as_none(self, _git_output) -> None:
        self.assertIsNone(resolve_diff_head("", self.repository_root))

    def test_user_scripts_directory_precedes_system_path(self) -> None:
        executable_name = "clang-format.exe" if os.name == "nt" else "clang-format"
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
            changed_cpp_line_ranges("base-sha", "head-sha", self.repository_root)


if __name__ == "__main__":
    unittest.main()

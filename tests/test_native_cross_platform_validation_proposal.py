"""Regression guards for the native Windows/macOS production validation audit."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-cross-platform-validation-proposal.md"


class NativeCrossPlatformValidationProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = PROPOSAL.read_text(encoding="utf-8")
        cls.latest = cls.document.split(
            "## 7. Latest upstream master re-verification — `c00f0ef`", 1
        )[1].split("## 8. Source evidence", 1)[0]

    def test_upstream_master_audit_is_distinct_from_the_production_pin(self) -> None:
        for phrase in (
            "c00f0efac3309830e4c27f9150dc68a0b7f4dbe6",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "five commits / 14 changed paths",
            "source comparison nor the post-pin MSVC include change is native platform acceptance evidence",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_latest_upstream_delta_scope_is_bounded(self) -> None:
        for phrase in (
            "pcbnew/CMakeLists.txt",
            "pcbnew/api/api_handler_board_collisions.cpp",
            "PCBNEW_CLASS_SRCS",
            "does not change the KIFACE module form, output suffix",
            ".gitlab/Windows-CI.yml",
            ".gitlab/macOS-CI.yml",
            "cmake/FindwxWidgets.cmake",
            "cmake/InstallSteps/SignMacOS.cmake",
            "common/kiway.cpp",
            "eeschema/CMakeLists.txt",
            "common/gal/CMakeLists.txt",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_post_pin_msvc_include_change_is_a_specific_compile_check(self) -> None:
        for phrase in (
            "d25fdca5c4fb20501475e7c2564c1023f33c1771",
            "pcbnew/api/footprint_context.cpp",
            "#include <footprint.h>",
            "Attempt to fix MSVC build",
            "after** the accepted KUA production pin",
            "not proof that every build at the older pin fails",
            "must compile this translation unit and establish the result",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_native_platform_acceptance_remains_open(self) -> None:
        for phrase in (
            "full native Windows/macOS production-proxy build",
            "binary audit",
            "editor load",
            "live smoke",
            "lifecycle checks remain outstanding",
            "does not change the accepted KUA production source pin",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_proposal_keeps_linux_acceptance_separate_from_windows_and_macos(self) -> None:
        self.assertIn("The pinned Linux production path is now accepted", self.document)
        self.assertIn("This Linux result does not substitute for the still-open native Windows/MSVC and macOS/AppleClang", self.document)
        self.assertIn("KICAD_WIN32_VERIFY_CODESIGN=ON", self.document)
        self.assertIn("Developer ID/Gatekeeper/notarization", self.document)


if __name__ == "__main__":
    unittest.main()

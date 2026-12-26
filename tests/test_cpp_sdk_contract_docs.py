from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path

from tools.validate_public_api_docs import ApiDocumentationError
from tools.validate_cpp_sdk_docs import validate_cpp_sdk_docs

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "kua.hpp"
MANIFEST = ROOT / "docs" / "api" / "cpp-sdk-contract-manifest.json"
EXAMPLE = "examples/cpp/wx_panel_extension.cpp"


class CppSdkDocumentationContractTests(unittest.TestCase):
    def setUp(self) -> None:
        self.header_text = HEADER.read_text(encoding="utf-8")
        self.manifest_text = MANIFEST.read_text(encoding="utf-8")

    def write_fixture(
        self,
        root: Path,
        *,
        header_text: str | None = None,
        include_example: bool = True,
    ) -> None:
        header_path = root / "include" / "kicad_unstable_api" / "kua.hpp"
        header_path.parent.mkdir(parents=True, exist_ok=True)
        header_path.write_text(header_text if header_text is not None else self.header_text, encoding="utf-8")

        manifest_path = root / "docs" / "api" / "cpp-sdk-contract-manifest.json"
        manifest_path.parent.mkdir(parents=True, exist_ok=True)
        manifest_path.write_text(self.manifest_text, encoding="utf-8")

        if include_example:
            example_path = root / EXAMPLE
            example_path.parent.mkdir(parents=True, exist_ok=True)
            example_path.write_text("/* canonical example fixture */\n", encoding="utf-8")

    def test_public_cpp_sdk_matches_reviewed_declaration_manifest(self) -> None:
        self.assertEqual(validate_cpp_sdk_docs(ROOT), 6)

    def test_unmanifested_public_member_is_rejected(self) -> None:
        changed = self.header_text.replace(
            "  private:",
            "    void unlisted() noexcept {}\n\n  private:",
            1,
        )
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.write_fixture(root, header_text=changed)
            with self.assertRaisesRegex(ApiDocumentationError, "expects 4 public members, found 5"):
                validate_cpp_sdk_docs(root)

    def test_parameter_documentation_must_match_manifest(self) -> None:
        changed = self.header_text.replace("@param window_handle", "@param wrong_handle", 1)
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.write_fixture(root, header_text=changed)
            with self.assertRaisesRegex(ApiDocumentationError, "do not match manifest"):
                validate_cpp_sdk_docs(root)

    def test_canonical_cpp_example_must_exist(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.write_fixture(root, include_example=False)
            with self.assertRaisesRegex(ApiDocumentationError, "missing example path"):
                validate_cpp_sdk_docs(root)


if __name__ == "__main__":
    unittest.main()

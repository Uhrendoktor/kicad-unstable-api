from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "core_client.hpp"


class CoreClientDocumentationTests(unittest.TestCase):
    def _doxygen_comment_before(self, source: str, declaration: str) -> str:
        offset = source.index(declaration)
        comment_start = source.rfind("/**", 0, offset)
        self.assertGreaterEqual(comment_start, 0, f"{declaration} needs a Doxygen comment")
        comment_end = source.find("*/", comment_start)
        self.assertGreater(comment_end, comment_start)
        between = source[comment_end + 2:offset].replace("[[nodiscard]]", "")
        self.assertEqual(between.strip(), "")
        return source[comment_start:comment_end + 2]

    def test_public_client_declarations_have_doxygen_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        declarations = (
            "enum class editor_kind",
            "class core_client final",
            "explicit core_client(",
            "bool available() const noexcept",
            "std::string_view host_build_tag() const noexcept",
            "editor_kind editor() const noexcept",
            "void log(std::int32_t level, const char* message) const noexcept",
        )
        for declaration in declarations:
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@brief", comment, declaration)

        log = self._doxygen_comment_before(
            source, "void log(std::int32_t level, const char* message) const noexcept"
        )
        self.assertIn("@param level ", log)
        self.assertIn("@param message ", log)
        self.assertIn("@details", log)
        self.assertIn("@example tests/native/test_kua_core_client.cpp", source)

    def test_client_page_documents_the_core_capability_boundary(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        self.assertIn("@page kua_core_cpp_client", source)
        self.assertIn("Logging is one of the Core operations that may be called off the GUI thread.", source)
        self.assertIn("or change the C ABI", source)


    def test_editor_document_client_declarations_have_doxygen_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        declarations = (
            "class editor_document_client final",
            "explicit editor_document_client(",
            "bool available() const noexcept",
            "std::int32_t document_path(",
            "std::optional<bool> document_is_modified(",
            "std::int32_t document_identity(",
            "std::int32_t current_sheet_path(",
        )
        for declaration in declarations:
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@brief", comment, declaration)

        path = self._doxygen_comment_before(source, "std::int32_t document_path(")
        self.assertIn("@param editor_frame ", path)
        self.assertIn("@param buffer ", path)
        self.assertIn("@param capacity ", path)
        self.assertIn("length query", path)

        modified = self._doxygen_comment_before(source, "std::optional<bool> document_is_modified(")
        self.assertIn("std::nullopt", modified)
        self.assertIn("true", modified)
        self.assertIn("false", modified)

    def test_editor_document_page_states_copy_and_validation_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        self.assertIn("@page kua_editor_document_cpp_client", source)
        editor_page = source.split("@page kua_editor_document_cpp_client", 1)[1]
        self.assertNotIn("@example tests/native/test_kua_core_client.cpp", editor_page)
        self.assertIn("required byte count excluding NUL", source)
        self.assertIn("The caller owns all buffers.", source)
        self.assertIn("GUI-thread validation", source)

    def test_current_sheet_path_documents_empty_unavailable_path(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        comment = self._doxygen_comment_before(source, "std::int32_t current_sheet_path(")
        self.assertIn("empty or unavailable active instance path", comment)


if __name__ == "__main__":
    unittest.main()

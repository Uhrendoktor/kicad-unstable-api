from __future__ import annotations

import unittest
from pathlib import Path

from tools.validate_public_api_docs import ApiDocumentationError
from tools.validate_cpp_sdk_docs import (
    validate_cpp_sdk_docs,
    validate_cpp_sdk_source,
)

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "kua.hpp"


class CppSdkDocumentationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.source = HEADER.read_text(encoding="utf-8")

    def test_every_public_cpp_sdk_declaration_has_a_complete_doc_contract(self) -> None:
        self.assertEqual(
            validate_cpp_sdk_docs(ROOT),
            {"classes": 1, "public_callables": 7},
        )

    def test_borrowed_window_class_links_to_backing_capability(self) -> None:
        source = self.source.replace(
            " * @see KUA_WindowsApi",
            "",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "missing @see KUA_WindowsApi"):
            validate_cpp_sdk_source(source, ROOT)

    def test_missing_parameter_description_is_rejected(self) -> None:
        source = self.source.replace(
            "* @param window_handle Live KUA window handle representing a native\n"
            "     * wxWindow owned by the current editor. Zero creates an empty wrapper.",
            "* @param window_handle",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "descriptions are empty"):
            validate_cpp_sdk_source(source, ROOT)

    def test_missing_return_description_is_rejected(self) -> None:
        source = self.source.replace(
            "* @return The opaque editor-scoped KUA window token, or zero when empty.",
            "* @result The opaque editor-scoped KUA window token, or zero when empty.",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "expected one non-empty @return"):
            validate_cpp_sdk_source(source, ROOT)

    def test_private_helpers_are_outside_the_public_contract(self) -> None:
        source = self.source.replace("  private:", "  private:\n    bool ready() const { return true; }")
        self.assertEqual(validate_cpp_sdk_source(source, ROOT)["public_callables"], 7)

    def test_window_handle_from_native_is_part_of_the_public_contract(self) -> None:
        self.assertIn("window_handle_from_native", self.source)
        self.assertIn("@see KUA_WindowsApi::ui_window_get_handle", self.source)

    def test_window_handle_from_native_requires_parameter_documentation(self) -> None:
        source = self.source.replace(
            "* @param native_window Borrowed wxWindow pointer from the wxWidgets runtime loaded by KiCad; it must not be null.",
            "* @param native_window",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "window_handle_from_native: one or more @param descriptions are empty"):
            validate_cpp_sdk_source(source, ROOT)

    def test_window_handle_from_native_requires_return_documentation(self) -> None:
        source = self.source.replace(
            "* @return A nonzero window_handle when the pointer belongs to a registered live editor window; nullopt for an invalid",
            "* @result A nonzero window_handle when the pointer belongs to a registered live editor window; nullopt for an invalid",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "window_handle_from_native: expected one non-empty @return"):
            validate_cpp_sdk_source(source, ROOT)

    def test_public_declaration_without_a_body_is_checked(self) -> None:
        source = self.source.replace("  private:", "    void send(std::pair<int, int> value);\n  private:")
        with self.assertRaisesRegex(ApiDocumentationError, "Unexpected public C\\+\\+ SDK callable declaration: send"):
            validate_cpp_sdk_source(source, ROOT)

    def test_undocumented_public_callable_cannot_be_added_silently(self) -> None:
        source = self.source.replace(
            "  private:",
            "    [[nodiscard]] bool ready() const noexcept { return true; }\n\n  private:",
            1,
        )
        with self.assertRaisesRegex(
            ApiDocumentationError,
            "Unexpected public C\\+\\+ SDK callable declaration: ready",
        ):
            validate_cpp_sdk_source(source, ROOT)

    def test_public_callable_signature_is_part_of_the_inventory(self) -> None:
        source = self.source.replace(
            "std::uint64_t handle() const noexcept",
            "std::uintptr_t handle() const noexcept",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "return type"):
            validate_cpp_sdk_source(source, ROOT)


if __name__ == "__main__":
    unittest.main()

from __future__ import annotations

import unittest
from pathlib import Path

from tools.validate_public_api_docs import ApiDocumentationError
from tools.validate_cpp_typed_handles_docs import (
    validate_typed_handle_docs,
    validate_typed_handle_source,
)

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "typed_handles.hpp"


class CppTypedHandleDocumentationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.source = HEADER.read_text(encoding="utf-8")

    def test_every_public_handle_declaration_has_a_complete_doc_contract(self) -> None:
        self.assertEqual(
            validate_typed_handle_docs(ROOT),
            {
                "classes": 1,
                "aliases": 15,
                "tag_declarations": 12,
                "constants": 1,
                "public_callables": 6,
            },
        )

    def test_untracked_alias_is_rejected(self) -> None:
        source = self.source.replace(
            "using property_grid_event_binding_token = opaque_handle<detail::property_grid_event_binding_token_tag>;",
            "using property_grid_event_binding_token = opaque_handle<detail::property_grid_event_binding_token_tag>;\n"
            "/**\n"
            " * @brief An extra alias inserted by the declaration inventory regression test.\n"
            " * @see docs/api/typed-handles.md\n"
            " */\n"
            "using document_handle = opaque_handle<detail::window_handle_tag>;",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "alias inventory mismatch"):
            validate_typed_handle_source(source, ROOT)

    def test_alias_cannot_silently_change_handle_domain(self) -> None:
        source = self.source.replace(
            "using window_handle = opaque_handle<detail::window_handle_tag>;",
            "using window_handle = opaque_handle<detail::sizer_handle_tag>;",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "alias inventory mismatch"):
            validate_typed_handle_source(source, ROOT)

    def test_public_alias_requires_immediately_preceding_documentation(self) -> None:
        source = self.source.replace(
            "/** @brief Handle identifying a host-tracked wxWindow, including editor-owned parents.\n"
            " * @see docs/api/typed-handles.md\n"
            " */\n",
            "",
            1,
        )
        with self.assertRaisesRegex(
            ApiDocumentationError,
            "window_handle: missing immediately preceding Doxygen comment",
        ):
            validate_typed_handle_source(source, ROOT)

    def test_comparison_parameters_must_be_named_and_documented(self) -> None:
        source = self.source.replace(
            "     * @param rhs Right-hand wrapper.\n",
            "",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "@param names/order"):
            validate_typed_handle_source(source, ROOT)

    def test_public_callable_requires_return_contract(self) -> None:
        source = self.source.replace(
            "     * @return The exact 64-bit token value, including zero for an invalid wrapper.\n"
            "     * This is a local value read and does not ask the host to validate liveness,\n"
            "     * editor ownership or thread context.\n",
            "",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "expected one non-empty @return"):
            validate_typed_handle_source(source, ROOT)

    def test_every_handle_declaration_links_to_the_contract_document(self) -> None:
        source = self.source.replace(
            " * @see docs/api/typed-handles.md\n */\nusing selection_observer_token",
            " */\nusing selection_observer_token",
            1,
        )
        with self.assertRaisesRegex(
            ApiDocumentationError,
            "selection_observer_token: missing canonical contract reference",
        ):
            validate_typed_handle_source(source, ROOT)

    def test_every_internal_tag_is_present_in_the_inventory(self) -> None:
        source = self.source.replace(
            "struct property_grid_event_binding_token_tag;\n",
            "struct property_grid_event_binding_token_tag;\nstruct document_handle_tag;\n",
            1,
        )
        with self.assertRaisesRegex(ApiDocumentationError, "tag inventory mismatch"):
            validate_typed_handle_source(source, ROOT)


if __name__ == "__main__":
    unittest.main()

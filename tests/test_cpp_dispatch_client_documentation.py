from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "gui_callback_adapter.hpp"


class CppDispatchClientDocumentationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.source = HEADER.read_text(encoding="utf-8")

    def _doxygen_comment_before(self, declaration: str) -> str:
        offset = self.source.index(declaration)
        comment_start = self.source.rfind("/**", 0, offset)
        self.assertGreaterEqual(
            comment_start, 0, f"{declaration} needs an immediately preceding Doxygen comment"
        )
        comment_end = self.source.find("*/", comment_start)
        self.assertGreater(comment_end, comment_start)
        between = self.source[comment_end + 2:offset].replace("[[nodiscard]]", "")
        self.assertEqual(between.strip(), "")
        return self.source[comment_start:comment_end + 2]

    def test_public_dispatch_declarations_have_doxygen_briefs(self) -> None:
        declarations = (
            "enum class dispatch_result",
            "class dispatch_client final",
            "explicit dispatch_client(const KUA_HostApi* host) noexcept",
            "[[nodiscard]] bool available() const noexcept",
            "[[nodiscard]] dispatch_result post(KUA_GuiCallback callback, void* user_data) const noexcept",
            "template <typename Callable>\n    [[nodiscard]] dispatch_result post(gui_callback_adapter<Callable>& callback) const noexcept",
        )
        for declaration in declarations:
            with self.subTest(declaration=declaration):
                self.assertIn("@brief", self._doxygen_comment_before(declaration))

    def test_post_overloads_document_parameters_and_result(self) -> None:
        raw = self._doxygen_comment_before(
            "dispatch_result post(KUA_GuiCallback callback, void* user_data) const noexcept"
        )
        self.assertIn("@param callback ", raw)
        self.assertIn("@param user_data ", raw)
        self.assertIn("@return", raw)
        self.assertIn("@details", raw)

        adapter = self._doxygen_comment_before(
            "template <typename Callable>\n    [[nodiscard]] dispatch_result post(gui_callback_adapter<Callable>& callback) const noexcept"
        )
        self.assertIn("@tparam Callable ", adapter)
        self.assertIn("@param callback ", adapter)
        self.assertIn("@return", adapter)

    def test_constructor_documents_unavailability_without_return_tag(self) -> None:
        constructor = self._doxygen_comment_before(
            "explicit dispatch_client(const KUA_HostApi* host) noexcept"
        )
        self.assertIn("@param host ", constructor)
        self.assertIn("@details", constructor)
        self.assertNotIn("@return", constructor)

    def test_dispatch_outcomes_and_async_lifetime_boundary_are_documented(self) -> None:
        for value in ("queued", "invalid_argument", "unavailable", "shutting_down", "internal_error",
                      "unexpected_status"):
            with self.subTest(value=value):
                self.assertRegex(self.source, rf"(?m)^    {value},?$")
        page = self.source.split("@page kua_cpp_gui_dispatch", 1)[1]
        self.assertIn("it does not mean that the callback has run", page)
        self.assertIn("KUA_Status", page)
        self.assertIn("shutting_down", page)
        self.assertIn("there is no cancellation token", page)
        self.assertIn("does not copy, own or cancel extension user_data", page)
        self.assertIn("@see KUA_DispatchApi", page)
        self.assertIn("@see kua::dispatch_client", page)
        self.assertIn("@see kua::dispatch_result", page)

    def test_exception_inspection_is_gui_thread_only_after_delivery(self) -> None:
        adapter = self._doxygen_comment_before(
            "template <typename Callable> class gui_callback_adapter final"
        )
        adapter_contract = " ".join(adapter.replace("*", " ").replace("/", " ").split())
        self.assertIn(
            "Call has_exception() and take_exception() only after callback delivery has returned",
            adapter_contract,
        )
        self.assertIn("on the owning KUA GUI thread", adapter_contract)

        for declaration in (
            "[[nodiscard]] bool has_exception() const noexcept",
            "[[nodiscard]] std::exception_ptr take_exception() noexcept",
        ):
            with self.subTest(declaration=declaration):
                comment = self._doxygen_comment_before(declaration)
                normalized = " ".join(comment.replace("*", " ").replace("/", " ").split())
                self.assertIn("only after callback delivery has returned", normalized)
                self.assertIn("on the owning KUA GUI thread", normalized)


if __name__ == "__main__":
    unittest.main()

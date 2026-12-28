"""Source contract tests for the move-only C++ selection subscription facade."""

from __future__ import annotations

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "selection_subscription.hpp"
EXAMPLE = "examples/cpp/selection_subscription_extension.cpp"


def doxygen_comment_before(source: str, declaration: str) -> str:
    """Return the nearest immediately preceding Doxygen comment."""
    index = source.index(declaration)
    if index < 0:
        raise AssertionError(f"Declaration not found: {declaration!r}")
    prefix = source[:index]
    comment_start = prefix.rfind("/**")
    comment_end = prefix.rfind("*/")
    if comment_start < 0 or comment_end < comment_start or prefix[comment_end + 2:].strip():
        raise AssertionError(f"Missing Doxygen comment immediately before {declaration!r}")
    return prefix[comment_start:comment_end + 2]


class CppSelectionSubscriptionDocumentationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.source = HEADER.read_text(encoding="utf-8")

    def test_move_only_class_has_one_canonical_example_and_capability_relationship(self) -> None:
        class_comment = doxygen_comment_before(self.source, "class selection_subscription final")
        self.assertIn("@brief", class_comment)
        self.assertIn("@example " + EXAMPLE, class_comment)
        self.assertIn("@see KUA_EditorApi", class_comment)
        self.assertIn("move-only", class_comment.lower())
        self.assertIn("same token remains valid", class_comment)
        self.assertIn("resumes automatically", class_comment)
        self.assertNotIn("must re-subscribe", class_comment)
        self.assertEqual(self.source.count("@example " + EXAMPLE), 1)

    def test_all_public_raii_declarations_have_complete_doxygen_comments(self) -> None:
        declarations = (
            "selection_subscription() noexcept",
            "explicit selection_subscription(const KUA_HostApi* host, std::uint64_t observer_token)",
            "selection_subscription(selection_subscription&& other)",
            "~selection_subscription() noexcept",
            "selection_subscription(const selection_subscription&) = delete",
            "selection_subscription& operator=(const selection_subscription&) = delete;",
            "selection_subscription& operator=(selection_subscription&& other)",
            "[[nodiscard]] bool reset() noexcept",
            "[[nodiscard]] std::uint64_t handle() const noexcept",
            "[[nodiscard]] std::uint64_t release() noexcept",
            "[[nodiscard]] explicit operator bool() const noexcept",
        )
        class_start = self.source.index("class selection_subscription final")
        class_end = self.source.index("\n};", class_start) + len("\n};")
        class_source = self.source[class_start:class_end]
        for declaration in declarations:
            comment = doxygen_comment_before(class_source, declaration)
            self.assertIn("@brief", comment, declaration)
            self.assertRegex(comment, r"@see\s+" + re.escape(EXAMPLE), declaration)

    def test_registration_helper_documents_borrowing_and_thread_contract(self) -> None:
        comment = doxygen_comment_before(self.source, "[[nodiscard]] inline selection_subscription observe_selection(")
        self.assertIn("@brief", comment)
        self.assertIn("@param host ", comment)
        self.assertIn("@param editor_frame ", comment)
        self.assertIn("@param callback ", comment)
        self.assertIn("@param user_data ", comment)
        self.assertIn("GUI thread", comment)
        self.assertIn("does not copy or own", comment)
        self.assertIn("@return", comment)
        self.assertIn("@see " + EXAMPLE, comment)
        self.assertNotIn("even if close is later vetoed", comment)

    def test_native_close_attempt_pauses_and_resumes_existing_tokens(self) -> None:
        proxy = (ROOT / "src/kiface_proxy.cpp").read_text(encoding="utf-8")
        observer_api = (ROOT / "src/selection_observer_api.cpp").read_text(encoding="utf-8")
        close_start = proxy.index("window->Bind(wxEVT_CLOSE_WINDOW")
        close_end = proxy.index("KUA_EditorContext context", close_start)
        close_handler = proxy[close_start:close_end]
        self.assertIn("pause_selection_observers_for_frame(window)", close_handler)
        self.assertIn("if (had_selection_observers)", close_handler)
        self.assertIn("schedule_selection_observer_resume(window);", close_handler)
        self.assertNotIn("resume_selection_observers_for_frame(still_live)", close_handler)
        self.assertNotIn("clear_selection_observers_for_frame(window)", close_handler)

        # The close handler delegates to an application-owned timer. Its delayed
        # weak-frame check only resumes the same observer tokens after a veto.
        self.assertIn("void schedule_selection_observer_resume(wxWindow* frame)", proxy)
        self.assertIn("StartOnce(250);", proxy)
        self.assertIn("live_frame->IsBeingDeleted()", proxy)
        self.assertIn("resume_selection_observers_for_frame(live_frame)", proxy)
        self.assertIn("pause_native_selection_observer", observer_api)
        self.assertIn("reset_snapshot(aFrame)", observer_api)

    def test_exact_source_runner_builds_and_validates_the_second_module(self) -> None:
        runner = (ROOT / "tools/smoke_real_kicad.py").read_text(encoding="utf-8")
        workflow = (ROOT / ".github/workflows/native-loader.yml").read_text(encoding="utf-8")
        self.assertIn("--cpp-selection-subscription-example-extension", runner)
        self.assertIn("stage_cpp_selection_subscription_extension", runner)
        self.assertIn("validate_selection_lifecycle(temp_root, require_close_veto=args.graceful_exit)", runner)
        self.assertIn('KUA_SMOKE_SELECTION_CLOSE_VETO', runner)
        self.assertIn("kua_cpp_selection_subscription_example", workflow)
        self.assertIn("validate_cpp_selection_lifecycle", runner)

    def test_example_disarms_host_revoked_tokens_without_reusing_native_api(self) -> None:
        example = (ROOT / EXAMPLE).read_text(encoding="utf-8")
        self.assertIn("host_revoked", example)
        self.assertIn("subscription->release()", example)
        self.assertIn("@see " + EXAMPLE, example)
        self.assertNotIn("@example " + EXAMPLE, example)


if __name__ == "__main__":
    unittest.main()

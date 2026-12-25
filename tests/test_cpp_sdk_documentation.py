"""Keep every public C++ SDK helper declaration tied to documented, tested usage evidence."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "kua.hpp"
EXAMPLE = ROOT / "examples" / "cpp" / "wx_panel_extension.cpp"
EXAMPLE_CMAKE = ROOT / "examples" / "cpp" / "CMakeLists.txt"
ROOT_CMAKE = ROOT / "CMakeLists.txt"
SDK_TEST = ROOT / "tests" / "native" / "test_kua_cpp_sdk.cpp"

SELECTION_EXAMPLE_PATH = "examples/cpp/selection_subscription_extension.cpp"
SELECTION_EXAMPLE = ROOT / SELECTION_EXAMPLE_PATH
SELECTION_MANIFEST = ROOT / "examples" / "cpp" / "selection-subscription-plugin.toml"


def doxygen_comment_before(source: str, declaration_pattern: str) -> str:
    """Return the Doxygen block immediately preceding a public declaration."""
    declaration = re.search(declaration_pattern, source, re.MULTILINE)
    if declaration is None:
        raise AssertionError(f"Missing public C++ SDK declaration: {declaration_pattern}")

    prefix = source[: declaration.start()].rstrip()
    if not prefix.endswith("*/"):
        raise AssertionError(f"Declaration has no immediately preceding Doxygen block: {declaration_pattern}")

    comment_start = prefix.rfind("/**")
    if comment_start < 0:
        raise AssertionError(f"Declaration has no Doxygen opening marker: {declaration_pattern}")
    return prefix[comment_start:]


class CppSdkDocumentationTests(unittest.TestCase):
    def test_public_sdk_declarations_have_complete_doxygen_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        declarations = {
            "borrowed_wx_window type": (
                r"^[ \t]*class borrowed_wx_window final\b",
                [],
                False,
                "examples/cpp/wx_panel_extension.cpp",
            ),
            "borrowed_wx_window constructor": (
                r"^[ \t]*borrowed_wx_window\(",
                ["host", "window_handle"],
                False,
                "examples/cpp/wx_panel_extension.cpp",
            ),
            "borrowed_wx_window.get": (
                r"^[ \t]*\[\[nodiscard\]\]\s+wxWindow\*\s+get\(",
                [],
                True,
                "examples/cpp/wx_panel_extension.cpp",
            ),
            "borrowed_wx_window.handle": (
                r"^[ \t]*\[\[nodiscard\]\]\s+std::uint64_t\s+handle\(",
                [],
                True,
                "examples/cpp/wx_panel_extension.cpp",
            ),
            "borrowed_wx_window.operator bool": (
                r"^[ \t]*\[\[nodiscard\]\]\s+explicit\s+operator\s+bool\(",
                [],
                True,
                "examples/cpp/wx_panel_extension.cpp",
            ),
            "editor_window": (
                r"^\[\[nodiscard\]\]\s+inline\s+borrowed_wx_window\s+editor_window\(",
                ["host", "context"],
                True,
                "examples/cpp/wx_panel_extension.cpp",
            ),
            "selection_subscription type": (
                r"^[ \t]*class selection_subscription final\b",
                [],
                False,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription default constructor": (
                r"^[ \t]*selection_subscription\(\) noexcept",
                [],
                False,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription adopting constructor": (
                r"^[ \t]*explicit selection_subscription\(const KUA_HostApi\* host, std::uint64_t observer_token\) noexcept",
                ["host", "observer_token"],
                False,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription move constructor": (
                r"^[ \t]*selection_subscription\(selection_subscription&& other\) noexcept",
                ["other"],
                False,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription destructor": (
                r"^[ \t]*~selection_subscription\(\) noexcept",
                [],
                False,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription copy constructor": (
                r"^[ \t]*selection_subscription\(const selection_subscription&\) = delete",
                [],
                False,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription copy assignment": (
                r"^[ \t]*selection_subscription& operator=\(const selection_subscription&\) = delete",
                [],
                False,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription move assignment": (
                r"^[ \t]*selection_subscription& operator=\(selection_subscription&& other\) noexcept",
                ["other"],
                True,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription.reset": (
                r"^[ \t]*\[\[nodiscard\]\] bool reset\(\) noexcept",
                [],
                True,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription.handle": (
                r"^[ \t]*\[\[nodiscard\]\] std::uint64_t handle\(\) const noexcept",
                [],
                True,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription.release": (
                r"^[ \t]*\[\[nodiscard\]\] std::uint64_t release\(\) noexcept",
                [],
                True,
                SELECTION_EXAMPLE_PATH,
            ),
            "selection_subscription.operator bool": (
                r"^[ \t]*\[\[nodiscard\]\] explicit operator bool\(\) const noexcept",
                [],
                True,
                SELECTION_EXAMPLE_PATH,
            ),
            "observe_selection": (
                r"^\[\[nodiscard\]\] inline selection_subscription observe_selection\(",
                ["host", "editor_frame", "callback", "user_data"],
                True,
                SELECTION_EXAMPLE_PATH,
            ),
        }

        selection_class_start = source.index("class selection_subscription final")
        selection_comment_start = source.rfind("/**", 0, selection_class_start)
        selection_source = source[selection_comment_start:]

        for name, (pattern, expected_params, has_return, example_path) in declarations.items():
            with self.subTest(declaration=name):
                declaration_source = (
                    selection_source
                    if name.startswith("selection_subscription") or name == "observe_selection"
                    else source
                )
                comment = doxygen_comment_before(declaration_source, pattern)
                self.assertIn("@brief", comment)
                self.assertIn(f"@example {example_path}", comment)
                self.assertEqual(
                    re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
                    expected_params,
                )
                if has_return:
                    self.assertIn("@return", comment)

        selection_class_comment = doxygen_comment_before(
            source, r"^[ \t]*class selection_subscription final\b"
        )
        def normalize_doxygen_comment(comment: str) -> str:
            return " ".join(line.strip().removeprefix("*").strip() for line in comment.splitlines())

        selection_class_text = normalize_doxygen_comment(selection_class_comment)
        self.assertIn("@code", selection_class_text)
        self.assertIn("kua::observe_selection", selection_class_text)
        self.assertIn("any callback already in progress has returned", selection_class_text)
        self.assertIn("even if close is later vetoed", selection_class_text)
        self.assertIn("must re-subscribe", selection_class_text)
        self.assertIn("std::optional<kua::selection_subscription>", selection_class_text)
        self.assertIn("subscription.reset()", selection_class_text)
        self.assertIn("subscription.emplace(kua::observe_selection", selection_class_text)
        self.assertIn("do not use this recovery path to hide a transient unobserve failure", selection_class_text)
        self.assertIn("subscriptions.clear()", selection_class_text)

        selection_reset_comment = doxygen_comment_before(
            selection_source, declarations["selection_subscription.reset"][0]
        )
        selection_reset_text = normalize_doxygen_comment(selection_reset_comment)
        self.assertIn("does not wait for a callback already in", selection_reset_text)
        self.assertIn("all in-flight callbacks have returned", selection_reset_text)

        observe_selection_comment = doxygen_comment_before(selection_source, declarations["observe_selection"][0])
        observe_selection_text = normalize_doxygen_comment(observe_selection_comment)
        self.assertIn("callback already in progress has returned", observe_selection_text)
        self.assertIn("even if close is later vetoed", observe_selection_text)
        self.assertIn("must re-subscribe", observe_selection_text)
        self.assertIn("recreating an optional owner", observe_selection_text)
        self.assertIn("move assignment into the", observe_selection_text)

    def test_sdk_documented_examples_and_contract_test_are_built(self) -> None:
        self.assertTrue(EXAMPLE.is_file())
        self.assertTrue(SDK_TEST.is_file())
        self.assertTrue(SELECTION_EXAMPLE.is_file())
        self.assertTrue(SELECTION_MANIFEST.is_file())
        example_source = EXAMPLE.read_text(encoding="utf-8")
        selection_example_source = SELECTION_EXAMPLE.read_text(encoding="utf-8")
        sdk_test = SDK_TEST.read_text(encoding="utf-8")
        example_cmake = EXAMPLE_CMAKE.read_text(encoding="utf-8")
        root_cmake = ROOT_CMAKE.read_text(encoding="utf-8")

        # The extension example demonstrates obtaining and resolving the native parent.
        self.assertRegex(example_source, r"kua::editor_window\s*\(")
        self.assertRegex(example_source, r"parent\.get\s*\(")
        self.assertIn("SOURCES wx_panel_extension.cpp", example_cmake)

        # The independent buildable C++ module demonstrates the RAII selection helper.
        self.assertIn("SOURCES selection_subscription_extension.cpp", example_cmake)
        self.assertIn("kua_apply_wx_build_config(kua_cpp_selection_subscription_example", example_cmake)
        self.assertIn(
            "add_dependencies(kua_cpp_wxwidgets_example kua_cpp_selection_subscription_example)",
            example_cmake,
        )
        self.assertIn("kua::selection_subscription", selection_example_source)
        self.assertIn("kua::observe_selection", selection_example_source)
        self.assertIn("state->subscription->reset()", selection_example_source)
        self.assertIn("callbacks_after_unsubscribe", selection_example_source)
        self.assertIn("KUA_CPP_SELECTION", selection_example_source)
        self.assertIn("KUA_EDITOR_SCHEMATIC", selection_example_source)
        self.assertIn("#include <optional>", selection_example_source)
        self.assertIn("std::optional<kua::selection_subscription> subscription", selection_example_source)
        self.assertIn("subscription.emplace(kua::observe_selection", selection_example_source)
        self.assertIn("do not move-assign into the stale token", selection_example_source)
        self.assertIn("g_observers.clear()", selection_example_source)
        self.assertIn("catch (...)", selection_example_source)
        self.assertIn("KUA_UI_SELECTION_CHANGED", selection_example_source)
        self.assertIn(
            'extension-modules = ["native/extensions/kua_cpp_selection_subscription_example"]',
            SELECTION_MANIFEST.read_text(encoding="utf-8"),
        )

        # The compiled SDK contract test covers borrowing and selection observer ownership.
        for snippet in (
            "kua::borrowed_wx_window borrowed(",
            "borrowed.handle()",
            "!borrowed",
            "borrowed.get()",
            "kua::editor_window(&host, &context)",
            "empty_context.handle()",
            "no_host_window_api",
            "kua::observe_selection(&host",
            "std::is_copy_constructible_v<kua::selection_subscription>",
            "std::is_move_constructible_v<kua::selection_subscription>",
            "std::move(subscription)",
            "moved.reset()",
            "subscription.release()",
            "destination = std::move(source)",
            "g_unobserve_calls != 5",
            "editor_without_unobserve.ui_selection_observe = &observe_selection;",
            "observe_calls_before_missing_unobserve",
            "selection_subscription not_adopted(",
            "not_adopted.handle() != 0",
            "g_fail_unobserve_once = true;",
            "before_failed_move",
            "g_unobserve_calls != before_failed_move + 2",
        ):
            with self.subTest(contract=snippet):
                self.assertIn(snippet, sdk_test)

        self.assertIn("add_executable(kua_cpp_sdk_test tests/native/test_kua_cpp_sdk.cpp)", root_cmake)
        self.assertIn("add_test(NAME cpp_sdk_borrowed_window COMMAND kua_cpp_sdk_test)", root_cmake)
        self.assertIn("add_subdirectory(examples/cpp)", root_cmake)
        self.assertIn("if(KUA_SMOKE_WITH_WX)", root_cmake)


if __name__ == "__main__":
    unittest.main()

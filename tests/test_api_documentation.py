"""Verify the documented host-function inventory stays in sync with the C ABI."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
REFERENCE = ROOT / "docs" / "api" / "reference.md"
GUIDE = ROOT / "docs" / "api" / "README.md"


def host_api_function_names() -> list[str]:
    source = HEADER.read_text(encoding="utf-8")
    start = source.index("typedef struct KUA_HostApi")
    end = source.index("} KUA_HostApi;", start)
    block = source[start:end]
    return re.findall(
        r"\b(?:uint64_t|int32_t|void)\s*\(\s*\*(\w+)\s*\)\s*\(",
        block,
    )


class ApiDocumentationTests(unittest.TestCase):
    def test_reference_covers_every_host_function_exactly_once(self) -> None:
        functions = host_api_function_names()
        reference = REFERENCE.read_text(encoding="utf-8")
        documented = re.findall(r"`host->([A-Za-z_]\w*)`", reference)

        self.assertEqual(len(functions), 165)
        self.assertEqual(len(documented), len(set(documented)))
        self.assertEqual(set(documented), set(functions))
        self.assertNotIn("${", reference, "Unresolved documentation template placeholder")

    def test_every_host_function_has_a_doxygen_contract_comment(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        start = source.index("typedef struct KUA_HostApi")
        end = source.index("} KUA_HostApi;", start)
        block = source[start:end]
        declarations = list(re.finditer(
            r"(?m)^([ \\t]*)(?:uint64_t|int32_t|void)\\s*\\(\\s*\\*(\\w+)\\s*\\)\\s*\\(([\\s\\S]*?)\\)\\s*;",
            block,
        ))
        self.assertEqual(len(declarations), 165)
        for declaration in declarations:
            prefix = block[:declaration.start()].rstrip()
            with self.subTest(function=declaration.group(2)):
                self.assertTrue(prefix.endswith("*/"), "Missing Doxygen comment")
                comment_start = prefix.rfind("/**")
                self.assertGreaterEqual(comment_start, 0)
                comment = prefix[comment_start:]
                self.assertIn("@brief", comment)
                self.assertIn("@details", comment)
                self.assertIn("@return", comment)
                params = [
                    re.search(r"([A-Za-z_]\\w*)\\s*$", item.strip()).group(1)
                    for item in declaration.group(3).split(",")
                    if item.strip()
                ]
                documented = re.findall(r"@param\\s+([A-Za-z_]\\w*)", comment)
                self.assertEqual(documented, params)

    def test_public_structs_and_callback_typedefs_have_doxygen_comments(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        for type_name in (
            "KUA_EditorContext", "KUA_AuiPaneOptions", "KUA_AuiPaneState",
            "KUA_AuiPaneDetails", "KUA_HostApi", "KUA_ExtensionApi",
            "KUA_GuiCallback", "KUA_UiWindowEventCallback",
            "KUA_UiPropertyGridEventCallback", "KUA_UiPropertyGridChangingCallback",
            "KUA_GetExtensionApi",
        ):
            with self.subTest(type_name=type_name):
                index = source.index(type_name)
                prefix = source[:index].rstrip()
                self.assertTrue(prefix.endswith("*/"))
                self.assertIn("@brief", prefix[prefix.rfind("/**"):])

    def test_header_documents_struct_fields_and_enum_values(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        for name in (
            "struct_size", "editor_kind", "frame", "canvas", "view", "host_build_tag",
            "extension_id", "direction", "flags", "is_shown", "floating_x", "has_icon",
        ):
            with self.subTest(field=name):
                self.assertRegex(source, rf"/\\*\\* @brief [^\\n]+ \\*/\\n[ \\t]*[^\\n;]+\\b{name}\\s*;")
        for value in (
            "KUA_EDITOR_SCHEMATIC", "KUA_EDITOR_PCB", "KUA_UI_WINDOW_DESTROYING",
            "KUA_UI_MENU_RADIO", "KUA_AUI_FLOATING", "KUA_AUI_PANE_PRESET_TOOLBAR",
            "KUA_AUI_INSERT_DOCK", "KUA_AUI_CLOSE_BUTTON",
        ):
            with self.subTest(value=value):
                self.assertRegex(source, rf"/\\*\\* @brief [^\\n]+ \\*/\\n[ \\t]*{value}\\s*=")

    def test_developer_guide_documents_core_abi_contracts(self) -> None:
        guide = GUIDE.read_text(encoding="utf-8")
        for contract in (
            "KUA_EXTENSION_ABI_V1",
            "KUA_EditorContext",
            "post_to_gui",
            "GUI-thread-only",
            "callback-scoped",
            "shutdown",
            "opaque",
            "struct_size",
        ):
            with self.subTest(contract=contract):
                self.assertIn(contract, guide)

    def test_root_readme_links_to_both_api_documents(self) -> None:
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("docs/api/README.md", readme)
        self.assertIn("docs/api/reference.md", readme)


if __name__ == "__main__":
    unittest.main()

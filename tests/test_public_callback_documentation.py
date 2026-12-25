"""Keep public C callback typedef contracts tied to buildable examples."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
PLUGIN_METADATA = ROOT / "include" / "kicad_unstable_api" / "plugin_metadata.h"

CALLBACKS = {
    "KUA_GuiCallback": (
        ["user_data"],
        "examples/c/gui-dispatch/gui_dispatch.c",
        "post_to_gui",
    ),
    "KUA_UiWindowEventCallback": (
        ["window", "event_kind", "user_data"],
        "examples/c/selection-identity-inspector/selection_identity_inspector.c",
        "ui_window_observe",
    ),
    "KUA_UiSelectionEventCallback": (
        ["editor_frame", "event_kind", "selection_count", "user_data"],
        "examples/c/selection-identity-inspector/selection_identity_inspector.c",
        "ui_selection_observe",
    ),
    "KUA_UiPropertyGridEventCallback": (
        ["grid", "event_kind", "property_name", "user_data"],
        "examples/c/property-grid-profile/property_grid_profile.c",
        "ui_property_grid_bind_event",
    ),
    "KUA_UiPropertyGridChangingCallback": (
        ["grid", "property_name", "proposed_value", "user_data"],
        "examples/c/property-grid-profile/property_grid_profile.c",
        "ui_property_grid_bind_changing_event",
    ),
    "KUA_UiCanvasInputCallback": (
        ["editor_frame", "event", "user_data"],
        "examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c",
        "ui_canvas_input_subscribe",
    ),
    "KUA_GetExtensionApi": (
        ["requested_abi"],
        "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
        "KUA_DEFINE_PLUGIN_WITH_INIT",
    ),
}

CALLBACK_RE = re.compile(
    r"typedef\\s+(.+?)\\s*\\(\\s*\\*(KUA_[A-Za-z0-9_]+)\\s*\\)\\s*"
    r"\\(([\\s\\S]*?)\\)\\s*;"
)


def preceding_doxygen_comment(source: str, position: int) -> str:
    """Return the Doxygen block immediately preceding a declaration."""
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""

    comment_start = prefix.rfind("/**")
    return prefix[comment_start:] if comment_start >= 0 else ""


def callback_parameter_names(parameter_text: str) -> list[str]:
    """Extract names from the simple C callback parameter lists in this header."""
    if not parameter_text.strip() or parameter_text.strip() == "void":
        return []

    names = []
    for parameter in parameter_text.split(","):
        match = re.search(r"([A-Za-z_]\\w*)\\s*$", parameter.strip())
        if match is None:
            raise AssertionError(f"Could not identify callback parameter in {parameter!r}")
        names.append(match.group(1))
    return names


class PublicCallbackDocumentationTests(unittest.TestCase):
    def test_every_public_callback_typedef_has_complete_contract_and_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        found = set()

        for declaration in CALLBACK_RE.finditer(source):
            return_type, name, parameter_text = declaration.groups()
            found.add(name)
            with self.subTest(callback=name):
                self.assertIn(name, CALLBACKS, f"Untracked public callback typedef: {name}")
                expected_params, example_path, example_marker = CALLBACKS[name]
                comment = preceding_doxygen_comment(source, declaration.start())

                self.assertIn("@brief", comment)
                self.assertIn("@details", comment)
                self.assertEqual(
                    re.findall(r"@param\\s+([A-Za-z_]\\w*)", comment),
                    expected_params,
                )
                return_match = re.search(r"@return\\s+([^\\n]+)", comment)
                self.assertIsNotNone(return_match, "Callback return behavior is undocumented")
                self.assertTrue(return_match.group(1).strip())
                if return_type.strip() == "void":
                    self.assertIn("No value", return_match.group(1))

                self.assertIn(f"@example {example_path}", comment)
                example = ROOT / example_path
                self.assertTrue(example.is_file(), f"Missing callback example: {example_path}")
                self.assertIn(example_marker, example.read_text(encoding="utf-8"))

        self.assertEqual(found, set(CALLBACKS), "Public callback typedef inventory changed")

    def test_extension_entrypoint_type_is_backed_by_the_plugin_macro_example(self) -> None:
        metadata = PLUGIN_METADATA.read_text(encoding="utf-8")
        example = (ROOT / CALLBACKS["KUA_GetExtensionApi"][1]).read_text(encoding="utf-8")
        self.assertIn("KUA_GetExtension(uint32_t requested_abi)", metadata)
        self.assertIn("KUA_DEFINE_PLUGIN_WITH_INIT", example)


if __name__ == "__main__":
    unittest.main()

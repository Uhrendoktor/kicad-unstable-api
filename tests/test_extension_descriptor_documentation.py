"""Keep extension-descriptor lifecycle callbacks documented and linked to a built example."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE_PATH = "examples/c/sizer-layout/sizer_layout.c"
EXAMPLE_CMAKE = ROOT / "examples" / "c" / "sizer-layout" / "CMakeLists.txt"
C_EXAMPLE_INDEX = ROOT / "examples" / "c" / "CMakeLists.txt"

CALLBACKS = {
    "initialize": (["host"], "int32_t", "initialize"),
    "on_editor_window_created": (["context"], "void", "on_editor_window_created"),
    "on_editor_reset": (["editor_kind"], "void", "on_editor_reset"),
    "shutdown": ([], "void", "shutdown_extension"),
}

FIELD_RE = re.compile(
    r"(?m)^[ \t]*(?P<return_type>int32_t|void)\s*\(\s*\*(?P<name>[A-Za-z_]\w*)\s*\)"
    r"\s*\((?P<parameters>[\s\S]*?)\)\s*;"
)


def struct_body(source: str, type_name: str) -> str:
    """Return one fixed-layout typedef struct body."""
    match = re.search(
        rf"typedef struct {re.escape(type_name)}\s*\{{(?P<body>.*?)\}}\s*{re.escape(type_name)}\s*;",
        source,
        re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"Missing public structure: {type_name}")
    return match.group("body")


def preceding_doxygen_comment(source: str, position: int) -> str:
    """Return the Doxygen block immediately preceding a declaration."""
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def parameter_names(parameter_text: str) -> list[str]:
    """Extract names from the simple C callback parameter lists in this descriptor."""
    if not parameter_text.strip() or parameter_text.strip() == "void":
        return []
    names = []
    for parameter in parameter_text.split(","):
        match = re.search(r"([A-Za-z_]\w*)\s*$", parameter.strip())
        if match is None:
            raise AssertionError(f"Could not identify lifecycle parameter in {parameter!r}")
        names.append(match.group(1))
    return names


class ExtensionDescriptorDocumentationTests(unittest.TestCase):
    def test_all_lifecycle_function_pointer_fields_have_complete_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        body = struct_body(source, "KUA_ExtensionApi")
        found = set()

        for declaration in FIELD_RE.finditer(body):
            return_type, name, parameters = declaration.group("return_type", "name", "parameters")
            found.add(name)
            with self.subTest(callback=name):
                self.assertIn(name, CALLBACKS, f"Untracked extension lifecycle callback field: {name}")
                expected_params, expected_return_type, _example_function = CALLBACKS[name]
                comment = preceding_doxygen_comment(body, declaration.start())

                self.assertIn("@brief", comment)
                self.assertIn("@details", comment)
                self.assertEqual(parameter_names(parameters), expected_params)
                self.assertEqual(return_type, expected_return_type)
                self.assertEqual(
                    re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
                    expected_params,
                )
                return_match = re.search(r"@return\s+([^\n]+)", comment)
                self.assertIsNotNone(return_match, "Lifecycle callback return behavior is undocumented")
                self.assertTrue(return_match.group(1).strip())
                if return_type == "void":
                    self.assertIn("No value", return_match.group(1))
                self.assertIn(f"@example {EXAMPLE_PATH}", comment)

        self.assertEqual(
            found,
            set(CALLBACKS),
            "KUA_ExtensionApi lifecycle callback inventory changed; update the documentation test.",
        )

    def test_example_implements_and_registers_every_lifecycle_callback(self) -> None:
        example = ROOT / EXAMPLE_PATH
        self.assertTrue(example.is_file())
        source = example.read_text(encoding="utf-8")

        for callback, (_params, _return_type, function_name) in CALLBACKS.items():
            with self.subTest(callback=callback):
                self.assertRegex(source, rf"\b{re.escape(function_name)}\s*\(")

        self.assertRegex(
            source,
            r"KUA_DEFINE_PLUGIN_WITH_INIT\s*\(\s*initialize\s*,\s*"
            r"on_editor_window_created\s*,\s*on_editor_reset\s*,\s*shutdown_extension\s*\)",
        )
        self.assertIn("SOURCES sizer_layout.c", EXAMPLE_CMAKE.read_text(encoding="utf-8"))
        self.assertIn("add_subdirectory(sizer-layout)", C_EXAMPLE_INDEX.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

"""Guard shared API utilities and avoid repeated GUI-thread validation."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"


def cpp_function_body(source: str, name: str) -> str:
    match = re.search(
        rf"int32_t {name}\\([^;]*?\\)\\s*\\{{",
        source,
        flags=re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"Function not found: {name}")

    opening = source.find("{", match.start())
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1:index]

    raise AssertionError(f"Unterminated function: {name}")


class ApiSharedHelperTests(unittest.TestCase):
    def test_utf8_copy_contracts_are_defined_once(self) -> None:
        helper = (SRC / "utf8_buffer.h").read_text(encoding="utf-8")
        self.assertIn("write_utf8_truncated", helper)
        self.assertIn("write_utf8_with_length", helper)
        self.assertIn("write_string_exact", helper)

        for relative in (
            "aui_api.cpp",
            "editor_api.cpp",
            "menu_api.cpp",
            "property_grid_api.cpp",
            "window_api.cpp",
        ):
            source = (SRC / relative).read_text(encoding="utf-8")
            with self.subTest(path=relative):
                self.assertNotRegex(source, r"\b(?:void|int32_t|bool)\s+copy_utf8_to_buffer\s*\(")
                self.assertNotRegex(source, r"\bint32_t\s+copy_utf8_with_length\s*\(")
                self.assertNotRegex(source, r"\bbool\s+copy_string_exact\s*\(")

    def test_property_grid_entry_points_use_the_handle_resolver_as_gui_gate(self) -> None:
        source = (SRC / "property_grid_api.cpp").read_text(encoding="utf-8")
        finder = re.search(
            r"wxPropertyGrid\* find_grid\(uint64_t grid_handle\)\s*\{([^}]*)\}",
            source,
            flags=re.DOTALL,
        )
        self.assertIsNotNone(finder)
        self.assertIn("resolve_property_grid_handle(grid_handle)", finder.group(1))
        self.assertNotIn("gui_thread_callbacks_enabled()", finder.group(1))

        # Each exported PropertyGrid operation resolves the handle before native
        # wxPropertyGrid access. The low-level resolver is the single GUI-thread
        # gate, so duplicating the same check in every wrapper is unnecessary.
        self.assertNotIn("gui_thread_callbacks_enabled() ||", source)
        self.assertNotIn("if (!gui_thread_callbacks_enabled())", source)

    def test_typed_property_access_uses_shared_variant_contracts(self) -> None:
        source = (SRC / "property_grid_api.cpp").read_text(encoding="utf-8")

        self.assertEqual(source.count("int32_t set_typed_property("), 1)
        self.assertEqual(source.count("int32_t get_typed_property("), 1)
        for name, helper in (
            ("ui_property_grid_set_bool", "set_typed_property"),
            ("ui_property_grid_get_bool", "get_typed_property"),
            ("ui_property_grid_set_int", "set_typed_property"),
            ("ui_property_grid_get_int", "get_typed_property"),
            ("ui_property_grid_set_float", "set_typed_property"),
            ("ui_property_grid_get_float", "get_typed_property"),
        ):
            with self.subTest(function=name):
                function_body = cpp_function_body(source, name)
                self.assertIn(helper + "(", function_body)
                self.assertNotIn("GetProperty(", function_body)
                self.assertNotIn("IsType(", function_body)

    def test_attribute_and_structure_operations_use_shared_helpers(self) -> None:
        source = (SRC / "property_grid_api.cpp").read_text(encoding="utf-8")

        self.assertEqual(source.count("int32_t set_property_attribute("), 1)
        self.assertEqual(source.count("int32_t get_property_attribute("), 1)
        attribute_functions = (
            "ui_property_grid_set_attribute_string",
            "ui_property_grid_set_attribute_bool",
            "ui_property_grid_set_attribute_int",
            "ui_property_grid_set_attribute_float",
            "ui_property_grid_clear_attribute",
        )
        for name in attribute_functions:
            with self.subTest(function=name):
                self.assertIn("set_property_attribute(", cpp_function_body(source, name))
        for name in (
            "ui_property_grid_get_attribute_string",
            "ui_property_grid_get_attribute_bool",
            "ui_property_grid_get_attribute_int",
            "ui_property_grid_get_attribute_float",
        ):
            with self.subTest(function=name):
                self.assertIn("get_property_attribute(", cpp_function_body(source, name))

        for name in (
            "ui_property_grid_append_string_in_category",
            "ui_property_grid_append_bool_in_category",
            "ui_property_grid_append_int_in_category",
            "ui_property_grid_append_float_in_category",
        ):
            with self.subTest(function=name):
                self.assertIn("append_property_in_category(", cpp_function_body(source, name))

        for name in (
            "ui_property_grid_insert_string_before",
            "ui_property_grid_insert_bool_before",
            "ui_property_grid_insert_int_before",
            "ui_property_grid_insert_float_before",
        ):
            with self.subTest(function=name):
                self.assertIn("insert_property_before(", cpp_function_body(source, name))

        self.assertLessEqual(len(source.splitlines()), 720)

    def test_property_grid_event_dispatch_has_its_own_translation_unit(self) -> None:
        api = (SRC / "property_grid_api.cpp").read_text(encoding="utf-8")
        events = (SRC / "property_grid_event_api.cpp").read_text(encoding="utf-8")
        build_tool = (ROOT / "tools" / "build_real_kicad_proxy.py").read_text(encoding="utf-8")

        self.assertNotIn("PropertyGridEventHandler::on_property_grid_event", api)
        self.assertNotIn("PropertyGridEventHandler::on_property_grid_changing_event", api)
        self.assertIn("PropertyGridEventHandler::on_property_grid_event", events)
        self.assertIn("PropertyGridEventHandler::on_property_grid_changing_event", events)
        self.assertIn("bind_property_grid_event(", events)
        self.assertIn("unbind_property_grid_event(", events)
        self.assertIn('repository_src / "property_grid_event_api.cpp"', build_tool)
        self.assertLessEqual(len(api.splitlines()), 600)
        self.assertLessEqual(len(events.splitlines()), 200)

    def test_utf8_buffer_helper_is_included_by_all_string_getter_modules(self) -> None:
        for relative in (
            "aui_api.cpp",
            "editor_api.cpp",
            "menu_api.cpp",
            "property_grid_api.cpp",
            "window_api.cpp",
        ):
            source = (SRC / relative).read_text(encoding="utf-8")
            with self.subTest(path=relative):
                self.assertIn('#include "utf8_buffer.h"', source)


if __name__ == "__main__":
    unittest.main()

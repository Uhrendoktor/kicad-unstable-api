from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "properties_client.hpp"


class PropertiesClientDocumentationTests(unittest.TestCase):
    def _doxygen_comment_before(self, source: str, declaration: str) -> str:
        offset = source.index(declaration)
        comment_start = source.rfind("/**", 0, offset)
        self.assertGreaterEqual(comment_start, 0, f"{declaration} needs a Doxygen comment")
        comment_end = source.find("*/", comment_start)
        self.assertGreater(comment_end, comment_start)
        between = source[comment_end + 2:offset].replace("[[nodiscard]]", "")
        self.assertEqual(between.strip(), "")
        return source[comment_start:comment_end + 2]

    def test_label_and_help_methods_have_doxygen_parameter_and_abi_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        methods = {
            "property_operation_result set_read_only(": (
                "ui_property_grid_set_read_only",
                ("grid", "name", "read_only"),
            ),
            "property_operation_result set_label(": ("ui_property_grid_set_label", ("grid", "name", "label")),
            "property_operation_result get_label(": ("ui_property_grid_get_label", ("grid", "name", "buffer", "capacity")),
            "property_operation_result set_help(": ("ui_property_grid_set_help", ("grid", "name", "help")),
            "property_operation_result get_help(": ("ui_property_grid_get_help", ("grid", "name", "buffer", "capacity")),
        }
        for declaration, (member, parameters) in methods.items():
            comment = self._doxygen_comment_before(source, declaration)
            for parameter in parameters:
                self.assertIn(f"@param {parameter} ", comment, declaration)
            self.assertIn("@return", comment, declaration)
            self.assertIn("1/-1", comment, declaration)
            self.assertIn(f"@see KUA_PropertiesApi::{member}", comment, declaration)

    def test_label_and_help_readers_document_caller_owned_truncated_buffers(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        for declaration in (
            "property_operation_result get_label(",
            "property_operation_result get_help(",
        ):
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("Caller-owned", comment)
            self.assertIn("nonzero", comment)
            self.assertIn("truncated to fit", comment)
            self.assertIn("length-query form", comment)
            self.assertIn("does not use 0", comment)



    def test_typed_attribute_methods_have_doxygen_parameter_and_abi_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        methods = {
            "property_operation_result set_attribute_string(": (
                "ui_property_grid_set_attribute_string",
                ("grid", "name", "attribute", "value"),
            ),
            "property_operation_result get_attribute_string(": (
                "ui_property_grid_get_attribute_string",
                ("grid", "name", "attribute", "buffer", "capacity"),
            ),
            "property_operation_result set_attribute_bool(": (
                "ui_property_grid_set_attribute_bool",
                ("grid", "name", "attribute", "value"),
            ),
            "property_read_result<bool> get_attribute_bool(": (
                "ui_property_grid_get_attribute_bool",
                ("grid", "name", "attribute"),
            ),
            "property_operation_result set_attribute_int(": (
                "ui_property_grid_set_attribute_int",
                ("grid", "name", "attribute", "value"),
            ),
            "property_read_result<std::int64_t> get_attribute_int(": (
                "ui_property_grid_get_attribute_int",
                ("grid", "name", "attribute"),
            ),
            "property_operation_result set_attribute_float(": (
                "ui_property_grid_set_attribute_float",
                ("grid", "name", "attribute", "value"),
            ),
            "property_read_result<double> get_attribute_float(": (
                "ui_property_grid_get_attribute_float",
                ("grid", "name", "attribute"),
            ),
            "property_operation_result clear_attribute(": (
                "ui_property_grid_clear_attribute",
                ("grid", "name", "attribute"),
            ),
        }
        for declaration, (member, parameters) in methods.items():
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@brief", comment, declaration)
            for parameter in parameters:
                self.assertIn(f"@param {parameter} ", comment, declaration)
            self.assertIn("@return", comment, declaration)
            self.assertIn(f"@see KUA_PropertiesApi::{member}", comment, declaration)

    def test_attribute_status_and_output_contracts_are_explicit(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        for declaration in (
            "property_operation_result set_read_only(",
            "property_operation_result set_attribute_string(",
            "property_operation_result set_attribute_bool(",
            "property_operation_result set_attribute_int(",
            "property_operation_result set_attribute_float(",
            "property_operation_result clear_attribute(",
        ):
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("strict 1/-1", comment)

        string_reader = self._doxygen_comment_before(source, "property_operation_result get_attribute_string(")
        self.assertIn("Caller-owned", string_reader)
        self.assertIn("truncates to fit", string_reader)
        self.assertIn("no length query", string_reader)
        self.assertIn("not_applied", string_reader)
        self.assertIn("output buffer is unchanged", string_reader)

        for declaration in (
            "property_read_result<bool> get_attribute_bool(",
            "property_read_result<std::int64_t> get_attribute_int(",
            "property_read_result<double> get_attribute_float(",
        ):
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("not_applied", comment)
            self.assertIn("value is populated only", comment)

if __name__ == "__main__":
    unittest.main()

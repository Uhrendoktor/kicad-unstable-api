from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "aui_client.hpp"


class AuiClientDocumentationTests(unittest.TestCase):
    def _doxygen_comment_before(self, source: str, declaration: str) -> str:
        offset = source.index(declaration)
        comment_start = source.rfind("/**", 0, offset)
        self.assertGreaterEqual(comment_start, 0, f"{declaration} needs a Doxygen comment")
        comment_end = source.find("*/", comment_start)
        self.assertGreater(comment_end, comment_start)
        between = source[comment_end + 2:offset].replace("[[nodiscard]]", "")
        self.assertEqual(between.strip(), "")
        return source[comment_start:comment_end + 2]

    def test_pane_configuration_methods_have_doxygen_and_abi_links(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        abi_members = {
            "std::int32_t pane_caption(": "ui_aui_pane_get_caption",
            "aui_operation_result set_pane_caption(": "ui_aui_pane_set_caption",
            "aui_operation_result set_pane_sizes(": "ui_aui_pane_set_sizes",
            "aui_operation_result set_floating_geometry(": "ui_aui_pane_set_floating_geometry",
            "aui_operation_result set_pane_flags(": "ui_aui_pane_set_flags",
        }
        for declaration, member in abi_members.items():
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@brief", comment, declaration)
            self.assertIn("@param manager ", comment, declaration)
            self.assertIn("@param window ", comment, declaration)
            self.assertIn("@return", comment, declaration)
            self.assertIn(f"@see KUA_DockingApi::{member}", comment, declaration)

    def test_pane_snapshot_methods_preserve_native_status_and_output_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        for declaration, member in (
            ("aui_operation_result pane_state(", "ui_aui_get_pane_state"),
            ("aui_operation_result pane_details(", "ui_aui_pane_get_details"),
        ):
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@param manager ", comment)
            self.assertIn("@param window ", comment)
            self.assertIn("@param " + ("state " if "pane_state(" in declaration else "details "), comment)
            self.assertIn("@return", comment)
            self.assertIn("applied", comment)
            self.assertIn("not_applied", comment)
            self.assertIn("error", comment)
            self.assertIn("fixed v1 value snapshot", comment)
            self.assertIn("unchanged", comment)
            self.assertIn(f"@see KUA_DockingApi::{member}", comment)


    def test_pane_lifecycle_and_docking_methods_have_doxygen_and_abi_links(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        for declaration in (
            "enum class aui_insert_level",
            "enum class aui_pane_preset",
            "enum class aui_direction",
        ):
            self.assertIn("@brief", self._doxygen_comment_before(source, declaration), declaration)

        abi_members = {
            "aui_operation_result insert_pane(": "ui_aui_insert_pane",
            "aui_operation_result apply_pane_preset(": "ui_aui_pane_apply_preset",
            "aui_operation_result maximize_pane(": "ui_aui_maximize_pane",
            "aui_operation_result restore_pane(": "ui_aui_restore_pane",
            "aui_operation_result restore_maximized_pane(": "ui_aui_restore_maximized_pane",
            "aui_operation_result set_pane_dock_location(": "ui_aui_pane_set_dock_location",
        }
        for declaration, member in abi_members.items():
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@param manager ", comment)
            if "pane_info" in declaration:
                self.assertIn("@param window ", comment)
            self.assertIn("@return", comment)
            self.assertIn(f"@see KUA_DockingApi::{member}", comment)

        insert = self._doxygen_comment_before(source, "aui_operation_result insert_pane(")
        for parameter in ("window", "relative_to", "level"):
            self.assertIn(f"@param {parameter} ", insert)
        self.assertIn("update()", insert)

        preset = self._doxygen_comment_before(source, "aui_operation_result apply_pane_preset(")
        self.assertIn("@param preset ", preset)
        self.assertIn("update()", preset)

        strict = self._doxygen_comment_before(source, "aui_operation_result restore_maximized_pane(")
        self.assertIn("1/-1", strict)

        location = self._doxygen_comment_before(source, "aui_operation_result set_pane_dock_location(")
        for parameter in ("direction", "layer", "row", "position"):
            self.assertIn(f"@param {parameter} ", location)
        self.assertIn("KUA_AUI_CENTER", location)
        self.assertIn("update()", location)



    def test_serialized_perspective_and_pane_info_methods_have_doxygen_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        methods = {
            "std::int32_t save_perspective(": ("ui_aui_save_perspective", ("buffer", "capacity")),
            "aui_operation_result load_perspective(": ("ui_aui_load_perspective", ("perspective", "update")),
            "std::int32_t save_pane_info(": ("ui_aui_save_pane_info", ("buffer", "capacity")),
            "aui_operation_result load_pane_info(": ("ui_aui_load_pane_info", ("serialized_info",)),
        }
        for declaration, (member, parameters) in methods.items():
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@param manager ", comment)
            if "pane_info" in declaration:
                self.assertIn("@param window ", comment)
            self.assertIn("@return", comment)
            self.assertIn(f"@see KUA_DockingApi::{member}", comment)
            for parameter in parameters:
                self.assertIn(f"@param {parameter} ", comment)

        for declaration in ("std::int32_t save_perspective(", "std::int32_t save_pane_info("):
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("zero performs a length query", comment)
            self.assertIn("length", comment)
            self.assertIn("truncated", comment)

        load_pane = self._doxygen_comment_before(source, "aui_operation_result load_pane_info(")
        self.assertIn("16 KiB", load_pane)
        self.assertIn("not_applied", load_pane)


    def test_pane_icon_methods_document_rgba8_bounds_and_status(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        icon = self._doxygen_comment_before(source, "aui_operation_result set_pane_icon(")
        for parameter in ("manager", "window", "rgba_pixels", "width", "height", "byte_count"):
            self.assertIn(f"@param {parameter} ", icon)
        self.assertIn("1 through 256", icon)
        self.assertIn("width * height * 4", icon)
        self.assertIn("copies the bytes", icon)
        self.assertIn("applied", icon)
        self.assertIn("not_applied", icon)
        self.assertIn("error", icon)
        self.assertIn("@see KUA_DockingApi::ui_aui_pane_set_icon", icon)

        clear = self._doxygen_comment_before(source, "aui_operation_result clear_pane_icon(")
        self.assertIn("@param manager ", clear)
        self.assertIn("@param window ", clear)
        self.assertIn("not_applied", clear)
        self.assertIn("@see KUA_DockingApi::ui_aui_pane_clear_icon", clear)

    def test_pane_caption_buffer_and_utf8_length_semantics(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        comment = self._doxygen_comment_before(source, "std::int32_t pane_caption(")
        self.assertIn("@param buffer ", comment)
        self.assertIn("@param capacity ", comment)
        self.assertIn("length query", comment)
        self.assertIn("truncated prefix", comment)
        self.assertIn("caller-owned", comment.casefold())

    def test_size_geometry_and_flag_validation_are_explicit(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        sizes = self._doxygen_comment_before(source, "aui_operation_result set_pane_sizes(")
        self.assertIn("(-1,-1)", sizes)
        self.assertIn("minimum", sizes)
        self.assertIn("maximum", sizes)
        for parameter in ("best_width", "best_height", "min_width", "min_height", "max_width", "max_height"):
            self.assertIn(f"@param {parameter} ", sizes)

        floating = self._doxygen_comment_before(source, "aui_operation_result set_floating_geometry(")
        self.assertIn("(-1,-1)", floating)
        for parameter in ("x", "y", "width", "height"):
            self.assertIn(f"@param {parameter} ", floating)
        flags = self._doxygen_comment_before(source, "aui_operation_result set_pane_flags(")
        self.assertIn("flag_mask", flags)
        self.assertIn("flag_values", flags)
        self.assertIn("@param flag_mask ", flags)
        self.assertIn("@param flag_values ", flags)


if __name__ == "__main__":
    unittest.main()

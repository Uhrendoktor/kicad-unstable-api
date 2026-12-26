"""Verify the documented fixed-layout capability ABI stays in sync with its headers."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
REFERENCE = ROOT / "docs" / "api" / "reference.md"
GUIDE = ROOT / "docs" / "api" / "README.md"

CAPABILITY_TABLES = {
    "KUA_CoreApi": "core",
    "KUA_DispatchApi": "dispatch",
    "KUA_EditorApi": "editor",
    "KUA_WindowsApi": "windows",
    "KUA_MenusApi": "menus",
    "KUA_DockingApi": "docking",
    "KUA_PropertiesApi": "properties",
    "KUA_GraphicsApi": "graphics",
}

FUNCTION_RE = re.compile(
    r"(?m)^[ \t]*(?:void\s*\*|uint64_t|int32_t|void)\s*"
    r"\(\s*\*(\w+)\s*\)\s*\(([\s\S]*?)\)\s*;"
)


def typedef_struct_body(source: str, type_name: str) -> str:
    match = re.search(
        rf"typedef struct {re.escape(type_name)}\s*\{{(.*?)\}}\s*{re.escape(type_name)}\s*;",
        source,
        re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"Missing public structure: {type_name}")
    return match.group(1)


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    comment_start = prefix.rfind("/**")
    return prefix[comment_start:] if comment_start >= 0 else ""


def callback_parameter_names(parameter_text: str) -> list[str]:
    if not parameter_text.strip() or parameter_text.strip() == "void":
        return []
    names = []
    for parameter in parameter_text.split(","):
        match = re.search(r"([A-Za-z_]\w*)\s*$", parameter.strip())
        if match is None:
            raise AssertionError(f"Could not identify parameter name in: {parameter!r}")
        names.append(match.group(1))
    return names


def api_function_declarations() -> dict[str, tuple[str, str, str]]:
    source = HEADER.read_text(encoding="utf-8")
    declarations: dict[str, tuple[str, str, str]] = {}
    for type_name, table_name in CAPABILITY_TABLES.items():
        body = typedef_struct_body(source, type_name)
        for match in FUNCTION_RE.finditer(body):
            field = match.group(1)
            if field in declarations:
                raise AssertionError(f"Duplicate capability member: {field}")
            declarations[field] = (
                table_name,
                body,
                body[:match.start()],
            )
    return declarations


class ApiDocumentationTests(unittest.TestCase):
    def test_sheet_path_documentation_describes_source_backed_reconstruction(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        editor = typedef_struct_body(source, "KUA_EditorApi")
        reference = REFERENCE.read_text(encoding="utf-8")
        guide = GUIDE.read_text(encoding="utf-8")
        catalog = (ROOT / "docs" / "api-capability-catalog.md").read_text(encoding="utf-8")
        for field in ("ui_schematic_get_sheet_path_count", "ui_schematic_get_sheet_path_at"):
            declaration = next((match for match in FUNCTION_RE.finditer(editor) if match.group(1) == field), None)
            self.assertIsNotNone(declaration)
            comment = preceding_doxygen_comment(editor, declaration.start())
            if field == "ui_schematic_get_sheet_path_count":
                self.assertIn("SCH_SCREEN::GetSheets()", comment)
            else:
                self.assertIn("same source-backed reconstruction", comment)
            self.assertIn("not exported across the KIFACE boundary", comment)
            self.assertIn("examples/c/schematic-sheet-paths/sheet_paths.c", comment)
            self.assertIn(f"host->editor->{field}", reference)
        for phrase in ("reconstructs the active root schematic", "shared screen", "sheet-path"):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase.lower(), (reference + guide + catalog).lower())

    def test_root_is_a_versioned_descriptor_not_a_flat_function_table(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        root = typedef_struct_body(source, "KUA_HostApi")
        self.assertIn("uint32_t abi_version;", root)
        self.assertIn("const KUA_CoreApi* core;", root)
        self.assertIn("const KUA_WindowsApi* windows;", root)
        self.assertIn("const KUA_GraphicsApi* graphics;", root)
        self.assertNotRegex(root, r"\(\s*\*\w+\s*\)\s*\(")
        self.assertNotIn("struct_size", source)

    def test_every_capability_operation_has_complete_doxygen_parameters_and_return(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        declarations = api_function_declarations()
        self.assertEqual(len(declarations), 188)

        for type_name in CAPABILITY_TABLES:
            body = typedef_struct_body(source, type_name)
            matches = list(FUNCTION_RE.finditer(body))
            for match in matches:
                field = match.group(1)
                comment = preceding_doxygen_comment(body, match.start())
                with self.subTest(table=type_name, function=field):
                    self.assertIn("@brief", comment)
                    self.assertIn("@return", comment)
                    self.assertEqual(
                        re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
                        callback_parameter_names(match.group(2)),
                    )

    def test_reference_index_covers_every_capability_operation_exactly_once(self) -> None:
        reference = REFERENCE.read_text(encoding="utf-8")
        index = reference.split("## Function index", 1)[1].split("## Structs and enums", 1)[0]
        documented = re.findall(r"`host->([A-Za-z_]\w*)->([A-Za-z_]\w*)`", index)
        actual = api_function_declarations()
        expected = {(table, field) for field, (table, _body, _prefix) in actual.items()}
        self.assertEqual(len(documented), len(set(documented)))
        self.assertEqual(set(documented), expected)
        self.assertNotIn("${", reference, "Unresolved documentation template placeholder")

    def test_documented_surface_counts_match_the_header(self) -> None:
        count = len(api_function_declarations())
        reference = REFERENCE.read_text(encoding="utf-8")
        guide = GUIDE.read_text(encoding="utf-8")
        self.assertIn(f"**Current surface:** {count} capability operations", reference)
        self.assertIn(f"documentation inventory covers {count} capability operations", guide.lower())

    def test_every_capability_operation_has_an_example_or_see_link(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        missing = []
        operation_count = 0

        for type_name in CAPABILITY_TABLES:
            body = typedef_struct_body(source, type_name)
            for declaration in FUNCTION_RE.finditer(body):
                operation_count += 1
                comment = preceding_doxygen_comment(body, declaration.start())
                if not re.search(r"@(?:example|see)\s+\S+", comment):
                    missing.append(f"{type_name}.{declaration.group(1)}")

        self.assertGreater(operation_count, 0)
        self.assertEqual([], missing, f"Capability operations without an example or see link: {missing}")
    def test_document_item_queries_accept_explicit_non_active_sheet_paths(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        editor = typedef_struct_body(source, "KUA_EditorApi")
        reference = REFERENCE.read_text(encoding="utf-8")
        for field in ("ui_document_get_item_class", "ui_document_get_item_bounds"):
            declaration = next(
                (match for match in FUNCTION_RE.finditer(editor) if match.group(1) == field),
                None,
            )
            self.assertIsNotNone(declaration, f"Missing Editor operation: {field}")
            comment = " ".join(preceding_doxygen_comment(editor, declaration.start()).lower().replace("*", " ").split())
            with self.subTest(operation=field):
                self.assertIn("need not be the currently displayed sheet", comment)
                self.assertIn("share one screen", comment)
                self.assertIn("beneath the active root", comment)
                index_line = next(line for line in reference.splitlines() if f"host->editor->{field}" in line)
                self.assertTrue("non-displayed" in index_line or "not displayed" in index_line)
                self.assertTrue("share a screen" in index_line or "share one screen" in index_line)

        focus = next(
            match for match in FUNCTION_RE.finditer(editor) if match.group(1) == "ui_document_focus_item"
        )
        focus_comment = preceding_doxygen_comment(editor, focus.start()).lower()
        self.assertIn("currently displayed sheet", focus_comment)


    def test_c_examples_link_every_operation_they_demonstrate(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        cmake = (ROOT / "examples" / "c" / "CMakeLists.txt").read_text(encoding="utf-8")
        examples = {
            ("KUA_CoreApi", "log"): "examples/c/action-inventory/action_inventory.c",
            ("KUA_EditorApi", "ui_action_get_count"): "examples/c/action-inventory/action_inventory.c",
            ("KUA_EditorApi", "ui_action_get_descriptor"): "examples/c/action-inventory/action_inventory.c",
            ("KUA_GraphicsApi", "ui_canvas_input_unsubscribe"): "examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c",
            ("KUA_WindowsApi", "ui_window_unobserve"): "examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c",
            ("KUA_GraphicsApi", "ui_canvas_query_unique_item_candidate"): "examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c",
            ("KUA_WindowsApi", "ui_window_observe"): "examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c",
            ("KUA_GraphicsApi", "ui_canvas_input_subscribe"): "examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c",
            ("KUA_WindowsApi", "ui_window_get_class_name"): "examples/c/capability_extension.c",
            ("KUA_WindowsApi", "ui_window_get_top_level_windows"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_window_get_children"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_window_get_size"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_window_get_position"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_notebook_get_page_count"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_notebook_get_selection"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_notebook_get_page_text"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_text_ctrl_get_value"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_check_box_get_value"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_choice_get_count"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_choice_get_selection"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_WindowsApi", "ui_choice_get_string_selection"): "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c",
            ("KUA_EditorApi", "ui_board_get_item_counts"): "examples/c/capability_extension.c",
            ("KUA_EditorApi", "ui_document_get_path"): "examples/c/schematic-sheet-paths/sheet_paths.c",
            ("KUA_EditorApi", "ui_document_is_modified"): "examples/c/schematic-sheet-paths/sheet_paths.c",
            ("KUA_EditorApi", "ui_schematic_get_current_sheet_path"): "examples/c/schematic-sheet-paths/sheet_paths.c",
            ("KUA_EditorApi", "ui_document_get_identity"): "examples/c/schematic-sheet-paths/sheet_paths.c",
            ("KUA_EditorApi", "ui_schematic_get_sheet_path_count"): "examples/c/schematic-sheet-paths/sheet_paths.c",
            ("KUA_EditorApi", "ui_schematic_get_sheet_path_at"): "examples/c/schematic-sheet-paths/sheet_paths.c",
            ("KUA_MenusApi", "ui_menu_bar_get_menu_count"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_bar_get_menu"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_bar_remove"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_destroy"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_unbind"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_EditorApi", "ui_selection_get_count"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_EditorApi", "ui_selection_get_item_identity"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_EditorApi", "ui_document_focus_items"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_EditorApi", "ui_document_focus_item"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_get_item_count"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_get_item_details"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_bar_get"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_create"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_append"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_bar_append"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_MenusApi", "ui_menu_bind"): "examples/c/selection-framing/selection_framing.c",
            ("KUA_EditorApi", "ui_selection_unobserve"): "examples/c/selection-identity-inspector/selection_identity_inspector.c",
            ("KUA_EditorApi", "ui_selection_get_item_bounds"): "examples/c/selection-identity-inspector/selection_identity_inspector.c",
            ("KUA_EditorApi", "ui_document_get_item_class"): "examples/c/selection-identity-inspector/selection_identity_inspector.c",
            ("KUA_EditorApi", "ui_document_get_item_bounds"): "examples/c/selection-identity-inspector/selection_identity_inspector.c",
            ("KUA_EditorApi", "ui_selection_observe"): "examples/c/selection-identity-inspector/selection_identity_inspector.c",
            ("KUA_PropertiesApi", "ui_properties_get_panel"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_properties_get_grid"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_string"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_bool"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_int"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_float"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_string"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_string"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_delete"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_bool"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_bool"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_int"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_int"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_float"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_float"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_label"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_label"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_help"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_help"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_attribute_string"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_attribute_string"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_attribute_bool"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_attribute_bool"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_attribute_int"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_attribute_int"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_set_attribute_float"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_attribute_float"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_clear_attribute"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_category"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_string_in_category"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_bool_in_category"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_int_in_category"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_append_float_in_category"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_get_property_index"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_insert_string_before"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_insert_bool_before"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_insert_int_before"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_insert_float_before"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_bind_event"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_unbind_event"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_PropertiesApi", "ui_property_grid_bind_changing_event"): "examples/c/property-grid-profile/property_grid_profile.c",
            ("KUA_DockingApi", "ui_aui_get_manager"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_add_pane"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_detach_pane"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_update"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_get_pane_state"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_insert_pane"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_show"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_save_perspective"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_load_perspective"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_get_pane_count"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_get_pane_window"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_get_details"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_get_caption"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_set_caption"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_set_sizes"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_set_floating_geometry"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_set_flags"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_save_pane_info"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_load_pane_info"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_maximize_pane"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_restore_pane"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_restore_maximized_pane"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_apply_preset"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_set_icon"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_clear_icon"): "examples/c/aui-pane-profile/aui_pane_profile.c",
            ("KUA_DockingApi", "ui_aui_pane_set_dock_location"): "examples/c/aui-pane-profile/aui_pane_profile.c",
        }
        for (table, field), example_path in examples.items():
            body = typedef_struct_body(source, table)
            declaration = next((match for match in FUNCTION_RE.finditer(body) if match.group(1) == field), None)
            self.assertIsNotNone(declaration, f"Missing {table}.{field}")
            comment = preceding_doxygen_comment(body, declaration.start())
            example = ROOT / example_path
            parts = Path(example_path).parts
            with self.subTest(operation=field):
                self.assertIn(f"@example {example_path}", comment)
                self.assertTrue(example.is_file())
                self.assertRegex(example.read_text(encoding="utf-8"), rf"\b{re.escape(field)}\s*\(")
                if len(parts) == 3:
                    self.assertIn(f"SOURCES {parts[-1]}", cmake)
                else:
                    self.assertIn(f"add_subdirectory({parts[2]})", cmake)

    def test_c_examples_use_fixed_capability_context_and_are_built(self) -> None:
        cmake = (ROOT / "examples" / "c" / "CMakeLists.txt").read_text(encoding="utf-8")
        for example in (
            "canvas-candidate-inspector",
            "selection-framing",
            "selection-identity-inspector",
            "action-inventory",
            "schematic-sheet-paths",
            "window-hierarchy-inspector",
            "property-grid-profile",
            "aui-pane-profile",
        ):
            source = next((ROOT / "examples" / "c" / example).glob("*.c")).read_text(encoding="utf-8")
            with self.subTest(example=example):
                self.assertIn(f"add_subdirectory({example})", cmake)
                self.assertNotIn("host->struct_size", source)
                self.assertNotIn("context->frame", source)
                self.assertNotIn("offsetof(KUA_EditorContext", source)
                if example == "action-inventory":
                    self.assertIn("g_host->core->log", source)
                    self.assertIn("g_host->editor->ui_action_get_count", source)
                    self.assertIn("g_host->editor->ui_action_get_descriptor", source)
                    self.assertNotIn("descriptor.struct_size", source)
                if example == "schematic-sheet-paths":
                    self.assertIn("ui_schematic_get_sheet_path_count", source)
                    self.assertIn("ui_schematic_get_sheet_path_at", source)
                    self.assertIn("ui_document_get_identity", source)
                    self.assertNotIn("SCHEMATIC*", source)
                if example == "aui-pane-profile":
                    self.assertIn("ui_aui_get_manager", source)
                    self.assertIn("ui_aui_add_pane", source)
                    self.assertIn("ui_aui_insert_pane", source)
                    self.assertIn("ui_aui_load_perspective", source)
                    self.assertIn("ui_aui_pane_set_icon", source)
                    self.assertIn("ui_aui_detach_pane", source)
                    self.assertIn("ui_aui_restore_maximized_pane", source)
                    self.assertNotIn("wxAuiManager*", source)
                    self.assertNotIn("wxAuiPaneInfo*", source)
                    self.assertNotIn("wxWindow*", source)
                    self.assertNotIn("KUA_AUI_DESTROY_ON_CLOSE", source)
                if example == "property-grid-profile":
                    self.assertIn("ui_properties_get_panel", source)
                    self.assertIn("ui_properties_get_grid", source)
                    self.assertIn("KUA_UI_PROPERTY_GRID_CHANGED", source)
                    self.assertIn("ui_property_grid_bind_changing_event", source)
                    self.assertNotIn("wxPropertyGrid*", source)
                    self.assertNotIn("EDA_ITEM*", source)
                if example == "window-hierarchy-inspector":
                    self.assertIn("ui_window_get_top_level_windows", source)
                    self.assertIn("ui_window_get_children", source)
                    self.assertIn("ui_window_get_class_name", source)
                    self.assertIn("ui_window_get_size", source)
                    self.assertIn("ui_window_get_position", source)
                    self.assertIn("ui_notebook_get_page_count", source)
                    self.assertIn("ui_notebook_get_selection", source)
                    self.assertIn("ui_notebook_get_page_text", source)
                    self.assertIn("ui_text_ctrl_get_value", source)
                    self.assertIn("ui_check_box_get_value", source)
                    self.assertIn("ui_choice_get_count", source)
                    self.assertIn("ui_choice_get_selection", source)
                    self.assertIn("ui_choice_get_string_selection", source)
                    for mutator in ("ui_choice_set_selection", "ui_text_ctrl_set_value",
                                    "ui_check_box_set_value", "ui_notebook_set_selection"):
                        self.assertNotIn(mutator, source)
                    self.assertNotIn("ui_window_destroy", source)
                    self.assertNotIn("ui_window_show", source)

    def test_editor_context_contains_only_kua_identity(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        context = typedef_struct_body(source, "KUA_EditorContext")
        self.assertIn("uint32_t editor_kind;", context)
        self.assertIn("uint64_t editor_window;", context)
        self.assertNotRegex(context, r"\bvoid\s*\*")
        for native_field in ("frame", "canvas", "view", "program", "kiway"):
            self.assertNotRegex(context, rf"\b{native_field}\s*;")

    def test_borrowed_wx_window_is_the_only_native_window_interop_operation(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        windows = typedef_struct_body(source, "KUA_WindowsApi")
        self.assertIn("ui_window_get_native_window", windows)
        self.assertIn("borrowed", windows)
        self.assertIn("must not be", windows)
        self.assertIn("wxWindow*", windows)
        self.assertIn("uint64_t window_handle", windows)

    def test_borrowed_wx_window_sdk_members_link_the_canonical_example(self) -> None:
        source = (ROOT / "include" / "kicad_unstable_api" / "kua.hpp").read_text(encoding="utf-8")
        example_path = "examples/cpp/wx_panel_extension.cpp"
        example = ROOT / example_path
        signatures = (
            "borrowed_wx_window(const KUA_HostApi* host",
            "wxWindow* get() const noexcept",
            "std::uint64_t handle() const noexcept",
            "explicit operator bool() const noexcept",
            "inline borrowed_wx_window editor_window(",
        )
        self.assertTrue(example.is_file())
        example_source = example.read_text(encoding="utf-8")
        for signature in signatures:
            with self.subTest(member=signature):
                position = source.find(signature)
                self.assertGreaterEqual(position, 0)
                comment_start = source.rfind("/**", 0, position)
                comment_end = source.find("*/", comment_start)
                comment = source[comment_start:comment_end + 2] if comment_start >= 0 and comment_end >= 0 else ""
                self.assertIn(f"@example {example_path}", comment)
        self.assertIn("kua::borrowed_wx_window", example_source)
        self.assertIn("kua::editor_window", example_source)
        self.assertIn("parent.get()", example_source)
        self.assertIn("host->windows->ui_window_get_native_window", example_source)

        c_header = HEADER.read_text(encoding="utf-8")
        windows = typedef_struct_body(c_header, "KUA_WindowsApi")
        declaration = windows.find("void* (*ui_window_get_native_window)")
        self.assertGreaterEqual(declaration, 0)
        comment = preceding_doxygen_comment(windows, declaration)
        self.assertIn(f"@example {example_path}", comment)

        cmake = (ROOT / "examples" / "cpp" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("SOURCES wx_panel_extension.cpp", cmake)

    def test_canvas_input_documents_coordinates_consumption_and_lifetime(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        graphics = typedef_struct_body(source, "KUA_GraphicsApi")
        declaration = re.search(
            r"(?m)^[ \t]*uint64_t\s*\(\s*\*ui_canvas_input_subscribe\s*\)",
            graphics,
        )
        self.assertIsNotNone(declaration)
        comment = preceding_doxygen_comment(graphics, declaration.start())
        normalized = " ".join(comment.replace("*", " ").split())
        for phrase in ("GAL canvas", "screen pixels", "world-space IU",
                       "normal event handling", "editor frame/canvas is destroyed"):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, normalized)

    def test_menu_popup_documents_native_ownership_and_nested_loop(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        menus = typedef_struct_body(source, "KUA_MenusApi")
        declaration = re.search(r"(?m)^[ \t]*int32_t\s*\(\s*\*ui_menu_popup\s*\)", menus)
        self.assertIsNotNone(declaration)
        comment = preceding_doxygen_comment(menus, declaration.start())
        for phrase in ("KUA-owned detached", "nested GUI event loop", "client coordinates",
                       "same editor frame", "menu remains KUA-owned"):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, comment)


    def test_library_browser_docs_distinguish_native_kapi_extension_services_and_provider_ui(self) -> None:
        provider_doc = (ROOT / "docs" / "library-browser-provider-proposal.md").read_text(encoding="utf-8")
        catalogue = (ROOT / "docs" / "api-capability-catalog.md").read_text(encoding="utf-8")
        for phrase in (
            "A generic extension-service registry is not the native browser-provider API",
            "extension-to-extension API discovery",
            "does not connect a provider to KiCad's native library browser",
            "The required provider registry and UI lifecycle must remain KiCad-owned",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, provider_doc + catalogue)
        self.assertEqual(
            catalogue.count("**Existing native KIAPI coverage (not yet wrapped by KUA):**"), 1
        )
        self.assertEqual(catalogue.count("**Native library-browser provider gap:**"), 1)


    def test_c_canvas_candidate_example_documents_api_limits_and_build_path(self) -> None:
        example = ROOT / "examples" / "c" / "canvas-candidate-inspector"
        readme = (example / "README.md").read_text(encoding="utf-8")
        source = (example / "canvas_candidate_inspector.c").read_text(encoding="utf-8")
        cmake = (example / "CMakeLists.txt").read_text(encoding="utf-8")
        for phrase in (
            "unique geometric candidate",
            "does not promise pixel-visible or topmost draw order",
            "ui_canvas_query_unique_item_candidate",
            "ui_canvas_input_subscribe",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, readme + source)
        self.assertIn("kua_add_extension", cmake)
        self.assertIn("SOURCES canvas_candidate_inspector.c", cmake)

    def test_c_selection_identity_example_documents_snapshot_and_ambiguity_contracts(self) -> None:
        example = ROOT / "examples" / "c" / "selection-identity-inspector"
        readme = (example / "README.md").read_text(encoding="utf-8")
        source = (example / "selection_identity_inspector.c").read_text(encoding="utf-8")
        cmake = (example / "CMakeLists.txt").read_text(encoding="utf-8")
        for phrase in (
            "100 ms",
            "not a stream of",
            "missing or ambiguous",
            "ui_selection_observe",
            "ui_selection_get_item_identity",
            "ui_selection_get_item_bounds",
            "ui_document_get_item_class",
            "full Eeschema sheet-instance KIID path",
            "document-class",
            "root schematic/board document UUID",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, readme + source)
        self.assertIn("kua_add_extension", cmake)
        self.assertIn("SOURCES selection_identity_inspector.c", cmake)
        self.assertNotIn("EDA_ITEM*", source)

    def test_aui_pane_profile_example_is_linked_and_documents_shared_manager_boundaries(self) -> None:
        guide = GUIDE.read_text(encoding="utf-8")
        catalogue = (ROOT / "docs" / "api-capability-catalog.md").read_text(encoding="utf-8")
        example_path = "examples/c/aui-pane-profile/README.md"
        example = ROOT / example_path
        example_readme = example.read_text(encoding="utf-8")
        cmake = (ROOT / "examples" / "c" / "CMakeLists.txt").read_text(encoding="utf-8")

        self.assertIn("../../" + example_path, guide)
        self.assertIn("../" + example_path, catalogue)
        self.assertIn("add_subdirectory(aui-pane-profile)", cmake)
        for phrase in (
            "wxAuiManager",
            "same manager",
            "not a request to restore persisted data",
            "do not persist or replay",
            "detaches the pane before destroying its panel",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase.lower(), (example_readme + guide + catalogue).lower())


    def test_every_capability_parameter_and_return_has_nonempty_documentation(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        tag_pattern = re.compile(
            r"(?m)^\s*\*\s*@(brief|param\s+[A-Za-z_]\w*|return)\b([^\r\n]*)"
        )

        for type_name in CAPABILITY_TABLES:
            body = typedef_struct_body(source, type_name)
            for declaration in FUNCTION_RE.finditer(body):
                field = declaration.group(1)
                comment = preceding_doxygen_comment(body, declaration.start())
                tags = list(tag_pattern.finditer(comment))
                for index, tag in enumerate(tags):
                    tag_name, first_line = tag.groups()
                    if tag_name.startswith("param "):
                        parameter_name = tag_name.split(None, 1)[1]
                        payload = re.sub(
                            rf"^\s*{re.escape(parameter_name)}\b", "", first_line, count=1
                        )
                    else:
                        parameter_name = None
                        payload = first_line

                    end = tags[index + 1].start() if index + 1 < len(tags) else comment.rfind("*/")
                    if end < 0:
                        end = len(comment)
                    continuation = comment[tag.end():end]
                    explanation = (payload + continuation).replace("*/", " ")
                    explanation = re.sub(r"(?m)^\s*\*\s?", " ", explanation)
                    explanation = " ".join(explanation.split())

                    label = f"{tag_name}"
                    with self.subTest(table=type_name, function=field, tag=label):
                        self.assertRegex(
                            explanation,
                            r"[A-Za-z0-9]",
                            f"{type_name}.{field} has an empty @{label} explanation",
                        )


    def test_gal_coordinate_conversions_document_argument_directions_and_flags(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        graphics = typedef_struct_body(source, "KUA_GraphicsApi")
        implementation = (ROOT / "src" / "editor_api.cpp").read_text(encoding="utf-8")
        reference = REFERENCE.read_text(encoding="utf-8")

        operations = (
            (
                "ui_view_to_world",
                [
                    "uint64_t editor_frame",
                    "int32_t absolute",
                    "double screen_x",
                    "double screen_y",
                    "double* world_x",
                    "double* world_y",
                ],
                ("screen_x", "screen_y"),
                ("world_x", "world_y"),
                "ToWorld",
            ),
            (
                "ui_view_to_screen",
                [
                    "uint64_t editor_frame",
                    "int32_t absolute",
                    "double world_x",
                    "double world_y",
                    "double* screen_x",
                    "double* screen_y",
                ],
                ("world_x", "world_y"),
                ("screen_x", "screen_y"),
                "ToScreen",
            ),
        )

        for field, expected_parameters, input_names, output_names, native_transform in operations:
            declaration = next(
                (match for match in FUNCTION_RE.finditer(graphics) if match.group(1) == field),
                None,
            )
            self.assertIsNotNone(declaration, f"Missing graphics operation: {field}")
            actual_parameters = [part.strip() for part in declaration.group(2).split(",")]
            comment = preceding_doxygen_comment(graphics, declaration.start())
            normalized = " ".join(comment.lower().replace("*", " ").split())

            with self.subTest(operation=field):
                self.assertEqual(actual_parameters, expected_parameters)
                self.assertIn("exactly `1` transforms a point", normalized)
                self.assertIn("exactly `0` transforms a direction vector", normalized)
                self.assertIn("other values are rejected", normalized)
                for axis, name in zip(("x", "y"), input_names):
                    self.assertIn(f"@param {name} input {axis} coordinate", normalized)
                for axis, name in zip(("x", "y"), output_names):
                    self.assertIn(
                        f"@param {name} non-null output pointer receiving the transformed {axis} coordinate",
                        normalized,
                    )
                self.assertIn("output pointers are not written on `-1`", normalized)
                self.assertIn("`absolute` outside `0`/`1`", normalized)
                self.assertIn(f"view->{native_transform}(", implementation)
                self.assertIn(f"host->graphics->{field}", reference)

        world_body = implementation.split("int32_t ui_view_to_world(", 1)[1].split(
            "int32_t ui_view_to_screen(", 1
        )[0]
        screen_body = implementation.split("int32_t ui_view_to_screen(", 1)[1].split(
            "int32_t ui_view_get_scale(", 1
        )[0]
        self.assertIn(
            "if (!gui_thread_callbacks_enabled() || !world_x || !world_y || (absolute != 0 && absolute != 1)",
            world_body,
        )
        self.assertLess(world_body.index("*world_x = world.x;"), world_body.index("return 1;"))
        self.assertLess(world_body.index("*world_y = world.y;"), world_body.index("return 1;"))
        self.assertIn(
            "if (!gui_thread_callbacks_enabled() || !screen_x || !screen_y || (absolute != 0 && absolute != 1)",
            screen_body,
        )
        self.assertLess(screen_body.index("*screen_x = screen.x;"), screen_body.index("return 1;"))
        self.assertLess(screen_body.index("*screen_y = screen.y;"), screen_body.index("return 1;"))

        self.assertIn(
            "exactly `1` for a point (translation included) or `0` for a direction vector",
            reference,
        )
        self.assertIn(
            "finite input `screen_x`/`screen_y` canvas pixels to output `world_x`/`world_y`",
            reference,
        )
        self.assertIn(
            "finite input `world_x`/`world_y` coordinates in IU to output `screen_x`/`screen_y`",
            reference,
        )


    def test_graphics_layer_setters_document_native_gal_identifiers(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        graphics = typedef_struct_body(source, "KUA_GraphicsApi")
        implementation = (ROOT / "src" / "editor_api.cpp").read_text(encoding="utf-8")
        reference = REFERENCE.read_text(encoding="utf-8")

        operations = (
            ("ui_view_set_layer_visible", "SetLayerVisible", "visible"),
            ("ui_view_set_layer_display_only", "SetLayerDisplayOnly", "display_only"),
        )
        for field, native_setter, flag in operations:
            declaration = next(
                (match for match in FUNCTION_RE.finditer(graphics) if match.group(1) == field),
                None,
            )
            self.assertIsNotNone(declaration, f"Missing graphics operation: {field}")
            comment = preceding_doxygen_comment(graphics, declaration.start())
            normalized = " ".join(comment.lower().replace("*", " ").split())

            with self.subTest(operation=field):
                self.assertIn("native gal layer id", normalized)
                self.assertIn("kigfx::view", normalized)
                self.assertIn("passed through unchanged", normalized)
                self.assertIn("not an aui docking layer index", normalized)
                self.assertIn("kiCad ignores ids unknown to that view".lower(), normalized)
                self.assertIn(f"when `{flag}` is not `0` or `1`", normalized)
                self.assertIn(f"view->{native_setter}(layer,", implementation)
                self.assertIn("KiCad intentionally ignores unknown layer IDs in this void setter.", implementation)
                index_line = next(line for line in reference.splitlines() if f"host->graphics->{field}" in line)
                self.assertIn("native GAL setter", index_line)
                self.assertIn("unknown GAL layer ID is ignored", index_line)

        self.assertIn("not AUI docking layer indexes", reference)
        self.assertIn(
            "KUA does not export a separate layer-ID enum",
            reference,
        )





    def test_gal_view_snapshots_document_native_units_validation_and_no_write_behavior(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        graphics = typedef_struct_body(source, "KUA_GraphicsApi")
        implementation = (ROOT / "src" / "editor_api.cpp").read_text(encoding="utf-8")
        reference = REFERENCE.read_text(encoding="utf-8")

        expected = {
            "ui_view_get_scale": (
                ("KIGFX::VIEW::GetScale()", "finite positive", "does not change the view",
                 "Required, non-null writable output pointer", "no output is written when validation fails",
                 "GUI thread", "never returns 0"),
                ("const double value = view->GetScale();", "value <= 0.0", "*scale = value;"),
                "positive finite value returned by",
            ),
            "ui_view_get_center": (
                ("KIGFX::VIEW::GetCenter()", "world-space", "internal units (IU)",
                 "output pointers", "distinct", "both finite", "Neither output is written on failure"),
                ("center_x == center_y", "view->GetCenter()", "std::isfinite(center.x)",
                 "std::isfinite(center.y)", "*center_x = center.x;", "*center_y = center.y;"),
                "world-space X/Y coordinates in IU",
            ),
            "ui_view_get_screen_pixel_size": (
                ("KIGFX::VIEW::GetScreenPixelSize()", "screen pixels", "Zero is a valid dimension",
                 "distinct", "non-negative dimensions", "Neither output is written on failure"),
                ("width == height", "view->GetScreenPixelSize()", "size.x < 0",
                 "*width = size.x;", "*height = size.y;"),
                "integer canvas width/height in screen pixels",
            ),
            "ui_view_get_viewport": (
                ("KIGFX::VIEW::GetViewport()", "left, top, right and bottom", "world-space internal units (IU)",
                 "distinct from all other output pointers", "right >= left", "bottom >= top", "No output is written on",
                 "failure"),
                ("left == top", "view->GetViewport()", "r < l", "b < t",
                 "*left = l;", "*top = t;", "*right = r;", "*bottom = b;"),
                "left/top/right/bottom bounds",
            ),
            "ui_view_refresh": (
                ("EDA_DRAW_PANEL_GAL::Refresh(false)", "requests a canvas repaint",
                 "without asking wxWidgets to erase the background", "does not change view",
                 "GUI thread", "never returns 0"),
                ("canvas->Refresh(false);", "return 1;"),
                "EDA_DRAW_PANEL_GAL::Refresh(false)",
            ),
        }

        for field, (doc_phrases, source_phrases, reference_phrase) in expected.items():
            declaration = next(
                (match for match in FUNCTION_RE.finditer(graphics) if match.group(1) == field),
                None,
            )
            self.assertIsNotNone(declaration, f"Missing graphics operation: {field}")
            comment = preceding_doxygen_comment(graphics, declaration.start())
            normalized = " ".join(comment.replace("*", " ").split())
            reference_line = next(
                line for line in reference.splitlines() if f"host->graphics->{field}" in line
            )

            with self.subTest(operation=field):
                for phrase in doc_phrases:
                    self.assertIn(phrase, normalized)
                for phrase in source_phrases:
                    self.assertIn(phrase, implementation)
                self.assertIn(reference_phrase, reference_line)

        # The shared resolver verifies that the view belongs to the canvas
        # resolved from the same live editor-frame handle.
        self.assertIn("resolve_editor_frame_access(editor_frame_handle, &access)", implementation)
        self.assertIn("native_canvas->GetView() != native_view", implementation)

if __name__ == "__main__":
    unittest.main()

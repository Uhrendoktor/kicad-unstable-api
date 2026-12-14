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


class ApiDocumentationTests(unittest.TestCase):
    def test_reference_covers_every_host_function_exactly_once(self) -> None:
        functions = host_api_function_names()
        reference = REFERENCE.read_text(encoding="utf-8")
        function_index = reference.split("## Function index", 1)[1].split("## Structs and enums", 1)[0]
        documented = re.findall(r"`host->([A-Za-z_]\w*)`", function_index)

        self.assertEqual(len(functions), 184)
        self.assertEqual(len(documented), len(set(documented)))
        self.assertEqual(set(documented), set(functions))
        self.assertNotIn("${", reference, "Unresolved documentation template placeholder")

    def test_documented_host_function_counts_match_the_header(self) -> None:
        count = len(host_api_function_names())
        reference = REFERENCE.read_text(encoding="utf-8")
        guide = GUIDE.read_text(encoding="utf-8")

        self.assertIn(f"**Current surface:** {count} function pointers", reference)
        self.assertIn(f"CTest checks all {count} host members", guide)
    def test_every_host_function_has_a_complete_doxygen_contract(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        start = source.index("typedef struct KUA_HostApi")
        end = source.index("} KUA_HostApi;", start)
        block = source[start:end]
        declarations = list(
            re.finditer(
                r"(?m)^([ \t]*)(?:uint64_t|int32_t|void)\s*"
                r"\(\s*\*(\w+)\s*\)\s*\(([\s\S]*?)\)\s*;",
                block,
            )
        )
        self.assertEqual(len(declarations), 184)

        for declaration in declarations:
            function_name = declaration.group(2)
            comment = preceding_doxygen_comment(block, declaration.start())
            with self.subTest(function=function_name):
                self.assertIn("@brief", comment)
                self.assertIn("@return", comment)
                self.assertEqual(
                    re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
                    callback_parameter_names(declaration.group(3)),
                )



    def test_menu_popup_documents_native_ownership_and_nested_loop(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]
        declaration = re.search(r"(?m)^[ \t]*int32_t\s*\(\s*\*ui_menu_popup\s*\)", host)
        self.assertIsNotNone(declaration)
        comment = preceding_doxygen_comment(host, declaration.start())
        for phrase in ("KUA-owned detached", "nested GUI event loop", "client coordinates",
                       "same editor frame", "menu remains KUA-owned"):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, comment)

    def test_canvas_input_documents_coordinates_and_pass_through(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        self.assertIn("typedef struct KUA_UiCanvasInputEvent", source)
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]
        declaration = re.search(
            r"(?m)^[ \t]*uint64_t\s*\(\s*\*ui_canvas_input_subscribe\s*\)", host
        )
        self.assertIsNotNone(declaration)
        comment = preceding_doxygen_comment(host, declaration.start())
        normalized = " ".join(comment.replace("*", " ").split())
        for phrase in ("GAL canvas", "screen pixels", "world-space IU",
                       "normal event handling", "editor frame/canvas is destroyed"):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, normalized)

        self.assertRegex(comment, r"Return\s+\*?\s*exactly 1 to consume")

    def test_function_return_contracts_are_not_misleading(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        self.assertNotIn("* * @", source)
        start = source.index("typedef struct KUA_HostApi")
        end = source.index("} KUA_HostApi;", start)
        block = source[start:end]
        self.assertNotIn(
            "1 on success; 0 when the underlying native operation declines or reports a type mismatch",
            block,
        )
        self.assertNotIn("See the function reference for operation-specific cases.", block)
        declaration = re.search(r"(?m)^[ \t]*int32_t\s*\(\s*\*ui_menu_bar_replace\)", block)
        self.assertIsNotNone(declaration)
        comment = preceding_doxygen_comment(block, declaration.start())
        normalized = re.sub(r"\s+", " ", re.sub(r"\n\s*\*\s*", " ", comment))
        self.assertIn("@return 1 on success", normalized)
        self.assertIn("-1 for invalid handles, index, output pointer or calling thread", normalized)
        brief = re.search(r"@brief\s+([\s\S]*?)(?=\n\s*\* @|\*/)", comment).group(1).strip()
        result = re.search(r"@return\s+([\s\S]*?)(?=\n\s*\* @|\*/)", comment).group(1).strip()
        self.assertNotEqual(brief, result)


    def test_per_function_return_map_covers_all_explicit_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        reference = REFERENCE.read_text(encoding="utf-8")
        section = reference.split("## Per-function return contracts", 1)[1].split(
            "\n## Function index", 1
        )[0]
        members = re.findall(r"(?m)^\| `host->([A-Za-z_]\w*)` \|", section)
        reference_contracts = {}
        for line in section.splitlines():
            if not line.startswith("| `host->"):
                continue
            cells = [cell.strip() for cell in line.strip("|").split("|")]
            reference_contracts[cells[0].strip("`").removeprefix("host->")] = cells[-1]
        self.assertEqual(set(members), set(reference_contracts))
        self.assertEqual(len(members), 136)
        self.assertEqual(len(set(members)), 136)
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]
        for name in members:
            with self.subTest(member=name):
                declaration = re.search(
                    r"(?m)^[ \t]*(?:uint64_t|int32_t|void)\s*\(\s*\*"
                    + re.escape(name) + r"\s*\)",
                    host,
                )
                self.assertIsNotNone(declaration)
                comment = preceding_doxygen_comment(host, declaration.start())
                self.assertIn("@return", comment)
                self.assertNotIn("Operation-specific result", comment)
                return_match = re.search(
                    r"@return\s+([\s\S]*?)(?=\n\s*\* @|\n\s*\*/)", comment
                )
                self.assertIsNotNone(return_match)
                normalize = lambda value: re.sub(
                    r"\s+", " ", re.sub(r"(?m)^\s*\* ?", " ", value)
                ).strip().replace("`", "")
                header_return = normalize(return_match.group(1))
                reference_return = normalize(reference_contracts[name])
                self.assertTrue(
                    reference_return.startswith(header_return),
                    f"Reference return contract for {name} must preserve the header contract; "
                    f"header={header_return!r}, reference={reference_return!r}",
                )

    def test_host_function_briefs_and_return_contracts_are_distinct(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]
        comments = re.findall(r"/\*\*[\s\S]*?\*/", host)
        normalize = lambda value: re.sub(r"\s+", " ", re.sub(r"\n\s*\*\s*", " ", value)).strip()
        for comment in comments:
            brief = re.search(r"@brief\s+([\s\S]*?)(?=\n\s*\* @|\*/)", comment)
            result = re.search(r"@return\s+([\s\S]*?)(?=\n\s*\* @|\*/)", comment)
            if brief and result:
                with self.subTest(brief=normalize(brief.group(1))):
                    self.assertNotEqual(normalize(brief.group(1)), normalize(result.group(1)))


    def test_parameter_docs_match_array_numeric_and_callback_lifetimes(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]

        def parameter_doc(function: str, parameter: str) -> str:
            declaration = re.search(
                r"(?m)^[ \t]*(?:uint64_t|int32_t|void)\s*\(\s*\*" + re.escape(function) + r"\s*\)",
                host,
            )
            self.assertIsNotNone(declaration, function)
            comment = preceding_doxygen_comment(host, declaration.start())
            match = re.search(
                r"@param\s+" + re.escape(parameter) +
                r"\s+([\s\S]*?)(?=\n\s*\* @|\n\s*\*/)",
                comment,
            )
            self.assertIsNotNone(match, f"{function}.{parameter}")
            description = re.sub(r"\n\s*\*\s?", " ", match.group(1))
            return re.sub(r"\s+", " ", description).strip().replace("`", "")

        for function in ("ui_window_get_children", "ui_window_get_top_level_windows"):
            with self.subTest(array_capacity=function):
                description = parameter_doc(function, "capacity")
                self.assertIn("element count", description)
                self.assertIn("not a byte count", description)

        typed_values = {
            "ui_property_grid_append_bool": ("value", "Boolean property value", "zero means false"),
            "ui_property_grid_append_int": ("value", "Signed 64-bit integer", "native long range"),
            "ui_property_grid_append_float": ("value", "Floating-point property value", "must be finite"),
            "ui_property_grid_get_bool": ("value", "Required output pointer", "0 or 1"),
            "ui_property_grid_get_int": ("value", "Required output pointer", "int64_t"),
            "ui_property_grid_get_float": ("value", "Required output pointer", "double"),
        }
        for function, (parameter, first, second) in typed_values.items():
            with self.subTest(typed_value=function):
                description = parameter_doc(function, parameter)
                self.assertIn(first, description)
                self.assertIn(second, description)
                self.assertNotIn("UTF-8 text", description)

        sizer_parameters = {
            ("ui_sizer_create", "kind"): ("KUA_UI_SIZER_BOX", "KUA_UI_SIZER_FLEX_GRID"),
            ("ui_sizer_create", "orientation"): ("wxHORIZONTAL", "wxVERTICAL"),
            ("ui_sizer_create", "rows"): ("fixed row count", "At least one of rows or cols must be positive"),
            ("ui_sizer_create", "cols"): ("fixed column count", "At least one of rows or cols must be positive"),
            ("ui_sizer_create", "vgap"): ("vertical gap", "ignored for a box sizer"),
            ("ui_sizer_create", "hgap"): ("horizontal gap", "ignored for a box sizer"),
            ("ui_sizer_add", "proportion"): ("Non-negative", "Negative values are rejected"),
            ("ui_sizer_add", "flags"): ("Native wxSizer item flags", "passed unchanged to wxSizer", "Use values matching the wxWidgets build bundled with KiCad"),
            ("ui_sizer_add", "border"): ("Non-negative border width in pixels", "negative values are rejected"),
        }
        for (function, parameter), phrases in sizer_parameters.items():
            with self.subTest(sizer_parameter=f"{function}.{parameter}"):
                description = parameter_doc(function, parameter)
                for phrase in phrases:
                    self.assertIn(phrase, description)

        window_creation = {
            ("ui_window_create", "kind"): ("KUA_UiWindowKind", "KUA_UI_WINDOW_PANEL", "KUA_UI_WINDOW_CHOICE"),
            ("ui_window_create", "id"): ("-1", "wxID_ANY"),
            ("ui_window_create", "text"): ("UTF-8", "does not retain"),
            ("ui_window_create", "style"): ("DIALOG", "FRAME", "NOTEBOOK", "default constructor styles"),
            ("ui_notebook_add_page", "page"): ("same editor frame", "direct child"),
            ("ui_notebook_add_page", "select"): ("zero leaves the current selection unchanged", "nonzero selects"),
            ("ui_notebook_insert_page", "index"): ("inclusive range", "0..page_count"),
            ("ui_notebook_insert_page", "page"): ("same editor frame", "direct child"),
        }
        for (function, parameter), phrases in window_creation.items():
            with self.subTest(window_parameter=f"{function}.{parameter}"):
                description = parameter_doc(function, parameter)
                for phrase in phrases:
                    self.assertIn(phrase, description)

        selection_index = parameter_doc("ui_selection_get_item_identity", "index")
        self.assertIn("current native selection", selection_index)

        queued_context = parameter_doc("post_to_gui", "user_data")
        self.assertIn("until that callback runs", queued_context)
        self.assertIn("no subscription", queued_context)

        for function in (
            "ui_menu_bind",
            "ui_window_observe",
            "ui_property_grid_bind_event",
            "ui_property_grid_bind_changing_event",
            "ui_selection_observe",
        ):
            with self.subTest(callback_context=function):
                description = parameter_doc(function, "user_data")
                self.assertIn("until", description)
                self.assertTrue(
                    "may run more than once" in description or "may occur repeatedly" in description
                    or "callbacks may occur repeatedly" in description
                )

    def test_sizer_creation_documents_all_zero_handle_failure_cases(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]
        declaration = re.search(r"(?m)^[ \t]*uint64_t\s*\(\s*\*ui_sizer_create\s*\)", host)
        self.assertIsNotNone(declaration)
        comment = " ".join(
            line.strip().lstrip("*").strip()
            for line in preceding_doxygen_comment(host, declaration.start()).splitlines()
        )
        self.assertIn("invalid box orientation", comment)
        self.assertIn("both flex-grid dimensions being zero", comment)
        self.assertIn("off the GUI thread", comment)

    def test_sizer_add_return_contract_mentions_negative_layout_values(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]
        declaration = re.search(r"(?m)^[ \t]*int32_t\s*\(\s*\*ui_sizer_add\s*\)", host)
        self.assertIsNotNone(declaration)
        comment = preceding_doxygen_comment(host, declaration.start())
        self.assertIn("negative", comment.lower())
        self.assertIn("proportion", comment)
        self.assertIn("border", comment)

    def test_selection_observer_is_documented_as_coalesced_and_frame_scoped(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]
        declaration = re.search(
            r"(?m)^[ \t]*uint64_t\s*\(\s*\*ui_selection_observe\s*\)",
            host,
        )
        self.assertIsNotNone(declaration)
        comment = preceding_doxygen_comment(host, declaration.start())
        normalized = re.sub(r"\s+", " ", re.sub(r"(?m)^\s*\* ?"," ", comment))
        for phrase in (
            "coalesced native selection-snapshot changes",
            "100 ms",
            "selected item UUID/pointer identities",
            "primary (last-added) selected item",
            "KUA_UI_SELECTION_CHANGED",
            "never mutates selection",
            "GUI thread",
            "frame close begins",
            "even if the close is later vetoed",
            "frame destruction",
            "unregister itself or other observers",
            "snapshots tokens and rechecks them",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, normalized)

    def test_host_api_abi_version_is_the_first_versioned_field(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        body = typedef_struct_body(source, "KUA_HostApi")
        abi_position = body.index("uint32_t abi_version;")
        size_position = body.index("uint32_t struct_size;")
        self.assertLess(abi_position, size_position)
        self.assertIn("@brief", preceding_doxygen_comment(body, abi_position))
        self.assertIn("ABI version", preceding_doxygen_comment(body, abi_position))
        self.assertIn("host-populated function table", preceding_doxygen_comment(body, size_position))

    def test_public_struct_size_fields_document_their_direction(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        expectations = {
            "KUA_EditorContext": ("host-populated callback context",),
            "KUA_AuiPaneOptions": ("caller-supplied input size", "ui_aui_add_pane"),
            "KUA_AuiPaneState": ("caller-supplied output capacity", "ui_aui_get_pane_state"),
            "KUA_AuiPaneDetails": ("caller-supplied output capacity", "original prefix"),
            "KUA_HostApi": ("host-populated function table", "appended function pointers"),
            "KUA_ExtensionApi": ("KUA_ExtensionApi descriptor", "sizeof(KUA_ExtensionApi)"),
        }
        for type_name, phrases in expectations.items():
            body = typedef_struct_body(source, type_name)
            position = body.index("uint32_t struct_size;")
            comment = preceding_doxygen_comment(body, position)
            normalized = re.sub(r"\s+", " ", re.sub(r"\n\s*\*\s*", " ", comment)).lower()
            with self.subTest(struct=type_name):
                for phrase in phrases:
                    self.assertIn(phrase.lower(), normalized)

    def test_host_table_documents_shared_thread_and_handle_contract_once(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        position = source.index("typedef struct KUA_HostApi")
        comment = preceding_doxygen_comment(source, position)
        for phrase in ("process-lifetime", "append-only", "GUI-thread-only", "log", "post_to_gui", "opaque"):
            with self.subTest(contract=phrase):
                self.assertIn(phrase, comment)

    def test_function_comments_do_not_repeat_generic_binding_boilerplate(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        self.assertNotIn(
            "The operation runs through the host's native KiCad/wxWidgets binding.",
            source,
        )
        self.assertNotIn("@details Use when the extension needs", source)

    def test_extension_lifecycle_callback_fields_are_documented(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        body = typedef_struct_body(source, "KUA_ExtensionApi")
        declarations = list(
            re.finditer(
                r"(?m)^([ \t]*)(?:uint64_t|int32_t|void)\s*"
                r"\(\s*\*(\w+)\s*\)\s*\(([\s\S]*?)\)\s*;",
                body,
            )
        )
        self.assertEqual(
            {item.group(2) for item in declarations},
            {"initialize", "on_editor_window_created", "on_editor_reset", "shutdown"},
        )
        for declaration in declarations:
            comment = preceding_doxygen_comment(body, declaration.start())
            with self.subTest(callback=declaration.group(2)):
                self.assertIn("@brief", comment)
                self.assertIn("@details", comment)
                self.assertEqual(
                    re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
                    callback_parameter_names(declaration.group(3)),
                )

    def test_every_simple_public_struct_field_has_a_comment(self) -> None:
        structure_names = (
            "KUA_EditorContext",
            "KUA_AuiPaneOptions",
            "KUA_AuiPaneState",
            "KUA_AuiPaneDetails",
            "KUA_HostApi",
            "KUA_ExtensionApi",
        )
        source = HEADER.read_text(encoding="utf-8")
        for type_name in structure_names:
            body = typedef_struct_body(source, type_name)
            # Blank comments without changing offsets so comment contents cannot
            # be mistaken for declarations (for example words ending in NUL;).
            declarations_only = re.sub(
                r"/\*[\s\S]*?\*/",
                lambda match: " " * len(match.group(0)),
                body,
            )
            declarations_only = re.sub(
                r"//[^\n]*",
                lambda match: " " * len(match.group(0)),
                declarations_only,
            )
            for match in re.finditer(r"(?m)^([ \t]*)([^/\n][^;\n]*;)\s*$", declarations_only):
                declaration = match.group(2).strip()
                if "(*" in declaration:
                    continue
                field_match = re.search(r"([A-Za-z_]\w*)\s*;$", declaration)
                if field_match is None:
                    continue
                field_name = field_match.group(1)
                comment = preceding_doxygen_comment(body, match.start())
                with self.subTest(struct=type_name, field=field_name):
                    self.assertIn("@brief", comment)

    def test_public_enum_types_have_type_documentation(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        enum_types = (
            "KUA_EditorKind",
            "KUA_UiPropertyGridEventKind",
            "KUA_ExtensionServiceEventKind",
            "KUA_UiWindowKind",
            "KUA_UiWindowEventKind",
            "KUA_UiCanvasInputEventKind",
            "KUA_UiCanvasInputModifier",
            "KUA_UiCanvasInputButton",
            "KUA_UiSelectionEventKind",
            "KUA_UiSizerKind",
            "KUA_UiMenuItemKind",
            "KUA_AuiDirection",
            "KUA_AuiPanePreset",
            "KUA_AuiInsertLevel",
        )
        for enum_type in enum_types:
            declaration = f"typedef enum {enum_type}"
            index = source.index(declaration)
            with self.subTest(enum_type=enum_type):
                comment = preceding_doxygen_comment(source, index)
                self.assertIn("@brief", comment)

        # The C header may be formatted with or without indentation; match the
        # declaration token rather than relying on an exact whitespace layout.
        # The anonymous flag enum must also explain how its bit values are used.
        preset_start = source.index("typedef enum KUA_AuiPanePreset")
        flags_match = re.search(r"\benum\s*\{", source[preset_start:])
        self.assertIsNotNone(flags_match)
        flags_enum = preset_start + flags_match.start()
        self.assertIn("@brief", preceding_doxygen_comment(source, flags_enum))

    def test_public_structs_and_callback_typedefs_have_type_documentation(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        type_declarations = (
            "typedef struct KUA_EditorContext",
            "typedef struct KUA_AuiPaneOptions",
            "typedef struct KUA_AuiPaneState",
            "typedef struct KUA_AuiPaneDetails",
            "typedef struct KUA_HostApi",
            "typedef struct KUA_ExtensionApi",
            "typedef void (*KUA_GuiCallback)",
            "typedef void (*KUA_ExtensionServiceAvailabilityCallback)",
            "typedef void (*KUA_UiWindowEventCallback)",
            "typedef void (*KUA_UiPropertyGridEventCallback)",
            "typedef int32_t (*KUA_UiPropertyGridChangingCallback)",
            "typedef const KUA_ExtensionApi* (*KUA_GetExtensionApi)",
        )
        for declaration in type_declarations:
            index = source.index(declaration)
            with self.subTest(declaration=declaration):
                comment = preceding_doxygen_comment(source, index)
                self.assertIn("@brief", comment)
                self.assertIn("@details", comment)

    def test_every_named_enum_value_has_a_comment(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        values = list(re.finditer(r"(?m)^([ \t]*)(KUA_[A-Z0-9_]+)\s*=", source))
        self.assertGreaterEqual(len(values), 60)
        for value in values:
            comment = preceding_doxygen_comment(source, value.start())
            with self.subTest(value=value.group(2)):
                self.assertIn("@brief", comment)

    def test_public_abi_constants_have_comments(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        for declaration in (
            "#define KUA_EXTENSION_ABI_V1",
            "#if defined(_WIN32)",
        ):
            index = source.index(declaration)
            with self.subTest(declaration=declaration):
                self.assertIn("@brief", preceding_doxygen_comment(source, index))

    def test_developer_guide_documents_core_abi_contracts(self) -> None:
        guide = GUIDE.read_text(encoding="utf-8")
        for contract in (
            "KUA_EXTENSION_ABI_V1",
            "KUA_GetExtension",
            "KUA_EditorContext",
            "post_to_gui",
            "GUI-thread-only",
            "callback-scoped",
            "entry point; an exception is logged",
            "shutdown",
            "opaque",
            "struct_size",
        ):
            with self.subTest(contract=contract):
                self.assertIn(contract, guide)


    def test_developer_guide_documents_native_properties_notebook_contract(self) -> None:
        guide = GUIDE.read_text(encoding="utf-8")
        for contract in (
            "DIALOG_SYMBOL_PROPERTIES_BASE",
            "DIALOG_FOOTPRINT_PROPERTIES_BASE",
            "ui_window_observe",
            "KUA_UI_WINDOW_SHOWN",
            "ui_window_get_children",
            "ui_window_get_class_name",
            "ui_notebook_get_page_text",
            "ui_window_create",
            "ui_notebook_add_page",
            "ui_notebook_insert_page",
            "callback-scoped",
            "GUI thread",
            "TransferDataFromWindow",
            "The plugin must own",
            "validation",
            "persistence",
            "Cancel",
            "automatic persistence",
        ):
            with self.subTest(contract=contract):
                self.assertIn(contract, guide)

    def test_extension_service_registry_contract_is_documented(self) -> None:
        functions = (
            "service_register",
            "service_unregister",
            "service_find",
            "service_observe",
            "service_unobserve",
        )
        source = HEADER.read_text(encoding="utf-8")
        host = source.split("typedef struct KUA_HostApi", 1)[1].split("} KUA_HostApi;", 1)[0]
        for function in functions:
            declaration = re.search(
                r"(?m)^[ \t]*(?:uint64_t|int32_t)\s*\(\s*\*" + re.escape(function) + r"\s*\)",
                host,
            )
            with self.subTest(function=function):
                self.assertIsNotNone(declaration)
                comment = preceding_doxygen_comment(host, declaration.start())
                self.assertIn("GUI-thread-only", comment)
                self.assertIn("host_context", comment)
                self.assertIn("@par Example", comment)
                self.assertIn("@code{.c}", comment)
                self.assertIn("@endcode", comment)

        self.assertNotIn("Queued notifications not yet dispatched", host)

        guide = GUIDE.read_text(encoding="utf-8")
        for contract in (
            "Extension services",
            "Define the service contract once",
            "Provider: implement, register and withdraw the service",
            "Consumer: observe availability and use the service",
            "Build the provider and consumer as separate modules",
            "kua_add_extension(metrics_provider",
            "kua_add_extension(metrics_consumer",
            "KUA_EXTENSION_SERVICE_AVAILABLE",
            "KUA_EXTENSION_SERVICE_UNAVAILABLE",
            "service_register",
            "service_unregister",
            "service_find",
            "service_observe",
            "service_unobserve",
            "stop_publishing",
            "add_to_observed_total",
            "read_observed_total",
            "read_total_once",
            "borrowed",
            "reentrant",
        ):
            with self.subTest(contract=contract):
                self.assertIn(contract, guide)

        reference = REFERENCE.read_text(encoding="utf-8")
        service_section = reference.split("### Extension service registry operations", 1)[1].split(
            "## Function index", 1
        )[0]
        for function in functions:
            with self.subTest(reference_function=function):
                self.assertIn(f"`host->{function}`", service_section)

    def test_root_readme_links_to_both_api_documents(self) -> None:
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("docs/api/README.md", readme)
        self.assertIn("docs/api/reference.md", readme)


if __name__ == "__main__":
    unittest.main()

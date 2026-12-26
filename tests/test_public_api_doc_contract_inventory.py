"""Declaration-driven public API documentation inventory checks.

Only public declarations and user-facing documentation are inspected. Private
adapter implementation fragments and private C++ layout are deliberately excluded.
"""
from __future__ import annotations

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
REFERENCE = ROOT / "docs" / "api" / "reference.md"
GUIDE = ROOT / "docs" / "api" / "README.md"
CPP_HEADER = ROOT / "include" / "kicad_unstable_api" / "kua.hpp"
PLUGIN_HEADER = ROOT / "include" / "kicad_unstable_api" / "plugin_metadata.h"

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
    r"\(\s*\*(?P<name>[A-Za-z_]\w*)\s*\)\s*\((?P<parameters>[\s\S]*?)\)\s*;"
)
STRUCT_RE = re.compile(
    r"typedef struct (?P<name>[A-Za-z_]\w*)\s*\{(?P<body>[\s\S]*?)\}\s*[A-Za-z_]\w*\s*;"
)
DATA_FIELD_RE = re.compile(
    r"(?m)^[ \t]*(?:const[ \t]+)?[A-Za-z_]\w*(?:[ \t]*\*)?[ \t]+"
    r"(?P<name>[A-Za-z_]\w*)[ \t]*(?:\[[^\]]+\])?[ \t]*;[ \t]*$"
)
NAMED_ENUM_RE = re.compile(
    r"typedef enum (?P<name>[A-Za-z_]\w*)\s*\{(?P<body>[\s\S]*?)\}\s*[A-Za-z_]\w*\s*;"
)
ANONYMOUS_ENUM_RE = re.compile(
    r"(?m)^[ \t]*enum[ \t]*\r?\n?[ \t]*\{(?P<body>[\s\S]*?)\}"
)
ENUM_VALUE_RE = re.compile(
    r"(?m)^[ \t]*(?P<name>KUA_[A-Z0-9_]+)[ \t]*(?:=[^,\n]+)?[ \t]*,?[ \t]*$"
)
CALLBACK_RE = re.compile(
    r"typedef\s+(.+?)\s*\(\s*\*(?P<name>KUA_[A-Za-z0-9_]+)\s*\)\s*"
    r"\((?P<parameters>[\s\S]*?)\)\s*;"
)
TAG_RE = re.compile(r"^@(brief|param|return|example|see|details)\b(.*)$")


def struct_body(source: str, name: str) -> str:
    match = re.search(
        rf"typedef struct {re.escape(name)}\s*\{{(?P<body>.*?)\}}\s*{re.escape(name)}\s*;",
        source,
        re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"Missing public structure: {name}")
    return match.group("body")


def preceding_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def doc_tags(comment: str) -> dict[str, list]:
    result = {"brief": [], "params": [], "return": [], "examples": [], "see": []}
    active: tuple[str, int] | None = None
    for raw in comment.replace("/**", "").replace("*/", "").splitlines():
        line = re.sub(r"^[ \t]*\*[ \t]?", "", raw).strip()
        if not line:
            continue
        match = TAG_RE.match(line)
        if match is None:
            if active is not None:
                bucket, index = active
                if bucket == "params":
                    name, payload = result[bucket][index]
                    result[bucket][index] = (name, f"{payload} {line}".strip())
                else:
                    result[bucket][index] = f"{result[bucket][index]} {line}".strip()
            continue
        tag, rest = match.groups()
        rest = rest.strip()
        if tag == "details":
            active = None
        elif tag == "param":
            param = re.match(r"([A-Za-z_]\w*)\b(.*)", rest)
            result["params"].append((param.group(1), param.group(2).strip()) if param else ("", ""))
            active = ("params", len(result["params"]) - 1)
        elif tag == "brief":
            result["brief"].append(rest)
            active = ("brief", len(result["brief"]) - 1)
        elif tag == "return":
            result["return"].append(rest)
            active = ("return", len(result["return"]) - 1)
        elif tag == "example":
            result["examples"].append(rest)
            active = ("examples", len(result["examples"]) - 1)
        elif tag == "see":
            result["see"].append(rest)
            active = ("see", len(result["see"]) - 1)
    return result


def split_parameters(text: str) -> list[str]:
    if not text.strip() or text.strip() == "void":
        return []
    parts, start, parens, brackets = [], 0, 0, 0
    for i, char in enumerate(text):
        if char == "(":
            parens += 1
        elif char == ")":
            parens -= 1
        elif char == "[":
            brackets += 1
        elif char == "]":
            brackets -= 1
        elif char == "," and parens == 0 and brackets == 0:
            parts.append(text[start:i].strip())
            start = i + 1
    parts.append(text[start:].strip())
    return parts


def parameter_name(text: str) -> str:
    pointer = re.search(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)", text)
    if pointer:
        return pointer.group(1)
    match = re.search(r"([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*$", text.strip())
    if not match:
        raise AssertionError(f"Cannot identify parameter name: {text!r}")
    return match.group(1)


def example_paths(tags: dict[str, list]) -> list[str]:
    found = []
    for value in tags["examples"] + tags["see"]:
        match = re.search(r"(examples/[A-Za-z0-9_./-]+)", value)
        if match:
            found.append(match.group(1).rstrip(".,;"))
    return found


def assert_callable_docs(case, comment: str, parameters: list[str], label: str) -> None:
    tags = doc_tags(comment)
    case.assertTrue(any(x.strip() for x in tags["brief"]), f"{label}: missing @brief")
    case.assertEqual([x[0] for x in tags["params"]], parameters, f"{label}: @param names/order mismatch")
    case.assertTrue(all(name and text.strip() for name, text in tags["params"]), f"{label}: empty @param")
    case.assertTrue(any(x.strip() for x in tags["return"]), f"{label}: missing @return")
    links = [x for x in tags["examples"] + tags["see"] if x.strip()]
    case.assertTrue(links, f"{label}: missing @example/@see")
    for path in example_paths(tags):
        case.assertTrue((ROOT / path).is_file(), f"{label}: missing example {path}")


def operations(header: str) -> dict[str, tuple[str, list[str], str]]:
    result = {}
    for type_name, table in CAPABILITY_TABLES.items():
        body = struct_body(header, type_name)
        for match in FUNCTION_RE.finditer(body):
            name = match.group("name")
            if name in result:
                raise AssertionError(f"Duplicate capability operation: {name}")
            params = [parameter_name(x) for x in split_parameters(match.group("parameters"))]
            result[name] = (table, params, preceding_comment(body, match.start()))
    return result


class PublicApiDocumentationInventoryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.header = HEADER.read_text(encoding="utf-8")
        cls.reference = REFERENCE.read_text(encoding="utf-8")
        cls.guide = GUIDE.read_text(encoding="utf-8")
        cls.ops = operations(cls.header)

    def test_function_index_and_surface_counts_match_public_capability_tables(self) -> None:
        self.assertGreater(len(self.ops), 0)
        index = self.reference.split("## Function index", 1)[1].split("## Structs and enums", 1)[0]
        pairs = re.findall(r"\x60host->([A-Za-z_]\w*)->([A-Za-z_]\w*)\x60", index)
        expected = {(table, name) for name, (table, _params, _comment) in self.ops.items()}
        self.assertEqual(len(pairs), len(set(pairs)), "Duplicate function-index entry")
        self.assertEqual(set(pairs), expected, "Function index does not match public capability tables")
        ref_count = re.search(r"\*\*Current surface:\*\*\s+(\d+) capability operations", self.reference)
        guide_count = re.search(r"documentation inventory covers (\d+) capability operations", self.guide, re.IGNORECASE)
        self.assertIsNotNone(ref_count)
        self.assertIsNotNone(guide_count)
        self.assertEqual(ref_count.group(1), str(len(self.ops)))
        self.assertEqual(guide_count.group(1), str(len(self.ops)))
        self.assertNotIn("$" + "{", self.reference)

    def test_every_operation_has_complete_parameter_return_and_example_documentation(self) -> None:
        for name, (_table, params, comment) in self.ops.items():
            with self.subTest(operation=name):
                assert_callable_docs(self, comment, params, name)

    def test_public_struct_fields_and_enum_values_have_brief_documentation(self) -> None:
        structs = list(STRUCT_RE.finditer(self.header))
        self.assertGreater(len(structs), 0)
        fields = 0
        for item in structs:
            name = item.group("name")
            self.assertTrue(any(x.strip() for x in doc_tags(preceding_comment(self.header, item.start()))["brief"]), name)
            body = item.group("body")
            offset = item.start("body")
            for field in DATA_FIELD_RE.finditer(body):
                fields += 1
                tags = doc_tags(preceding_comment(self.header, offset + field.start()))
                with self.subTest(field=f"{name}.{field.group('name')}"):
                    self.assertTrue(any(x.strip() for x in tags["brief"]))
        self.assertGreater(fields, 0)

        enums = list(NAMED_ENUM_RE.finditer(self.header))
        self.assertGreater(len(enums), 0)
        for enum in enums:
            name, body = enum.group("name", "body")
            self.assertTrue(any(x.strip() for x in doc_tags(preceding_comment(self.header, enum.start()))["brief"]), name)
            offset = enum.start("body")
            for value in ENUM_VALUE_RE.finditer(body):
                tags = doc_tags(preceding_comment(self.header, offset + value.start()))
                with self.subTest(enum_value=f"{name}.{value.group('name')}"):
                    self.assertTrue(any(x.strip() for x in tags["brief"]))

        for index, enum in enumerate(ANONYMOUS_ENUM_RE.finditer(self.header), start=1):
            self.assertTrue(any(x.strip() for x in doc_tags(preceding_comment(self.header, enum.start()))["brief"]), index)
            body, offset = enum.group("body"), enum.start("body")
            for value in ENUM_VALUE_RE.finditer(body):
                self.assertTrue(
                    any(x.strip() for x in doc_tags(preceding_comment(self.header, offset + value.start()))["brief"])
                )

    def test_callback_typedefs_and_extension_lifecycle_fields_have_complete_contracts(self) -> None:
        callbacks = list(CALLBACK_RE.finditer(self.header))
        self.assertGreater(len(callbacks), 0)
        for item in callbacks:
            name = item.group("name")
            params = [parameter_name(x) for x in split_parameters(item.group("parameters"))]
            with self.subTest(callback=name):
                assert_callable_docs(self, preceding_comment(self.header, item.start()), params, name)

        lifecycle = struct_body(self.header, "KUA_ExtensionApi")
        members = list(FUNCTION_RE.finditer(lifecycle))
        self.assertGreater(len(members), 0)
        for item in members:
            name = item.group("name")
            params = [parameter_name(x) for x in split_parameters(item.group("parameters"))]
            with self.subTest(lifecycle=name):
                assert_callable_docs(self, preceding_comment(lifecycle, item.start()), params, f"KUA_ExtensionApi.{name}")

    def test_public_abi_macros_have_brief_documentation(self) -> None:
        abi = re.search(r"(?m)^#define KUA_EXTENSION_ABI_V1\b", self.header)
        self.assertIsNotNone(abi)
        self.assertTrue(any(x.strip() for x in doc_tags(preceding_comment(self.header, abi.start()))["brief"]))
        export = re.search(
            r"/\*\*[\s\S]*?@brief[\s\S]*?\*/\s*#if defined\(_WIN32\)\s*#\s*define KUA_EXTENSION_EXPORT",
            self.header,
        )
        self.assertIsNotNone(export)

    def test_operation_specific_boolean_return_and_gal_contracts_are_explicit(self) -> None:
        def comment(name: str) -> str:
            self.assertIn(name, self.ops)
            return self.ops[name][2]

        def normalized(name: str) -> str:
            return " ".join(comment(name).replace("`", "").replace("*", " ").lower().split())

        def rows(name: str) -> str:
            return "\n".join(line for line in self.reference.splitlines() if "host->" in line and f"->{name}" in line).lower()

        boolean_contracts = {
            "ui_window_show": ("show", "zero hides the window", "any nonzero value shows it"),
            "ui_check_box_set_value": ("checked", "zero clears the checked state", "any nonzero value sets it checked"),
            "ui_window_enable": ("enabled", "zero disables the window", "any nonzero value enables it"),
            "ui_menu_enable": ("enabled", "zero disables the menu item", "any nonzero value enables it"),
            "ui_menu_check": ("checked", "zero clears the menu item's checked state", "any nonzero value sets it checked"),
            "ui_aui_pane_show": ("shown", "zero hides the pane", "any nonzero value shows it"),
            "ui_aui_load_perspective": ("update", "zero passes false", "any nonzero value passes true"),
        }
        for operation, (param, first, second) in boolean_contracts.items():
            text = normalized(operation)
            names = [name for name, _payload in doc_tags(comment(operation))["params"]]
            self.assertIn(param, names)
            self.assertIn(first, text)
            self.assertIn(second, text)
            ref = rows(operation)
            self.assertTrue(ref)
            self.assertIn("== 0", ref)
            self.assertIn("nonzero", ref)
        self.assertIn("ui_aui_update", rows("ui_aui_pane_show"))

        selection = normalized("ui_selection_get_count")
        self.assertIn("number of items in the active native selection", selection)
        self.assertIn("zero when the selection is empty", selection)
        self.assertIn("does not expose an item index", selection)
        menu_count = normalized("ui_menu_get_item_count")
        self.assertIn("number of menu items", menu_count)
        self.assertIn("including separators", menu_count)
        self.assertIn("returns -1 for an invalid", menu_count)
        board_count = normalized("ui_board_get_item_counts")
        self.assertIn("pairwise distinct", board_count)
        self.assertIn("all outputs remain unchanged on failure", board_count)

        world = normalized("ui_view_to_world")
        screen = normalized("ui_view_to_screen")
        for value in ("screen pixels", "world-space internal units", "exactly 1 transforms a point",
                      "exactly 0 transforms a direction vector", "output pointers are not written"):
            self.assertIn(value, world)
        for value in ("world-space internal units", "canvas screen pixels", "exactly 1 transforms a point",
                      "exactly 0 transforms a direction vector", "output pointers are not written"):
            self.assertIn(value, screen)
        for operation in ("ui_view_set_layer_visible", "ui_view_set_layer_display_only"):
            self.assertIn("native gal layer id", normalized(operation))
            self.assertIn("not an aui docking layer index", normalized(operation))

        snapshots = {
            "ui_view_get_scale": ("getscale", "finite positive scale factor"),
            "ui_view_get_center": ("getcenter", "world-space internal units (iu)"),
            "ui_view_get_screen_pixel_size": ("getscreenpixelsize", "screen pixels"),
            "ui_view_get_viewport": ("getviewport", "right >= left", "bottom >= top", "no output is written on failure"),
            "ui_view_refresh": ("refresh(false)", "does not change view scale/center", "selection or undo history"),
        }
        for operation, phrases in snapshots.items():
            text = normalized(operation)
            with self.subTest(view_operation=operation):
                for phrase in phrases:
                    self.assertIn(phrase, text)


class CppSdkAndPluginMetadataDocumentationTests(unittest.TestCase):
    def test_cpp_sdk_declarations_link_to_the_buildable_example(self) -> None:
        source = CPP_HEADER.read_text(encoding="utf-8")
        declarations = {
            "borrowed_wx_window": (r"^[ \t]*class borrowed_wx_window final\b", [], False),
            "constructor": (r"^[ \t]*borrowed_wx_window\(", ["host", "window_handle"], False),
            "get": (r"^[ \t]*\[\[nodiscard\]\]\s+wxWindow\*\s+get\(", [], True),
            "handle": (r"^[ \t]*\[\[nodiscard\]\]\s+std::uint64_t\s+handle\(", [], True),
            "operator bool": (r"^[ \t]*\[\[nodiscard\]\]\s+explicit\s+operator\s+bool\(", [], True),
            "editor_window": (r"^\[\[nodiscard\]\]\s+inline\s+borrowed_wx_window\s+editor_window\(", ["host", "context"], True),
        }
        for name, (pattern, expected, has_return) in declarations.items():
            match = re.search(pattern, source, re.MULTILINE)
            self.assertIsNotNone(match, f"Missing C++ SDK declaration: {name}")
            tags = doc_tags(preceding_comment(source, match.start()))
            with self.subTest(declaration=name):
                self.assertTrue(any(x.strip() for x in tags["brief"]))
                self.assertEqual([x[0] for x in tags["params"]], expected)
                links = " ".join(tags["examples"] + tags["see"])
                self.assertIn("examples/cpp/wx_panel_extension.cpp", links)
                if has_return:
                    self.assertTrue(any(x.strip() for x in tags["return"]))
        self.assertTrue((ROOT / "examples/cpp/wx_panel_extension.cpp").is_file())
        self.assertTrue((ROOT / "tests/native/test_kua_cpp_sdk.cpp").is_file())
        self.assertIn("wx_panel_extension.cpp", (ROOT / "examples/cpp/CMakeLists.txt").read_text(encoding="utf-8"))

    def test_plugin_registration_macros_document_parameters_and_examples(self) -> None:
        source = PLUGIN_HEADER.read_text(encoding="utf-8")
        macros = {
            "KUA_DEFINE_PLUGIN_WITH_INIT": ["INITIALIZE", "EDITOR_WINDOW_CREATED", "EDITOR_RESET", "SHUTDOWN"],
            "KUA_DEFINE_PLUGIN": ["EDITOR_WINDOW_CREATED", "EDITOR_RESET", "SHUTDOWN"],
        }
        for name, expected in macros.items():
            match = re.search(rf"(?m)^#define {name}\(", source)
            self.assertIsNotNone(match, f"Missing plugin macro: {name}")
            tags = doc_tags(preceding_comment(source, match.start()))
            with self.subTest(macro=name):
                self.assertTrue(any(x.strip() for x in tags["brief"]))
                self.assertEqual([x[0] for x in tags["params"]], expected)
                self.assertTrue(all(x.strip() for _name, x in tags["params"]))
                self.assertTrue(tags["examples"] or tags["see"])
                for path in example_paths(tags):
                    self.assertTrue((ROOT / path).is_file(), f"{name}: missing example {path}")


if __name__ == "__main__":
    unittest.main()

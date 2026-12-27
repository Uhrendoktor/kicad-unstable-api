#!/usr/bin/env python3
"""Generate the embedded KUA pybind11 surface and matching Python stub with litgen."""

from __future__ import annotations

import argparse
import ast
import importlib.metadata
from pathlib import Path
import sys
import textwrap

EXPECTED_LITGEN_VERSION = "0.23.0"
EXPECTED_SRCML_CALLER_VERSION = "0.6.1"


def check_tool_versions() -> None:
    versions = {
        "litgen": importlib.metadata.version("litgen"),
        "srcml-caller": importlib.metadata.version("srcml-caller"),
    }
    expected = {
        "litgen": EXPECTED_LITGEN_VERSION,
        "srcml-caller": EXPECTED_SRCML_CALLER_VERSION,
    }
    mismatches = [
        f"{name}=={versions[name]} (expected {expected[name]})"
        for name in expected
        if versions[name] != expected[name]
    ]
    if mismatches:
        raise RuntimeError("Python SDK generator toolchain mismatch: " + ", ".join(mismatches))


def generate(header: Path) -> tuple[str, str]:
    import litgen

    options = litgen.LitgenOptions()
    # litgen expects namespace components separately; both become roots of m.
    options.namespaces_root = ["kua", "python_sdk"]
    # The native runtime forward declaration is not part of the Python API.
    options.namespace_exclude__regex = r"[Ii]nternal|[Dd]etail|embedded_python"
    options.python_convert_to_snake_case = True
    # The standard replacements miss std-qualified fixed-width typedefs.
    for cpp_type in ("std::int32_t", "std::int64_t", "std::uint32_t", "std::uint64_t"):
        options.type_replacements.add_first_replacement(rf"\b{cpp_type}\b", "int")

    # Normalize Doxygen syntax once, before it reaches both pybind docstrings
    # and Python stubs. These rules are part of the one binding generator.
    # The source header's @file tag belongs to C++ Doxygen only; do not copy it
    # into the generated Python module stub, which Doxygen parses as a separate file.
    options.comments_replacements.add_first_replacement(r"(?m)^\s*@file\s+.*$", "")

    options.comments_replacements.add_first_replacement(r"(?m)^\s*@brief\s*", "")
    options.comments_replacements.add_first_replacement(r"(?m)^\s*@param\s+(\w+)\s*", r"Args: \1 — ")
    options.comments_replacements.add_first_replacement(r"(?m)^\s*@return\s*", "Returns: ")
    options.comments_replacements.add_first_replacement(r"(?m)^\s*@details\s*", "Notes: ")
    options.comments_replacements.add_first_replacement(r"(?m)^\s*@throws\s+([^\s]+)\s*", r"Raises \1: ")
    options.comments_replacements.add_first_replacement(r"(?m)^\s*\*\s?", "")
    options.python_reproduce_cpp_layout = False
    options.python_run_black_formatter = False
    options.member_readonly_by_name__regex = r".*"

    generated = litgen.generate_code_for_file(options, str(header))
    pydef = generated.pydef_code.strip()
    stub_lines = generated.stub_code.strip().splitlines()
    stub = "\n".join(
        line for line in stub_lines if not line.lstrip().startswith(("# #ifndef ", "# #endif"))
    )

    # litgen copies the source file banner into the stub, including a source
    # location marker and the C++ header's file-level synopsis. That banner is
    # not part of the Python API and can contain literal escaped newlines that
    # Doxygen interprets as commands. Remove it, preserving the first class
    # declaration and every generated class/member docstring.
    banner_marker = "<generated_from:kua_python_sdk.hpp>"
    banner_index = stub.find(banner_marker)
    if banner_index >= 0:
        first_class_index = stub.find("class EditorKind", banner_index)
        if first_class_index < 0:
            raise RuntimeError("litgen source banner was found, but the first KUA SDK class was not")
        banner_start = stub.rfind("\n", 0, banner_index) + 1
        stub = stub[:banner_start] + stub[first_class_index:]
    required_cpp = [
        "EditorKind", "WindowHandle", "EditorContext", "SelectionItem", "SelectionItemResult",
        "CoreClient", "EditorClient", "Host", "document_is_modified", "document_path",
        "selection_count", "selection_item_at", "WindowKind", "WindowOperationResult", "WindowCreateResult",
        "WindowClient", "WindowChildrenResult", "create", "show", "destroy", "set_text", "children", "layout", "window",
        "SizerOrientation", "SizerOperationResult", "SizerHandle", "SizerClient", "sizers",
        "create_box", "create_flex_grid", "add_window", "add_sizer", "set_root_sizer",
        "AuiManagerHandle", "AuiManagerResult", "AuiCountResult", "AuiWindowResult", "AuiClient",
        "manager_for", "pane_count", "pane_window", "aui",
        "MenuBarHandle", "MenuHandle", "MenuBarResult", "MenuResult", "MenuCountResult",
        "MenuTextResult", "MenuBoolResult", "MenuClient", "menus", "menu_bar_for",
        "NotebookCountResult", "NotebookPageResult", "NotebookTextResult", "NotebookClient", "notebooks",
        "add_page", "insert_page", "remove_page", "delete_page", "page_count", "set_selection",
        "selection", "page", "page_text", "set_page_text",
        "menu_bar_count", "menu_at", "menu_bar_title", "item_count", "item_label",
        "item_enabled", "item_checked",
        "PropertyOperationResult", "PropertyGridHandle", "PropertyGridResult", "PropertyBoolResult",
        "PropertyIntResult", "PropertyFloatResult", "PropertyTextResult", "PropertyIndexResult",
        "PropertiesClient", "properties", "panel_for", "grid_for", "append_string", "append_bool",
        "append_int", "append_float", "set_string", "get_string", "set_bool", "get_bool", "set_int",
        "get_int", "set_float", "get_float", "remove", "property_index",
        "set_label", "get_label", "set_help", "get_help",
        "set_attribute_string", "get_attribute_string", "set_attribute_bool", "get_attribute_bool",
        "set_attribute_int", "get_attribute_int", "set_attribute_float", "get_attribute_float", "clear_attribute",
    ]
    required_stub = [
        "class EditorKind", "class WindowHandle", "class EditorContext",
        "class SelectionItem", "class SelectionItemResult", "class CoreClient",
        "class EditorClient", "class Host", "def document_is_modified",
        "def document_path", "def selection_count", "def selection_item_at", "class WindowKind", "class WindowOperationResult",
        "class WindowCreateResult", "class WindowChildrenResult", "class WindowClient", "def window", "def layout", "def create", "def show",
        "class SizerOrientation", "class SizerOperationResult", "class SizerHandle", "class SizerClient", "def sizers",
        "def create_box", "def create_flex_grid", "def add_window", "def add_sizer", "def set_root_sizer",
        "def destroy", "def set_text", "def children", "class AuiManagerHandle", "class AuiManagerResult",
        "class AuiCountResult", "class AuiWindowResult", "class AuiClient", "def manager_for",
        "def pane_count", "def pane_window", "def aui",
        "class MenuBarHandle", "class MenuHandle", "class MenuBarResult", "class MenuResult",
        "class MenuCountResult", "class MenuTextResult", "class MenuBoolResult", "class MenuClient",
        "def menus", "def menu_bar_for", "def menu_bar_count", "def menu_at", "def menu_bar_title",
        "def item_count", "def item_label", "def item_enabled", "def item_checked",
        "class NotebookCountResult", "class NotebookPageResult", "class NotebookTextResult",
        "class NotebookClient", "def notebooks", "def add_page", "def insert_page", "def remove_page",
        "def delete_page", "def page_count", "def set_selection", "def selection", "def page",
        "def page_text", "def set_page_text",
        "class PropertyOperationResult", "class PropertyGridHandle", "class PropertyGridResult",
        "class PropertyBoolResult", "class PropertyIntResult", "class PropertyFloatResult",
        "class PropertyTextResult", "class PropertyIndexResult", "class PropertiesClient", "def properties",
        "def panel_for", "def grid_for", "def append_string", "def append_bool", "def append_int", "def append_float",
        "def set_string", "def get_string", "def set_bool", "def get_bool", "def set_int", "def get_int",
        "def set_float", "def get_float", "def remove", "def property_index",
        "def set_label", "def get_label", "def set_help", "def get_help",
        "def set_attribute_string", "def get_attribute_string", "def set_attribute_bool", "def get_attribute_bool",
        "def set_attribute_int", "def get_attribute_int", "def set_attribute_float", "def get_attribute_float", "def clear_attribute",
    ]
    missing_cpp = [token for token in required_cpp if token not in pydef]
    missing_stub = [token for token in required_stub if token not in stub]
    required_docs = [
        "modified state", "UTF-8", "GUI-thread-only", "copied direct-child snapshot", "copied identity",
        "AUI manager", "valid zero pane count", "current zero-based pane index",
        "native menu snapshots", "empty menu bar", "empty menu", "bounded output buffer",
        "native KUA sizer trees", "flexible-grid sizer", "root layout",
        "native wxNotebook", "remove_page", "delete_page", "bounded 512-byte",
        "property label and help", "typed wxVariant attributes",
    ]
    missing_docs = [token for token in required_docs if token not in pydef]
    nested_sdk = 'def_submodule("python_sdk"' in pydef or "class python_sdk" in stub
    invalid_integer_types = [token for token in ("std.int", "std.uint") if token in stub]
    if missing_cpp or missing_stub or missing_docs or nested_sdk or invalid_integer_types:
        generated_submodules = [
            line.strip() for line in pydef.splitlines() if "def_submodule(" in line
        ]
        raise RuntimeError(
            "litgen did not generate the complete documented top-level KUA API surface; "
            f"missing C++ declarations={missing_cpp}, missing Python declarations={missing_stub}, "
            f"missing documentation={missing_docs}, nested_sdk_submodule={nested_sdk}, "
            f"generated_submodules={generated_submodules}, invalid_integer_types={invalid_integer_types}"
        )

    generated_header = (
        "// Generated by tools/generate_python_sdk.py using litgen 0.23.0. DO NOT EDIT.\n"
        "#pragma once\n"
        '#include "kua_python_sdk.hpp"\n'
        "#include <pybind11/embed.h>\n"
        "#include <pybind11/stl.h>\n"
        "#include <memory>\n"
        "#include <string>\n"
        "#include <utility>\n"
        "\n"
        "namespace kua {\n"
        "namespace python_sdk {\n"
        "namespace generated {\n"
        "inline void bind(py::module_& m)\n"
        "{\n"
        + textwrap.indent(pydef, "    ")
        + "\n}\n"
        "} // namespace generated\n"
        "} // namespace python_sdk\n"
        "} // namespace kua\n"
    )
    stub_imports = (
        '"""Public Python API for the embedded KUA module.\n'
        "This stub is generated from the documented C++ SDK façade and parsed\n"
        "directly by the project's Doxygen site generator. Do not edit by hand.\n"
        '"""\n'
        "# Generated by tools/generate_python_sdk.py using litgen 0.23.0. DO NOT EDIT.\n"
        "from __future__ import annotations\n"
        "import enum\n"
        "import typing\n"
        "from typing import Any, Dict, List, Literal, Optional, Tuple, Union\n\n"
    )
    generated_stub = (
        stub_imports
        + stub
        + "\n\n"
        "# Runtime-injected attributes owned independently by each subinterpreter.\n"
        "API_VERSION: int\n"
        "HOST_ABI_VERSION: int\n"
        "host: Host | None\n"
        "current_editor: EditorContext | None\n"
    )
    try:
        ast.parse(generated_stub)
    except SyntaxError as error:
        raise RuntimeError(
            f"litgen produced an invalid Python stub at line {error.lineno}: {error.msg}"
        ) from error

    return generated_header, generated_stub

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--header", required=True, type=Path)
    parser.add_argument("--output-header", required=True, type=Path)
    parser.add_argument("--output-stub", required=True, type=Path)
    args = parser.parse_args()

    try:
        check_tool_versions()
        first = generate(args.header)
        second = generate(args.header)
        if first != second:
            raise RuntimeError("litgen output is not deterministic across consecutive generation passes")
        for path, content in zip((args.output_header, args.output_stub), first):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content, encoding="utf-8", newline="\n")
        print(
            "Generated the KUA Python binding and stub with "
            f"litgen {EXPECTED_LITGEN_VERSION} / srcml-caller {EXPECTED_SRCML_CALLER_VERSION}."
        )
        return 0
    except Exception as error:  # noqa: BLE001 - build tool must emit one actionable failure.
        print(f"KUA Python SDK generation failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

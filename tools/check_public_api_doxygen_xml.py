#!/usr/bin/env python3
"""Validate the public API from generated Doxygen XML, not header source text."""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOXYFILE = ROOT / "Doxyfile"
XML_DIR = ROOT / "build" / "public-api-doxygen" / "xml"
REFERENCE = ROOT / "docs" / "api" / "reference.md"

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

EXPECTED_STRUCTS = 16
EXPECTED_DATA_FIELDS = 94
EXPECTED_NAMED_ENUMS = 16
EXPECTED_ENUM_VALUES = 98

EXAMPLE_RE = re.compile(r"((?:examples|tests/native)/[A-Za-z0-9_./-]+)")
PARAM_NAME_RE = re.compile(r"([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*$")


class ContractError(RuntimeError):
    """Raised when generated public API documentation misses a contract."""


def fail(message: str) -> None:
    raise ContractError(message)


def element_text(element: ET.Element | None) -> str:
    if element is None:
        return ""
    return " ".join(" ".join(element.itertext()).split())


def parse_argsstring(argsstring: str) -> list[str]:
    """Extract names from a Doxygen function argument signature."""
    opening = argsstring.find("(")
    closing = argsstring.rfind(")")
    if opening < 0 or closing <= opening:
        return []
    body = argsstring[opening + 1 : closing].strip()
    if not body or body == "void":
        return []

    declarations: list[str] = []
    start = depth = 0
    for index, char in enumerate(body):
        if char in "([":
            depth += 1
        elif char in ")]":
            depth -= 1
        elif char == "," and depth == 0:
            declarations.append(body[start:index].strip())
            start = index + 1
    declarations.append(body[start:].strip())

    names: list[str] = []
    for declaration in declarations:
        declaration = declaration.split("=", 1)[0].strip()
        match = PARAM_NAME_RE.search(declaration)
        if match is None:
            fail(f"Cannot extract parameter name from Doxygen argsstring fragment: {declaration!r}")
        names.append(match.group(1))
    return names


def documented_params(member: ET.Element) -> tuple[list[str], list[str]]:
    detail = member.find("detaileddescription")
    param_items = detail.findall(".//parameterlist[@kind='param']/parameteritem") if detail is not None else []
    names: list[str] = []
    descriptions: list[str] = []
    for item in param_items:
        name_list = item.find("parameternamelist")
        name_parts = name_list.findall("parametername") if name_list is not None else []
        if not name_parts:
            names.append("")
            descriptions.append("")
            continue
        for name_part in name_parts:
            names.append(element_text(name_part))
        descriptions.append(element_text(item.find("parameterdescription")))
    return names, descriptions


def callable_description(member: ET.Element) -> str:
    return element_text(member.find("briefdescription"))


def member_is_callable(member: ET.Element) -> bool:
    kind = member.get("kind", "")
    argsstring = element_text(member.find("argsstring"))
    return kind in {"function", "slot"} or (
        kind in {"variable", "typedef", "define"} and "(" in argsstring and ")" in argsstring
    )


def validate_callable(member: ET.Element, label: str, *, require_return: bool = True) -> list[str]:
    brief = callable_description(member)
    if not brief:
        fail(f"{label}: missing Doxygen brief description")

    argsstring = element_text(member.find("argsstring"))
    if argsstring:
        actual = parse_argsstring(argsstring)
        documented, descriptions = documented_params(member)
        if documented != actual:
            fail(f"{label}: @param names/order {documented!r} do not match args {actual!r}")
        if len(descriptions) != len(actual) or any(not item for item in descriptions):
            fail(f"{label}: one or more @param descriptions are empty")

    detail = member.find("detaileddescription")
    detail_text = element_text(detail)
    if require_return and member.get("kind") in {"function", "slot", "typedef", "variable"}:
        returns = detail.findall(".//simplesect[@kind='return']") if detail is not None else []
        if not any(element_text(item) for item in returns):
            fail(f"{label}: missing non-empty @return description")

    links = EXAMPLE_RE.findall(detail_text)
    if not links:
        fail(f"{label}: missing @example/@see link to a canonical example")
    for raw_path in links:
        path = raw_path.rstrip(".,;:")
        if not (ROOT / path).is_file():
            fail(f"{label}: documented example does not exist: {path}")
    return links


def compound_map(xml_root: Path) -> dict[str, ET.Element]:
    result: dict[str, ET.Element] = {}
    for path in xml_root.glob("*.xml"):
        if path.name in {"index.xml", "DoxygenLayout.xml"}:
            continue
        try:
            root = ET.parse(path).getroot()
        except ET.ParseError as exc:
            fail(f"Invalid Doxygen XML {path}: {exc}")
        for compound in root.findall(".//compounddef"):
            name = element_text(compound.find("compoundname"))
            if name:
                result[name] = compound
    return result


def all_members(compound: ET.Element) -> list[ET.Element]:
    return compound.findall(".//memberdef")


def validate_api_tables(compounds: dict[str, ET.Element]) -> dict[str, set[str]]:
    expected_index: dict[str, set[str]] = {}
    total = 0
    for compound_name, table_name in CAPABILITY_TABLES.items():
        compound = compounds.get(compound_name)
        if compound is None:
            fail(f"Missing Doxygen compound for public capability table {compound_name}")
        operations = [
            member
            for member in all_members(compound)
            if member.get("kind") == "variable" and element_text(member.find("argsstring"))
        ]
        names = {element_text(member.find("name")) for member in operations}
        names.discard("")
        if not operations:
            fail(f"{compound_name}: Doxygen XML contains no function-pointer operations")
        if len(names) != len(operations):
            fail(f"{compound_name}: duplicate or unnamed capability-table member")
        for member in operations:
            name = element_text(member.find("name"))
            validate_callable(member, f"{compound_name}.{name}")
        expected_index[table_name] = names
        total += len(names)

    if total != 188:
        fail(f"Expected 188 public capability operations, found {total}")
    return expected_index


def validate_lifecycle_and_callbacks(compounds: dict[str, ET.Element]) -> int:
    lifecycle = compounds.get("KUA_ExtensionApi")
    if lifecycle is None:
        fail("Missing KUA_ExtensionApi Doxygen compound")
    members = [
        item for item in all_members(lifecycle)
        if item.get("kind") == "variable" and element_text(item.find("argsstring"))
    ]
    if len(members) != 4:
        fail(f"Expected four KUA_ExtensionApi lifecycle callbacks, found {len(members)}")
    for member in members:
        validate_callable(member, f"KUA_ExtensionApi.{element_text(member.find('name'))}")

    callbacks = [
        member
        for compound in compounds.values()
        for member in all_members(compound)
        if member.get("kind") == "typedef"
        and element_text(member.find("name")).startswith("KUA_")
        and element_text(member.find("argsstring"))
    ]
    if len(callbacks) != 7:
        fail(f"Expected seven public callback typedefs, found {len(callbacks)}")
    for member in callbacks:
        validate_callable(member, f"callback {element_text(member.find('name'))}")
    return len(members) + len(callbacks)


def validate_public_types(compounds: dict[str, ET.Element]) -> tuple[int, int]:
    structures = [
        (name, compound)
        for name, compound in compounds.items()
        if compound.get("kind") == "struct" and name.startswith("KUA_")
    ]
    if len(structures) != EXPECTED_STRUCTS:
        fail(f"Expected {EXPECTED_STRUCTS} public structures, found {len(structures)}")

    fields = 0
    for name, compound in structures:
        if not callable_description(compound):
            fail(f"{name}: missing structure brief")
        for member in all_members(compound):
            if member.get("kind") != "variable":
                continue
            type_text = element_text(member.find("type"))
            # Doxygen emits fixed-array extents in argsstring too; only skip
            # actual function-pointer declarations, identified by their type.
            if re.search(r"\(\s*\*", type_text):
                continue
            field_name = element_text(member.find("name"))
            if not callable_description(member):
                fail(f"{name}.{field_name}: missing public field brief")
            fields += 1

    if fields != EXPECTED_DATA_FIELDS:
        fail(f"Expected {EXPECTED_DATA_FIELDS} public data fields, found {fields}")

    enum_defs = [
        member
        for compound in compounds.values()
        for member in all_members(compound)
        if member.get("kind") == "enum"
        and (member.find("location") is not None)
        and "extension_api.h" in member.find("location").get("file", "")
    ]
    named_enums = [
        member
        for member in enum_defs
        if element_text(member.find("name")).startswith("KUA_")
    ]
    anonymous_enums = [
        member
        for member in enum_defs
        if not element_text(member.find("name"))
    ]
    if len(named_enums) != EXPECTED_NAMED_ENUMS:
        fail(f"Expected {EXPECTED_NAMED_ENUMS} named public enums, found {len(named_enums)}")
    if len(anonymous_enums) != 1:
        fail(f"Expected one public anonymous flag enum, found {len(anonymous_enums)}")

    enum_values = [
        value
        for enum in enum_defs
        for value in enum.findall("enumvalue")
    ]
    if len(enum_values) != EXPECTED_ENUM_VALUES:
        fail(f"Expected {EXPECTED_ENUM_VALUES} named and anonymous public enum values, found {len(enum_values)}")

    for enum in enum_defs:
        enum_name = element_text(enum.find("name")) or "<anonymous enum>"
        if not callable_description(enum):
            fail(f"{enum_name}: missing enum brief")
    for value in enum_values:
        value_name = element_text(value.find("name"))
        if not callable_description(value):
            fail(f"{value_name}: missing enumerator brief")
    return len(structures), fields


def validate_cpp_sdk(compounds: dict[str, ET.Element]) -> int:
    class_compound = compounds.get("kua::borrowed_wx_window")
    if class_compound is None:
        # Doxygen may present the namespace scope and class compound under a
        # compiler-generated refid while keeping this fully qualified name.
        class_compound = next(
            (
                item for name, item in compounds.items()
                if name.endswith("borrowed_wx_window")
            ),
            None,
        )
    if class_compound is None or not callable_description(class_compound):
        fail("Missing documented C++ borrowed_wx_window class")

    methods = [
        member for member in all_members(class_compound)
        if member.get("kind") in {"function", "slot"}
    ]
    if not methods:
        fail("Doxygen XML contains no borrowed_wx_window public methods")
    for member in methods:
        validate_callable(
            member,
            f"borrowed_wx_window::{element_text(member.find('name'))}",
            require_return=element_text(member.find("name")) not in {"borrowed_wx_window"},
        )

    editor_window = [
        member
        for compound in compounds.values()
        for member in all_members(compound)
        if member.get("kind") == "function" and element_text(member.find("name")) == "editor_window"
    ]
    if not editor_window:
        fail("Missing documented kua::editor_window function")
    for member in editor_window:
        validate_callable(member, "kua::editor_window")
    return len(methods) + len(editor_window)


def validate_plugin_macros(compounds: dict[str, ET.Element]) -> int:
    defines = [
        member
        for compound in compounds.values()
        for member in all_members(compound)
        if member.get("kind") == "define"
    ]
    by_name: dict[str, list[ET.Element]] = {}
    for member in defines:
        by_name.setdefault(element_text(member.find("name")), []).append(member)

    required_macros = {"KUA_DEFINE_PLUGIN", "KUA_DEFINE_PLUGIN_WITH_INIT"}
    if not required_macros.issubset(by_name):
        fail(f"Missing public plugin registration macros: {sorted(required_macros - set(by_name))}")
    for name in sorted(required_macros):
        # The two registration macros have the documented example/parameter contract.
        for member in by_name[name]:
            validate_callable(member, name, require_return=False)

    for name in ("KUA_EXTENSION_ABI_V1", "KUA_EXTENSION_EXPORT"):
        members = by_name.get(name, [])
        if not members or not any(callable_description(member) for member in members):
            fail(f"{name}: missing public ABI macro brief description")
    return len(required_macros) + 2


def validate_reference(expected_index: dict[str, set[str]]) -> int:
    reference = REFERENCE.read_text(encoding="utf-8")
    if "## Function index" not in reference:
        fail("API reference is missing its function index")
    index = reference.split("## Function index", 1)[1].split("## Structs and enums", 1)[0]
    pairs = re.findall(r"\x60host->([A-Za-z_]\w*)->([A-Za-z_]\w*)\x60", index)
    observed = [(table, name) for table, name in pairs]
    if len(observed) != len(set(observed)):
        fail("API reference function index contains duplicate operation rows")
    actual = {(table, name) for table, names in expected_index.items() for name in names}
    if set(observed) != actual:
        missing = sorted(actual - set(observed))
        extra = sorted(set(observed) - actual)
        fail(f"API reference index mismatch; missing={missing}, extra={extra}")
    surface = re.search(r"\*\*Current surface:\*\*\s+(\d+) capability operations", reference)
    if surface is None or int(surface.group(1)) != len(actual):
        fail("API reference current-surface count does not match the generated Doxygen inventory")
    return len(observed)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--doxygen", default=shutil.which("doxygen") or "doxygen")
    parser.add_argument("--xml-dir", type=Path, default=XML_DIR)
    parser.add_argument("--skip-generation", action="store_true")
    args = parser.parse_args()

    if not args.skip_generation:
        if shutil.which(args.doxygen) is None:
            print(f"Doxygen executable not found: {args.doxygen}", file=sys.stderr)
            return 2
        args.xml_dir.parent.mkdir(parents=True, exist_ok=True)
        completed = subprocess.run(
            [args.doxygen, str(DOXYFILE)],
            cwd=ROOT,
            capture_output=True,
            text=True,
            check=False,
        )
        if completed.returncode != 0:
            print(completed.stdout, file=sys.stderr)
            print(completed.stderr, file=sys.stderr)
            print("Doxygen generation failed; inspect build/public-api-doxygen/warnings.log.", file=sys.stderr)
            return completed.returncode

    try:
        compounds = compound_map(args.xml_dir)
        expected_index = validate_api_tables(compounds)
        callback_count = validate_lifecycle_and_callbacks(compounds)
        struct_count, field_count = validate_public_types(compounds)
        cpp_count = validate_cpp_sdk(compounds)
        macro_count = validate_plugin_macros(compounds)
        reference_count = validate_reference(expected_index)
    except (ContractError, OSError, ET.ParseError) as exc:
        print(f"public API Doxygen contract validation failed: {exc}", file=sys.stderr)
        return 1

    operation_count = sum(len(names) for names in expected_index.values())
    print(
        "public API Doxygen contract validation passed: "
        f"{operation_count} capability operations, {callback_count} callbacks/lifecycle entries, "
        f"{struct_count} structs, {field_count} fields, {cpp_count} C++ declarations, "
        f"{macro_count} registration macros, {reference_count} reference-index rows"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

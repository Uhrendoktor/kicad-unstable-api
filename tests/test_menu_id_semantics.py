from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
REFERENCE = ROOT / "docs" / "api" / "reference.md"


def function_comment(header: str, field: str) -> str:
    declaration = re.search(
        rf"(?:int32_t|uint64_t)\s+\(\*{re.escape(field)}\)\s*\(",
        header,
    )
    if declaration is None:
        raise AssertionError(f"Missing menu function-pointer declaration: {field}")

    prefix = header[: declaration.start()]
    comment_end = prefix.rfind("*/")
    comment_start = prefix.rfind("/**", 0, comment_end)
    if comment_start < 0:
        raise AssertionError(f"Missing Doxygen comment attached to {field}")
    if prefix[comment_end + 2 : declaration.start()].strip():
        raise AssertionError(f"Doxygen comment is not attached to {field}")
    return prefix[comment_start : comment_end + 2]


def implementation_body(source: str, function: str) -> str:
    declaration = re.search(
        rf"\b(?:int32_t|uint64_t|bool)\s+{re.escape(function)}\s*\([^)]*\)\s*\{{",
        source,
    )
    if declaration is None:
        raise AssertionError(f"Missing implementation for {function}")

    opening = source.find("{", declaration.start())
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1 : index]
    raise AssertionError(f"Unterminated implementation body for {function}")


class MenuCommandIdSemanticsTests(unittest.TestCase):
    def test_command_id_parameter_contracts_match_native_menu_paths(self) -> None:
        header = HEADER.read_text(encoding="utf-8")
        reference = REFERENCE.read_text(encoding="utf-8")
        menu_source = (ROOT / "src" / "menu_api.cpp").read_text(encoding="utf-8")
        proxy_source = (ROOT / "src" / "kiface_proxy.cpp").read_text(encoding="utf-8")

        contracts = (
            (
                "ui_menu_append",
                ("command id assigned to the newly appended item",
                 "does not look up an existing item"),
                menu_source,
                "menu->Append(id,",
                "assigned to the new item",
            ),
            (
                "ui_menu_delete",
                ("command id of an existing item in this menu or its submenu hierarchy",
                 "fails if no item matches"),
                proxy_source,
                "menu->FindChildItem(id)",
                "existing item resolved by command id",
            ),
            (
                "ui_menu_bind",
                ("command id used to match \x60wxevt_menu\x60 events routed through this frame",
                 "no existing menu item is required",
                 "a second kua binding for the same frame and id is rejected"),
                proxy_source,
                "frame->Bind(wxEVT_MENU, &KuaMenuEventHandler::on_menu, handler.get(), id, id)",
                "does not look up or create a menu item",
            ),
            (
                "ui_menu_insert",
                ("command id assigned to the newly inserted item",
                 "does not look up an existing item"),
                menu_source,
                "menu->Insert(index, id,",
                "assigned to the new item",
            ),
            (
                "ui_menu_enable",
                ("command id of an existing item resolved by this menu's native lookup",
                 "fails if no item matches"),
                menu_source,
                "menu->FindItem(id)",
                "existing item resolved by command id",
            ),
            (
                "ui_menu_check",
                ("command id of an existing checkable item resolved by this menu's native lookup",
                 "fails if the item is absent or not checkable"),
                menu_source,
                "item->IsCheckable()",
                "existing checkable item resolved by \x60id\x60",
            ),
            (
                "ui_menu_is_enabled",
                ("command id of an existing item resolved by this menu's native lookup",
                 "returns \x60-1\x60 if no item matches"),
                menu_source,
                "menu->FindItem(id)",
                "existing item resolved by \x60id\x60",
            ),
            (
                "ui_menu_is_checked",
                ("command id of an existing checkable item resolved by this menu's native lookup",
                 "returns \x60-1\x60 if absent or not checkable"),
                menu_source,
                "item->IsCheckable()",
                "existing checkable item resolved by \x60id\x60",
            ),
            (
                "ui_menu_set_label",
                ("command id of an existing item resolved by this menu's native lookup",
                 "fails if no item matches"),
                menu_source,
                "menu->SetLabel(id,",
                "existing item resolved by command id",
            ),
            (
                "ui_menu_get_label",
                ("command id of an existing item resolved by this menu's native lookup",
                 "fails if no item matches"),
                menu_source,
                "menu->GetLabel(id)",
                "existing item resolved by command id",
            ),
            (
                "ui_menu_append_submenu",
                ("command id assigned to the new submenu item",
                 "must not already exist in the parent menu's child-item hierarchy"),
                proxy_source,
                "validate_submenu_attach(parent_menu_handle, submenu_handle, id,",
                "new command id",
            ),
            (
                "ui_menu_insert_submenu",
                ("command id assigned to the new submenu item",
                 "must not already exist in the parent menu's child-item hierarchy"),
                proxy_source,
                "validate_submenu_attach(parent_menu_handle, submenu_handle, id,",
                "new command id",
            ),
        )

        for field, phrases, source, implementation_phrase, reference_phrase in contracts:
            with self.subTest(operation=field):
                comment = function_comment(header, field)
                normalized = " ".join(comment.lower().replace("*", " ").split())
                body = implementation_body(source, field)
                reference_rows = [
                    line
                    for line in reference.splitlines()
                    if f"host->menus->{field}" in line
                ]
                self.assertTrue(reference_rows, f"Missing API reference row for {field}")
                self.assertIn("@param id", normalized)
                for phrase in phrases:
                    self.assertIn(phrase, normalized)
                self.assertNotIn(
                    "used to find the menu item or create the control",
                    normalized,
                )
                self.assertIn(implementation_phrase, body)
                self.assertTrue(
                    any(reference_phrase in line.lower() for line in reference_rows),
                    f"Reference does not describe the ID contract for {field}",
                )

        delete_body = implementation_body(proxy_source, "ui_menu_delete")
        self.assertIn("menu->FindChildItem(id)", delete_body)

        bind_body = implementation_body(proxy_source, "ui_menu_bind")
        self.assertIn("entry.id == id", bind_body)
        self.assertNotIn("FindItem(id)", bind_body)
        self.assertNotIn("FindChildItem(id)", bind_body)

        attach_helper = implementation_body(proxy_source, "validate_submenu_attach")
        native_helper = implementation_body(menu_source, "native_menu_can_attach_submenu")
        self.assertIn("native_menu_can_attach_submenu(parent_menu, submenu, id)", attach_helper)
        self.assertIn("!parent->FindChildItem(id)", native_helper)
        self.assertIn("parent->Append(id,", implementation_body(menu_source, "native_menu_append_submenu"))
        self.assertIn("parent->Insert(index, id,", implementation_body(menu_source, "native_menu_insert_submenu"))

        self.assertNotIn(
            "used to find the menu item or create the control",
            header.lower(),
        )


if __name__ == "__main__":
    unittest.main()

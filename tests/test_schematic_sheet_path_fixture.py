"""Structural guard for the native shared-sheet hierarchy smoke fixture."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1] / "tests" / "fixtures"
ROOT_UUID = "776ab682-a66a-485f-8b01-1127e87612ac"
CHILD_A_UUID = "11111111-1111-4111-8111-111111111111"
CHILD_B_UUID = "22222222-2222-4222-8222-222222222222"
NESTED_A_UUID = "0203a5e0-a22b-467e-bbd1-13728dd7050e"
NESTED_B_UUID = "efd6cf1d-46e4-43a3-833d-ac2e75973904"
UPSTREAM_ROOT_UUID = "30037e9f-fb8a-4b65-9af4-98689a2fae61"
UPSTREAM_CHILD_A_UUID = "48e5c29d-dae7-410f-a801-6c402cc42990"
UPSTREAM_CHILD_B_UUID = "745d7512-5b57-4355-bb9c-332f95478133"
UPSTREAM_NESTED_A_UUID = "0203a5e0-a22b-467e-bbd1-13728dd7050e"
UPSTREAM_NESTED_B_UUID = "efd6cf1d-46e4-43a3-833d-ac2e75973904"


class SchematicSheetPathFixtureTests(unittest.TestCase):
    def test_flat_general_smoke_fixture_preserves_modal_symbols_without_child_sheets(self) -> None:
        hierarchical = (ROOT / "modal_properties_smoke.kicad_sch").read_text(encoding="utf-8")
        flat = (ROOT / "modal_properties_flat_smoke.kicad_sch").read_text(encoding="utf-8")

        self.assertIn(f"(uuid {ROOT_UUID})", flat)
        self.assertIn('(sheet_instances', flat)
        self.assertIn('(path "/" (page "1"))', flat)
        self.assertNotIn("sheet_path_shared.kicad_sch", flat)
        self.assertNotIn("sheet_path_nested.kicad_sch", flat)
        self.assertNotIn("\n  (sheet\n", flat)
        self.assertEqual(flat.count("(symbol (lib_id"), 3)
        for symbol_uuid in (
            "98cdeafb-9fec-4cb2-b0e0-dd01c8d9a0e6",
            "91b2a5ec-3c62-4238-9d23-edd2113e4ace",
            "ec75eb37-1e9e-4445-af6e-4e1214099824",
        ):
            with self.subTest(symbol_uuid=symbol_uuid):
                self.assertIn(symbol_uuid, flat)
                self.assertIn(symbol_uuid, hierarchical)

    def test_upstream_control_expected_order_matches_native_page_sort(self) -> None:
        expected_paths = (
            f"/{UPSTREAM_ROOT_UUID}",
            f"/{UPSTREAM_ROOT_UUID}/{UPSTREAM_CHILD_A_UUID}/{UPSTREAM_NESTED_B_UUID}",
            f"/{UPSTREAM_ROOT_UUID}/{UPSTREAM_CHILD_A_UUID}",
            f"/{UPSTREAM_ROOT_UUID}/{UPSTREAM_CHILD_A_UUID}/{UPSTREAM_NESTED_A_UUID}",
            f"/{UPSTREAM_ROOT_UUID}/{UPSTREAM_CHILD_B_UUID}/{UPSTREAM_NESTED_B_UUID}",
            f"/{UPSTREAM_ROOT_UUID}/{UPSTREAM_CHILD_B_UUID}",
            f"/{UPSTREAM_ROOT_UUID}/{UPSTREAM_CHILD_B_UUID}/{UPSTREAM_NESTED_A_UUID}",
        )
        smoke_extension = (ROOT.parent / "native" / "test_real_smoke_extension.cpp").read_text(encoding="utf-8")
        ordered_block_start = smoke_extension.index("constexpr const char* expected_paths[]")
        ordered_block_end = smoke_extension.index("};", ordered_block_start)
        ordered_block = smoke_extension[ordered_block_start:ordered_block_end]
        # C++ concatenates adjacent string literals; clang-format may split a long
        # path across two source lines, so normalize those boundaries before checking.
        ordered_block = re.sub(r'"\s*"', '', ordered_block)
        positions = [ordered_block.index(f'"{path}"') for path in expected_paths]
        self.assertEqual(positions, sorted(positions))
        # The serialized fixture contains a duplicate page 4 and one empty
        # nested page. KiCad repairs those during load to pages 6 and 7, then
        # SortByPageNumbers returns the post-load order asserted by the live smoke.

    def test_two_sheet_instances_share_a_child_screen_with_two_shared_nested_screens(self) -> None:
        root = (ROOT / "modal_properties_smoke.kicad_sch").read_text(encoding="utf-8")
        shared = (ROOT / "sheet_path_shared.kicad_sch").read_text(encoding="utf-8")
        nested = (ROOT / "sheet_path_nested.kicad_sch").read_text(encoding="utf-8")

        shared_file = '(property "Sheetfile" "sheet_path_shared.kicad_sch"'
        self.assertEqual(root.count(shared_file), 2)
        self.assertIn(f'(uuid "{CHILD_A_UUID}")', root)
        self.assertIn(f'(uuid "{CHILD_B_UUID}")', root)
        self.assertIn(f'(path "/{ROOT_UUID}" (page "2"))', root)
        self.assertIn(f'(path "/{ROOT_UUID}" (page "4"))', root)

        nested_file = '(property "Sheetfile" "sheet_path_nested.kicad_sch"'
        self.assertEqual(shared.count(nested_file), 2)
        self.assertIn(f"(uuid {NESTED_A_UUID})", shared)
        self.assertIn(f"(uuid {NESTED_B_UUID})", shared)

        expected_nested_paths = (
            f'(path "/{ROOT_UUID}/{CHILD_A_UUID}/{NESTED_A_UUID}"',
            f'(path "/{ROOT_UUID}/{CHILD_B_UUID}/{NESTED_A_UUID}"',
            f'(path "/{ROOT_UUID}/{CHILD_A_UUID}/{NESTED_B_UUID}"',
            f'(path "/{ROOT_UUID}/{CHILD_B_UUID}/{NESTED_B_UUID}"',
        )
        for path in expected_nested_paths:
            with self.subTest(path=path):
                self.assertIn(path, nested)

        # Adapted from KiCad's issue10926 shared-screen regression fixture at source
        # SHA b7066f886375b186ca8fa469de3a6382f6bba400. It keeps two top-level
        # instances of one screen, whose two nested sheet symbols both reference
        # one further shared screen. The project root above retains KUA's
        # modal-properties symbols used by the rest of the live smoke.
        self.assertIn('(sheet_instances', root)
        self.assertNotIn('(sheet_instances', shared)
        self.assertNotIn('(sheet_instances', nested)


if __name__ == "__main__":
    unittest.main()

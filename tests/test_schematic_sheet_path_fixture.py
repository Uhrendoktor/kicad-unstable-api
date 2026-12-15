"""Structural guard for the native shared-sheet hierarchy smoke fixture."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1] / "tests" / "fixtures"
ROOT_UUID = "776ab682-a66a-485f-8b01-1127e87612ac"
CHILD_A_UUID = "11111111-1111-4111-8111-111111111111"
CHILD_B_UUID = "22222222-2222-4222-8222-222222222222"
NESTED_UUID = "44444444-4444-4444-8444-444444444444"


class SchematicSheetPathFixtureTests(unittest.TestCase):
    def test_two_sheet_instances_share_one_child_file_and_have_one_nested_child(self) -> None:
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
        self.assertEqual(shared.count(nested_file), 1)
        self.assertIn(f'(uuid "{NESTED_UUID}")', shared)
        self.assertIn(f'(path "/{ROOT_UUID}/{CHILD_A_UUID}" (page "3"))', shared)
        self.assertIn(f'(path "/{ROOT_UUID}/{CHILD_B_UUID}" (page "5"))', shared)

        nested_a = f'(path "/{ROOT_UUID}/{CHILD_A_UUID}/{NESTED_UUID}" (page "3"))'
        nested_b = f'(path "/{ROOT_UUID}/{CHILD_B_UUID}/{NESTED_UUID}" (page "5"))'
        self.assertIn(nested_a, nested)
        self.assertIn(nested_b, nested)


if __name__ == "__main__":
    unittest.main()

"""Structural guard for the native shared-sheet hierarchy smoke fixture."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1] / "tests" / "fixtures"
ROOT_UUID = "776ab682-a66a-485f-8b01-1127e87612ac"
CHILD_A_UUID = "a1b2c3d4-e5f6-47a8-91b2-c3d4e5f6a701"
CHILD_B_UUID = "a1b2c3d4-e5f6-47a8-91b2-c3d4e5f6a702"
NESTED_UUID = "c1d2e3f4-a5b6-4789-8c1d-2e3f4a5b6703"


class SchematicSheetPathFixtureTests(unittest.TestCase):
    def test_two_sheet_instances_share_one_child_file_and_have_one_nested_child(self) -> None:
        root = (ROOT / "modal_properties_smoke.kicad_sch").read_text(encoding="utf-8")
        shared = (ROOT / "sheet_paths_shared_child.kicad_sch").read_text(encoding="utf-8")
        nested = (ROOT / "sheet_paths_nested_child.kicad_sch").read_text(encoding="utf-8")

        shared_file = '(property "Sheetfile" "sheet_paths_shared_child.kicad_sch"'
        self.assertEqual(root.count(shared_file), 2)
        self.assertIn(f'(uuid "{CHILD_A_UUID}")', root)
        self.assertIn(f'(uuid "{CHILD_B_UUID}")', root)
        self.assertIn(f'(path "/{ROOT_UUID}" (page "2"))', root)
        self.assertIn(f'(path "/{ROOT_UUID}" (page "4"))', root)

        self.assertEqual(shared.count('(property "Sheetfile" "sheet_paths_nested_child.kicad_sch"'), 1)
        self.assertIn(f'(uuid "{NESTED_UUID}")', shared)
        self.assertIn(f'(path "/{ROOT_UUID}/{CHILD_A_UUID}" (page "3"))', shared)
        self.assertIn(f'(path "/{ROOT_UUID}/{CHILD_B_UUID}" (page "5"))', shared)

        self.assertIn("(kicad_sch", nested)
        self.assertEqual(nested.count("(uuid "), 1)


if __name__ == "__main__":
    unittest.main()

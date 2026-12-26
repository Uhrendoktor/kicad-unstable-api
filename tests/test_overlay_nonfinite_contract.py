from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src" / "overlay_api.cpp"
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"


class OverlayNonFiniteContractTests(unittest.TestCase):
    def test_legacy_overlay_primitives_reject_non_finite_values_before_native_lookup(self) -> None:
        source = SOURCE.read_text(encoding="utf-8")
        contracts = {
            "overlay_set_style": ("sr", "sg", "sb", "sa", "fr", "fg", "fb", "fa", "width"),
            "overlay_line": ("x1", "y1", "x2", "y2"),
            "overlay_circle": ("cx", "cy", "radius"),
            "overlay_rectangle": ("x1", "y1", "x2", "y2"),
        }

        for name, parameters in contracts.items():
            match = re.search(
                rf"int32_t\s+{name}\s*\([^)]*\)\s*\{{([\s\S]*?)\n\}}",
                source,
            )
            self.assertIsNotNone(match, f"Missing native overlay implementation: {name}")
            body = match.group(1)
            native_lookup = body.find("find_overlay(")
            self.assertGreater(native_lookup, 0, f"{name} must validate before resolving its overlay.")

            for parameter in parameters:
                with self.subTest(operation=name, parameter=parameter):
                    check = f"!std::isfinite({parameter})"
                    self.assertIn(check, body)
                    self.assertLess(body.find(check), native_lookup)

    def test_public_contract_documents_finite_numeric_inputs(self) -> None:
        header = HEADER.read_text(encoding="utf-8")

        for name in ("overlay_set_style", "overlay_line", "overlay_circle", "overlay_rectangle"):
            declaration = re.search(rf"int32_t\s+\(\*\s*{name}\s*\)", header)
            self.assertIsNotNone(declaration, f"Missing public API declaration: {name}")
            preceding = header[: declaration.start()]
            comment = re.search(r"/\*\*([\s\S]*?)\*/\s*$", preceding)
            self.assertIsNotNone(comment, f"Missing Doxygen block for {name}.")
            self.assertIn("finite", comment.group(1).lower(), f"{name} must document finite inputs.")


if __name__ == "__main__":
    unittest.main()

"""Public overlay numeric-input documentation checks."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"


class OverlayNonFiniteContractTests(unittest.TestCase):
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

"""Unit tests for KIFACE adapter vtable forwarding order."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.verify_kiface_abi import adapter_override_names, virtual_method_names


class KifaceAbiTests(unittest.TestCase):
    def test_adapter_overrides_follow_the_test_kiface_contract_vtable_order(self) -> None:
        synthetic = (ROOT / "tests" / "native" / "test_kiface_contract.hpp").read_text(
            encoding="utf-8"
        )
        adapter = (ROOT / "src" / "kiface_adapter.cpp").read_text(encoding="utf-8")
        proxy_runtime = (ROOT / "src" / "kiface_proxy.cpp").read_text(encoding="utf-8")

        required = [name for name in virtual_method_names(synthetic) if name != "~KIFACE"]

        self.assertIn("class KIFACE_PROXY", adapter)
        self.assertNotIn("class KIFACE_PROXY", proxy_runtime)
        self.assertEqual(adapter_override_names(adapter), required)


if __name__ == "__main__":
    unittest.main()

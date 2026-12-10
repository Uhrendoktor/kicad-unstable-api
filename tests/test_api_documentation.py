"""Verify the documented host-function inventory stays in sync with the C ABI."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
REFERENCE = ROOT / "docs" / "api" / "reference.md"
GUIDE = ROOT / "docs" / "api" / "README.md"


def host_api_function_names() -> list[str]:
    source = HEADER.read_text(encoding="utf-8")
    start = source.index("typedef struct KUA_HostApi")
    end = source.index("} KUA_HostApi;", start)
    block = source[start:end]
    return re.findall(
        r"\b(?:uint64_t|int32_t|void)\s*\(\s*\*(\w+)\s*\)\s*\(",
        block,
    )


class ApiDocumentationTests(unittest.TestCase):
    def test_reference_covers_every_host_function_exactly_once(self) -> None:
        functions = host_api_function_names()
        reference = REFERENCE.read_text(encoding="utf-8")
        documented = re.findall(r"`host->([A-Za-z_]\w*)`", reference)

        self.assertEqual(len(functions), 165)
        self.assertEqual(len(documented), len(set(documented)))
        self.assertEqual(set(documented), set(functions))
        self.assertNotIn("${", reference, "Unresolved documentation template placeholder")

    def test_developer_guide_documents_core_abi_contracts(self) -> None:
        guide = GUIDE.read_text(encoding="utf-8")
        for contract in (
            "KUA_EXTENSION_ABI_V1",
            "KUA_EditorContext",
            "post_to_gui",
            "GUI-thread-only",
            "callback-scoped",
            "shutdown",
            "opaque",
            "struct_size",
        ):
            with self.subTest(contract=contract):
                self.assertIn(contract, guide)

    def test_root_readme_links_to_both_api_documents(self) -> None:
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("docs/api/README.md", readme)
        self.assertIn("docs/api/reference.md", readme)


if __name__ == "__main__":
    unittest.main()

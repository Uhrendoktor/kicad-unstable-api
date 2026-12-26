from __future__ import annotations

import subprocess
import sys
import unittest
from pathlib import Path

from tools.validate_public_api_docs import (
    _strip_comments_preserving_lines,
    validate_public_c_declaration_docs,
)

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "validate_public_api_docs.py"


class PublicApiDocumentationContractTests(unittest.TestCase):
    def test_parser_input_strips_comments_without_changing_lines_or_literals(self) -> None:
        source = (
            'const char* url = "https://example.invalid/path";\n'
            '/* first line\n second line */ int value; // trailing comment\n'
            "char quote = '/';\n"
        )
        parsed = _strip_comments_preserving_lines(source)

        self.assertEqual(source.count("\n"), parsed.count("\n"))
        self.assertIn('"https://example.invalid/path"', parsed)
        self.assertIn("char quote = '/';", parsed)
        self.assertNotIn("first line", parsed)
        self.assertNotIn("trailing comment", parsed)

    def test_public_capability_documentation_matches_header_and_reference(self) -> None:
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--root", str(ROOT)],
            capture_output=True,
            text=True,
            check=False,
            timeout=30,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("188 capability operations across 8 tables", result.stdout)

    def test_public_c_type_enum_callback_and_macro_inventories_are_documented(self) -> None:
        inventory = validate_public_c_declaration_docs(ROOT)
        self.assertEqual(
            inventory,
            {
                "structs": 16,
                "data_fields": 94,
                "named_enums": 16,
                "anonymous_enums": 1,
                "enum_values": 98,
                "callback_typedefs": 7,
                "lifecycle_callbacks": 4,
                "plugin_macros": 2,
                "abi_macros": 1,
            },
        )


if __name__ == "__main__":
    unittest.main()

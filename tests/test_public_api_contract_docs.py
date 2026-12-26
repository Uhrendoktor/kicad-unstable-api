from __future__ import annotations

import subprocess
import sys
import unittest
from pathlib import Path

from tools.validate_public_api_docs import _strip_comments_preserving_lines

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


if __name__ == "__main__":
    unittest.main()

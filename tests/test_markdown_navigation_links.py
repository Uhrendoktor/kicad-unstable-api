"""Keep central documentation pages and operator guides free of broken local links."""

from __future__ import annotations

import re
import unittest
from pathlib import Path
from urllib.parse import unquote, urlsplit


ROOT = Path(__file__).resolve().parents[1]
LINK_AUDIT_PAGES = (
    Path("README.md"),
    Path("docs/README.md"),
    Path("docs/native-integration-gates.md"),
    Path("docs/api/README.md"),
    Path("docs/platform-loader.md"),
    Path("docs/research.md"),
    Path("docs/native-validation-history.md"),
)
MARKDOWN_LINK_RE = re.compile(r"(?<!!)\[[^\]]+\]\(\s*(?:<([^>]+)>|([^\s)]+))")


def local_markdown_targets(markdown: str):
    """Yield (original target, decoded path) for inline links within the repository."""
    for match in MARKDOWN_LINK_RE.finditer(markdown):
        target = match.group(1) or match.group(2)
        parsed = urlsplit(target)
        if parsed.scheme or parsed.netloc or not parsed.path:
            continue
        yield target, unquote(parsed.path)


class MarkdownNavigationLinkTests(unittest.TestCase):
    def test_selected_documentation_and_research_pages_have_valid_local_targets(self) -> None:
        root = ROOT.resolve()
        for source in LINK_AUDIT_PAGES:
            markdown = (ROOT / source).read_text(encoding="utf-8")
            for target, relative_path in local_markdown_targets(markdown):
                with self.subTest(source=source.as_posix(), target=target):
                    candidate = (ROOT / source.parent / relative_path).resolve()
                    try:
                        candidate.relative_to(root)
                    except ValueError:
                        self.fail(f"{source}: link escapes the repository: {target}")
                    self.assertTrue(
                        candidate.exists(),
                        f"{source}: broken local Markdown link {target!r} "
                        f"(resolved to {candidate.relative_to(root).as_posix()!r})",
                    )


if __name__ == "__main__":
    unittest.main()

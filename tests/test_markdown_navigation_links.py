"""Keep repository documentation and example guides free of broken local links."""

from __future__ import annotations

import unittest
from pathlib import Path
from urllib.parse import unquote, urlsplit

from markdown_it import MarkdownIt


ROOT = Path(__file__).resolve().parents[1]
LINK_AUDIT_PAGES = (
    Path("README.md"),
    *sorted(
        path.relative_to(ROOT)
        for directory in ("docs", "examples")
        for path in (ROOT / directory).rglob("*.md")
    ),
)
MARKDOWN_PARSER = MarkdownIt("commonmark")


def local_markdown_targets(markdown: str):
    """Yield (original target, decoded path) for CommonMark links in the repository."""
    for block in MARKDOWN_PARSER.parse(markdown):
        if block.type != "inline":
            continue
        for token in block.children or ():
            if token.type != "link_open":
                continue
            target = token.attrGet("href")
            if not target:
                continue
            parsed = urlsplit(target)
            if parsed.scheme or parsed.netloc or not parsed.path:
                continue
            yield target, unquote(parsed.path)


class MarkdownNavigationLinkTests(unittest.TestCase):
    def test_parser_handles_commonmark_links_without_scanning_code_or_images(self) -> None:
        markdown = """
[balanced](../docs/reference_(v1).md)
[reference][api]
[spaced](<../docs/file with spaces.md>)
[query](../docs/guide.md?mode=full#section)
![image](../assets/example.png)
`[inline code](../missing-inline.md)`

```markdown
[fenced code](../missing-fenced.md)
```

[external](https://example.com/docs.md)
[anchor](#section)

[api]: ../docs/api/reference.md "API reference"
"""
        self.assertEqual(
            list(local_markdown_targets(markdown)),
            [
                ("../docs/reference_(v1).md", "../docs/reference_(v1).md"),
                ("../docs/api/reference.md", "../docs/api/reference.md"),
                ("../docs/file with spaces.md", "../docs/file with spaces.md"),
                ("../docs/guide.md?mode=full#section", "../docs/guide.md"),
            ],
        )

    def test_all_documentation_and_example_pages_have_valid_local_targets(self) -> None:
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

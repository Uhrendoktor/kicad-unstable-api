"""Sphinx configuration for the KUA plugin-developer documentation site."""

from __future__ import annotations

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

project = "KiCad Unstable API"
author = "KUA contributors"
version = "ABI v1"
release = "experimental"

extensions = [
    "myst_parser",
]

root_doc = "index"
source_suffix = {
    ".md": "markdown",
    ".rst": "restructuredtext",
}

myst_enable_extensions = [
    "colon_fence",
    "deflist",
    "tasklist",
]
myst_heading_anchors = 4

templates_path = []
exclude_patterns = [
    "README.md",
    "docs/maintainer-index.md",
    "docs/adr/**",
    "docs/api/public-contract-inventory.md",
    "docs/api-capability-catalog.md",
    "docs/implementation-plan.md",
    "docs/library-browser-provider-proposal.md",
    "docs/native-*.md",
    "docs/research.md",
    "docs/symbol-editor-*.md",
    "docs/use-case-matrix.md",
    "build/**",
    ".git/**",
    ".github/**",
    ".venv/**",
    "tests/**",
    "src/**",
    "tools/**",
    "kicad_unstable_api/**",
    "cmake/**",
]

primary_domain = "cpp"
highlight_language = "c"
language = "en"

html_theme = "furo"
html_title = "KUA Plugin Developer Documentation"
html_static_path = []
html_extra_path = [
    str(ROOT / "examples"),
    str(ROOT / "include"),
]
html_show_sourcelink = False
html_copy_source = False
html_last_updated_fmt = "%Y-%m-%d"
html_theme_options = {
    "navigation_with_keys": True,
    "sidebar_hide_name": False,
}
html_meta = {
    "description": "Developer documentation for the experimental KiCad Unstable API native extension runtime.",
    "viewport": "width=device-width, initial-scale=1",
}

nitpicky = False
todo_include_todos = False
suppress_warnings = []

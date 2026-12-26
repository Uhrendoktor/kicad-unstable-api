"""m.css configuration for the KUA C/C++ developer documentation."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MCSS_ROOT = ROOT / "build" / "m.css"

DOXYFILE = "Doxyfile"

PROJECT_NAME = "KiCad Unstable API"
PROJECT_BRIEF = "Plugin developer documentation"
MAIN_PROJECT_URL = "https://github.com/Uhrendoktor/kicad-unstable-api"

STYLESHEETS = [
    str(MCSS_ROOT / "css" / "m-dark+documentation.compiled.css"),
]
FAVICON = str(MCSS_ROOT / "documentation" / "favicon-dark.png")
THEME_COLOR = "#22272e"

LINKS_NAVBAR1 = [
    ("Guides", "pages", []),
    ("Namespaces", "namespaces", []),
]
LINKS_NAVBAR2 = [
    ("Types", "annotated", []),
    ("Headers", "files", []),
    ('<a href="https://github.com/Uhrendoktor/kicad-unstable-api">GitHub</a>', []),
]

# The docs include no math that needs a local LaTeX toolchain.
M_MATH_RENDER_AS_CODE = True
SEARCH_DISABLED = False
SEARCH_DOWNLOAD_BINARY = False
VERSION_LABELS = True
SHOW_UNDOCUMENTED = False

FINE_PRINT = (
    "KUA is experimental software. Build and test against the exact KiCad "
    "source/build used by the target installation."
)

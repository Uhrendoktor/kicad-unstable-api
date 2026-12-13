#!/usr/bin/env python3
"""Compatibility entry point for the packaged KUA modloader implementation.

The implementation lives in kicad_unstable_api.modloader so downstream Python
packages do not need to install this repository's generic tools package.
"""
from __future__ import annotations

from pathlib import Path
import sys

_REPOSITORY_ROOT = Path(__file__).resolve().parents[1]
if str(_REPOSITORY_ROOT) not in sys.path:
    sys.path.insert(0, str(_REPOSITORY_ROOT))

from kicad_unstable_api import modloader as _implementation  # noqa: E402

globals().update({
    name: getattr(_implementation, name)
    for name in dir(_implementation)
    if not name.startswith("__")
})

if __name__ == "__main__":
    raise SystemExit(_implementation.main())

"""Guard shared API utilities and avoid repeated GUI-thread validation."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"


class ApiSharedHelperTests(unittest.TestCase):
    def test_utf8_copy_contracts_are_defined_once(self) -> None:
        helper = (SRC / "utf8_buffer.h").read_text(encoding="utf-8")
        self.assertIn("write_utf8_truncated", helper)
        self.assertIn("write_utf8_with_length", helper)
        self.assertIn("write_string_exact", helper)

        for relative in (
            "aui_api.cpp",
            "editor_api.cpp",
            "menu_api.cpp",
            "property_grid_api.cpp",
            "window_api.cpp",
        ):
            source = (SRC / relative).read_text(encoding="utf-8")
            with self.subTest(path=relative):
                self.assertNotRegex(source, r"\b(?:void|int32_t|bool)\s+copy_utf8_to_buffer\s*\(")
                self.assertNotRegex(source, r"\bint32_t\s+copy_utf8_with_length\s*\(")
                self.assertNotRegex(source, r"\bbool\s+copy_string_exact\s*\(")

    def test_property_grid_entry_points_use_the_handle_resolver_as_gui_gate(self) -> None:
        source = (SRC / "property_grid_api.cpp").read_text(encoding="utf-8")
        finder = re.search(
            r"wxPropertyGrid\* find_grid\(uint64_t grid_handle\)\s*\{([^}]*)\}",
            source,
            flags=re.DOTALL,
        )
        self.assertIsNotNone(finder)
        self.assertIn("resolve_property_grid_handle(grid_handle)", finder.group(1))
        self.assertNotIn("gui_thread_callbacks_enabled()", finder.group(1))

        # Each exported PropertyGrid operation resolves the handle before native
        # wxPropertyGrid access. The low-level resolver is the single GUI-thread
        # gate, so duplicating the same check in every wrapper is unnecessary.
        self.assertNotIn("gui_thread_callbacks_enabled() ||", source)
        self.assertNotIn("if (!gui_thread_callbacks_enabled())", source)

    def test_utf8_buffer_helper_is_included_by_all_string_getter_modules(self) -> None:
        for relative in (
            "aui_api.cpp",
            "editor_api.cpp",
            "menu_api.cpp",
            "property_grid_api.cpp",
            "window_api.cpp",
        ):
            source = (SRC / relative).read_text(encoding="utf-8")
            with self.subTest(path=relative):
                self.assertIn('#include "utf8_buffer.h"', source)


if __name__ == "__main__":
    unittest.main()

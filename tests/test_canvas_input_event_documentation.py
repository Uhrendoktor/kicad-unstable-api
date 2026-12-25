"""Check that the public canvas-input event documents exactly its real fields."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"


class CanvasInputEventDocumentationTests(unittest.TestCase):
    def test_every_canvas_input_event_field_has_one_matching_doxygen_comment(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        match = re.search(
            r"typedef struct KUA_UiCanvasInputEvent\\s*\\{(?P<body>.*?)\\}\\s*KUA_UiCanvasInputEvent\\s*;",
            source,
            re.DOTALL,
        )
        self.assertIsNotNone(match, "KUA_UiCanvasInputEvent declaration is missing")
        body = match.group("body")

        declared_fields = re.findall(
            r"^\\s*(?:u?int(?:32|64)_t|int32_t|double)\\s+([A-Za-z_]\\w*)\\s*;",
            body,
            re.MULTILINE,
        )
        documented_fields = []
        for comment in re.finditer(r"/\\*\\*(?P<doc>.*?)\\*/", body, re.DOTALL):
            following = body[comment.end():]
            field = re.match(
                r"\\s*(?:u?int(?:32|64)_t|int32_t|double)\\s+([A-Za-z_]\\w*)\\s*;",
                following,
            )
            self.assertIsNotNone(
                field,
                "A Doxygen field comment in KUA_UiCanvasInputEvent is not attached to a real field",
            )
            self.assertRegex(comment.group("doc"), r"@brief\\s+\\S+")
            documented_fields.append(field.group(1))

        self.assertEqual(documented_fields, declared_fields)
        self.assertEqual(
            declared_fields,
            [
                "event_kind", "modifiers", "buttons", "screen_x", "screen_y",
                "canvas_x", "canvas_y", "world_x", "world_y",
                "wheel_rotation", "wheel_delta", "key_code",
            ],
        )


if __name__ == "__main__":
    unittest.main()

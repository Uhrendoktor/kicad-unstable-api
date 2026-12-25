"""Pin the documented result contracts of the editor count operations."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"


def editor_member_comment(member: str) -> str:
    source = HEADER.read_text(encoding="utf-8")
    table_start = source.index("typedef struct KUA_EditorApi")
    body_start = source.index("{", table_start) + 1
    body_end = source.index("} KUA_EditorApi;", body_start)
    body = source[body_start:body_end]
    declaration = body.find(f"(*{member})")
    if declaration < 0:
        raise AssertionError(f"Missing KUA_EditorApi.{member}")
    comment_end = body.rfind("*/", 0, declaration)
    comment_start = body.rfind("/**", 0, comment_end)
    if comment_start < 0 or comment_end < 0:
        raise AssertionError(f"Missing Doxygen comment for KUA_EditorApi.{member}")
    return body[comment_start:comment_end + 2]

def menu_member_comment(member: str) -> str:
    source = HEADER.read_text(encoding="utf-8")
    table_start = source.index("typedef struct KUA_MenusApi")
    body_start = source.index("{", table_start) + 1
    body_end = source.index("} KUA_MenusApi;", body_start)
    body = source[body_start:body_end]
    declaration = body.find(f"(*{member})")
    if declaration < 0:
        raise AssertionError(f"Missing KUA_MenusApi.{member}")
    comment_end = body.rfind("*/", 0, declaration)
    comment_start = body.rfind("/**", 0, comment_end)
    if comment_start < 0 or comment_end < 0:
        raise AssertionError(f"Missing Doxygen comment for KUA_MenusApi.{member}")
    return body[comment_start:comment_end + 2]


class EditorCountDocumentationTests(unittest.TestCase):
    def test_board_counts_describe_distinct_outputs_and_error_behavior(self) -> None:
        comment = editor_member_comment("ui_board_get_item_counts")
        for phrase in (
            "number of board footprints",
            "number of board track items",
            "number of board drawings",
            "number of board zones",
            "pairwise distinct",
            "Eeschema",
            "All outputs remain",
            "@example examples/c/capability_extension.c",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, comment)
        self.assertNotIn("handle result", comment.lower())

        example = (ROOT / "examples" / "c" / "capability_extension.c").read_text(encoding="utf-8")
        cmake = (ROOT / "examples" / "c" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("ui_board_get_item_counts(", example)
        self.assertIn("SOURCES capability_extension.c", cmake)

    def test_selection_count_is_a_count_not_an_item_index(self) -> None:
        comment = editor_member_comment("ui_selection_get_count")
        normalized = " ".join(comment.lower().replace("*", " ").split())
        self.assertIn("number of items in the active native selection", normalized)
        self.assertIn("zero when the selection is empty", normalized)
        self.assertIn("does not expose an item index", normalized)
        self.assertNotIn("requested count or zero-based index", normalized)

    def test_menu_item_count_is_a_count_not_an_item_index(self) -> None:
        comment = menu_member_comment("ui_menu_get_item_count")
        normalized = " ".join(comment.lower().replace("*", " ").split())
        self.assertIn("number of menu items", normalized)
        self.assertIn("including separators", normalized)
        self.assertIn("returns -1 for an invalid", normalized)
        self.assertNotIn("requested count or zero-based index", normalized)


if __name__ == "__main__":
    unittest.main()

"""Contract checks for the C++ selection and window-handle example."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE = ROOT / "examples" / "cpp" / "selection-window-api" / "selection_window_api.cpp"
README = ROOT / "examples" / "cpp" / "selection-window-api" / "README.md"
CMAKE = ROOT / "examples" / "cpp" / "selection-window-api" / "CMakeLists.txt"
CMAKE_ROOT = ROOT / "examples" / "cpp" / "CMakeLists.txt"
EXAMPLE_LINK = "examples/cpp/selection-window-api/selection_window_api.cpp"


class CppSelectionWindowApiExampleTests(unittest.TestCase):
    def test_all_three_operation_comments_link_to_this_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        for name in (
            "ui_selection_set_item_selected",
            "ui_selection_clear",
            "ui_window_get_handle",
        ):
            with self.subTest(operation=name):
                position = source.index(f"(*{name})")
                comment_start = source.rfind("/**", 0, position)
                comment_end = source.find("*/", comment_start)
                self.assertGreaterEqual(comment_start, 0)
                self.assertGreater(comment_end, comment_start)
                self.assertIn(EXAMPLE_LINK, source[comment_start:comment_end])

    def test_example_calls_both_selection_mutators_with_copied_identity(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        self.assertIn("ui_selection_get_item_identity", source)
        self.assertIn("ui_selection_set_item_selected", source)
        self.assertIn("identity.document_uuid", source)
        self.assertIn("identity.sheet_path", source)
        self.assertIn("identity.item_uuid", source)
        self.assertIn("watch->editor_frame, identity.document_uuid, identity.sheet_path", source)
        self.assertIn("identity.sheet_path, identity.item_uuid, 0", source)
        self.assertIn("identity.sheet_path, identity.item_uuid, 1", source)
        self.assertIn("ui_selection_clear", source)

    def test_borrowed_wx_pointer_round_trips_through_a_kua_handle(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        self.assertIn("kua::editor_window(g_host, context)", source)
        self.assertIn("ui_window_get_handle(probe)", source)
        self.assertIn("ui_window_get_native_window(probe_handle)", source)
        self.assertIn("round_trip != probe", source)
        self.assertIn("wxWeakRef<wxPanel>", source)
        self.assertIn("probe->Destroy()", source)
        self.assertNotIn("native_parent->Destroy()", source)

    def test_example_menu_bindings_and_frame_cleanup_are_tracked(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        self.assertIn("ui_menu_bind", source)
        self.assertIn("ui_menu_unbind", source)
        self.assertIn("ui_window_observe", source)
        self.assertIn("ui_window_unobserve", source)
        self.assertIn("detach_and_destroy_menu", source)
        self.assertIn("KUA_UI_WINDOW_DESTROYING", source)
        self.assertIn("shutdown_extension", source)

    def test_cmake_manifest_and_example_index_are_registered(self) -> None:
        root_cmake = CMAKE_ROOT.read_text(encoding="utf-8")
        project_cmake = CMAKE.read_text(encoding="utf-8")
        readme = (ROOT / "examples" / "README.md").read_text(encoding="utf-8")
        example_readme = README.read_text(encoding="utf-8")
        manifest = (ROOT / "examples" / "cpp" / "selection-window-api" / "kua-plugin.toml").read_text(
            encoding="utf-8"
        )
        self.assertIn("add_subdirectory(selection-window-api)", root_cmake)
        self.assertIn("kua_cpp_selection_window_api", project_cmake)
        self.assertIn("native/extensions/kua_cpp_selection_window_api", manifest)
        self.assertIn("selection-window-api/README.md", readme)
        self.assertIn("## Build the C++/wxWidgets examples", readme)
        self.assertIn("../../README.md#build-the-cwxwidgets-examples", example_readme)


if __name__ == "__main__":
    unittest.main()

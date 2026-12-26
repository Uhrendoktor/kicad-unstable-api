from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
WINDOW_SOURCE = ROOT / "src" / "window_api.cpp"
PUBLIC_HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
LIVE_SMOKE = ROOT / "tests" / "native" / "real_smoke_windows.cpp"


def _function_body(source: str, signature: str) -> str:
    start = source.find(signature)
    if start < 0:
        raise AssertionError(f"Function signature not found: {signature}")

    opening = source.find("{", start)
    if opening < 0:
        raise AssertionError(f"Function body not found: {signature}")

    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1:index]

    raise AssertionError(f"Unterminated function body: {signature}")


class WindowGetterOutputRangeContractTests(unittest.TestCase):
    def setUp(self) -> None:
        self.window_source = WINDOW_SOURCE.read_text(encoding="utf-8")
        self.public_header = PUBLIC_HEADER.read_text(encoding="utf-8")
        self.live_smoke = LIVE_SMOKE.read_text(encoding="utf-8")

    def _assert_overlap_guard_precedes_window_resolution(
        self,
        signature: str,
        guard: str,
    ) -> None:
        body = _function_body(self.window_source, signature)
        normalized = " ".join(body.split())
        expected = f"{guard} return -1;"
        self.assertIn(expected, normalized)

        overlap_check = body.find("detail::output_ranges_overlap")
        window_resolution = body.find("find_window(handle)")
        self.assertGreaterEqual(overlap_check, 0)
        self.assertGreaterEqual(window_resolution, 0)
        self.assertLess(
            overlap_check,
            window_resolution,
            "Reject aliased output storage before resolving the native window.",
        )

    def test_size_getter_rejects_overlapping_width_and_height_outputs_first(self) -> None:
        self._assert_overlap_guard_precedes_window_resolution(
            "int32_t ui_window_get_size(",
            "if (!width || !height || detail::output_ranges_overlap("
            "width, sizeof(*width), height, sizeof(*height)))",
        )

    def test_position_getter_rejects_overlapping_x_and_y_outputs_first(self) -> None:
        self._assert_overlap_guard_precedes_window_resolution(
            "int32_t ui_window_get_position(",
            "if (!x || !y || detail::output_ranges_overlap("
            "x, sizeof(*x), y, sizeof(*y)))",
        )

    def test_public_contract_documents_no_write_rejection_for_both_getters(self) -> None:
        for name in ("ui_window_get_size", "ui_window_get_position"):
            with self.subTest(getter=name):
                declaration = f"int32_t (*{name})"
                position = self.public_header.find(declaration)
                self.assertGreaterEqual(position, 0)
                comment_start = self.public_header.rfind("/**", 0, position)
                comment = self.public_header[comment_start:position]
                normalized_lines = [
                    line.strip().lstrip("*").strip() for line in comment.splitlines()
                ]
                normalized_comment = " ".join(normalized_lines)
                self.assertIn("distinct and non-overlapping", normalized_comment)
                self.assertIn("Aliased or partially overlapping", normalized_comment)
                self.assertIn("Neither output is modified", normalized_comment)

    def test_live_editor_smoke_requires_partially_overlapping_outputs_to_preserve_sentinels(self) -> None:
        normalized = " ".join(self.live_smoke.split())
        for fragment in (
            "partial_size_height = reinterpret_cast<int32_t*>(partial_size_storage.data() + 1)",
            "reject_partial_size_outputs == -1 && partial_size_storage == partial_size_storage_sentinel",
            "partial_position_y = reinterpret_cast<int32_t*>(partial_position_storage.data() + sizeof(int32_t) - 1)",
            "reject_partial_position_outputs == -1 && partial_position_storage == partial_position_storage_sentinel",
        ):
            with self.subTest(fragment=fragment):
                self.assertIn(fragment, normalized)

        aggregate = normalized.split("common_window_ops_ok =", 1)[1].split(
            "native_controls_ok =", 1
        )[0]
        self.assertIn("reject_partial_size_outputs == -1", aggregate)
        self.assertIn("reject_partial_position_outputs == -1", aggregate)

    def test_live_editor_smoke_requires_aliased_outputs_to_preserve_sentinels(self) -> None:
        normalized = " ".join(self.live_smoke.split())
        self.assertIn(
            "reject_aliased_size_outputs == -1 && aliased_size_output == aliased_size_sentinel",
            normalized,
        )
        self.assertIn(
            "reject_aliased_position_outputs == -1 && aliased_position_output == aliased_position_sentinel",
            normalized,
        )
        aggregate = normalized.split("common_window_ops_ok =", 1)[1].split(
            "native_controls_ok =", 1
        )[0]
        self.assertIn("reject_aliased_size_outputs == -1", aggregate)
        self.assertIn("reject_aliased_position_outputs == -1", aggregate)


if __name__ == "__main__":
    unittest.main()

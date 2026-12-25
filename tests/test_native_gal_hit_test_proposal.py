"""Regression guards for the current-master native GAL hit-test audit."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-gal-hit-test-proposal.md"


class NativeGalHitTestProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = PROPOSAL.read_text(encoding="utf-8")
        cls.latest = cls.document.split(
            "## 4. Current KiCad master re-verification — d51e9b", 1
        )[1]
        cls.current = cls.document.split(
            "## 5. Latest upstream-master re-verification — `c00f0ef`", 1
        )[1]

    def test_latest_upstream_tip_is_not_the_accepted_production_pin(self) -> None:
        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "0ddb26684c89ade26b0667bcb0920ddc01bd20d7",
            "three commits / 33 changed paths",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_master_delta_does_not_change_view_order_or_visibility_sources(self) -> None:
        for phrase in (
            "common/view/view.cpp",
            "include/view/view.h",
            "include/view/view_item.h",
            "Eeschema/PCB collectors or selection-tool point-query paths",
            "per-item hidden-state representation",
            "Same-layer painter/draw-priority order is not exposed as a stable per-item sort key",
            "The ordinary `HIDDEN` bit remains private to view implementation state.",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_existing_query_and_collector_semantics_remain_conservative(self) -> None:
        for phrase in (
            "VIEW::Query()",
            "SCH_SELECTION_TOOL::CollectHits()",
            "PCB_SELECTION_TOOL::collectAtPoint()",
            "not a generic GAL topmost-pixel hit-test service",
            "KUA must receive only copied identity/value results",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_new_pcb_collision_query_is_not_a_gal_pick_api(self) -> None:
        for phrase in (
            "c00f0efac3309830e4c27f9150dc68a0b7f4dbe6",
            "five commits / 14 changed paths",
            "api/proto/board/board_commands.proto",
            "pcbnew/api/api_handler_board_collisions.cpp",
            "DRC_PROVIDER::IsGeometryItem()",
            "DRC_PROVIDER::ForEachGeometryItem()",
            "CheckItemCollisions",
            "has no cursor/screen point",
            "not a combined predicate",
            "same-layer painter/draw-priority order",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.current)

    def test_collision_visibility_does_not_expose_view_hidden_state(self) -> None:
        for phrase in (
            "PCB_FIELD::IsVisible()",
            "model-level",
            "VIEW::Hide()",
            "private",
            "VIEW_ITEM_DATA::HIDDEN",
            "does not provide a reusable GAL hit-test service",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.current)

    def test_latest_collision_audit_does_not_close_kua_gate(self) -> None:
        for phrase in (
            "It does not add a KUA GAL hit-test capability",
            "root #3 / consumer #31 hit-testing gate",
            "does not claim that KUA has built or live-tested KiCad master `c00f0ef`",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.current)

    def test_no_kua_hit_test_capability_or_acceptance_is_claimed(self) -> None:
        for phrase in (
            "It does not change KUA runtime, source pin",
            "root #3 / consumer #31 checklist state",
            "does not claim that KUA has built or live-tested d51e9b",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)




    def test_latest_upstream_master_delta_does_not_change_gal_hit_testing(self) -> None:
        latest = self.document.split(
            "## 6. Latest upstream-master re-verification — `b720909`", 1
        )[1]

        for phrase in (
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "five commits / eight changed paths",
            "3d-viewer/3d_rendering/opengl/create_scene.cpp",
            "utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp",
            "pcb_calculator/calculator_panels/panel_pth_size.cpp",
            "pcbnew/toolbars_pcb_editor.cpp",
            "pcbnew/pcb_marker.cpp",
            "qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp",
            "common/view/view.cpp",
            "include/view/view.h",
            "include/view/view_item.h",
            "GAL renderer/draw-priority code",
            "Eeschema/PCB selection collectors",
            "complete protobuf `items()` list",
            "SetItems(ids)",
            "more than four item IDs",
            "not view visibility, clipping, point-hit geometry, or painter order",
            "does not add access to the private `VIEW_ITEM_DATA::HIDDEN` state",
            "does not change the accepted production pin, KUA ABI/runtime",
            "does not claim that KUA has built or live-tested KiCad master `b720909`",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)

    def test_latest_hit_test_audit_keeps_topmost_picking_gate_open(self) -> None:
        latest = self.document.split(
            "## 6. Latest upstream-master re-verification — `b720909`", 1
        )[1]
        for phrase in (
            "actual per-item visibility",
            "layer visibility",
            "clipping/viewport visibility",
            "exact painter ordering",
            "root #3 / consumer #31 hit-testing acceptance state",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)


if __name__ == "__main__":
    unittest.main()

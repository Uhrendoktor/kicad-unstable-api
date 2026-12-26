"""Regression guards for the native action/transaction dispatch audit."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-tool-dispatch-proposal.md"


class NativeToolDispatchProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = PROPOSAL.read_text(encoding="utf-8")
        cls.latest = cls.document.split(
            "## 8. Current KiCad master re-verification — d51e9b", 1
        )[1]

    def test_current_master_delta_is_separate_from_the_production_pin(self) -> None:
        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "0ddb26684c89ade26b0667bcb0920ddc01bd20d7",
            "three commits / 33 changed paths",
            "e3efa3e925e51ac46897204142e0c7146b124539",
            "f1071ac5732b8f95982ed0d2360ede483bc5fa6c",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_native_action_and_interactive_move_routes_remain_api_server_only(self) -> None:
        for phrase in (
            "RunAction",
            "InteractiveMoveItems",
            "API_HANDLER_BOARD",
            "API_HANDLER_SCH",
            "KIFACE::HandleApiRequest",
            "KIWAY::ProcessApiRequest",
            "TOOL_MANAGER",
            "does not make the API-server commands a KUA extension API",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_member_dependent_via_stack_cleanup_stays_inside_board_commit(self) -> None:
        for phrase in (
            "pcbnew/board_commit.cpp",
            "pcbnew/generators/pcb_via_stack.h",
            "BOARD_COMMIT::Push()",
            "RequiresMembers()",
            "GetItems()` is empty",
            "PCB_VIA_STACK",
            "updates native selection bookkeeping",
            "must execute inside the owning editor/document",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_no_kua_runtime_or_acceptance_is_claimed(self) -> None:
        for phrase in (
            "It does not change the accepted production pin, KUA ABI/runtime",
            "does not claim that KUA has built or live-tested KiCad master",
            "root #3 / consumer #31 acceptance state",
            "Stable native action dispatch still needs a KiCad-owned, frame-scoped in-process service.",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)


    def test_current_master_pcb_collision_api_is_not_a_kua_dispatch_service(self) -> None:
        current = self.document.split(
            "## 9. Current KiCad master re-verification — PCB collision query API (c00f0ef, 2026-12-25)", 1
        )[1]

        for phrase in (
            "c00f0efac3309830e4c27f9150dc68a0b7f4dbe6",
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "five commits / 14 changed paths",
            "CheckItemCollisions",
            "API_HANDLER_BOARD",
            "API_HANDLER_PCB",
            "Pgm().GetApiServer()",
            "HandleInternalApiRequest()",
            "GenerateNetlistRequest",
            "RelinkFootprintsRequest",
            "not in this internal allow-list",
            "cannot be treated as a KUA extension call",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

    def test_collision_query_is_document_geometry_not_rendered_gal_picking(self) -> None:
        current = self.document.split(
            "## 9. Current KiCad master re-verification — PCB collision query API (c00f0ef, 2026-12-25)", 1
        )[1]

        for phrase in (
            "DRC_PROVIDER::IsGeometryItem()",
            "DRC_PROVIDER::ForEachGeometryItem()",
            "DRC_RTREE",
            "GetEffectiveShape()",
            "has no cursor/screen point",
            "viewport or GAL layer-item query input",
            "No painter-order key is returned.",
            "VIEW_ITEM_DATA::HIDDEN",
            "PCB_FIELD::IsVisible()",
            "not the topmost object at a mouse location",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

    def test_collision_result_shape_and_candidate_nonmutation_are_documented(self) -> None:
        current = self.document.split(
            "## 9. Current KiCad master re-verification — PCB collision query API (c00f0ef, 2026-12-25)", 1
        )[1]

        for phrase in (
            "google.protobuf.Any",
            "at least one board layer",
            "optional list of target KIIDs",
            "actual geometric distance",
            "corresponding position",
            "not against one another",
            "non-mutation for proposed candidates/new nets",
            "invisible-field filtering",
            "does not change KUA ABI/runtime",
            "root #3 / consumer #31 acceptance state",
            "does not claim that KUA has built or live-tested that upstream revision",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)


    def test_latest_drc_exclusion_serialization_delta_preserves_collision_api_boundary(self) -> None:
        current = self.document.split(
            "## 10. Latest KiCad master delta — DRC exclusion marker restoration (b720909, 2026-12-25)", 1
        )[1]

        for phrase in (
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "c00f0efac3309830e4c27f9150dc68a0b7f4dbe6",
            "five commits / nine changed paths",
            "pcbnew/pcb_marker.cpp",
            "PCB_MARKER::FromProto()",
            "first four item identifiers",
            "all repeated `DrcMarker.items`",
            "more than four associated item UUIDs",
            "api/proto/board/board_commands.proto",
            "pcbnew/api/api_handler_board_collisions.cpp",
            "pcbnew/api/api_handler_pcb.cpp",
            "pcbnew/drc/drc_provider.cpp",
            "pcbnew/drc/drc_rtree.h",
            "common/view/view.cpp",
            "CheckItemCollisions",
            "GenerateNetlistRequest",
            "RelinkFootprintsRequest",
            "No cursor-point",
            "changes no KUA ABI/runtime",
            "root #3 / consumer #31 acceptance state",
            "does not claim that KUA has built or live-tested that upstream revision",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)


    def test_latest_master_delta_does_not_add_kua_action_or_commit_bridge(self) -> None:
        current = self.document.split(
            "## 11. Current KiCad master re-verification — d51e9b to b720909 (2026-12-26)", 1
        )[1]

        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "ten commits / 22 changed paths",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "CheckItemCollisions",
            "handleCheckItemCollisions",
            "normal board API-server handler map",
            "not a general action dispatcher",
            "pcbnew/api/api_handler_pcb.cpp",
            "not in the KIFACE in-process allow-list",
            "GenerateNetlistRequest",
            "RelinkFootprintsRequest",
            "pcbnew/toolbars_pcb_editor.cpp",
            "placeBarcode",
            "default right toolbar",
            "does not add a toolbar-mutation API",
            "include/tool/tool_manager.h",
            "common/tool/tool_manager.cpp",
            "common/kiway.cpp",
            "common/api/api_server.cpp",
            "eeschema/api/api_handler_sch.cpp",
            "pcbnew/board_commit.cpp",
            "eeschema/sch_commit.cpp",
            "RunAction",
            "InteractiveMoveItems",
            "source-only re-verification",
            "changes no KUA ABI/runtime",
            "root #3 / consumer #31 acceptance state",
            "does not claim that KUA has built or live-tested KiCad master",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

if __name__ == "__main__":
    unittest.main()

"""Regression checks for the current-master Symbol Editor dispatch audit."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "symbol-editor-lifecycle-proposal.md"


class SymbolEditorDispatchAuditTests(unittest.TestCase):
    def setUp(self) -> None:
        self.document = PROPOSAL.read_text(encoding="utf-8")
        self.latest = self.document.split("## Latest upstream-master re-verification (2026-12-25)", 1)[1]

    def test_latest_source_and_production_pin_are_distinguished(self) -> None:
        self.assertIn("e3efa3e925e51ac46897204142e0c7146b124539", self.latest)
        self.assertIn("984d9ebb915cfca766b15527c391174a8afaab23", self.latest)
        self.assertIn("68 commits ahead", self.latest)
        self.assertIn("production build pin is unchanged", self.latest)

    def test_in_process_kiface_route_does_not_target_live_symbol_editor(self) -> None:
        for phrase in (
            "IFACE::HandleApiRequest()",
            "`FRAME_SCH`",
            "`m_openHandler->HandleInternalApiRequest(...)`",
            "does not resolve `FRAME_SCH_SYMBOL_EDITOR`",
            "or dispatch through `m_openSymbolHandler`",
            "`KIWAY::ProcessApiRequest()`",
            "synchronously calls",
            "does not queue the request to the GUI thread",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_live_symbol_handler_is_registered_with_socket_server(self) -> None:
        for phrase in (
            "`API_HANDLER_SYMBOL`",
            "`Pgm().GetApiServer().RegisterHandler(...)`",
            "`m_handlers`",
            "`handleApiRequestString()`",
            "queues a wx event",
            "private",
            "not an extension-callable frame dispatcher",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_typed_operations_and_target_identity_are_described_precisely(self) -> None:
        for phrase in (
            "`OpenLibraryItem`",
            "`GetOpenDocuments`",
            "`SaveDocument`",
            "`SaveCopyOfDocument`",
            "`RevertDocument`",
            "`context()->LoadSymbol(libId)`",
            "`context()->SaveSymbol()`",
            "explicit target-player identity",
            "`DocumentType`",
            "`LibraryIdentifier`",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_reverification_does_not_claim_kua_implementation_or_acceptance(self) -> None:
        for phrase in (
            "No KUA ABI, runtime behavior, fixtures, production source pin or live-editor acceptance evidence changes",
            "No root #3 or consumer #31 implementation checkbox is changed",
            "A safe KUA implementation still requires a KiCad-owned in-process service",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_current_master_source_links_are_pinned_to_the_audited_sha(self) -> None:
        for path in (
            "eeschema/eeschema.cpp#L1545-L1558",
            "eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441",
            "eeschema/api/api_handler_symbol.cpp#L207-L374",
            "include/api/api_server.h#L72-L160",
            "common/api/api_server.cpp#L254-L373",
            "common/kiway.cpp#L860-L866",
            "api/proto/common/commands/editor_commands.proto#L39-L44",
        ):
            with self.subTest(path=path):
                self.assertIn(f"/blob/e3efa3e925e51ac46897204142e0c7146b124539/{path}", self.latest)


    def test_latest_upstream_master_reverification_preserves_symbol_editor_boundary(self) -> None:
        current = self.document.split(
            "## 9. Current KiCad master re-verification — b720909 (2026-12-25)", 1
        )[1]

        for phrase in (
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "e3efa3e925e51ac46897204142e0c7146b124539",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "79 commits ahead",
            "11 commits / 23 changed paths",
            "no Eeschema Symbol Editor frame",
            "symbol_edit_frame.cpp",
            "api_handler_symbol.cpp",
            "OpenLibraryItem",
            "GetOpenDocuments",
            "SaveDocument",
            "SaveCopyOfDocument",
            "RevertDocument",
            "API_HANDLER_SYMBOL",
            "Pgm().GetApiServer()",
            "IFACE::HandleApiRequest()",
            "byte-identical",
            "does not select `FRAME_SCH_SYMBOL_EDITOR`",
            "m_openSymbolHandler",
            "m_openHandler->HandleInternalApiRequest",
            "does not identify a target Symbol Editor/player",
            "It changes no KUA ABI/runtime",
            "no root #3 / consumer #31 implementation checkbox changes",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

    def test_current_master_symbol_dispatch_source_links_use_the_current_sha(self) -> None:
        current = self.document.split(
            "## 9. Current KiCad master re-verification — b720909 (2026-12-25)", 1
        )[1]

        for path in (
            "eeschema/eeschema.cpp#L1545-L1558",
            "eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441",
            "eeschema/api/api_handler_symbol.cpp#L56-L74",
            "eeschema/api/api_handler_symbol.cpp#L207-L374",
            "api/proto/common/commands/editor_commands.proto#L39-L44",
            "include/api/api_server.h#L72-L160",
            "common/api/api_server.cpp#L254-L373",
            "common/kiway.cpp#L860-L866",
        ):
            with self.subTest(path=path):
                self.assertIn(f"/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/{path}", current)


    def test_latest_2026_master_reverification_preserves_symbol_editor_boundary(self) -> None:
        current = self.document.split(
            "## 10. Latest upstream-master re-verification — 1ed62b5 (2026-12-26)", 1
        )[1]

        for phrase in (
            "1ed62b5336bb1915348f6e3bf1c2b564a0921b46",
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "18 commits / 37 changed paths",
            "eeschema_jobs_handler.cpp",
            "CLI schematic-loading path",
            "eeschema/sch_sheet.cpp",
            "exact pin/no-connect position",
            "eeschema/symbol_editor/symbol_edit_frame.cpp",
            "eeschema/api/api_handler_symbol.cpp",
            "api/proto/common/commands/editor_commands.proto",
            "include/api/api_server.h",
            "common/api/api_server.cpp",
            "IFACE::HandleApiRequest()",
            "FRAME_SCH_SYMBOL_EDITOR",
            "m_openSymbolHandler",
            "explicit target Symbol Editor/player identity",
            "changes no KUA ABI/runtime",
            "does not close the root #3 / consumer #31 Symbol Editor dispatch gate",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

    def test_2026_current_master_symbol_dispatch_source_links_use_1ed62b5(self) -> None:
        current = self.document.split(
            "## 10. Latest upstream-master re-verification — 1ed62b5 (2026-12-26)", 1
        )[1]

        for path in (
            "eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441",
            "eeschema/api/api_handler_symbol.cpp#L56-L74",
            "eeschema/api/api_handler_symbol.cpp#L207-L374",
            "eeschema/eeschema.cpp#L1545-L1558",
            "api/proto/common/commands/editor_commands.proto#L39-L44",
            "include/api/api_server.h#L72-L160",
            "common/api/api_server.cpp#L254-L373",
            "common/kiway.cpp#L860-L866",
        ):
            with self.subTest(path=path):
                self.assertIn(f"/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/{path}", current)


if __name__ == "__main__":
    unittest.main()

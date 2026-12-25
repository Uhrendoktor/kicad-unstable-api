"""Regression guards for the current-master native library-browser provider audit."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "library-browser-provider-proposal.md"


class LibraryBrowserProviderProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = PROPOSAL.read_text(encoding="utf-8")
        cls.latest = cls.document.split(
            "## 9. Current KiCad master re-verification — d51e9b", 1
        )[1]

    def test_latest_upstream_tip_is_separate_from_the_production_pin(self) -> None:
        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "0ddb26684c89ade26b0667bcb0920ddc01bd20d7",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "three commits / 33 changed paths",
            "None of the changed paths touches the native library-browser/provider boundary.",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_library_tree_and_provider_sources_are_unchanged(self) -> None:
        for phrase in (
            "include/lib_tree_item.h",
            "include/lib_tree_model_adapter.h",
            "include/widgets/lib_tree.h",
            "common/lib_tree_model_adapter.cpp",
            "common/api/api_handler_libraries.cpp",
            "api/proto/common/commands/library_commands.proto",
            "Eeschema symbol chooser/tree/preview implementation sources",
            "common design-block chooser/tree adapter",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_search_libraries_is_declared_but_not_registered(self) -> None:
        for phrase in (
            "API_HANDLER_LIBRARIES",
            "GetLibraryItems",
            "GetLibraryStatuses",
            "ReloadLibrary",
            "GetItemsFromLibrary",
            "SearchLibraries",
            "no `registerHandler<SearchLibraries>`",
            "A message declaration alone is not a callable native command.",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_exported_metadata_mix_in_is_not_a_provider_registry(self) -> None:
        for phrase in (
            "LIB_TREE_ITEM",
            "APIEXPORT",
            "LIB_ID",
            "wxString",
            "LIB_TREE_MODEL_ADAPTER",
            "PANEL_SYMBOL_CHOOSER",
            "PANEL_FOOTPRINT_CHOOSER",
            "native C++ preview seam",
            "authoritative provider registry",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_provider_capability_remains_unimplemented(self) -> None:
        for phrase in (
            "The native library-browser/provider capability remains unimplemented",
            "does not change the accepted production pin, KUA ABI/runtime",
            "root #3 / consumer #31 acceptance state",
            "no claim is made that KUA has built or live-tested KiCad master",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)


if __name__ == "__main__":
    unittest.main()

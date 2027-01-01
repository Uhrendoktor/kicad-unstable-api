"""Regression guards for the current-master native preview renderer audit."""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-ui-platform-audits.md"


class NativePreviewRendererProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = PROPOSAL.read_text(encoding="utf-8")
        cls.latest = cls.document.split(
            "## 6. Current KiCad master re-verification (2026-12-25)", 1
        )[1]

    def test_latest_upstream_tip_is_separated_from_the_production_pin(self) -> None:
        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "69 commits / 191 changed files",
            "0ddb26684c89ade26b0667bcb0920ddc01bd20d7",
            "three commits / 33 changed files",
            "upstream-source review only",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_intervening_master_delta_does_not_touch_preview_sources(self) -> None:
        for phrase in (
            "f1071ac5732b8f95982ed0d2360ede483bc5fa6c",
            "pcbnew: remove a tuning pattern when its last track is deleted",
            "resolve text variables everywhere a field's URL is opened",
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "pcbnew: remove a microvia stack when its last via is deleted",
            "None of these three commits changes a preview widget, preview panel, preview renderer, KIFACE preview factory or preview-specific CMake source list.",
            "No preview-related path appears in the 33-file delta.",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_footprint_factory_is_exported_but_remains_a_native_cpp_seam(self) -> None:
        for phrase in (
            "FOOTPRINT_PREVIEW_PANEL_BASE",
            "APIEXPORT",
            "Create(wxWindow*, KIWAY&)",
            "DisplayFootprint(const LIB_ID&)",
            "KIWAY::KiFACE(KIWAY::FACE_PCB)",
            "FRAME_FOOTPRINT_PREVIEW",
            "dynamic_cast",
            "preview-owned dummy BOARD and separate view",
            "std::shared_ptr<FOOTPRINT>",
            "EDA_DRAW_PANEL_GAL*",
            "host-owned opaque record",
            "It must not forward the base pointer or its C++ values to separately built extensions.",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_symbol_and_schematic_preview_are_not_exported_factories(self) -> None:
        for phrase in (
            "SYMBOL_PREVIEW_WIDGET",
            "unannotated wxPanel subclass",
            "SCH_PREVIEW_PANEL",
            "unannotated EDA_DRAW_PANEL_GAL subclass",
            "FRAME_SCH_VIEWER",
            "full SYMBOL_VIEWER_FRAME",
            "does not add a reusable embeddable symbol-preview factory",
            "KiCad global C++ visibility remains hidden",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_pinned_source_audit_separates_widget_visibility_from_exported_factory(self) -> None:
        for phrase in (
            "SYMBOL_PREVIEW_WIDGET",
            "unannotated wxPanel subclass",
            "SCH_PREVIEW_PANEL",
            "unannotated EDA_DRAW_PANEL_GAL subclass",
            "KiCad global C++ visibility remains hidden",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_kua_native_preview_source_overlay_covers_all_four_renderers(self) -> None:
        audit = self.document.split(
            "## 10. Native preview factories through a KUA CMake source overlay", 1
        )[1]

        for phrase in (
            "CMAKE_PROJECT_INCLUDE",
            "eeschema_kiface_objects",
            "pcbnew_kiface_objects",
            "SYMBOL_PREVIEW_WIDGET",
            "SCH_DESIGN_BLOCK_PREVIEW_WIDGET",
            "FOOTPRINT_PREVIEW_PANEL::New",
            "PCB_IO_MGR::Load",
            "KUA_GetNativePreviewBridgeV1",
            "original_module.symbol",
            "stock prebuilt KIFACE",
            "exact-source KIFACE build and live interaction validation are pending",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, audit)

    def test_proxy_uses_only_the_opaque_in_module_preview_bridge(self) -> None:
        proxy = (ROOT / "src" / "kiface_proxy.cpp").read_text(encoding="utf-8")
        adapter = (ROOT / "src" / "kiface_adapter.cpp").read_text(encoding="utf-8")
        bridge_header = (ROOT / "src" / "native_preview_bridge.h").read_text(encoding="utf-8")
        eeschema_bridge = (ROOT / "src" / "native_preview_bridge_eeschema.cpp").read_text(encoding="utf-8")
        pcbnew_bridge = (ROOT / "src" / "native_preview_bridge_pcbnew.cpp").read_text(encoding="utf-8")
        overlay = (ROOT / "cmake" / "kua-stock-proxies.cmake").read_text(encoding="utf-8")

        for phrase in (
            "native_preview_bridge_for",
            "KUA_NATIVE_PREVIEW_BRIDGE_SERVICE_ID",
            "bridge->create",
            "bridge->load_symbol",
            "bridge->load_schematic",
            "bridge->load_footprint",
            "bridge->load_pcb_layout",
            "bridge->get_viewport",
            "bridge->set_viewport",
            "bridge->destroy",
            "window_belongs_to_editor",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, proxy)

        for phrase in (
            "original_preview_getter",
            "KUA_NATIVE_PREVIEW_BRIDGE_ABI_VERSION",
            "KUA_NATIVE_PREVIEW_BRIDGE_SERVICE_ID",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, adapter)

        for phrase in (
            "KUA_NativePreviewBridgeV1",
            "void* state",
            "void** window_out",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, bridge_header)

        for phrase in (
            "SYMBOL_PREVIEW_WIDGET",
            "SCH_DESIGN_BLOCK_PREVIEW_WIDGET",
            "EESCHEMA_HELPERS::LoadSchematic",
            "BuildSheetListSortedByPageNumbers",
            "SetCurrentSheet",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, eeschema_bridge)

        for phrase in (
            "FOOTPRINT_PREVIEW_PANEL::New",
            "PCB_IO_MGR::Load",
            "SyncLayersVisibility",
            "DisplayBoard",
            "std::unique_ptr<BOARD>",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, pcbnew_bridge)

        for phrase in (
            "cmake_language(DEFER",
            "kua_stock_proxies",
            "KUA_STOCK_PROXY",
            "proxy-exports.map",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, overlay)

        self.assertNotIn("FOOTPRINT_PREVIEW_PANEL_BASE::Create", proxy)
        self.assertNotIn("SYMBOL_PREVIEW_WIDGET", proxy)
        self.assertNotIn("SCH_DESIGN_BLOCK_PREVIEW_WIDGET", proxy)
        self.assertNotIn("BOARD_LOADER", proxy)


    @unittest.skipUnless(
        sys.platform.startswith("linux") and all(shutil.which(tool) for tool in ("cc", "ldd", "nm")),
        "requires Linux ELF tools",
    )
    def test_stage_proxies_preserves_both_stock_modules(self) -> None:
        workflow = (ROOT / ".github/workflows/native-loader.yml").read_text(encoding="utf-8")
        step = workflow.split("- name: Verify stock runtime and stage only KUA proxies", 1)[1].split("- name:", 1)[0]
        script = textwrap.dedent(step.split("run: |", 1)[1])
        with tempfile.TemporaryDirectory(prefix="stock build ") as tmp:
            root = Path(tmp)
            build = root / ".cache/kicad-build/kua-proxies"
            build.mkdir(parents=True)
            stock = root / "stock"
            stock.mkdir()
            for name in ("_eeschema.kiface", "_pcbnew.kiface"):
                for folder, result in ((build, 1), (stock, 2)):
                    subprocess.run(
                        ["cc", "-shared", "-fPIC", "-x", "c", "-", "-o", str(folder / name)],
                        input=f"int KIFACE_1(void) {{ return {result}; }}",
                        text=True, check=True,
                    )
                shutil.copyfile(stock / name, root / name)
            env = dict(os.environ, GITHUB_WORKSPACE=tmp, GITHUB_ENV=str(root / "env"),
                       KUA_STOCK_KIFACE_DIR=str(stock), LD_LIBRARY_PATH=tmp,
                       KUA_EESCHEMA_INSTALL_DIR=tmp, KUA_PCBNEW_INSTALL_DIR=tmp)
            subprocess.run(["sh", "-ec", script], cwd=tmp, env=env, check=True)
            for name in ("_eeschema.kiface", "_pcbnew.kiface"):
                self.assertEqual((root / name).read_bytes(), (stock / name).read_bytes())
                self.assertEqual((root / "build/real-kicad" / name).read_bytes(), (build / name).read_bytes())
            shutil.copyfile(build / "_eeschema.kiface", root / "_eeschema.kiface")
            mismatch = subprocess.run(["sh", "-ec", script], cwd=tmp, env=env, capture_output=True)
            self.assertNotEqual(mismatch.returncode, 0)

    def test_live_preview_smoke_exercises_owner_and_cross_editor_renderers(self) -> None:
        smoke = (ROOT / "tests" / "native" / "real_smoke_windows.cpp").read_text(encoding="utf-8")

        for phrase in (
            "const bool schematic_editor = state.editor_kind == KUA_EDITOR_SCHEMATIC;",
            "const size_t common_preview_index = schematic_editor ? 0u : 2u;",
            "const size_t document_preview_index = schematic_editor ? 1u : 3u;",
            "cross_editor_board_ok",
            "board_preview.stale_preview == -1",
            "symbol_file.c_str()",
            "native_preview_probes[common_preview_index].destroyed > 0",
            "native_preview_probes[document_preview_index].destroyed > 0",
            "const bool native_preview_document_seen",
            "(!require_native_previews || native_preview_document_seen)",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, smoke)

        # Eeschema composes an independent board from the PCBNew factory.
        self.assertIn("state.editor_kind == KUA_EDITOR_SCHEMATIC", smoke)
        self.assertIn("KUA_PREVIEW_SYMBOL", smoke)
        self.assertIn("KUA_PREVIEW_FOOTPRINT", smoke)

    def test_latest_3d_preview_changes_do_not_create_an_eda_preview_api(self) -> None:
        current = self.document.split(
            "## 7. Latest KiCad master re-verification — Windows 3D file preview is a separate path (b720909, 2026-12-26)", 1
        )[1]

        for phrase in (
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "10 commits / 22 changed paths",
            "e50cb19c08df241172a390c76ebb6fcd1e47866f",
            "KICAD_3D_PREVIEW_HANDLER::InitializeOpenCascadeComponents()",
            "IPreviewHandler",
            "host-provided native `HWND`",
            "directional key/fill lights and ambient lighting",
            "LoadAndDisplay3DContent()",
            "asynchronously imports a model file path",
            "no KUA extension callback, opaque preview handle or C ABI",
            "6215791ea05a7bbf2da45a9db92dd4daa6943b4f",
            "RENDER_3D_OPENGL::backfillPostMachine()",
            "plugR <= holeOuterR",
            "coincident shell/Z-fighting",
            "FOOTPRINT_PREVIEW_PANEL_BASE",
            "SYMBOL_PREVIEW_WIDGET",
            "SCH_PREVIEW_PANEL",
            "not a 2D GAL preview widget or a new preview-context API",
            "changes no KUA preview ABI/runtime",
            "root #3 / consumer #31 acceptance checkbox",
            "does not claim that KUA has built or live-tested that upstream revision",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

    def test_current_master_keeps_native_pan_zoom_but_still_lacks_an_exported_factory(self) -> None:
        current = self.document.split(
            "### Current KiCad master re-verification — b221dae (2026-12-27)", 1
        )[1]

        for phrase in (
            "b221dae1030be378ecad4850ce568f31275511ba",
            "20 commits / 42 changed paths",
            "KIGFX::WX_VIEW_CONTROLS",
            "DRAG_PANNING",
            "DRAG_ZOOMING",
            "native mouse-wheel",
            "per-KIFACE preview factory/service",
            "does not close root #3 / consumer #31 preview acceptance",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

        self.assertIn('CMAKE_CXX_VISIBILITY_PRESET "hidden"', current)

    def test_native_symbol_chooser_uses_the_preview_widget_blocks_should_embed(self) -> None:
        current = self.document.split(
            "### Current KiCad master re-verification — b221dae (2026-12-27)", 1
        )[1]

        for phrase in (
            "PANEL_SYMBOL_CHOOSER",
            "constructs `SYMBOL_PREVIEW_WIDGET` directly",
            "DisplaySymbol()",
            "selected library ID, unit and body style",
            "panel_symbol_chooser.cpp#L508-L534",
            "panel_symbol_chooser.cpp#L698-L699",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

    def test_kua_proxy_uses_opaque_owner_kiface_bridges_for_all_four_renderers(self) -> None:
        source = (ROOT / "src" / "kiface_proxy.cpp").read_text(encoding="utf-8")
        api = (ROOT / "include" / "kicad_unstable_api" / "extension_api.h").read_text(encoding="utf-8")
        adapter = (ROOT / "src" / "kiface_adapter.cpp").read_text(encoding="utf-8")

        for phrase in (
            "native_preview_bridge_for",
            "bridge->create",
            "bridge->load_symbol",
            "bridge->load_schematic",
            "bridge->load_footprint",
            "bridge->load_pcb_layout",
            "bridge->get_viewport",
            "bridge->set_viewport",
            "bridge->destroy",
            "window_belongs_to_editor",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, source)

        for phrase in (
            "original_preview_getter",
            "KUA_NATIVE_PREVIEW_BRIDGE_ABI_VERSION",
            "KUA_NATIVE_PREVIEW_BRIDGE_SERVICE_ID",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, adapter)

        for phrase in (
            "KUA_PREVIEW_SYMBOL",
            "KUA_PREVIEW_SCHEMATIC",
            "KUA_PREVIEW_FOOTPRINT",
            "KUA_PREVIEW_PCB_LAYOUT",
            "ui_preview_create",
            "ui_preview_load_symbol",
            "ui_preview_load_schematic",
            "ui_preview_load_footprint",
            "ui_preview_load_pcb_layout",
            "ui_preview_destroy",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, api)

        # KiCad renderer classes and model loaders live only inside owner-KIFACE bridge TUs.
        for private_symbol in (
            "FOOTPRINT_PREVIEW_PANEL_BASE::Create",
            "SYMBOL_PREVIEW_WIDGET",
            "SCH_DESIGN_BLOCK_PREVIEW_WIDGET",
            "BOARD_LOADER",
        ):
            with self.subTest(private_symbol=private_symbol):
                self.assertNotIn(private_symbol, source)

    def test_preview_abi_consumers_require_the_matching_kua_runtime(self) -> None:
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        package = (ROOT / "pyproject.toml").read_text(encoding="utf-8")
        c_manifest = (ROOT / "examples" / "c" / "footprint-preview" / "kua-plugin.toml").read_text(
            encoding="utf-8"
        )
        cpp_manifest = (ROOT / "examples" / "cpp" / "native-previews" / "kua-plugin.toml").read_text(
            encoding="utf-8"
        )
        self.assertIn("project(kicad_unstable_api VERSION 0.1.3", cmake)
        self.assertIn('version = "0.1.3"', package)
        self.assertIn('kua-version = "0.1.3"', c_manifest)
        self.assertIn('kua-version = "0.1.3"', cpp_manifest)

    def test_capability_catalogue_tracks_the_latest_preview_audit(self) -> None:
        catalogue = (
            ROOT / "docs" / "api-capability-catalog.md"
        ).read_text(encoding="utf-8")
        section = catalogue.split("### Native preview-context boundary", 1)[1]
        section = section.split("## 11.", 1)[0]

        for phrase in (
            "**SDK implemented; native bridge in progress:**",
            "Native wheel/drag/pan input remains in KiCad's existing GAL controls.",
            "Generic host callback and typed C++ facade implemented",
            "in-module factory routing added on the feature branch",
            "exact-source compilation, runtime interaction and multi-platform acceptance are still pending",
            "FOOTPRINT_PREVIEW_PANEL",
            "PCB_IO_MGR::Load",
            ".kicad_sym",
            "CMAKE_PROJECT_INCLUDE",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, section)


if __name__ == "__main__":
    unittest.main()

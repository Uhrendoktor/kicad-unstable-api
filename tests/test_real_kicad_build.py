from __future__ import annotations

import importlib.util
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

ROOT = Path(__file__).parents[1]
SPEC = importlib.util.spec_from_file_location(
    "kua_build_real_kicad_proxy", ROOT / "tools" / "build_real_kicad_proxy.py"
)
assert SPEC and SPEC.loader
build_proxy = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(build_proxy)


class RealKiCadBuildToolTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.build_dir = self.root / "build"
        self.source_dir = self.root / "kicad"
        self.build_dir.mkdir()
        self.source_dir.mkdir()
        self.source_file = self.source_dir / "eeschema" / "eeschema.cpp"
        self.source_file.parent.mkdir()
        self.source_file.write_text("// compile database fixture\n", encoding="utf-8")

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_build_kiapi_target_generates_headers_and_returns_library(self) -> None:
        build_root = self.root / "kicad-build"
        api_cpp = build_root / "api" / "cpp"
        envelope_header = api_cpp / "api" / "common" / "envelope.pb.h"
        cross_probe_header = api_cpp / "api" / "common" / "commands" / "cross_probe_commands.pb.h"
        kiapi_library = build_root / "api" / "libkiapi.so"

        def fake_build(command, check):
            self.assertEqual(
                command,
                ["cmake", "--build", str(build_root), "--target", "kiapi", "--parallel", "2"],
            )
            self.assertTrue(check)
            envelope_header.parent.mkdir(parents=True, exist_ok=True)
            cross_probe_header.parent.mkdir(parents=True, exist_ok=True)
            envelope_header.touch()
            cross_probe_header.touch()
            kiapi_library.parent.mkdir(parents=True, exist_ok=True)
            kiapi_library.touch()

        with patch.object(build_proxy.subprocess, "run", side_effect=fake_build) as run:
            include_dir, library = build_proxy.build_kiapi_target(build_root)

        run.assert_called_once()
        self.assertEqual(include_dir, api_cpp)
        self.assertEqual(library, kiapi_library.resolve())

    def test_extracts_real_compile_flags_without_object_outputs(self) -> None:
        entry = {
            "directory": str(self.build_dir),
            "file": str(self.source_file),
            "arguments": [
                "/usr/bin/c++",
                "-std=gnu++20",
                "-I/source/include",
                "-I/generated/include",
                "-DKICAD_TEST_FLAG=1",
                "-c",
                str(self.source_file),
                "-o",
                "CMakeFiles/eeschema.dir/eeschema.cpp.o",
                "-MD",
                "-MF",
                "CMakeFiles/eeschema.dir/eeschema.cpp.o.d",
                "-MT",
                "CMakeFiles/eeschema.dir/eeschema.cpp.o",
            ],
        }
        compiler, flags = build_proxy.compiler_and_flags(entry)

        self.assertEqual(compiler, "/usr/bin/c++")
        self.assertIn("-std=gnu++20", flags)
        self.assertIn("-I/source/include", flags)
        self.assertIn("-I/generated/include", flags)
        self.assertIn("-DKICAD_TEST_FLAG=1", flags)
        self.assertNotIn("-c", flags)
        self.assertNotIn(str(self.source_file), flags)
        self.assertFalse(any(flag.startswith("-o") for flag in flags))
        self.assertFalse(any(flag.startswith("-MF") for flag in flags))
        self.assertFalse(any(flag.startswith("-MT") for flag in flags))

    def test_build_command_targets_each_editor_and_embeds_source_tag(self) -> None:
        entry = {
            "directory": str(self.build_dir),
            "file": str(self.source_file),
            "arguments": ["/usr/bin/c++", "-std=c++20", "-I/kicad/include",
                          "-c", str(self.source_file), "-o", "eeschema.o"],
        }
        proxy_sources = [
            ROOT / "src" / "kiface_proxy.cpp",
            ROOT / "src" / "ui_handle_registry.cpp",
            ROOT / "src" / "kiface_adapter.cpp",
            ROOT / "src" / "editor_api.cpp",
            ROOT / "src" / "property_grid_api.cpp",
            ROOT / "src" / "aui_api.cpp",
            ROOT / "src" / "menu_api.cpp",
            ROOT / "src" / "window_api.cpp",
            ROOT / "src" / "sizer_api.cpp",
            ROOT / "src" / "overlay_api.cpp",
        ]
        output = self.build_dir / "real-kicad" / "_pcbnew.kiface"
        generated_api_include = self.build_dir / "api" / "cpp"
        kiapi_library = self.build_dir / "api" / "libkiapi.so"
        command = build_proxy.make_link_command(
            entry, proxy_sources, output, "pcbnew", "b7066f886375b186ca8fa469de3a6382f6bba400",
            self.root / "libkigal.so.9.0.0",
            self.root / "pcbnew",
            generated_api_include,
            kiapi_library,
        )

        self.assertEqual(command[0], "/usr/bin/c++")
        self.assertIn("-std=c++20", command)
        self.assertIn("-fPIC", command)
        self.assertIn(str(generated_api_include), command)
        self.assertIn('-DKUA_KICAD_ABI_TAG="b7066f886375b186ca8fa469de3a6382f6bba400"', command)
        self.assertIn("-DKUA_BUILD_EDITOR_PCB", command)
        self.assertIn("-shared", command)
        for source in proxy_sources:
            self.assertIn(str(source), command)
        for previous, following in zip(proxy_sources, proxy_sources[1:]):
            self.assertLess(command.index(str(previous)), command.index(str(following)))
        self.assertIn(str(self.root / "libkigal.so.9.0.0"), command)
        self.assertIn(str(kiapi_library), command)
        self.assertIn("-Wl,-rpath,$ORIGIN/../common/gal", command)
        self.assertIn("-Wl,-rpath,$ORIGIN/../api", command)
        self.assertIn("-ldl", command)
        self.assertEqual(command[-1], str(output))

    def test_gal_import_verifier_finds_missing_kicad_gal_exports(self) -> None:
        proxy_undefined = (
            "                 U _ZN5KIGFX4VIEW11MakeOverlayEv\n"
            "                 U _ZN5KIGFX12VIEW_OVERLAY5ClearEv\n"
            "                 U _ZN3wx6Window6EnableEb\n"
        )
        gal_defined = (
            "0000000000010000 T _ZN5KIGFX4VIEW11MakeOverlayEv\n"
        )
        self.assertEqual(
            build_proxy.missing_gal_symbols(proxy_undefined, gal_defined),
            ["_ZN5KIGFX12VIEW_OVERLAY5ClearEv"],
        )

    def test_rejects_hidden_kicad_rtti_imports_that_break_eager_loading(self) -> None:
        proxy_undefined = (
            "                 U _ZTI14EDA_DRAW_FRAME\n"
            "                 U _ZTI16PROPERTIES_PANEL\n"
            "                 U _ZTI8EDA_ITEM\n"
            "                 U _ZTI8wxWindow\n"
        )
        self.assertEqual(
            build_proxy.unresolved_hidden_kicad_rtti(proxy_undefined),
            ["_ZTI14EDA_DRAW_FRAME", "_ZTI16PROPERTIES_PANEL", "_ZTI8EDA_ITEM"],
        )

    def test_allows_exported_wxwidgets_rtti_imports(self) -> None:
        proxy_undefined = "                 U _ZTI8wxWindow\n"
        self.assertEqual(build_proxy.unresolved_hidden_kicad_rtti(proxy_undefined), [])

    def test_resolves_one_compile_command_for_source_file(self) -> None:
        entry = {"file": str(self.source_file), "directory": str(self.build_dir)}
        result = build_proxy.resolve_entry([entry], "eeschema/eeschema.cpp")
        self.assertEqual(result, entry)

    def test_rejects_ambiguous_compile_database_entries(self) -> None:
        entry = {"file": str(self.source_file), "directory": str(self.build_dir)}
        with self.assertRaisesRegex(ValueError, "found 2"):
            build_proxy.resolve_entry([entry, entry], "eeschema/eeschema.cpp")


if __name__ == "__main__":
    unittest.main()

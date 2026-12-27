from __future__ import annotations

import importlib.util
import tempfile
import unittest
from unittest import mock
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
        output = self.root / "_pcbnew.kiface"
        command = build_proxy.make_link_command(
            entry, proxy_sources, output, "pcbnew", "984d9ebb915cfca766b15527c391174a8afaab23",
            self.root / "libkigal.so.9.0.0",
            self.root / "pcbnew",
        )

        self.assertEqual(command[0], "/usr/bin/c++")
        self.assertIn("-std=c++20", command)
        self.assertIn("-fPIC", command)
        self.assertIn('-DKUA_KICAD_ABI_TAG="984d9ebb915cfca766b15527c391174a8afaab23"', command)
        self.assertIn("-DKUA_EDITOR_KIND=KUA_EDITOR_KIND_PCB", command)
        self.assertNotIn("-DKUA_BUILD_EDITOR_PCB", command)

        schematic_command = build_proxy.make_link_command(
            entry, proxy_sources, self.root / "_eeschema.kiface", "eeschema",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            self.root / "libkigal.so.9.0.0", self.root / "pcbnew",
        )
        self.assertIn("-DKUA_EDITOR_KIND=KUA_EDITOR_KIND_SCHEMATIC", schematic_command)
        self.assertIn("-shared", command)
        for source in proxy_sources:
            self.assertIn(str(source), command)
        for previous, following in zip(proxy_sources, proxy_sources[1:]):
            self.assertLess(command.index(str(previous)), command.index(str(following)))
        self.assertIn(str(self.root / "libkigal.so.9.0.0"), command)
        self.assertIn("-Wl,-rpath,$ORIGIN/../common/gal", command)
        self.assertIn("-ldl", command)
        self.assertEqual(command[-1], str(output))

    def test_kiapi_command_links_generated_protobuf_and_build_relative_runtime_path(self) -> None:
        entry = {
            "directory": str(self.build_dir),
            "file": str(self.source_file),
            "arguments": ["/usr/bin/c++", "-std=c++20", "-c", str(self.source_file), "-o", "eeschema.o"],
        }
        generated = self.build_dir / "api" / "cpp"
        kiapi = self.build_dir / "api" / "libkiapi.so"
        kicommon = self.build_dir / "common" / "libkicommon.so"
        command = build_proxy.make_link_command(
            entry,
            [ROOT / "src" / "editor_api.cpp"],
            self.root / "real-kicad" / "_eeschema.kiface",
            "eeschema",
            "test-abi",
            self.root / "libkigal.so",
            self.source_dir / "pcbnew",
            generated,
            kiapi,
            kicommon,
        )
        self.assertIn(str(generated), command)
        self.assertIn(str(kiapi), command)
        self.assertIn(str(kicommon), command)
        self.assertIn("-Wl,-rpath,$ORIGIN/../build/api", command)
        self.assertIn("-Wl,-rpath,$ORIGIN/../build/common", command)
        self.assertIn("-Wl,-rpath,$ORIGIN/../common/gal", command)

    def test_build_kiapi_target_requires_generated_headers_and_library(self) -> None:
        generated = self.build_dir / "api" / "cpp"
        (generated / "api" / "common").mkdir(parents=True)
        (generated / "api" / "internal").mkdir(parents=True)
        (generated / "api" / "common" / "envelope.pb.h").touch()
        (generated / "api" / "internal" / "cross_probe_commands.pb.h").touch()
        library_dir = self.build_dir / "api"
        library_dir.mkdir(parents=True, exist_ok=True)
        (library_dir / "libkiapi.so").touch()
        common_dir = self.build_dir / "common"
        common_dir.mkdir(parents=True, exist_ok=True)
        (common_dir / "libkicommon.so").touch()
        with mock.patch.object(build_proxy.subprocess, "run") as run:
            include_dir, library, common_library = build_proxy.build_kiapi_target(self.build_dir)
        run.assert_called_once_with(
            ["cmake", "--build", str(self.build_dir), "--target", "kicommon", "--parallel", "2"],
            check=True,
        )
        self.assertEqual(include_dir, generated)
        self.assertEqual(library, (library_dir / "libkiapi.so").resolve())
        self.assertEqual(common_library, (common_dir / "libkicommon.so").resolve())

    def test_schematic_symbol_snapshot_uses_explicit_editor_kind_guard(self) -> None:
        source = (ROOT / "src" / "editor_api.cpp").read_text(encoding="utf-8")
        start = source.index("int32_t ui_schematic_read_symbol(")
        body = source[start:]
        guard = body.index("#if", 0)
        end = body.index("#endif", guard)
        editor_guard = body[guard:end]

        self.assertIn("#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB", editor_guard)
        self.assertNotIn("KUA_BUILD_EDITOR_PCB", editor_guard)

    def test_rejects_unknown_editor_kind(self) -> None:
        entry = {
            "directory": str(self.build_dir),
            "file": str(self.source_file),
            "arguments": ["/usr/bin/c++", "-std=c++20"],
        }
        with self.assertRaisesRegex(ValueError, "Unsupported editor"):
            build_proxy.make_link_command(
                entry, [], self.root / "_unknown.kiface", "unknown",
                "984d9ebb915cfca766b15527c391174a8afaab23",
                self.root / "libkigal.so.9.0.0", self.root / "pcbnew",
            )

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

"""Tests for exporting and consuming the pinned wxWidgets build configuration."""

from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from tools import export_wx_build_config as exporter


class WxBuildConfigExporterTests(unittest.TestCase):
    def test_read_cmake_cache_can_skip_build_compiler_validation_for_probe_caches(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            cache = Path(temporary) / "CMakeCache.txt"
            cache.write_text(
                "KUA_PROBE_VERSION:INTERNAL=3.4.0\\n",
                encoding="utf-8",
            )

            with self.assertRaisesRegex(exporter.ConfigError, "CMAKE_CXX_COMPILER is missing"):
                exporter.read_cmake_cache(cache)

            self.assertEqual(
                exporter.read_cmake_cache(cache, require_compiler=False),
                {"KUA_PROBE_VERSION": "3.4.0"},
            )

    def test_compile_flag_parser_separates_includes_definitions_and_options(self) -> None:
        parsed = exporter.parse_compile_flags(
            "-I/usr/include/wx-3.2 -isystem /opt/wx/include -D__WXGTK__ "
            "-DwxUSE_UNICODE=1 -pthread -fvisibility=hidden -std=c++11",
            Path.cwd(),
        )
        self.assertEqual(
            parsed["include_dirs"],
            [str(Path("/usr/include/wx-3.2").resolve()), str(Path("/opt/wx/include").resolve())],
        )
        self.assertEqual(parsed["definitions"], ["__WXGTK__", "wxUSE_UNICODE=1"])
        self.assertEqual(parsed["options"], ["-pthread", "-fvisibility=hidden"])

    def test_link_flag_parser_preserves_libraries_frameworks_and_link_options(self) -> None:
        parsed = exporter.parse_link_flags(
            "-L/usr/lib/wx -lwx_gtk3u_core-3.2 -lwx_baseu-3.2 "
            "-pthread -Wl,-rpath,/usr/lib/wx"
        )
        self.assertEqual(parsed["library_dirs"], [str(Path("/usr/lib/wx").resolve())])
        self.assertEqual(parsed["libraries"], ["wx_gtk3u_core-3.2", "wx_baseu-3.2"])
        self.assertEqual(parsed["options"], ["-pthread", "-Wl,-rpath,/usr/lib/wx"])

    def test_export_records_exact_compiler_wx_flags_and_abi(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            wx_include = root / "wx" / "include"
            wx_include.mkdir(parents=True)
            library_dir = root / "wx" / "lib"
            library_dir.mkdir(parents=True)
            wx_config = root / "wx-config"
            wx_config.write_text("test executable placeholder", encoding="utf-8")

            compiler = Path(exporter.sys.executable).resolve()
            cache = root / "CMakeCache.txt"
            cache.write_text(
                f"CMAKE_CXX_COMPILER:FILEPATH={compiler}\n"
                "CMAKE_CXX_COMPILER_ID:STRING=GNU\n"
                "CMAKE_CXX_COMPILER_VERSION:STRING=13.3.0\n"
                "CMAKE_BUILD_TYPE:STRING=Release\n"
                f"wxWidgets_CONFIG_EXECUTABLE:FILEPATH={wx_config}\n",
                encoding="utf-8",
            )
            source = root / "source" / "eeschema" / "eeschema.cpp"
            source.parent.mkdir(parents=True)
            source.touch()
            compile_database = root / "compile_commands.json"
            compile_database.write_text(
                json.dumps([{
                    "directory": str(root),
                    "file": str(source),
                    "arguments": [
                        str(compiler),
                        "-D_GLIBCXX_USE_CXX11_ABI=1",
                        "-std=c++20",
                        "-fno-rtti",
                        "-I" + str(wx_include),
                        "-c",
                        str(source),
                    ],
                }]),
                encoding="utf-8",
            )
            output = root / "wx-build-config.json"

            def fake_run(command, cwd=None):
                if command[0] == str(compiler) and command[1] == "--version":
                    return "g++ (GCC) 13.3.0"
                if command[0] == str(compiler) and command[1] == "-dumpmachine":
                    return "x86_64-linux-gnu"
                if Path(command[0]).resolve() == wx_config.resolve() and command[1] == "--version":
                    return "3.2.6"
                if Path(command[0]).resolve() == wx_config.resolve() and command[1] == "--selected-config":
                    return "gtk3-unicode-3.2"
                if Path(command[0]).resolve() == wx_config.resolve() and command[1] == "--cxxflags":
                    return f"-I{wx_include} -D__WXGTK__ -DwxUSE_UNICODE=1 -pthread"
                if Path(command[0]).resolve() == wx_config.resolve() and command[1] == "--libs":
                    return f"-L{library_dir} -lwx_gtk3u_core-3.2 -pthread"
                raise AssertionError(f"Unexpected command: {command}")

            with (
                mock.patch.object(exporter, "run_output", side_effect=fake_run),
                mock.patch.object(exporter.shutil, "which", side_effect=lambda value: value if Path(value).is_file() else None),
            ):
                metadata = exporter.export_config(
                    str(wx_config), cache, compile_database, output
                )

            self.assertTrue(output.is_file())
            self.assertEqual(metadata["schema_version"], 1)
            self.assertEqual(metadata["wxwidgets"]["version"], "3.2.6")
            self.assertEqual(metadata["wxwidgets"]["port"], "gtk3")
            self.assertTrue(metadata["wxwidgets"]["unicode"])
            self.assertEqual(metadata["wxwidgets"]["compile_definitions"], ["__WXGTK__", "wxUSE_UNICODE=1"])
            self.assertEqual(metadata["wxwidgets"]["libraries"], ["wx_gtk3u_core-3.2"])
            self.assertEqual(metadata["toolchain"]["compiler_id"], "GNU")
            self.assertEqual(metadata["toolchain"]["compiler_version"], "13.3.0")
            self.assertEqual(metadata["toolchain"]["compiler_target"], "x86_64-linux-gnu")
            self.assertEqual(metadata["toolchain"]["cxx_standard"], "20")
            self.assertEqual(metadata["toolchain"]["build_type"], "Release")
            self.assertEqual(metadata["toolchain"]["runtime_abi_definitions"], ["_GLIBCXX_USE_CXX11_ABI=1"])
            self.assertEqual(metadata["toolchain"]["runtime_abi_options"], ["-fno-rtti"])

    def test_export_rejects_wx_config_from_another_installation(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            wx_include = root / "wx" / "include"
            wx_include.mkdir(parents=True)
            other_include = root / "other-wx" / "include"
            other_include.mkdir(parents=True)
            library_dir = root / "wx" / "lib"
            library_dir.mkdir(parents=True)
            wx_config = root / "wx-config"
            wx_config.write_text("test executable placeholder", encoding="utf-8")
            compiler = Path(exporter.sys.executable).resolve()
            cache = root / "CMakeCache.txt"
            cache.write_text(
                f"CMAKE_CXX_COMPILER:FILEPATH={compiler}\n"
                "CMAKE_CXX_COMPILER_ID:STRING=GNU\n"
                "CMAKE_CXX_COMPILER_VERSION:STRING=13.3.0\n"
                "CMAKE_BUILD_TYPE:STRING=Release\n"
                f"wxWidgets_CONFIG_EXECUTABLE:FILEPATH={wx_config}\n",
                encoding="utf-8",
            )
            source = root / "source" / "eeschema" / "eeschema.cpp"
            source.parent.mkdir(parents=True)
            source.touch()
            compile_database = root / "compile_commands.json"
            compile_database.write_text(
                json.dumps([{
                    "directory": str(root),
                    "file": str(source),
                    "arguments": [str(compiler), "-I" + str(wx_include), "-c", str(source)],
                }]),
                encoding="utf-8",
            )

            def fake_run(command, cwd=None):
                if command[0] == str(compiler) and command[1] == "--version":
                    return "g++ (GCC) 13.3.0"
                if command[0] == str(compiler) and command[1] == "-dumpmachine":
                    return "x86_64-linux-gnu"
                if Path(command[0]).resolve() == wx_config.resolve() and command[1] == "--version":
                    return "3.2.6"
                if Path(command[0]).resolve() == wx_config.resolve() and command[1] == "--selected-config":
                    return "gtk3-unicode-3.2"
                if Path(command[0]).resolve() == wx_config.resolve() and command[1] == "--cxxflags":
                    return f"-I{other_include} -D__WXGTK__"
                if Path(command[0]).resolve() == wx_config.resolve() and command[1] == "--libs":
                    return f"-L{library_dir} -lwx_gtk3u_core-3.2"
                raise AssertionError(f"Unexpected command: {command}")

            with (
                mock.patch.object(exporter, "run_output", side_effect=fake_run),
                mock.patch.object(exporter.shutil, "which", side_effect=lambda value: value if Path(value).is_file() else None),
            ):
                with self.assertRaisesRegex(exporter.ConfigError, "not present in the pinned Eeschema compile command"):
                    exporter.export_config(
                        str(wx_config), cache, compile_database, root / "out.json"
                    )


if __name__ == "__main__":
    unittest.main()

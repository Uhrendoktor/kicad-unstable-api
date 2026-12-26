"""Tests for the native Windows/MSVC wxWidgets CMake metadata exporter."""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from tools import export_wx_build_config_native_cmake as native


class NativeWxBuildConfigTests(unittest.TestCase):
    def test_components_are_validated_and_deduplicated(self) -> None:
        self.assertEqual(native.parse_components("core,base,aui,core"), ["core", "base", "aui"])
        with self.assertRaisesRegex(native.ConfigError, "component"):
            native.parse_components("core,../unexpected")

    def test_probe_command_preserves_vcpkg_and_cmake_path_lists(self) -> None:
        root = Path("build-root").resolve()
        source = Path("kicad-source").resolve()
        build = Path("probe-build").resolve()
        cache = {
            "CMAKE_GENERATOR": "Ninja",
            "CMAKE_PREFIX_PATH": "wx-prefix;other-prefix",
            "CMAKE_FIND_ROOT_PATH": "sysroot-a;sysroot-b",
            "VCPKG_OVERLAY_PORTS": "overlay-a;overlay-b",
            "VCPKG_OVERLAY_TRIPLETS": "triplets-a;triplets-b",
            "VCPKG_ROOT": "vcpkg-root",
            "VCPKG_TOOLCHAIN": "ON",
            "VCPKG_TARGET_TRIPLET": "x64-windows",
            "BUILD_SHARED_LIBS": "ON",
            "CMAKE_BUILD_TYPE": "Release",
        }
        command = native.build_probe_command(
            "cmake.exe", cache, root, source, build, ["core", "base", "aui"]
        )
        values = {item.split("=", 1)[0]: item.split("=", 1)[1]
                  for item in command if item.startswith("-D") and "=" in item}
        self.assertEqual(
            values["-DCMAKE_PREFIX_PATH"],
            f"{(root / 'wx-prefix').resolve()};{(root / 'other-prefix').resolve()}",
        )
        self.assertEqual(
            values["-DCMAKE_FIND_ROOT_PATH"],
            f"{(root / 'sysroot-a').resolve()};{(root / 'sysroot-b').resolve()}",
        )
        self.assertEqual(
            values["-DVCPKG_OVERLAY_PORTS"],
            f"{(root / 'overlay-a').resolve()};{(root / 'overlay-b').resolve()}",
        )
        self.assertEqual(
            values["-DVCPKG_OVERLAY_TRIPLETS"],
            f"{(root / 'triplets-a').resolve()};{(root / 'triplets-b').resolve()}",
        )
        self.assertIn(f"-DKUA_WX_COMPONENTS=core;base;aui", command)
        self.assertFalse(any(item.startswith("-DKUA_WX_METADATA_OUTPUT=") for item in command))

    def test_exporter_rejects_non_windows_target_before_running_cmake(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            cache = root / "CMakeCache.txt"
            cache.write_text(
                "CMAKE_CXX_COMPILER:FILEPATH=cl.exe\n"
                "CMAKE_SYSTEM_NAME:STRING=Linux\n"
                "CMAKE_BUILD_TYPE:STRING=Release\n",
                encoding="utf-8",
            )
            source = root / "source"
            (source / "cmake").mkdir(parents=True)
            (source / "cmake" / "FindwxWidgets.cmake").write_text("", encoding="utf-8")
            with mock.patch.object(native.platform, "system", return_value="Linux"):
                with self.assertRaisesRegex(native.ConfigError, "Windows/MSVC"):
                    native.export_config_from_cmake(
                        "cmake", cache, root / "compile_commands.json", source, root / "out.json"
                    )

    def test_exporter_rejects_non_msvc_compiler(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            (source / "cmake").mkdir(parents=True)
            (source / "cmake" / "FindwxWidgets.cmake").write_text("", encoding="utf-8")
            cache = root / "CMakeCache.txt"
            cache.write_text(
                f"CMAKE_HOME_DIRECTORY:INTERNAL={source}\n"
                "CMAKE_SYSTEM_NAME:STRING=Windows\n"
                "CMAKE_GENERATOR:INTERNAL=Ninja\n"
                "CMAKE_BUILD_TYPE:STRING=Release\n"
                "CMAKE_CXX_COMPILER:FILEPATH=cl.exe\n"
                f"wxWidgets_ROOT_DIR:PATH={root / 'wx'}\n"
                f"wxWidgets_LIB_DIR:PATH={root / 'wx' / 'lib'}\n"
                "wxWidgets_CONFIGURATION:STRING=mswu\n",
                encoding="utf-8",
            )
            compile_database = root / "compile_commands.json"
            compile_database.write_text("[]", encoding="utf-8")
            compiler_info = {
                "compiler": str(root / "clang-cl.exe"),
                "compiler_id": "Clang",
                "compiler_version": "18.1",
                "compiler_target": "x86_64-pc-windows-msvc",
                "system": "Windows",
                "processor": "AMD64",
            }
            with (
                mock.patch.object(native.platform, "system", return_value="Windows"),
                mock.patch.object(native.base, "load_eeschema_compile_command",
                                  return_value=(["clang-cl.exe", "/c"], root)),
                mock.patch.object(native.base, "compiler_metadata", return_value=compiler_info),
            ):
                with self.assertRaisesRegex(native.ConfigError, "only the pinned MSVC compiler"):
                    native.export_config_from_cmake(
                        "cmake", cache, compile_database, source, root / "out.json"
                    )

    def test_exporter_rejects_visual_studio_multi_config_generator(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            (source / "cmake").mkdir(parents=True)
            (source / "cmake" / "FindwxWidgets.cmake").write_text("", encoding="utf-8")
            cache = root / "CMakeCache.txt"
            cache.write_text(
                f"CMAKE_HOME_DIRECTORY:INTERNAL={source}\n"
                "CMAKE_SYSTEM_NAME:STRING=Windows\n"
                "CMAKE_GENERATOR:INTERNAL=Visual Studio 17 2022\n"
                "CMAKE_BUILD_TYPE:STRING=Release\n"
                "CMAKE_CXX_COMPILER:FILEPATH=cl.exe\n",
                encoding="utf-8",
            )
            compile_database = root / "compile_commands.json"
            compile_database.write_text("[]", encoding="utf-8")
            with mock.patch.object(native.platform, "system", return_value="Windows"):
                with self.assertRaisesRegex(native.ConfigError, "single-config Ninja"):
                    native.export_config_from_cmake(
                        "cmake", cache, root / "compile_commands.json", source, root / "out.json"
                    )

    def test_exporter_rejects_a_different_source_tree_from_the_build_cache(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "requested-source"
            source.mkdir()
            other_source = root / "different-source"
            cache = root / "CMakeCache.txt"
            cache.write_text(
                "CMAKE_CXX_COMPILER:FILEPATH=cl.exe\n"
                "CMAKE_SYSTEM_NAME:STRING=Windows\n"
                f"CMAKE_HOME_DIRECTORY:INTERNAL={other_source}\n",
                encoding="utf-8",
            )
            with mock.patch.object(native.platform, "system", return_value="Windows"):
                with self.assertRaisesRegex(native.ConfigError, "does not match CMAKE_HOME_DIRECTORY"):
                    native.export_config_from_cmake(
                        "cmake", cache, root / "compile_commands.json", source, root / "out.json"
                    )

    def test_export_records_cmake_resolved_mswwx_inputs(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            compiler = root / "cl.exe"
            cmake = root / "cmake.exe"
            compiler.touch()
            cmake.touch()
            include = root / "wx" / "include"
            include.mkdir(parents=True)
            import_library = root / "wx" / "lib" / "wxmsw32u_core.lib"
            import_library.parent.mkdir(parents=True)
            import_library.touch()
            source = root / "kicad-source"
            (source / "cmake").mkdir(parents=True)
            (source / "cmake" / "FindwxWidgets.cmake").write_text("# pinned finder", encoding="utf-8")
            cache = root / "CMakeCache.txt"
            cache.write_text(
                f"CMAKE_CXX_COMPILER:FILEPATH={compiler}\n"
                "CMAKE_CXX_COMPILER_ID:STRING=MSVC\n"
                "CMAKE_CXX_COMPILER_VERSION:STRING=19.43.34809\n"
                "CMAKE_SYSTEM_NAME:STRING=Windows\n"
                "CMAKE_SYSTEM_PROCESSOR:STRING=AMD64\n"
                f"CMAKE_HOME_DIRECTORY:INTERNAL={source}\n"
                "CMAKE_GENERATOR:INTERNAL=Ninja\n"
                "CMAKE_BUILD_TYPE:STRING=Release\n"
                f"wxWidgets_ROOT_DIR:PATH={root / 'wx'}\n"
                f"wxWidgets_LIB_DIR:PATH={root / 'wx' / 'lib'}\n"
                "wxWidgets_CONFIGURATION:STRING=mswu\n",
                encoding="utf-8",
            )
            compile_database = root / "compile_commands.json"
            compile_database.write_text("[]", encoding="utf-8")
            output = root / "wx-build-config.json"
            compiler_arguments = [
                str(compiler), f"/I{include}", "/DWXUSINGDLL", "/DUNICODE",
                "/D_UNICODE", "/D__WXMSW__", "/c", "eeschema.cpp",
            ]
            wx = {
                "version": "3.4.0",
                "configuration": "mswu",
                "port": "msw",
                "unicode": True,
                "debug": False,
                "shared": True,
                "components": ["core", "base", "aui"],
                "include_dirs": [str(include)],
                "compile_definitions": ["WXUSINGDLL", "UNICODE", "_UNICODE", "__WXMSW__"],
                "compile_options": [],
                "library_dirs": [str(import_library.parent)],
                "libraries": [str(import_library)],
                "link_options": [],
                "raw_cxxflags": '/DNAME="compile value with spaces" /W3',
                "raw_link_flags": '/WX /WHOLEARCHIVE:"link value with spaces.lib"',
            }

            def fake_run(command, **_kwargs):
                build_dir = Path(command[command.index("-B") + 1])
                build_dir.mkdir(parents=True, exist_ok=True)
                probe_cache = {
                    "VERSION": wx["version"],
                    "CONFIGURATION": wx["configuration"],
                    "PORT": wx["port"],
                    "UNICODE": "true" if wx["unicode"] else "false",
                    "DEBUG": "true" if wx["debug"] else "false",
                    "SHARED": "true" if wx["shared"] else "false",
                    "COMPONENTS": ";".join(wx["components"]),
                    "INCLUDE_DIRS": ";".join(wx["include_dirs"]),
                    "COMPILE_DEFINITIONS": ";".join(wx["compile_definitions"]),
                    "COMPILE_OPTIONS": ";".join(wx["compile_options"]),
                    "LIBRARY_DIRS": ";".join(wx["library_dirs"]),
                    "LIBRARIES": ";".join(wx["libraries"]),
                    "LINK_OPTIONS": ";".join(wx["link_options"]),
                    "RAW_CXXFLAGS": wx["raw_cxxflags"],
                    "RAW_LINK_FLAGS": wx["raw_link_flags"],
                }
                lines = [f"CMAKE_CXX_COMPILER:FILEPATH={compiler}"]
                lines.extend(f"KUA_PROBE_{key}:INTERNAL={value}" for key, value in probe_cache.items())
                (build_dir / "CMakeCache.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
                return subprocess.CompletedProcess(command, 0, stdout="", stderr="")

            compiler_info = {
                "compiler": str(compiler.resolve()),
                "compiler_id": "MSVC",
                "compiler_version": "19.43.34809",
                "compiler_target": "AMD64",
                "system": "Windows",
                "processor": "AMD64",
                "cxx_standard": "20",
                "runtime_abi_options": ["/MD"],
                "runtime_abi_definitions": [],
            }

            with (
                mock.patch.object(native.platform, "system", return_value="Windows"),
                mock.patch.object(native.base, "load_eeschema_compile_command",
                                  return_value=(compiler_arguments, root)),
                mock.patch.object(native.base, "compiler_metadata", return_value=compiler_info),
                mock.patch.object(
                    native.base,
                    "resolve_executable",
                    side_effect=lambda value, *_args: str(Path(value).resolve()),
                ),
                mock.patch.object(native.subprocess, "run", side_effect=fake_run) as run,
            ):
                metadata = native.export_config_from_cmake(
                    str(cmake), cache, compile_database, source, output
                )

            run.assert_called_once()
            self.assertEqual(metadata["schema_version"], 1)
            self.assertEqual(metadata["wxwidgets"]["version"], "3.4.0")
            self.assertEqual(metadata["wxwidgets"]["port"], "msw")
            self.assertTrue(metadata["wxwidgets"]["shared"])
            self.assertEqual(metadata["wxwidgets"]["libraries"], [str(import_library)])
            self.assertEqual(metadata["wxwidgets"]["raw_cxxflags"], wx["raw_cxxflags"])
            self.assertEqual(metadata["wxwidgets"]["raw_link_flags"], wx["raw_link_flags"])
            self.assertIsNone(metadata["provenance"]["wx_config"])
            self.assertIn("FindwxWidgets.cmake", metadata["provenance"]["wx_config_source"])
            self.assertIn("original build cache", metadata["provenance"]["wx_link_source"])
            self.assertEqual(json.loads(output.read_text(encoding="utf-8")), metadata)
            self.assertFalse(any(item.startswith("-DKUA_WX_METADATA_OUTPUT=") for item in run.call_args.args[0]))

    @unittest.skipUnless(shutil.which("cmake"), "CMake is required for the native wx metadata probe test")
    def test_cmake_probe_resolves_selected_vcpkg_triplet_linkage(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            fake_kicad_cmake = root / "fake-kicad-cmake"
            fake_kicad_cmake.mkdir()
            include = root / "wx" / "include"
            include.mkdir(parents=True)
            library_dir = root / "wx" / "lib"
            library_dir.mkdir(parents=True)
            import_library = library_dir / "wx_fake.lib"
            import_library.touch()
            finder = f'''
set(wxWidgets_FOUND TRUE)
set(wxWidgets_VERSION_STRING "3.4.0")
set(wxWidgets_CONFIGURATION "mswu")
set(wxWidgets_INCLUDE_DIRS "{include.as_posix()}")
set(wxWidgets_LIBRARY_DIRS "{library_dir.as_posix()}")
set(wxWidgets_DEFINITIONS "UNICODE;_UNICODE;__WXMSW__")
set(wxWidgets_CXX_FLAGS [=[/DNAME="compile value with spaces" /W3]=])
set(wxWidgets_LINK_FLAGS [=[/WX /WHOLEARCHIVE:"link value with spaces.lib"]=])
set(wxWidgets_LIBRARIES wx_fake)
add_library(wx_fake UNKNOWN IMPORTED)
set_target_properties(wx_fake PROPERTIES
    IMPORTED_CONFIGURATIONS "RELWITHDEBINFO"
    MAP_IMPORTED_CONFIG_RELEASE "RELWITHDEBINFO"
    IMPORTED_IMPLIB_RELWITHDEBINFO "{import_library.as_posix()}"
)
'''
            (fake_kicad_cmake / "FindwxWidgets.cmake").write_text(finder, encoding="utf-8")

            vcpkg_root = root / "vcpkg"
            default_triplets = vcpkg_root / "triplets"
            default_triplets.mkdir(parents=True)
            (default_triplets / "x64-windows.cmake").write_text(
                "set(VCPKG_LIBRARY_LINKAGE dynamic)\n", encoding="utf-8"
            )
            overlay = root / "overlay-triplets"
            overlay.mkdir()
            # Match KiCad's custom triplet: an overlay wrapper that includes
            # the standard x64-windows triplet from the selected Vcpkg root.
            (overlay / "x64-windows.cmake").write_text(
                'include("${VCPKG_ROOT_DIR}/triplets/x64-windows.cmake")\n',
                encoding="utf-8",
            )
            (overlay / "x64-windows-static.cmake").write_text(
                "set(VCPKG_LIBRARY_LINKAGE static)\n", encoding="utf-8"
            )

            build = root / "build"
            command = [
                shutil.which("cmake"),
                "-S", str(native.PROBE_SOURCE),
                "-B", str(build),
                "-DKUA_KICAD_CMAKE_MODULE_PATH=" + str(fake_kicad_cmake),
                "-DKUA_WX_COMPONENTS=core;base;aui",
                "-DKUA_WX_TEST_ALLOW_NON_WINDOWS=ON",
                "-DVCPKG_TOOLCHAIN=ON",
                "-DVCPKG_TARGET_TRIPLET=x64-windows",
                "-DVCPKG_ROOT_DIR=" + str(vcpkg_root),
                "-DVCPKG_OVERLAY_TRIPLETS=" + str(overlay),
                "-DBUILD_SHARED_LIBS=OFF",
                "-DCMAKE_BUILD_TYPE=Release",
            ]
            result = subprocess.run(command, capture_output=True, text=True, check=False)
            self.assertEqual(result.returncode, 0, result.stdout + "\n" + result.stderr)
            metadata = native._read_probe_metadata(build / "CMakeCache.txt")
            self.assertEqual(metadata["raw_cxxflags"], '/DNAME="compile value with spaces" /W3')
            self.assertEqual(metadata["raw_link_flags"], '/WX /WHOLEARCHIVE:"link value with spaces.lib"')
            self.assertIn("/W3", metadata["compile_options"])
            self.assertIn("/WHOLEARCHIVE:link value with spaces.lib", metadata["link_options"])
            self.assertEqual(metadata["version"], "3.4.0")
            self.assertEqual(metadata["port"], "msw")
            # The selected overlay includes the base x64-windows triplet, whose
            # explicit dynamic linkage wins over the unrelated build flag.
            self.assertTrue(metadata["shared"])
            self.assertEqual(metadata["components"], ["core", "base", "aui"])
            self.assertEqual(Path(metadata["libraries"][0]).resolve(), import_library.resolve())

            static_command = list(command)
            static_build = root / "build-static"
            static_command[static_command.index("-B") + 1] = str(static_build)
            static_command[static_command.index("-DBUILD_SHARED_LIBS=OFF")] = "-DBUILD_SHARED_LIBS=ON"
            for index, value in enumerate(static_command):
                if value == "-DVCPKG_TARGET_TRIPLET=x64-windows":
                    static_command[index] = "-DVCPKG_TARGET_TRIPLET=x64-windows-static"
            static_result = subprocess.run(
                static_command, capture_output=True, text=True, check=False
            )
            self.assertEqual(
                static_result.returncode, 0,
                static_result.stdout + "\n" + static_result.stderr,
            )
            static_metadata = native._read_probe_metadata(static_build / "CMakeCache.txt")
            # A static triplet remains static even when BUILD_SHARED_LIBS is ON.
            self.assertFalse(static_metadata["shared"])

            unknown_command = list(command)
            unknown_command[unknown_command.index("-B") + 1] = str(root / "build-unknown")
            for index, value in enumerate(unknown_command):
                if value == "-DVCPKG_TARGET_TRIPLET=x64-windows":
                    unknown_command[index] = "-DVCPKG_TARGET_TRIPLET=custom-windows"
            unknown_result = subprocess.run(
                unknown_command, capture_output=True, text=True, check=False
            )
            self.assertNotEqual(unknown_result.returncode, 0)
            self.assertIn("Could not resolve selected Vcpkg triplet", unknown_result.stderr)



if __name__ == "__main__":
    unittest.main()

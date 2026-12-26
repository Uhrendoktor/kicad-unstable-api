#!/usr/bin/env python3
"""Export Windows/MSVC wxWidgets inputs using KiCad's native CMake finder."""

from __future__ import annotations

import argparse
import json
import platform
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any, Sequence

try:
    from . import export_wx_build_config as base
except ImportError:  # Running as a script from the tools directory.
    import export_wx_build_config as base


ConfigError = base.ConfigError
PROBE_SOURCE = Path(__file__).resolve().parent / "wx_build_config_probe"
CACHE_KEYS = (
    "CMAKE_CXX_COMPILER",
    "CMAKE_MAKE_PROGRAM",
    "CMAKE_TOOLCHAIN_FILE",
    "CMAKE_SYSROOT",
    "CMAKE_PREFIX_PATH",
    "CMAKE_FIND_ROOT_PATH",
    "CMAKE_MSVC_RUNTIME_LIBRARY",
    "CMAKE_GENERATOR_INSTANCE",
    "CMAKE_CXX_COMPILER_TARGET",
    "BUILD_SHARED_LIBS",
    "VCPKG_TOOLCHAIN",
    "wxWidgets_ROOT_DIR",
    "wxWidgets_LIB_DIR",
    "wxWidgets_CONFIGURATION",
    "wxWidgets_USE_REL_AND_DBG",
    "wxWidgets_USE_STATIC",
    "WX_ROOT_DIR",
    "WX_LIB_DIR",
    "VCPKG_ROOT",
    "VCPKG_INSTALLED_DIR",
    "VCPKG_TARGET_TRIPLET",
    "VCPKG_HOST_TRIPLET",
    "VCPKG_OVERLAY_PORTS",
    "VCPKG_OVERLAY_TRIPLETS",
    "VCPKG_MANIFEST_MODE",
    "VCPKG_MANIFEST_DIR",
    "VCPKG_FEATURE_FLAGS",
    "VCPKG_CHAINLOAD_TOOLCHAIN_FILE",
    "VCPKG_LIBRARY_LINKAGE",
    "VCPKG_CRT_LINKAGE",
)


def parse_components(value: str) -> list[str]:
    components = [item.strip() for item in value.split(",") if item.strip()]
    if not components:
        raise ConfigError("At least one wxWidgets component is required")
    if any(not re.fullmatch(r"[A-Za-z0-9_+-]+", item) for item in components):
        raise ConfigError(f"Invalid wxWidgets component list: {value!r}")
    return list(dict.fromkeys(components))


def _cmake_path(value: str, base_directory: Path) -> str:
    path = Path(value)
    if not path.is_absolute():
        path = base_directory / path
    return str(path.resolve())


def _cmake_path_list(value: str, base_directory: Path) -> str:
    """Normalize a semicolon-separated CMake list of paths without collapsing it to one path."""
    entries = [item for item in value.split(";") if item]
    return ";".join(_cmake_path(item, base_directory) for item in entries)


def build_probe_command(
    cmake_executable: str,
    cache: dict[str, str],
    cache_directory: Path,
    source_directory: Path,
    build_directory: Path,
    components: Sequence[str],
) -> list[str]:
    generator = cache.get("CMAKE_GENERATOR")
    if not generator:
        raise ConfigError("CMAKE_GENERATOR is missing from the KiCad CMake cache")

    command = [
        cmake_executable,
        "-S",
        str(PROBE_SOURCE),
        "-B",
        str(build_directory),
        "-G",
        generator,
        f"-DKUA_KICAD_CMAKE_MODULE_PATH={source_directory / 'cmake'}",
        f"-DKUA_WX_COMPONENTS={';'.join(components)}",
        f"-DCMAKE_BUILD_TYPE={cache.get('CMAKE_BUILD_TYPE', '')}",
        "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
    ]

    generator_platform = cache.get("CMAKE_GENERATOR_PLATFORM")
    if generator_platform:
        command.extend(["-A", generator_platform])
    generator_toolset = cache.get("CMAKE_GENERATOR_TOOLSET")
    if generator_toolset:
        command.extend(["-T", generator_toolset])

    path_keys = {
        "CMAKE_CXX_COMPILER", "CMAKE_MAKE_PROGRAM", "CMAKE_TOOLCHAIN_FILE",
        "CMAKE_SYSROOT", "CMAKE_GENERATOR_INSTANCE", "VCPKG_ROOT",
        "VCPKG_INSTALLED_DIR", "VCPKG_MANIFEST_DIR", "VCPKG_CHAINLOAD_TOOLCHAIN_FILE",
        "wxWidgets_ROOT_DIR", "wxWidgets_LIB_DIR", "WX_ROOT_DIR", "WX_LIB_DIR",
    }
    path_list_keys = {
        "CMAKE_PREFIX_PATH", "CMAKE_FIND_ROOT_PATH", "VCPKG_OVERLAY_PORTS",
        "VCPKG_OVERLAY_TRIPLETS",
    }
    for key in CACHE_KEYS:
        value = cache.get(key)
        if not value:
            continue
        if key in path_keys:
            value = _cmake_path(value, cache_directory)
        elif key in path_list_keys:
            value = _cmake_path_list(value, cache_directory)
        command.append(f"-D{key}={value}")

    return command


def _compile_command_inputs(arguments: Sequence[str], directory: Path) -> tuple[set[str], set[str]]:
    includes: set[str] = set()
    definitions: set[str] = set()
    index = 0
    while index < len(arguments):
        value, next_index = base._consume_pair(arguments, index, ("-I", "-isystem", "-iquote", "/I"))
        if value is not None:
            path = Path(value)
            if not path.is_absolute():
                path = directory / path
            includes.add(str(path.resolve()))
            index = next_index
            continue

        value, next_index = base._consume_pair(arguments, index, ("-D", "/D"))
        if value is not None:
            definitions.add(value)
            index = next_index
            continue
        index += 1
    return includes, definitions


def _read_probe_metadata(cache_path: Path) -> dict[str, Any]:
    """Read typed wx metadata values exported as CMake cache entries."""
    values = base.read_cmake_cache(cache_path, require_compiler=False)

    def required(name: str) -> str:
        value = values.get(f"KUA_PROBE_{name}")
        if value is None:
            raise ConfigError(f"KiCad CMake wx probe did not export {name.lower()} metadata")
        return value

    def items(name: str) -> list[str]:
        value = required(name)
        return [item for item in value.split(";") if item]

    def boolean(name: str) -> bool:
        value = required(name).lower()
        if value not in {"true", "false", "on", "off", "1", "0"}:
            raise ConfigError(f"KiCad CMake wx probe returned invalid {name.lower()} flag: {value!r}")
        return value in {"true", "on", "1"}

    return {
        "version": required("VERSION"),
        "configuration": required("CONFIGURATION"),
        "port": required("PORT"),
        "unicode": boolean("UNICODE"),
        "debug": boolean("DEBUG"),
        "shared": boolean("SHARED"),
        "components": items("COMPONENTS"),
        "include_dirs": items("INCLUDE_DIRS"),
        "compile_definitions": items("COMPILE_DEFINITIONS"),
        "compile_options": items("COMPILE_OPTIONS"),
        "raw_cxxflags": required("RAW_CXXFLAGS"),
        "library_dirs": items("LIBRARY_DIRS"),
        "libraries": items("LIBRARIES"),
        "link_options": items("LINK_OPTIONS"),
        "raw_link_flags": required("RAW_LINK_FLAGS"),
    }


def _validate_probe_metadata(metadata: dict[str, Any]) -> None:
    required = {
        "version": str,
        "configuration": str,
        "port": str,
        "unicode": bool,
        "debug": bool,
        "shared": bool,
        "components": list,
        "include_dirs": list,
        "compile_definitions": list,
        "compile_options": list,
        "raw_cxxflags": str,
        "library_dirs": list,
        "libraries": list,
        "link_options": list,
        "raw_link_flags": str,
    }
    for key, expected_type in required.items():
        value = metadata.get(key)
        if not isinstance(value, expected_type):
            raise ConfigError(f"KiCad CMake wx probe returned invalid {key!r} metadata")
    if not re.fullmatch(r"\d+\.\d+(?:\.\d+)?", metadata["version"]):
        raise ConfigError(f"KiCad CMake wx probe returned an invalid version: {metadata['version']!r}")
    if metadata["port"] != "msw":
        raise ConfigError(f"Expected native MSW wxWidgets, found port {metadata['port']!r}")
    if not metadata["include_dirs"] or not metadata["libraries"]:
        raise ConfigError("KiCad CMake wx probe did not return include directories and libraries")
    if any(not isinstance(item, str) or not item for key in ("include_dirs", "compile_definitions",
                                                               "compile_options", "library_dirs",
                                                               "libraries", "link_options")
           for item in metadata[key]):
        raise ConfigError("KiCad CMake wx probe returned an empty or non-string list entry")


def export_config_from_cmake(
    cmake_executable: str,
    cmake_cache_path: Path,
    compile_commands_path: Path,
    kicad_source_directory: Path,
    output_path: Path,
    components_value: str = "core,base,aui",
) -> dict[str, Any]:
    cache = base.read_cmake_cache(cmake_cache_path)
    if platform.system() != "Windows" or cache.get("CMAKE_SYSTEM_NAME") != "Windows":
        raise ConfigError("The native CMake wx metadata exporter must run in the target Windows/MSVC environment")
    configured_source = cache.get("CMAKE_HOME_DIRECTORY")
    if not configured_source or Path(configured_source).resolve() != kicad_source_directory.resolve():
        raise ConfigError("The supplied KiCad source directory does not match CMAKE_HOME_DIRECTORY in the build cache")
    if compile_commands_path.resolve().parent != cmake_cache_path.resolve().parent:
        raise ConfigError("compile_commands.json and CMakeCache.txt must belong to the same KiCad build directory")
    if not compile_commands_path.is_file():
        raise ConfigError(f"compile database does not exist: {compile_commands_path}")
    if cache.get("CMAKE_GENERATOR") != "Ninja":
        raise ConfigError(
            "The native MSVC wx metadata exporter requires a single-config Ninja build; "
            "Visual Studio/multi-config generators do not provide the required compile_commands.json"
        )
    if not cache.get("CMAKE_BUILD_TYPE"):
        raise ConfigError("KiCad CMake cache has no CMAKE_BUILD_TYPE; export from a single-config exact build")
    if not (kicad_source_directory / "cmake" / "FindwxWidgets.cmake").is_file():
        raise ConfigError(f"Pinned KiCad FindwxWidgets.cmake was not found under {kicad_source_directory}")
    if not cache.get("wxWidgets_ROOT_DIR") and not cache.get("WX_ROOT_DIR"):
        raise ConfigError("KiCad CMake cache does not contain wxWidgets_ROOT_DIR or WX_ROOT_DIR")
    if not cache.get("wxWidgets_LIB_DIR") and not cache.get("WX_LIB_DIR"):
        raise ConfigError("KiCad CMake cache does not contain wxWidgets_LIB_DIR or WX_LIB_DIR")
    if not cache.get("wxWidgets_CONFIGURATION"):
        raise ConfigError("KiCad CMake cache does not contain wxWidgets_CONFIGURATION")

    components = parse_components(components_value)
    arguments, compile_directory = base.load_eeschema_compile_command(compile_commands_path)
    compiler = base.compiler_metadata(arguments, compile_directory)
    if compiler.get("compiler_id") != "MSVC":
        raise ConfigError(
            "The native Windows wx metadata exporter currently supports only the pinned MSVC compiler; "
            f"found {compiler.get('compiler_id')!r}"
        )

    configured_compiler = base.resolve_executable(cache["CMAKE_CXX_COMPILER"], cmake_cache_path.parent)
    if configured_compiler != compiler["compiler"]:
        raise ConfigError(
            "The Eeschema compile command and KiCad CMake cache use different compilers: "
            f"{compiler['compiler']} != {configured_compiler}"
        )
    for cache_key, metadata_key in (
        ("CMAKE_CXX_COMPILER_ID", "compiler_id"),
        ("CMAKE_CXX_COMPILER_VERSION", "compiler_version"),
    ):
        configured = cache.get(cache_key)
        if configured and configured != compiler[metadata_key]:
            raise ConfigError(
                f"The Eeschema compiler {metadata_key} disagrees with KiCad CMake cache: "
                f"{compiler[metadata_key]} != {configured}"
            )

    with tempfile.TemporaryDirectory(prefix="kua-wx-cmake-probe-") as temporary:
        root = Path(temporary)
        probe_build = root / "build"
        cmake = base.resolve_executable(cmake_executable)
        command = build_probe_command(
            cmake,
            cache,
            cmake_cache_path.parent,
            kicad_source_directory.resolve(),
            probe_build,
            components,
        )
        result = subprocess.run(
            command,
            cwd=str(root),
            check=False,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
        if result.returncode != 0:
            detail = (result.stderr or result.stdout).strip()
            raise ConfigError(
                f"KiCad CMake wx probe failed ({result.returncode}):\n"
                f"{detail[-12000:]}"
            )
        probe_cache = probe_build / "CMakeCache.txt"
        if not probe_cache.is_file():
            raise ConfigError("KiCad CMake wx probe completed without writing its CMake cache")
        wx = _read_probe_metadata(probe_cache)

    _validate_probe_metadata(wx)
    if wx["components"] != components:
        raise ConfigError(
            "KiCad CMake wx probe resolved a different component set: "
            f"{wx['components']} != {components}"
        )

    command_includes, command_definitions = _compile_command_inputs(arguments, compile_directory)
    missing_includes = [item for item in wx["include_dirs"] if str(Path(item).resolve()) not in command_includes]
    if missing_includes:
        raise ConfigError(
            "CMake-probed wx include directories are not present in the pinned Eeschema compile command: "
            + ", ".join(missing_includes)
        )
    missing_definitions = [item for item in wx["compile_definitions"] if item not in command_definitions]
    if missing_definitions:
        raise ConfigError(
            "CMake-probed wx compile definitions are not present in the pinned Eeschema compile command: "
            + ", ".join(missing_definitions)
        )

    build_type = cache["CMAKE_BUILD_TYPE"]
    compiler["build_type"] = build_type
    compiler["system"] = cache.get("CMAKE_SYSTEM_NAME", "Windows")
    compiler["processor"] = cache.get("CMAKE_SYSTEM_PROCESSOR", compiler["processor"])
    if cache.get("CMAKE_CXX_COMPILER_TARGET"):
        compiler["compiler_target"] = cache["CMAKE_CXX_COMPILER_TARGET"]

    metadata: dict[str, Any] = {
        "schema_version": 1,
        "wxwidgets": wx,
        "toolchain": compiler,
        "provenance": {
            "wx_config": None,
            "wx_config_source": "pinned KiCad FindwxWidgets.cmake native Windows/MSVC branch",
            "wx_link_source": "re-evaluated pinned KiCad FindwxWidgets.cmake using the original build cache and toolchain",
            "cmake_cache": str(cmake_cache_path.resolve()),
            "compile_commands": str(compile_commands_path.resolve()),
            "kicad_source": str(kicad_source_directory.resolve()),
            "compiler_source": "pinned Eeschema compile command",
        },
    }

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(json.dumps(metadata, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return metadata


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cmake", default="cmake", help="CMake executable from the target Windows build environment")
    parser.add_argument("--cmake-cache", type=Path, required=True, help="CMakeCache.txt from the exact KiCad source build")
    parser.add_argument("--compile-commands", type=Path, required=True, help="compile_commands.json from the exact KiCad source build")
    parser.add_argument("--kicad-source", type=Path, required=True, help="Exact KiCad source tree that provided the original build")
    parser.add_argument("--output", type=Path, required=True, help="Output JSON file (machine-local; do not commit)")
    parser.add_argument("--components", default="core,base,aui", help="Comma-separated wxWidgets components")
    args = parser.parse_args()

    try:
        metadata = export_config_from_cmake(
            args.cmake,
            args.cmake_cache,
            args.compile_commands,
            args.kicad_source,
            args.output,
            args.components,
        )
    except (ConfigError, OSError) as error:
        print(f"Native CMake wxWidgets metadata export failed: {error}", file=sys.stderr)
        return 2

    wx = metadata["wxwidgets"]
    toolchain = metadata["toolchain"]
    print(
        f"Exported wxWidgets {wx['version']} ({wx['configuration']}) using "
        f"{toolchain['compiler_id']} {toolchain['compiler_version']} to {args.output}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

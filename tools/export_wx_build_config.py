#!/usr/bin/env python3
"""Export the exact wxWidgets and C++ toolchain inputs used by a KiCad build."""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any, Sequence


ABI_DEFINITION_NAMES = {
    "_GLIBCXX_USE_CXX11_ABI",
    "_ITERATOR_DEBUG_LEVEL",
    "_HAS_EXCEPTIONS",
    "_SECURE_SCL",
    "_LIBCPP_ABI_VERSION",
    "_LIBCPP_ABI_UNSTABLE",
}
ABI_OPTION_PREFIXES = (
    "-stdlib=",
    "-fabi-version=",
    "-mabi=",
    "-mfloat-abi=",
    "-fshort-wchar",
    "-fshort-enums",
    "-fpack-struct",
    "-fno-exceptions",
    "-fno-rtti",
    "/MD",
    "/MT",
    "/EH",
    "/GR",
    "/Zc:wchar_t",
)


class ConfigError(RuntimeError):
    """Raised when the target KiCad wxWidgets configuration is ambiguous."""


def run_output(command: Sequence[str], cwd: Path | None = None) -> str:
    result = subprocess.run(
        list(command),
        cwd=str(cwd) if cwd else None,
        check=False,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        raise ConfigError(f"Command failed ({result.returncode}): {shlex.join(command)}\n{detail}")
    return result.stdout.strip()


def read_cmake_cache(path: Path) -> dict[str, str]:
    if not path.is_file():
        raise ConfigError(f"KiCad CMake cache does not exist: {path}")
    values: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line or line.startswith(("#", "//")) or "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.split(":", 1)[0]
        values[key] = value
    compiler = values.get("CMAKE_CXX_COMPILER")
    if not compiler:
        raise ConfigError(f"CMAKE_CXX_COMPILER is missing from {path}")
    return values


def resolve_executable(value: str, working_directory: Path | None = None) -> str:
    candidate = Path(value)
    if not candidate.is_absolute() and working_directory:
        local_candidate = working_directory / candidate
        if local_candidate.exists():
            candidate = local_candidate
    resolved = shutil.which(str(candidate)) or shutil.which(value)
    if resolved:
        return str(Path(resolved).resolve())
    if candidate.is_file():
        return str(candidate.resolve())
    raise ConfigError(f"Executable not found: {value}")


def load_eeschema_compile_command(path: Path) -> tuple[list[str], Path]:
    if not path.is_file():
        raise ConfigError(f"KiCad compile database does not exist: {path}")
    try:
        entries = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise ConfigError(f"Cannot read compile database {path}: {error}") from error

    matches = [
        entry for entry in entries
        if Path(str(entry.get("file", ""))).as_posix().endswith("eeschema/eeschema.cpp")
    ]
    if len(matches) != 1:
        raise ConfigError(
            "Expected exactly one pinned Eeschema compile command, "
            f"found {len(matches)} in {path}"
        )

    entry = matches[0]
    directory = Path(entry.get("directory") or path.parent).resolve()
    if entry.get("arguments"):
        arguments = [str(item) for item in entry["arguments"]]
    else:
        arguments = shlex.split(str(entry.get("command", "")), posix=os.name != "nt")
    if not arguments:
        raise ConfigError("The Eeschema compile command is empty")

    # CMake may put ccache/sccache in front of the actual compiler.
    compiler_index = 0
    launchers = {"ccache", "sccache", "distcc"}
    while compiler_index < len(arguments) and Path(arguments[compiler_index]).name.lower() in launchers:
        compiler_index += 1
    if compiler_index >= len(arguments):
        raise ConfigError("Could not locate the compiler in the Eeschema compile command")
    if compiler_index:
        arguments = arguments[compiler_index:]
    return arguments, directory


def _consume_pair(tokens: Sequence[str], index: int, prefixes: tuple[str, ...]) -> tuple[str | None, int]:
    token = tokens[index]
    for prefix in prefixes:
        if token == prefix and index + 1 < len(tokens):
            return tokens[index + 1], index + 2
        if token.startswith(prefix) and token != prefix:
            return token[len(prefix):], index + 1
    return None, index + 1


def parse_compile_flags(flags: str, base_directory: Path) -> dict[str, list[str]]:
    tokens = shlex.split(flags, posix=os.name != "nt")
    includes: list[str] = []
    definitions: list[str] = []
    options: list[str] = []
    index = 0
    while index < len(tokens):
        token = tokens[index]
        value, next_index = _consume_pair(tokens, index, ("-I", "-isystem", "-iquote", "/I"))
        if value is not None:
            include = Path(value)
            if not include.is_absolute():
                include = base_directory / include
            includes.append(str(include.resolve()))
            index = next_index
            continue
        value, next_index = _consume_pair(tokens, index, ("-D", "/D"))
        if value is not None:
            definitions.append(value)
            index = next_index
            continue
        if token.startswith("-std=") or token.lower().startswith("/std:"):
            index += 1
            continue
        options.append(token)
        index += 1
    return {
        "include_dirs": list(dict.fromkeys(includes)),
        "definitions": list(dict.fromkeys(definitions)),
        "options": list(dict.fromkeys(options)),
    }


def parse_link_flags(flags: str, base_directory: Path | None = None) -> dict[str, list[str]]:
    tokens = shlex.split(flags, posix=os.name != "nt")
    library_dirs: list[str] = []
    libraries: list[str] = []
    options: list[str] = []
    index = 0
    while index < len(tokens):
        token = tokens[index]
        value, next_index = _consume_pair(tokens, index, ("-L",))
        if value is not None:
            library_path = Path(value)
            if not library_path.is_absolute() and base_directory:
                library_path = base_directory / library_path
            library_dirs.append(str(library_path.resolve()))
            index = next_index
            continue
        value, next_index = _consume_pair(tokens, index, ("-l",))
        if value is not None:
            libraries.append(value)
            index = next_index
            continue
        if token in ("-framework", "-weak_framework") and index + 1 < len(tokens):
            options.extend((token, tokens[index + 1]))
            index += 2
            continue
        options.append(token)
        index += 1
    return {
        "library_dirs": list(dict.fromkeys(library_dirs)),
        "libraries": list(dict.fromkeys(libraries)),
        "options": list(dict.fromkeys(options)),
    }


def compiler_metadata(arguments: Sequence[str], directory: Path) -> dict[str, Any]:
    compiler = resolve_executable(arguments[0], directory)
    compiler_name = Path(compiler).name.lower()
    if compiler_name in {"cl", "cl.exe"}:
        version_output = run_output([compiler, "/Bv"], directory)
    else:
        version_output = run_output([compiler, "--version"], directory)

    lowered = version_output.lower()
    if "apple clang" in lowered:
        compiler_id = "AppleClang"
    elif "clang" in lowered:
        compiler_id = "Clang"
    elif "microsoft" in lowered or compiler_name in {"cl", "cl.exe"}:
        compiler_id = "MSVC"
    elif "gcc" in lowered or "free software foundation" in lowered or compiler_name in {"g++", "gcc", "c++"}:
        compiler_id = "GNU"
    else:
        raise ConfigError(f"Unsupported or unrecognized C++ compiler: {version_output.splitlines()[0]}")

    version_match = re.search(r"\b(\d+\.\d+(?:\.\d+)?)\b", version_output)
    if not version_match:
        raise ConfigError(f"Could not determine the C++ compiler version: {version_output}")
    compiler_version = version_match.group(1)

    target = ""
    if compiler_id == "MSVC":
        target = os.environ.get("VSCMD_ARG_TGT_ARCH", platform.machine())
    else:
        for option in ("-dumpmachine", "-print-target-triple"):
            result = subprocess.run(
                [compiler, option], cwd=str(directory), check=False,
                capture_output=True, text=True, encoding="utf-8", errors="replace"
            )
            if result.returncode == 0 and result.stdout.strip():
                target = result.stdout.strip()
                break
    if not target:
        target = platform.machine()

    standard = ""
    for token in arguments:
        match = re.match(r"-std=(?:gnu\+\+|c\+\+)(\d+)", token)
        if match:
            standard = match.group(1)
            break
        match = re.match(r"/std:c\+\+(\d+)", token, re.IGNORECASE)
        if match:
            standard = match.group(1)
            break

    abi_options = [
        token for token in arguments
        if any(token == prefix or token.startswith(prefix) for prefix in ABI_OPTION_PREFIXES)
    ]
    abi_definitions: list[str] = []
    for index, token in enumerate(arguments):
        definition = None
        if token in ("-D", "/D") and index + 1 < len(arguments):
            definition = arguments[index + 1]
        elif token.startswith("-D") or token.startswith("/D"):
            definition = token[2:]
        if definition:
            name = definition.split("=", 1)[0]
            if name in ABI_DEFINITION_NAMES:
                abi_definitions.append(definition)

    return {
        "compiler": compiler,
        "compiler_id": compiler_id,
        "compiler_version": compiler_version,
        "compiler_target": target,
        "system": platform.system(),
        "processor": platform.machine(),
        "cxx_standard": standard,
        "runtime_abi_options": list(dict.fromkeys(abi_options)),
        "runtime_abi_definitions": list(dict.fromkeys(abi_definitions)),
    }


def export_config(
    wx_config_value: str,
    cmake_cache_path: Path,
    compile_commands_path: Path,
    output_path: Path,
    components: str = "core,base,aui",
) -> dict[str, Any]:
    cache = read_cmake_cache(cmake_cache_path)
    arguments, compile_directory = load_eeschema_compile_command(compile_commands_path)
    compiler = compiler_metadata(arguments, compile_directory)

    configured_compiler = resolve_executable(cache["CMAKE_CXX_COMPILER"], cmake_cache_path.parent)
    if configured_compiler != compiler["compiler"]:
        raise ConfigError(
            "The Eeschema compile command and KiCad CMake cache use different compilers: "
            f"{compiler['compiler']} != {configured_compiler}"
        )
    configured_compiler_id = cache.get("CMAKE_CXX_COMPILER_ID")
    if configured_compiler_id and configured_compiler_id != compiler["compiler_id"]:
        raise ConfigError(
            "The Eeschema compiler identity disagrees with KiCad CMake cache: "
            f"{compiler['compiler_id']} != {configured_compiler_id}"
        )
    configured_compiler_version = cache.get("CMAKE_CXX_COMPILER_VERSION")
    if configured_compiler_version and configured_compiler_version != compiler["compiler_version"]:
        raise ConfigError(
            "The Eeschema compiler version disagrees with KiCad CMake cache: "
            f"{compiler['compiler_version']} != {configured_compiler_version}"
        )

    build_type = cache.get("CMAKE_BUILD_TYPE", "")
    if not build_type:
        raise ConfigError("KiCad CMake cache has no CMAKE_BUILD_TYPE; export from a single-config exact build")
    compiler["build_type"] = build_type

    wx_config = resolve_executable(wx_config_value)
    configured_wx_config = cache.get("wxWidgets_CONFIG_EXECUTABLE")
    if configured_wx_config:
        configured_wx_config = resolve_executable(configured_wx_config, cmake_cache_path.parent)
        if configured_wx_config != wx_config:
            raise ConfigError(
                "wx-config does not match the executable selected by KiCad CMake: "
                f"{wx_config} != {configured_wx_config}"
            )
    wx_version = run_output([wx_config, "--version"])
    if not re.fullmatch(r"\d+\.\d+(?:\.\d+)?", wx_version):
        raise ConfigError(f"Unrecognized wxWidgets version from {wx_config}: {wx_version}")
    selected_config = run_output([wx_config, "--selected-config"])
    raw_cxxflags = run_output([wx_config, "--cxxflags"])
    raw_libs = run_output([wx_config, "--libs", components])

    compile_config = parse_compile_flags(raw_cxxflags, compile_directory)
    link_config = parse_link_flags(raw_libs, compile_directory)
    if not compile_config["include_dirs"] or not link_config["libraries"]:
        raise ConfigError("wx-config did not provide both include directories and link libraries")

    # A config from another wx installation is unsafe even when its version number
    # happens to match. Confirm that its include roots are used by KiCad itself.
    command_includes = set()
    index = 0
    while index < len(arguments):
        value, next_index = _consume_pair(arguments, index, ("-I", "-isystem", "-iquote", "/I"))
        if value is not None:
            include = Path(value)
            if not include.is_absolute():
                include = compile_directory / include
            command_includes.add(str(include.resolve()))
            index = next_index
        else:
            index += 1
    missing_wx_includes = [
        item for item in compile_config["include_dirs"] if item not in command_includes
    ]
    if missing_wx_includes:
        raise ConfigError(
            "wx-config include directories are not present in the pinned Eeschema compile command: "
            + ", ".join(missing_wx_includes)
        )

    selected_lower = selected_config.lower()
    port = selected_config.split("-", 1)[0]
    metadata: dict[str, Any] = {
        "schema_version": 1,
        "wxwidgets": {
            "version": wx_version,
            "configuration": selected_config,
            "port": port,
            "unicode": "unicode" in selected_lower,
            "debug": "debug" in selected_lower,
            "shared": "static" not in selected_lower,
            "components": [item.strip() for item in components.split(",") if item.strip()],
            "include_dirs": compile_config["include_dirs"],
            "compile_definitions": compile_config["definitions"],
            "compile_options": compile_config["options"],
            "library_dirs": link_config["library_dirs"],
            "libraries": link_config["libraries"],
            "link_options": link_config["options"],
            "raw_cxxflags": raw_cxxflags,
            "raw_link_flags": raw_libs,
        },
        "toolchain": compiler,
        "provenance": {
            "wx_config": wx_config,
            "cmake_cache": str(cmake_cache_path.resolve()),
            "compile_commands": str(compile_commands_path.resolve()),
            "compiler_source": "pinned Eeschema compile command",
        },
    }

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(json.dumps(metadata, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return metadata


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wx-config", default="wx-config", help="wx-config executable from the target KiCad build")
    parser.add_argument("--cmake-cache", type=Path, required=True, help="CMakeCache.txt from the exact KiCad source build")
    parser.add_argument("--compile-commands", type=Path, required=True, help="compile_commands.json from the exact KiCad source build")
    parser.add_argument("--output", type=Path, required=True, help="Output JSON file (machine-local; do not commit)")
    parser.add_argument("--components", default="core,base,aui", help="Comma-separated wxWidgets components (default: core,base,aui)")
    args = parser.parse_args()

    try:
        metadata = export_config(
            args.wx_config, args.cmake_cache, args.compile_commands, args.output, args.components
        )
    except (ConfigError, OSError) as error:
        print(f"wxWidgets build metadata export failed: {error}", file=sys.stderr)
        return 2

    wx = metadata["wxwidgets"]
    toolchain = metadata["toolchain"]
    print(
        f"Exported wxWidgets {wx['version']} ({wx['configuration']}) for "
        f"{toolchain['compiler_id']} {toolchain['compiler_version']} to {args.output}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

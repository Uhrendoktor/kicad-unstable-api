#!/usr/bin/env python3
"""Build the KUA proxy pair for a matching stock Linux KiCad installation.

Compile the native services with the pinned editor SDK. Only KUA outputs
are staged. The optional core-only build reuses a compile database and GAL
for ABI development without the preview and schematic services.
"""
from __future__ import annotations

import argparse
import json
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

DEFAULT_KICAD_SOURCE_SHA = "984d9ebb915cfca766b15527c391174a8afaab23"
EDITOR_SOURCES = {
    "eeschema": "eeschema/eeschema.cpp",
    "pcbnew": "pcbnew/pcbnew.cpp",
}
EDITOR_KIND_DEFINITIONS = {
    "eeschema": "KUA_EDITOR_KIND_SCHEMATIC",
    "pcbnew": "KUA_EDITOR_KIND_PCB",
}


def resolve_entry(entries: list[dict[str, Any]], relative_source: str) -> dict[str, Any]:
    suffix = Path(relative_source).as_posix()
    matches = [
        item for item in entries
        if Path(item["file"]).as_posix().endswith("/" + suffix)
        or Path(item["file"]).as_posix() == suffix
    ]
    if len(matches) != 1:
        raise ValueError(
            f"Expected exactly one compile command for {relative_source}; found {len(matches)}."
        )
    return matches[0]


def command_arguments(entry: dict[str, Any]) -> list[str]:
    if "arguments" in entry:
        return list(entry["arguments"])
    if "command" in entry:
        return shlex.split(entry["command"], posix=(os.name != "nt"))
    raise ValueError("compile_commands entry has neither 'arguments' nor 'command'.")


def compiler_and_flags(entry: dict[str, Any]) -> tuple[str, list[str]]:
    args = command_arguments(entry)
    compiler_names = {"c++", "g++", "clang++", "icpx", "icpc"}
    compiler_index = next(
        (i for i, arg in enumerate(args) if Path(arg).name in compiler_names),
        None,
    )
    if compiler_index is None:
        raise ValueError(f"Could not identify a C++ compiler in compile command: {args[:5]}")
    compiler = args[compiler_index]
    directory = Path(entry["directory"])
    raw_source = Path(entry["file"])
    source = (raw_source if raw_source.is_absolute() else directory / raw_source).resolve()
    flags: list[str] = []
    skip_next = False
    discard_with_value = {"-o", "-MF", "-MT", "-MQ", "-MJ"}
    discard_single = {"-c", "-MD", "-MMD", "-MP"}

    for arg in args[compiler_index + 1:]:
        if skip_next:
            skip_next = False
            continue
        if arg in discard_with_value:
            skip_next = True
            continue
        if arg in discard_single:
            continue
        if arg.startswith(("-o", "-MF", "-MT", "-MQ", "-MJ")) and arg != "-ObjC":
            continue
        try:
            candidate = Path(arg)
            candidate = candidate if candidate.is_absolute() else directory / candidate
            if not arg.startswith("-") and candidate.resolve() == source:
                continue
        except (OSError, ValueError):
            pass
        flags.append(arg)

    return compiler, flags


def parse_nm_symbol_names(output: str) -> set[str]:
    names: set[str] = set()
    for line in output.splitlines():
        fields = line.split()
        if len(fields) >= 2:
            names.add(fields[-1].split("@", 1)[0])
    return names


HIDDEN_KICAD_RTTI_SYMBOLS = {
    # These classes are declared without an export annotation in the pinned
    # KiCad headers and their typeinfo is hidden by kicommon's visibility.
    # A dynamic_cast in the separately loaded KIFACE creates an unresolved
    # RTLD_NOW relocation and prevents KIFACE_1 from being entered.
    "_ZTI14EDA_DRAW_FRAME",
    "_ZTI16PROPERTIES_PANEL",
    "_ZTI8EDA_ITEM",
}


def unresolved_hidden_kicad_rtti(proxy_undefined: str) -> list[str]:
    undefined = parse_nm_symbol_names(proxy_undefined)
    return sorted(undefined & HIDDEN_KICAD_RTTI_SYMBOLS)


def missing_gal_symbols(proxy_undefined: str, gal_defined: str) -> list[str]:
    undefined = parse_nm_symbol_names(proxy_undefined)
    defined = parse_nm_symbol_names(gal_defined)
    required = {name for name in undefined if name.startswith("_ZN5KIGFX")}
    return sorted(required - defined)


def make_link_command(
    entry: dict[str, Any],
    source_files: list[Path],
    output_file: Path,
    editor: str,
    abi_tag: str,
    gal_library: Path,
    pcbnew_include_dir: Path,
) -> list[str]:
    try:
        editor_kind = EDITOR_KIND_DEFINITIONS[editor]
    except KeyError as error:
        expected = ", ".join(sorted(EDITOR_KIND_DEFINITIONS))
        raise ValueError(f"Unsupported editor {editor!r}; expected one of: {expected}.") from error

    compiler, flags = compiler_and_flags(entry)
    project_include = Path(__file__).resolve().parents[1] / "include"
    flags.extend(["-I", str(project_include)])
    # All proxy translation units share the selected editor's compile flags.
    # Some transitive native headers referenced by common KiCad types live
    # under pcbnew/ even for the Eeschema build.
    flags.extend(["-I", str(pcbnew_include_dir)])
    if not any(flag.startswith("-std=") for flag in flags):
        flags.append("-std=c++20")
    if "-fPIC" not in flags:
        flags.append("-fPIC")

    flags.extend([
        f'-DKUA_KICAD_ABI_TAG="{abi_tag}"',
        f"-DKUA_EDITOR_KIND={editor_kind}",
    ])
    # KiCad loads this module eagerly before it loads the original KIFACE.
    # Therefore every KiCad symbol referenced directly by the proxy must be
    # resolvable at dlopen(RTLD_NOW) time. GAL's VIEW/VIEW_OVERLAY methods live
    # in libkigal, which the editor launcher itself does not load.
    return [
        compiler, *flags, "-shared", *(str(source_file) for source_file in source_files),
        str(gal_library),
        *(["-lprotobuf"] if editor == "eeschema" else []),
        "-Wl,-rpath,$ORIGIN/../common/gal",
        "-ldl", "-o", str(output_file),
    ]


def build_stock_proxies(source: Path, build: Path, output: Path, *, dry_run: bool) -> None:
    """Build both private adapters without a KiCad install or editor build target."""
    project = Path(__file__).resolve().parents[1] / "cmake" / "kua-stock-proxies.cmake"
    commands = [
        ["cmake", "-S", str(source), "-B", str(build), "-G", "Ninja",
         "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
         "-DKICAD_USE_CMAKE_FINDPROTOBUF=ON", "-DKICAD_USE_PCH=OFF",
         "-DKICAD_SCRIPTING_WXPYTHON=OFF", "-DKICAD_BUILD_QA_TESTS=OFF",
         "-DKICAD_BUILD_I18N=OFF", "-DKUA_TEST_SCHEMATIC_TOOLS=OFF",
         f"-DCMAKE_PROJECT_INCLUDE={project}"],
        ["cmake", "--build", str(build), "--target", "kua_stock_proxies"],
    ]
    for command in commands:
        print(shlex.join(command), flush=True)
        if not dry_run:
            subprocess.run(command, check=True)
    if dry_run:
        return

    modules = [build / "kua-proxies" / f"_{name}.kiface" for name in EDITOR_SOURCES]
    for module in modules:
        exports = parse_nm_symbol_names(subprocess.check_output(
            ["nm", "-D", "--defined-only", str(module)], text=True))
        if "KIFACE_1" not in exports or "KUA_TestToolStep" in exports:
            raise ValueError(f"{module} does not have the production proxy exports.")
        # Staging a build must never overwrite a live editor in-place.
        target = output / module.name
        if target.is_symlink() or (target.exists() and not module.samefile(target)):
            raise ValueError(f"Use an empty staging directory. Refusing to replace {target}.")
    output.mkdir(parents=True, exist_ok=True)
    for module in modules:
        if module.parent != output:
            shutil.copy2(module, output / module.name)
    print(f"Stock KiCad proxies staged in {output}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--kicad-source", type=Path, required=True)
    parser.add_argument("--kicad-build", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument(
        "--expected-source-sha",
        default=DEFAULT_KICAD_SOURCE_SHA,
        help="Required KiCad source commit (default: the repository's pinned baseline).",
    )
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--core-only", action="store_true",
                        help="Build just the forwarding adapter for development (no native services).")
    args = parser.parse_args()

    try:
        source_root = args.kicad_source.resolve()
        build_root = args.kicad_build.resolve()
        repository_src = Path(__file__).resolve().parents[1] / "src"
        proxy_sources = [
            repository_src / "kiface_proxy.cpp",
            repository_src / "ui_handle_registry.cpp",
            repository_src / "kiface_adapter.cpp",
            repository_src / "extension_runtime.cpp",
            repository_src / "module_loader.cpp",
            repository_src / "editor_api.cpp",
            repository_src / "property_grid_api.cpp",
            repository_src / "property_grid_event_api.cpp",
            repository_src / "aui_api.cpp",
            repository_src / "menu_api.cpp",
            repository_src / "window_api.cpp",
            repository_src / "sizer_api.cpp",
            repository_src / "selection_observer_api.cpp",
            repository_src / "overlay_api.cpp",
        ]
        compile_db = build_root / "compile_commands.json"
        header = source_root / "include" / "kiway.h"

        missing_sources = [path for path in proxy_sources if not path.is_file()]
        if not header.is_file() or missing_sources:
            missing = ", ".join(str(path) for path in missing_sources)
            raise ValueError(
                "KiCad include/kiway.h or a required KUA proxy source is missing: "
                + (missing or str(header))
            )
        head = subprocess.run(
            ["git", "-C", str(source_root), "rev-parse", "HEAD"],
            check=True, capture_output=True, text=True,
        ).stdout.strip()
        if head != args.expected_source_sha:
            raise ValueError(
                f"KiCad source commit mismatch: expected {args.expected_source_sha}, found {head}."
            )

        if not args.core_only:
            build_stock_proxies(source_root, build_root, args.output_dir.resolve(), dry_run=args.dry_run)
            return 0
        if not compile_db.is_file():
            raise ValueError(f"{compile_db} is missing. Configure KiCad with Ninja or Makefiles first.")
        entries = json.loads(compile_db.read_text(encoding="utf-8"))
        gal_candidates = list((build_root / "common" / "gal").glob("libkigal.so"))
        if not gal_candidates:
            gal_candidates = list((build_root / "common" / "gal").glob("libkigal.so.*"))
        if not gal_candidates:
            raise ValueError(
                "KiCad libkigal was not built. Build the 'gal' target first: "
                "cmake --build <kicad-build> --target gal"
            )
        gal_library = gal_candidates[0].resolve()
        if not gal_library.is_file():
            raise ValueError(f"KiCad GAL library is not a regular file: {gal_library}")

        output_dir = args.output_dir.resolve()
        output_dir.mkdir(parents=True, exist_ok=True)
        for editor, relative_source in EDITOR_SOURCES.items():
            entry = resolve_entry(entries, relative_source)
            output = output_dir / f"_{editor}.kiface"
            pcbnew_include_dir = source_root / "pcbnew"
            if not pcbnew_include_dir.is_dir():
                raise ValueError(f"KiCad PCB source include directory is missing: {pcbnew_include_dir}")
            command = make_link_command(
                entry, proxy_sources, output, editor, head, gal_library, pcbnew_include_dir
            )
            print(f"[{editor}] compiler command from {relative_source}")
            if args.dry_run:
                print(shlex.join(command))
                continue

            subprocess.run(command, cwd=entry["directory"], check=True)
            symbols = subprocess.run(
                ["nm", "-D", "--defined-only", str(output)],
                check=True, capture_output=True, text=True,
            ).stdout
            if not any(line.rstrip().endswith(" KIFACE_1") for line in symbols.splitlines()):
                raise ValueError(f"{output} does not export KIFACE_1.")

            dynamic = subprocess.run(
                ["readelf", "-d", str(output)],
                check=True, capture_output=True, text=True,
            ).stdout
            if "libkigal.so" not in dynamic:
                raise ValueError(f"{output} does not declare a DT_NEEDED dependency on KiCad libkigal.")
            if "$ORIGIN/../common/gal" not in dynamic:
                raise ValueError(f"{output} is missing its relative KiCad build-tree GAL RUNPATH.")

            undefined = subprocess.run(
                ["nm", "-D", "--undefined-only", str(output)],
                check=True, capture_output=True, text=True,
            ).stdout
            hidden_rtti = unresolved_hidden_kicad_rtti(undefined)
            if hidden_rtti:
                raise ValueError(
                    f"{output} has unresolved KiCad RTTI symbols that prevent eager KIFACE loading: "
                    + ", ".join(hidden_rtti)
                )

            gal_defined = subprocess.run(
                ["nm", "-D", "--defined-only", str(gal_library)],
                check=True, capture_output=True, text=True,
            ).stdout
            missing_gal = missing_gal_symbols(undefined, gal_defined)
            if missing_gal:
                raise ValueError(
                    f"{output} references GAL symbols not exported by {gal_library}: "
                    + ", ".join(missing_gal)
                )
            print(
                f"PASS: {output} exports KIFACE_1, links libkigal, resolves direct GAL references, "
                f"and has no known hidden KiCad RTTI imports (KiCad {head})."
            )

    except (OSError, subprocess.CalledProcessError, ValueError, KeyError, json.JSONDecodeError) as error:
        print(f"real KiCad proxy build failed: {error}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

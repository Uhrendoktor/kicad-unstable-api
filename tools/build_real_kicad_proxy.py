#!/usr/bin/env python3
"""Build production KIFACE proxies with flags from a configured KiCad build.

KiCad does not publish a stable C++ ABI. This tool reuses the actual editor
translation-unit compile flags from the matching KiCad compile_commands.json
and compiles all proxy translation units against those same source, generated
and wxWidgets headers into one module. It intentionally builds Linux ELF
modules only; other platforms need their native build toolchain and packaging
rules.
"""
from __future__ import annotations

import argparse
import json
import os
import shlex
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


def build_kiapi_target(build_root: Path) -> tuple[Path, Path, Path]:
    """Build KiCad's pinned KIAPI protobuf and KICOMMON API client shared libraries."""
    # kicommon links to kiapi and contains CROSS_PROBE_CLIENT,
    # PackKiwayApiMessage and KICAD_API_CLIENT.
    subprocess.run(
        ["cmake", "--build", str(build_root), "--target", "kicommon", "--parallel", "2"],
        check=True,
    )

    generated_api_include_dir = build_root / "api" / "cpp"
    required_headers = (
        generated_api_include_dir / "api" / "common" / "envelope.pb.h",
        generated_api_include_dir / "api" / "internal" / "cross_probe_commands.pb.h",
    )
    missing_headers = [path for path in required_headers if not path.is_file()]
    if missing_headers:
        raise ValueError(
            "KiCad target 'kiapi' did not generate required protobuf headers: "
            + ", ".join(str(path) for path in missing_headers)
        )

    api_build_dir = build_root / "api"
    libraries = [path for path in api_build_dir.rglob("libkiapi.so*") if path.is_file()]
    if not libraries:
        raise ValueError(f"KiCad target 'kiapi' did not produce libkiapi.so under {api_build_dir}.")

    libraries.sort(key=lambda path: (path.name != "libkiapi.so", len(path.name), path.name))
    common_build_dir = build_root / "common"
    common_libraries = [
        path for path in common_build_dir.rglob("libkicommon.so*") if path.is_file()
    ]
    if not common_libraries:
        raise ValueError(f"KiCad target 'kicommon' did not produce libkicommon.so under {common_build_dir}.")
    common_libraries.sort(
        key=lambda path: (path.name != "libkicommon.so", len(path.name), path.name)
    )
    return generated_api_include_dir, libraries[0].resolve(), common_libraries[0].resolve()


def make_link_command(
    entry: dict[str, Any],
    source_files: list[Path],
    output_file: Path,
    editor: str,
    abi_tag: str,
    gal_library: Path,
    pcbnew_include_dir: Path,
    generated_api_include_dir: Path | None = None,
    kiapi_library: Path | None = None,
    kicommon_library: Path | None = None,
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
    if generated_api_include_dir is not None:
        flags.extend(["-I", str(generated_api_include_dir)])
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
    linked_libraries = [str(gal_library)]
    runtime_paths = ["-Wl,-rpath,$ORIGIN/../common/gal"]
    if kiapi_library is not None:
        linked_libraries.append(str(kiapi_library))
        relative_kiapi_dir = Path(os.path.relpath(kiapi_library.parent, output_file.parent)).as_posix()
        runtime_paths.append(f"-Wl,-rpath,$ORIGIN/{relative_kiapi_dir}")
    if kicommon_library is not None:
        linked_libraries.append(str(kicommon_library))
        relative_kicommon_dir = Path(os.path.relpath(kicommon_library.parent, output_file.parent)).as_posix()
        runtime_paths.append(f"-Wl,-rpath,$ORIGIN/{relative_kicommon_dir}")

    return [
        compiler, *flags, "-shared", *(str(source_file) for source_file in source_files),
        *linked_libraries,
        *(["-lprotobuf"] if editor == "eeschema" else []),
        *runtime_paths,
        "-ldl", "-o", str(output_file),
    ]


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
        if not compile_db.is_file():
            raise ValueError(
                f"{compile_db} is missing. Configure KiCad with Ninja or Makefiles first."
            )

        head = subprocess.run(
            ["git", "-C", str(source_root), "rev-parse", "HEAD"],
            check=True, capture_output=True, text=True,
        ).stdout.strip()
        if head != args.expected_source_sha:
            raise ValueError(
                f"KiCad source commit mismatch: expected {args.expected_source_sha}, found {head}."
            )

        if args.dry_run:
            generated_api_include_dir = build_root / "api" / "cpp"
            kiapi_library = build_root / "api" / "libkiapi.so"
            kicommon_library = build_root / "common" / "libkicommon.so"
        else:
            generated_api_include_dir, kiapi_library, kicommon_library = build_kiapi_target(build_root)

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
                entry, proxy_sources, output, editor, head, gal_library, pcbnew_include_dir,
                generated_api_include_dir, kiapi_library, kicommon_library,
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
            if kiapi_library is not None:
                if "libkiapi.so" not in dynamic:
                    raise ValueError(f"{output} does not declare a DT_NEEDED dependency on KiCad libkiapi.")
                relative_kiapi_dir = os.path.relpath(kiapi_library.parent, output.parent)
                if f"$ORIGIN/{relative_kiapi_dir}" not in dynamic:
                    raise ValueError(f"{output} is missing its relative KIAPI build-tree RUNPATH.")
            if kicommon_library is not None:
                if "libkicommon.so" not in dynamic:
                    raise ValueError(f"{output} does not declare a DT_NEEDED dependency on KiCad libkicommon.")
                relative_kicommon_dir = os.path.relpath(kicommon_library.parent, output.parent)
                if f"$ORIGIN/{relative_kicommon_dir}" not in dynamic:
                    raise ValueError(f"{output} is missing its relative KICOMMON build-tree RUNPATH.")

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

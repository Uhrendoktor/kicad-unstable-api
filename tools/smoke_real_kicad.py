#!/usr/bin/env python3
"""Reversible live-editor smoke test for a matching Linux KiCad installation.

The script can use one shared plugin directory or separate Eeschema/PCB Editor
build directories. It temporarily installs the proxy, places the probe
extension beside each editor KIFACE, checks real frame/canvas/view handles and
GAL calls, and restores all original modules in a finally block.
Use only on a disposable KiCad installation or integration runner.
"""
from __future__ import annotations

import argparse
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from kicad_unstable_api import modloader


def stop_process(process: subprocess.Popen, grace_seconds: float = 10.0) -> None:
    if process.poll() is not None:
        return
    try:
        os.killpg(process.pid, signal.SIGTERM)
    except ProcessLookupError:
        pass
    try:
        process.wait(timeout=grace_seconds)
    except subprocess.TimeoutExpired:
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        process.wait(timeout=5)


def stage_sheet_path_control_fixture(source_root: Path, destination: Path) -> Path:
    """Stage KiCad's upstream shared-screen regression fixture beside its child sheets."""
    source_root = source_root.resolve()
    source_dir = source_root.parent
    if source_root.name != "issue10926_1.kicad_sch" or not source_root.is_file():
        raise RuntimeError(f"Expected KiCad upstream issue10926_1.kicad_sch fixture, found {source_root}")

    filenames = (
        source_root.name,
        "issue10926_1_subsheet_1.kicad_sch",
        "issue10926_1_subsheet_1_1.kicad_sch",
    )
    destination.mkdir(parents=True, exist_ok=True)
    for filename in filenames:
        source = source_dir / filename
        if not source.is_file():
            raise RuntimeError(f"Missing sibling file in KiCad shared-screen fixture: {source}")
        shutil.copy2(source, destination / filename)

    return destination / source_root.name


def stage_cpp_wx_example_extension(source: Path, extension_dir: Path) -> Path:
    """Stage the C++ example at the exact module name declared by its manifest."""
    source = source.resolve()
    if not source.is_file() or source.name != "kua_cpp_wxwidgets_example.so":
        raise RuntimeError(f"Expected a built kua_cpp_wxwidgets_example.so module, found {source}")

    extension_dir.mkdir(parents=True, exist_ok=True)
    destination = extension_dir / source.name
    if destination.exists():
        raise RuntimeError(f"Refusing to overwrite an existing C++ wxWidgets extension: {destination}")
    shutil.copy2(source, destination)
    return destination


def stage_cpp_selection_subscription_extension(source: Path, extension_dir: Path) -> Path:
    """Stage the RAII selection-subscription module beside the live smoke extensions."""
    source = source.resolve()
    if not source.is_file() or source.name != "kua_cpp_selection_subscription_example.so":
        raise RuntimeError(
            "Expected a built kua_cpp_selection_subscription_example.so module, found "
            f"{source}"
        )

    extension_dir.mkdir(parents=True, exist_ok=True)
    destination = extension_dir / source.name
    if destination.exists():
        raise RuntimeError(f"Refusing to overwrite an existing C++ selection extension: {destination}")
    shutil.copy2(source, destination)
    return destination


def editor_required_events(editor_kind: int, cpp_wx_lifecycle_enabled: bool) -> tuple[str, ...] | None:
    """Return readiness events; optionally require the live C++ teardown probe before close."""
    if not cpp_wx_lifecycle_enabled:
        return None

    return (
        f"initialize|editor={editor_kind}|",
        f"window|editor={editor_kind}|",
        f"overlay-ready|editor={editor_kind}|",
        f"native-ui-ready|editor={editor_kind}|",
        f"cpp-wx-shutdown-fallback-probe|editor={editor_kind}|",
    )


def run_editor(
    name: str,
    editor_kind: int,
    executable: Path,
    arguments: list[str],
    log_file: Path,
    output_log: Path,
    timeout_seconds: float,
    graceful_exit: bool = False,
    shutdown_timeout_seconds: float = 45.0,
    environment_overrides: dict[str, str] | None = None,
    required_events: tuple[str, ...] | None = None,
) -> None:
    environment = os.environ.copy()
    environment["KUA_SMOKE_LOG"] = str(log_file)
    environment["KICAD_ENABLE_WXTRACE"] = "1"
    if graceful_exit:
        environment["KUA_SMOKE_GRACEFUL_EXIT"] = "1"
    if environment_overrides:
        environment.update(environment_overrides)
    # Preserve dynamic-loader diagnostics when a real KIFACE cannot be opened.
    # glibc writes one diagnostic file per process under LD_DEBUG_OUTPUT.
    if os.environ.get("KUA_SMOKE_LD_DEBUG"):
        environment["LD_DEBUG"] = "libs,files"
        environment["LD_DEBUG_OUTPUT"] = str(output_log.with_suffix(".ld-debug"))
    command = [str(executable), *arguments]
    if os.environ.get("KUA_SMOKE_GDB") == "1":
        debugger = shutil.which("gdb")
        if not debugger:
            raise RuntimeError("KUA_SMOKE_GDB=1 but gdb is not installed.")
        command = [
            debugger, "--batch", "--quiet",
            "-ex", "set pagination off",
            "-ex", "run",
            "-ex", "thread apply all bt full",
            "--args", *command,
        ]

    trace_log = output_log.with_suffix(".strace")
    strace = shutil.which("strace")
    if strace:
        command = [
            strace, "-f", "-s", "256",
            "-e", "trace=openat,open,statx",
            "-o", str(trace_log),
            "--", *command,
        ]

    with output_log.open("w", encoding="utf-8") as output:
        output.write(f"Executable: {executable}\nArguments: {arguments}\n")
        output.write(f"Command: {command}\n")
        output.flush()
        process = subprocess.Popen(
            command,
            cwd=executable.parent,
            env=environment,
            stdout=output,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )

        deadline = time.monotonic() + timeout_seconds
        last_content = ""
        missing: list[str] = []
        failure: str | None = None
        expected_events = required_events or (
            f"initialize|editor={editor_kind}|",
            f"window|editor={editor_kind}|",
            f"overlay-ready|editor={editor_kind}|",
            f"native-ui-ready|editor={editor_kind}|",
        )
        try:
            while time.monotonic() < deadline:
                last_content = log_file.read_text(encoding="utf-8", errors="replace") if log_file.exists() else ""
                missing = [event for event in expected_events if event not in last_content]
                native_ui_failure = f"native-ui-failed|editor={editor_kind}|"
                failure_records = [
                    line for line in last_content.splitlines()
                    if line.startswith(native_ui_failure)
                ]
                if failure_records:
                    failure = f"{name} reported native UI failure: {failure_records[-1]}"
                    break
                if not missing:
                    if graceful_exit:
                        try:
                            exit_code = process.wait(timeout=shutdown_timeout_seconds)
                        except subprocess.TimeoutExpired:
                            failure = (
                                f"{name} did not complete normal wx/KiCad shutdown after "
                                f"top-level close events within {shutdown_timeout_seconds:.1f}s."
                            )
                            break

                        final_content = (
                            log_file.read_text(encoding="utf-8", errors="replace")
                            if log_file.exists() else ""
                        )
                        shutdown_prefix = f"shutdown|editor={editor_kind}|"
                        shutdown_lines = [
                            line for line in final_content.splitlines()
                            if line.startswith(shutdown_prefix)
                        ]
                        close_record = f"graceful-windows-close-requested|editor={editor_kind}|"
                        if exit_code == 0 and close_record in final_content and shutdown_lines and all(
                            token in shutdown_lines[-1]
                            for token in ("attached_stale=-1", "detached_stale=-1")
                        ):
                            print(
                                f"PASS: {name} exited normally through KiCad OnExit/OnKifaceEnd; "
                                f"extension shutdown confirmed both menu handles stale."
                            )
                            return

                        failure = (
                            f"{name} graceful shutdown failed: exit_code={exit_code}; "
                            f"windows_close_record={close_record in final_content}; "
                            f"shutdown_record={shutdown_lines[-1] if shutdown_lines else '<missing>'}."
                        )
                        break

                    print(f"PASS: {name} satisfied required events: {', '.join(required_events or expected_events)}.")
                    return
                if process.poll() is not None:
                    failure = f"{name} exited with code {process.returncode} before events {missing}."
                    break
                time.sleep(0.25)

            if failure is None:
                failure = f"{name} timed out waiting for {missing}."
        finally:
            stop_process(process)

    process_text = output_log.read_text(encoding="utf-8", errors="replace")
    extension_text = log_file.read_text(encoding="utf-8", errors="replace") if log_file.exists() else ""
    trace_text = ""
    if trace_log.exists():
        trace_lines = trace_log.read_text(encoding="utf-8", errors="replace").splitlines()
        interesting = [
            line for line in trace_lines
            if any(token in line.lower() for token in (
                "kiface", "kicad-unstable-api", "schemas", "plugins", "enoent", "eacces"
            ))
        ]
        trace_text = "\n".join(interesting[-160:]) or "\n".join(trace_lines[-80:])

    raise RuntimeError(
        f"{failure}\n"
        f"Extension log:\n{extension_text}\n"
        f"Process log:\n{process_text}\n"
        f"KiCad file trace:\n{trace_text}"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--install-dir", type=Path,
        help="Shared directory containing both original KIFACE modules (legacy mode).",
    )
    parser.add_argument(
        "--eeschema-install-dir", type=Path,
        help="Directory containing the original _eeschema.kiface.",
    )
    parser.add_argument(
        "--pcbnew-install-dir", type=Path,
        help="Directory containing the original _pcbnew.kiface.",
    )
    parser.add_argument("--proxy-dir", type=Path, required=True,
                        help="Directory containing production _eeschema.kiface and _pcbnew.kiface.")
    parser.add_argument("--smoke-extension", type=Path, required=True,
                        help="Build of kua_real_smoke_extension.")
    parser.add_argument(
        "--cpp-wx-example-extension", type=Path,
        help="Optional built kua_cpp_wxwidgets_example.so to load in each live editor.",
    )
    parser.add_argument(
        "--cpp-selection-subscription-example-extension", type=Path,
        help="Optional built RAII selection-subscription module to load in both live editors.",
    )
    parser.add_argument("--eeschema", type=Path, required=True, help="Matching Eeschema executable.")
    parser.add_argument("--pcbnew", type=Path, required=True, help="Matching PCB Editor executable.")
    parser.add_argument(
        "--sheet-path-control-fixture",
        type=Path,
        help="Pinned KiCad issue10926_1.kicad_sch used for an isolated seven-path hierarchy control.",
    )
    parser.add_argument("--timeout", type=float, default=90.0)
    parser.add_argument(
        "--graceful-exit",
        action="store_true",
        help="Request wx main-loop exit after the native smoke and require the KIFACE shutdown callback.",
    )
    parser.add_argument("--shutdown-timeout", type=float, default=45.0)
    parser.add_argument(
        "--diagnostics-dir", type=Path,
        help="Directory in which to retain process logs and KIFACE file traces.",
    )
    parser.add_argument("--allow-existing-extensions", action="store_true",
                        help="Allow other shared libraries in the KUA extension directories.")
    parser.add_argument("--eeschema-arg", action="append", default=[])
    parser.add_argument("--pcbnew-arg", action="append", default=[])
    args = parser.parse_args()

    if not sys.platform.startswith("linux"):
        parser.error("The live smoke runner currently supports Linux only.")
    if not os.environ.get("DISPLAY"):
        parser.error("A live X11 display is required; use xvfb-run on a headless runner.")
    if args.timeout <= 0:
        parser.error("--timeout must be positive.")
    if args.shutdown_timeout <= 0:
        parser.error("--shutdown-timeout must be positive.")

    if args.install_dir and (args.eeschema_install_dir or args.pcbnew_install_dir):
        parser.error("Use either --install-dir or the two editor-specific install directories, not both.")
    if args.install_dir:
        eeschema_install_dir = pcbnew_install_dir = args.install_dir.resolve()
    elif args.eeschema_install_dir and args.pcbnew_install_dir:
        eeschema_install_dir = args.eeschema_install_dir.resolve()
        pcbnew_install_dir = args.pcbnew_install_dir.resolve()
    else:
        parser.error("Supply --install-dir or both --eeschema-install-dir and --pcbnew-install-dir.")

    proxy_dir = args.proxy_dir.resolve()
    extension = args.smoke_extension.resolve()
    python_dir = os.environ.get("KUA_SMOKE_PYTHON_DIR")
    cpp_wx_extension = args.cpp_wx_example_extension.resolve() if args.cpp_wx_example_extension else None
    cpp_selection_extension = (
        args.cpp_selection_subscription_example_extension.resolve()
        if args.cpp_selection_subscription_example_extension else None
    )
    eeschema = args.eeschema.resolve()
    pcbnew = args.pcbnew.resolve()
    install_specs = [
        ("_eeschema", eeschema_install_dir, eeschema, 1, args.eeschema_arg, "eeschema"),
        ("_pcbnew", pcbnew_install_dir, pcbnew, 2, args.pcbnew_arg, "pcbnew"),
    ]

    for module, install_root, executable, _, _, _ in install_specs:
        required = (
            install_root / f"{module}.kiface",
            proxy_dir / f"{module}.kiface",
            executable,
        )
        for path in required:
            if not path.is_file():
                parser.error(f"Required file does not exist: {path}")
        manifest = install_root / modloader.MANIFEST_NAME
        if manifest.exists():
            parser.error(f"Refusing to run over an existing managed install: {manifest}")

    if not extension.is_file():
        parser.error(f"Smoke extension does not exist: {extension}")
    if cpp_wx_extension is not None:
        if not cpp_wx_extension.is_file():
            parser.error(f"C++ wxWidgets example extension does not exist: {cpp_wx_extension}")
        if cpp_wx_extension.name != "kua_cpp_wxwidgets_example.so":
            parser.error(
                "--cpp-wx-example-extension must name the built kua_cpp_wxwidgets_example.so module."
            )
    if cpp_selection_extension is not None:
        if not cpp_selection_extension.is_file():
            parser.error(
                f"C++ selection-subscription extension does not exist: {cpp_selection_extension}"
            )
        if cpp_selection_extension.name != "kua_cpp_selection_subscription_example.so":
            parser.error(
                "--cpp-selection-subscription-example-extension must name the built "
                "kua_cpp_selection_subscription_example.so module."
            )

    extension_dirs = {
        install_root / "kicad-unstable-api" / "extensions"
        for _, install_root, _, _, _, _ in install_specs
    }
    for extension_dir in extension_dirs:
        existing = [p for p in extension_dir.glob("*") if p.is_file()] if extension_dir.exists() else []
        if existing and not args.allow_existing_extensions:
            parser.error(
                f"{extension_dir} already contains extensions. Use a clean test installation, "
                "or pass --allow-existing-extensions after reviewing those modules."
            )

    test_extension_name = f"kua_real_smoke_{uuid.uuid4().hex}.so"
    test_extensions: list[Path] = []
    created_extension_dirs: list[Path] = []
    installed_dirs: list[Path] = []
    temp_root = (
        args.diagnostics_dir.resolve()
        if args.diagnostics_dir
        else Path(tempfile.mkdtemp(prefix="kua-real-smoke-"))
    )
    temp_root.mkdir(parents=True, exist_ok=True)
    succeeded = False
    try:
        for extension_dir in extension_dirs:
            existed = extension_dir.exists()
            extension_dir.mkdir(parents=True, exist_ok=True)
            if not existed:
                created_extension_dirs.append(extension_dir)
            test_extension = extension_dir / test_extension_name
            shutil.copy2(extension, test_extension)
            test_extensions.append(test_extension)

            if python_dir:
                for name in ("kua_python_host.so", "kua_block_selection.so", "kua_block_selection.python.zip"):
                    destination = extension_dir / name
                    if destination.exists() or destination.is_symlink():
                        raise RuntimeError(f"Refusing to overwrite an existing mixed plugin file: {destination}")
                    test_extensions.append(destination)
                    shutil.copy2(Path(python_dir) / name, destination)

            if cpp_wx_extension is not None:
                test_extensions.append(
                    stage_cpp_wx_example_extension(cpp_wx_extension, extension_dir)
                )
            if cpp_selection_extension is not None:
                test_extensions.append(
                    stage_cpp_selection_subscription_extension(cpp_selection_extension, extension_dir)
                )

        # Install one KIFACE module in each editor directory. This also supports
        # KiCad's own build tree, where Eeschema and PCB Editor have separate
        # module/executable directories.
        install_groups: dict[Path, list[str]] = {}
        for module, install_root, _, _, _, _ in install_specs:
            install_groups.setdefault(install_root, []).append(module)

        for install_root, modules in install_groups.items():
            result = modloader.install(
                install_root, proxy_dir, modules=modules, suffix=".kiface"
            )
            if result.get("state") == "installed":
                installed_dirs.append(install_root)

        if args.sheet_path_control_fixture:
            control_fixture = stage_sheet_path_control_fixture(
                args.sheet_path_control_fixture, temp_root / "upstream-sheet-path-control"
            )
            control_events = (
                "initialize|editor=1|",
                "sheet-path-control-ready|editor=1|",
            )
            run_editor(
                "eeschema-sheet-path-control",
                1,
                eeschema,
                [str(control_fixture)],
                temp_root / "eeschema-sheet-path-control-extension.log",
                temp_root / "eeschema-sheet-path-control-process.log",
                args.timeout,
                False,
                args.shutdown_timeout,
                environment_overrides={"KUA_SMOKE_SHEET_PATH_ONLY": "1"},
                required_events=control_events,
            )
            print("PASS: pinned KiCad issue10926_1 hierarchy exposes seven unique sheet-instance paths.")

        lifecycle_environment: dict[str, str] = {}
        if cpp_wx_extension is not None:
            lifecycle_environment["KUA_WX_LIFECYCLE_SMOKE"] = "1"
        if cpp_selection_extension is not None and args.graceful_exit:
            lifecycle_environment["KUA_SMOKE_SELECTION_CLOSE_VETO"] = "1"
        if not lifecycle_environment:
            lifecycle_environment = None
        for module, _, executable, editor_kind, arguments, label in install_specs:
            required_events = editor_required_events(editor_kind, cpp_wx_extension is not None)
            if cpp_selection_extension is not None and args.graceful_exit:
                base_events = required_events or (
                    f"initialize|editor={editor_kind}|",
                    f"window|editor={editor_kind}|",
                    f"overlay-ready|editor={editor_kind}|",
                    f"native-ui-ready|editor={editor_kind}|",
                )
                required_events = tuple(base_events) + (f"selection-observer-ready|editor={editor_kind}|frame=",)

            run_editor(
                label, editor_kind, executable, arguments,
                temp_root / f"{label}-extension.log",
                temp_root / f"{label}-process.log",
                args.timeout,
                args.graceful_exit,
                args.shutdown_timeout,
                environment_overrides=lifecycle_environment,
                required_events=required_events,
            )

            if python_dir:
                log = (temp_root / f"{label}-process.log").read_text(encoding="utf-8", errors="replace")
                required = ["Block selection ready"]
                if args.graceful_exit:
                    required.append("Block selection stopped")
                for event in required:
                    if f"[kicad-unstable-api:1] {event}" not in log:
                        raise RuntimeError(f"{label} missing Python lifecycle event {event}")
                print(f"PASS: {label} ran the mixed C++/Python extension.")

        if cpp_selection_extension is not None:
            from tools.validate_cpp_selection_lifecycle import validate_diagnostics as validate_selection_lifecycle
            validate_selection_lifecycle(temp_root, require_close_veto=args.graceful_exit)
            print("PASS: C++ selection-subscription lifecycle validated in Eeschema and PCB Editor.")

        succeeded = True
    except (OSError, RuntimeError, TimeoutError, subprocess.SubprocessError, modloader.ModloaderError) as error:
        succeeded = False
        print(f"REAL KICAD SMOKE TEST FAILED: {error}", file=sys.stderr)
        print(f"Diagnostic logs retained at: {temp_root}", file=sys.stderr)
    finally:
        # Restore each editor's original module independently; never discard a
        # backup if restoration fails.
        for install_root in reversed(installed_dirs):
            try:
                restore = modloader.uninstall(install_root)
                print(f"Restored original KiCad modules: {restore['restored']}")
            except Exception as error:
                succeeded = False
                print(
                    f"CRITICAL: proxy uninstall failed in {install_root}; "
                    f"backups and manifest were retained: {error}",
                    file=sys.stderr,
                )

        for test_extension in test_extensions:
            test_extension.unlink(missing_ok=True)
        for extension_dir in reversed(created_extension_dirs):
            try:
                extension_dir.rmdir()
                extension_dir.parent.rmdir()
            except OSError:
                pass

    if succeeded and not args.diagnostics_dir:
        shutil.rmtree(temp_root, ignore_errors=True)
    if succeeded:
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())

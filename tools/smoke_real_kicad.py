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
import json
import os
import re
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


def _locate_kicad_cli(editor_executable: Path | None = None) -> str:
    """Find kicad-cli from the matching editor installation before falling back to PATH."""
    explicit_cli = os.environ.get("KUA_KICAD_CLI")
    if explicit_cli and Path(explicit_cli).is_file():
        return explicit_cli

    if editor_executable is not None:
        sibling_cli = editor_executable.parent / "kicad-cli"
        if sibling_cli.is_file():
            return str(sibling_cli)

    path_cli = shutil.which("kicad-cli")
    if path_cli:
        return path_cli

    raise RuntimeError("Could not locate kicad-cli beside the editor executable or on PATH.")


def _kicad_settings_version(executable: Path) -> str:
    """Return the matching KiCad major.minor settings directory from kicad-cli."""
    cli_executable = _locate_kicad_cli(executable)

    result = subprocess.run(
        [cli_executable, "version"],
        capture_output=True,
        text=True,
        timeout=15,
        check=False,
    )
    version_output = f"{result.stdout}\n{result.stderr}"
    match = re.search(r"\b(\d+)\.(\d+)(?:\.\d+)?\b", version_output)
    if result.returncode != 0 or not match:
        raise RuntimeError(
            f"Could not determine KiCad settings version using {cli_executable} version "
            f"(exit={result.returncode}): {version_output.strip()}"
        )
    return f"{match.group(1)}.{match.group(2)}"


def _validate_cross_probe_schematic_netlist(
    schematic_path: Path, netlist_path: Path, editor_executable: Path | None = None
) -> dict[str, object]:
    """Require the smoke net to exist in the matching KiCad schematic connectivity graph."""
    cli_executable = _locate_kicad_cli(editor_executable)

    netlist_path.parent.mkdir(parents=True, exist_ok=True)
    command = [
        cli_executable,
        "sch",
        "export",
        "netlist",
        "--format",
        "kicadsexpr",
        "--output",
        str(netlist_path),
        str(schematic_path),
    ]
    result = subprocess.run(
        command,
        capture_output=True,
        text=True,
        timeout=60,
        check=False,
    )
    if result.returncode != 0 or not netlist_path.is_file():
        raise RuntimeError(
            "Could not export the cross-probe schematic netlist "
            f"(exit={result.returncode}): {(result.stdout + chr(10) + result.stderr).strip()}"
        )

    netlist = netlist_path.read_text(encoding="utf-8", errors="replace")
    net_name = "KUA_XPROBE_NET"
    lines = netlist.splitlines()
    matching_block: str | None = None

    # KiCad's kicadsexpr exporter writes net names and node fields on separate
    # lines. Parse each balanced (net ...) block instead of assuming one-line
    # formatting, which is not part of the exporter contract.
    for index, line in enumerate(lines):
        if not line.lstrip().startswith("(net"):
            continue

        depth = 0
        block_lines: list[str] = []
        for block_index in range(index, len(lines)):
            block_line = lines[block_index]
            block_lines.append(block_line)
            depth += block_line.count("(") - block_line.count(")")
            if depth == 0:
                break

        block = "\n".join(block_lines)
        name_match = re.search(r'\(name\s+"([^"]+)"\)', block)
        if name_match and name_match.group(1) == net_name:
            matching_block = block
            break

    if matching_block is None:
        discovered_names = re.findall(r'\(name\s+"([^"]+)"\)', netlist)
        raise RuntimeError(
            f"Cross-probe schematic net {net_name!r} is absent from the native KiCad netlist; "
            f"exported names: {discovered_names}"
        )

    nodes = re.findall(
        r'\(node\s+\(ref\s+"([^"]+)"\)\s+\(pin\s+"([^"]+)"',
        matching_block,
    )
    references = sorted({reference for reference, _ in nodes})
    if len(nodes) < 2:
        raise RuntimeError(
            f"Cross-probe schematic net {net_name!r} must connect at least two symbol pins; "
            f"native netlist nodes: {nodes}"
        )

    summary = {
        "net_name": net_name,
        "node_count": len(nodes),
        "references": references,
        "nodes": nodes,
        "netlist_path": str(netlist_path),
    }
    evidence_path = netlist_path.with_name("cross-probe-netlist-preflight.log")
    evidence_path.write_text(
        f"cross-probe-schematic-net-ready|net={net_name}|nodes={len(nodes)}|"
        f"references={','.join(references)}\n",
        encoding="utf-8",
    )
    print(
        f"PASS: native KiCad schematic netlist contains {net_name} on "
        f"{len(nodes)} pins ({', '.join(references)})."
    )
    return summary


def _write_cross_probe_api_profile(
    config_home: Path, settings_version: str, editor_name: str
) -> tuple[Path, Path]:
    """Enable standalone IPC and net highlight in an isolated editor-specific profile."""
    editor_settings = {
        "eeschema": ("eeschema.json", 4),
        "pcbnew": ("pcbnew.json", 5),
    }
    try:
        settings_filename, schema_version = editor_settings[editor_name]
    except KeyError as error:
        raise ValueError(f"Unsupported cross-probe editor profile: {editor_name}") from error

    settings_dir = config_home / settings_version
    settings_dir.mkdir(parents=True, exist_ok=True)
    common_file = settings_dir / "kicad_common.json"
    common_file.write_text(
        json.dumps({"api": {"enable_server": True}, "meta": {"version": 7}}, indent=2) + "\n",
        encoding="utf-8",
    )

    editor_file = settings_dir / settings_filename
    editor_file.write_text(
        json.dumps(
            {
                "cross_probing": {"auto_highlight": True},
                "meta": {"version": schema_version},
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )

    # Enable the pinned KIAPI server's request/response log. Redirect the
    # documents tree so api.log stays inside this disposable profile.
    advanced_file = settings_dir / "kicad_advanced"
    advanced_file.write_text("EnableAPILogging=1\n", encoding="utf-8")
    return common_file, editor_file



def _run_live_schematic_netlist_probe(executable: Path, diagnostics_dir: Path) -> dict[str, object]:
    """Query Eeschema's live KIAPI netlist from a separate process and persist the result."""
    socket_directory = Path(tempfile.gettempdir()) / "kicad"
    evidence_path = diagnostics_dir / "live-schematic-netlist-probe.log"

    try:
        result = subprocess.run(
            [str(executable), str(socket_directory)],
            capture_output=True,
            text=True,
            timeout=20,
            check=False,
        )
        output = result.stdout + result.stderr
        evidence_path.write_text(
            f"live-schematic-netlist-probe|exit_code={result.returncode}|"
            f"socket_directory={socket_directory}\n{output}",
            encoding="utf-8",
        )
        print(f"LIVE KIAPI NETLIST PROBE (exit={result.returncode}):\n{output}")
        return {"exit_code": result.returncode, "evidence_path": evidence_path, "output": output}
    except Exception as error:
        output = f"live-schematic-netlist-probe|launch_error={type(error).__name__}|message={error}\n"
        evidence_path.write_text(output, encoding="utf-8")
        print(output, file=sys.stderr)
        return {"exit_code": -1, "evidence_path": evidence_path, "output": output}


def _wait_for_paired_editor_events(
    entry: dict[str, object],
    required_events: tuple[str, ...],
    timeout_seconds: float,
    phase: str,
    on_poll=None,
) -> None:
    """Wait for one editor's log events while surfacing native failures immediately."""
    deadline = time.monotonic() + timeout_seconds
    log_file = entry["log_file"]
    editor_kind = entry["editor_kind"]

    while time.monotonic() < deadline:
        if on_poll is not None:
            on_poll()
        log_text = log_file.read_text(encoding="utf-8", errors="replace") if log_file.exists() else ""
        for failure_prefix in (
            f"native-ui-failed|editor={editor_kind}|",
            f"cross-probe-failed|editor={editor_kind}|",
        ):
            failure_lines = [line for line in log_text.splitlines() if line.startswith(failure_prefix)]
            if failure_lines:
                raise RuntimeError(f"{entry['name']} reported {failure_lines[-1]}")

        missing = [event for event in required_events if event not in log_text]
        if not missing:
            return

        process = entry["process"]
        if process.poll() is not None:
            raise RuntimeError(
                f"{entry['name']} exited with code {process.returncode} before {phase} events {missing}. "
                f"Extension log: {log_text}"
            )
        time.sleep(0.25)

    log_text = log_file.read_text(encoding="utf-8", errors="replace") if log_file.exists() else ""
    missing = [event for event in required_events if event not in log_text]
    raise RuntimeError(
        f"timed out waiting for {entry['name']} {phase} events {missing}. Extension log: {log_text}"
    )


def run_editor_pair(
    install_specs: list[tuple[str, Path, Path, int, list[str], str]],
    diagnostics_dir: Path,
    timeout_seconds: float,
    shutdown_timeout_seconds: float,
    environment_overrides: dict[str, str] | None = None,
) -> None:
    """Run both editors together, staging startup before the standalone cross-probe IPC smoke."""
    entries: list[dict[str, object]] = []
    config_root = Path(tempfile.mkdtemp(prefix="kua-cross-probe-config-"))
    try:
        eeschema_arguments = install_specs[0][4]
        if not eeschema_arguments:
            raise RuntimeError("Paired cross-probe smoke requires an Eeschema schematic fixture.")
        _validate_cross_probe_schematic_netlist(
            Path(eeschema_arguments[0]),
            diagnostics_dir / "cross-probe-schematic.net",
            install_specs[0][2],
        )
        settings_version = _kicad_settings_version(install_specs[0][2])
        for index, (_, _, executable, editor_kind, arguments, label) in enumerate(install_specs):
            log_file = diagnostics_dir / f"{label}-extension.log"
            output_log = diagnostics_dir / f"{label}-process.log"
            environment = os.environ.copy()
            environment["KUA_SMOKE_LOG"] = str(log_file)
            environment["KICAD_ENABLE_WXTRACE"] = "1"
            environment["KUA_SMOKE_GRACEFUL_EXIT"] = "1"
            environment["KUA_SMOKE_PAIRED_CROSS_PROBE"] = "1"
            if environment_overrides:
                environment.update(environment_overrides)
            # CROSS_PROBE_CLIENT only works when KiCad's standalone IPC server
            # is enabled. Give each editor a private profile to avoid racing
            # over shared settings or changing the runner user's preferences.
            config_home = config_root / label
            _write_cross_probe_api_profile(config_home, settings_version, label)
            environment["KICAD_CONFIG_HOME"] = str(config_home)
            environment["KICAD_DOCUMENTS_HOME"] = str(config_home / "documents")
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

            output = output_log.open("w", encoding="utf-8")
            output.write(f"Executable: {executable}\\nArguments: {arguments}\\n")
            output.write(f"Command: {command}\\n")
            output.flush()
            try:
                process = subprocess.Popen(
                    command,
                    cwd=executable.parent,
                    env=environment,
                    stdout=output,
                    stderr=subprocess.STDOUT,
                    start_new_session=True,
                )
            except Exception:
                output.close()
                raise

            entry: dict[str, object] = {
                "name": label,
                "editor_kind": editor_kind,
                "process": process,
                "output": output,
                "log_file": log_file,
                "output_log": output_log,
                "trace_log": trace_log,
                "config_home": config_home,
            }
            entries.append(entry)

            # KiCad's first-run settings/project initialization and positional
            # OpenProjectFiles() dispatch are not safe to race across both
            # standalone editor processes. Finish the first editor's document
            # and native UI startup before launching its counterpart. Its
            # cross-probe timer keeps retrying while the peer is brought up.
            if index == 0:
                startup_events = (
                    f"initialize|editor={editor_kind}|",
                    f"window|editor={editor_kind}|",
                    f"overlay-ready|editor={editor_kind}|",
                    f"native-ui-ready|editor={editor_kind}|",
                )
                _wait_for_paired_editor_events(entry, startup_events, timeout_seconds, "document/UI startup")

                # One isolated diagnostic probe belongs between Eeschema readiness and peer startup.
                # Establish Eeschema live connectivity before the peer can send its
                # first reverse HighlightNets request. GetSchematicNetlist may rebuild
                # connectivity; this experiment tests whether doing so before
                # HandleRemoteNetHighlight changes the result.
                probe_executable = os.environ.get("KUA_LIVE_NETLIST_PROBE")
                probe_order_log = diagnostics_dir / "cross-probe-connectivity-init-order.log"
                if probe_executable:
                    print("CROSS-PROBE CONNECTIVITY PRE-PROBE: before PCB launch")
                    probe_result = _run_live_schematic_netlist_probe(Path(probe_executable), diagnostics_dir)
                    if probe_result["exit_code"] != 0 or "|present=1|" not in probe_result["output"]:
                        raise RuntimeError(
                            "The pre-peer live Eeschema netlist probe did not find KUA_XPROBE_NET: "
                            f"{probe_result['output']}"
                        )
                    probe_order_log.write_text(
                        "stage=after-eeschema-native-ui-ready-before-pcb-launch|"
                        f"exit_code={probe_result['exit_code']}|present=1\n{probe_result['output']}",
                        encoding="utf-8",
                    )
                else:
                    probe_order_log.write_text(
                        "stage=after-eeschema-native-ui-ready-before-pcb-launch|"
                        "skipped=KUA_LIVE_NETLIST_PROBE_not_set\\n",
                        encoding="utf-8",
                    )

        # Both processes are now alive and have opened their fixtures. The first
        # editor timer is retrying until the second standalone IPC peer appears.
        ready_events = {
            entry["name"]: (
                f"initialize|editor={entry['editor_kind']}|",
                f"window|editor={entry['editor_kind']}|",
                f"overlay-ready|editor={entry['editor_kind']}|",
                f"native-ui-ready|editor={entry['editor_kind']}|",
                f"cross-probe-ready|editor={entry['editor_kind']}|",
            )
            for entry in entries
        }

        for entry in entries:
            _wait_for_paired_editor_events(
                entry, ready_events[entry["name"]], timeout_seconds, "paired cross-probe"
            )

        # The extension schedules graceful close only after each editor has
        # observed the complete forward/reverse highlight and clear sequence.
        shutdown_deadline = time.monotonic() + shutdown_timeout_seconds
        while time.monotonic() < shutdown_deadline:
            if all(entry["process"].poll() is not None for entry in entries):
                break
            time.sleep(0.25)
        else:
            still_running = [
                entry["name"] for entry in entries if entry["process"].poll() is None
            ]
            raise RuntimeError(
                f"paired editors did not finish their normal KIFACE shutdown within "
                f"{shutdown_timeout_seconds:.1f}s: {still_running}"
            )

        for entry in entries:
            process = entry["process"]
            log_text = entry["log_file"].read_text(encoding="utf-8", errors="replace")
            editor_kind = entry["editor_kind"]
            shutdown_prefix = f"shutdown|editor={editor_kind}|"
            shutdown_lines = [line for line in log_text.splitlines() if line.startswith(shutdown_prefix)]
            close_record = f"graceful-windows-close-requested|editor={editor_kind}|"
            if process.returncode != 0 or close_record not in log_text or not shutdown_lines or not all(
                token in shutdown_lines[-1] for token in ("attached_stale=-1", "detached_stale=-1")
            ):
                raise RuntimeError(
                    f"{entry['name']} graceful shutdown failed: exit_code={process.returncode}; "
                    f"windows_close_record={close_record in log_text}; "
                    f"shutdown_record={shutdown_lines[-1] if shutdown_lines else '<missing>'}. "
                    f"Extension log: {log_text}"
                )

            print(
                f"PASS: {entry['name']} completed paired native highlight/clear and normal KiCad KIFACE shutdown."
            )
    finally:
        for entry in entries:
            config_home = entry.get("config_home")
            if not isinstance(config_home, Path):
                continue

            api_log = config_home / "documents" / "kicad" / settings_version / "logs" / "api.log"
            evidence = diagnostics_dir / f"{entry['name']}-api.log"
            if api_log.is_file():
                shutil.copy2(api_log, evidence)
                print(f"Captured {entry['name']} KIAPI request log: {evidence}")
            else:
                evidence.write_text(
                    f"api-log-missing|expected_path={api_log}\n",
                    encoding="utf-8",
                )

        for entry in reversed(entries):
            process = entry["process"]
            stop_process(process)
            entry["output"].close()
        shutil.rmtree(config_root, ignore_errors=True)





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
        "--paired-cross-probe", action="store_true",
        help="Launch both editors together and verify bidirectional native net highlight/clear.",
    )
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
        if args.paired_cross_probe:
            if not args.graceful_exit:
                parser.error("--paired-cross-probe requires --graceful-exit.")
            if args.sheet_path_control_fixture:
                parser.error("--paired-cross-probe uses its own schematic fixture; omit --sheet-path-control-fixture.")
            run_editor_pair(
                install_specs, temp_root, args.timeout, args.shutdown_timeout,
                environment_overrides=lifecycle_environment,
            )
            if python_dir:
                for _module, _root, _exe, _kind, _args, label in install_specs:
                    log = (temp_root / f"{label}-process.log").read_text(encoding="utf-8", errors="replace")
                    required = ["Block selection ready", "Block selection stopped"]
                    for event in required:
                        if f"[kicad-unstable-api:1] {event}" not in log:
                            raise RuntimeError(f"{label} missing Python lifecycle event {event}")
                    print(f"PASS: {label} ran the mixed C++/Python extension.")
        else:
            for module, _, executable, editor_kind, arguments, label in install_specs:
                run_editor(
                    label, editor_kind, executable, arguments,
                    temp_root / f"{label}-extension.log",
                    temp_root / f"{label}-process.log",
                    args.timeout,
                    args.graceful_exit,
                    args.shutdown_timeout,
                    environment_overrides=lifecycle_environment,
                    required_events=editor_required_events(editor_kind, cpp_wx_extension is not None),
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

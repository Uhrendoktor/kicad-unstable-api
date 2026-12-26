from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
SCRIPT = ROOT / "tools" / "smoke_real_kicad.py"
from tools import smoke_real_kicad


class RealKiCadSmokeRunnerTests(unittest.TestCase):
    def test_help_is_available_without_editor_installation(self) -> None:
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--help"],
            capture_output=True,
            text=True,
            timeout=10,
            check=False,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("--eeschema-install-dir", result.stdout)
        self.assertIn("--pcbnew-install-dir", result.stdout)
        self.assertIn("--sheet-path-control-fixture", result.stdout)
        self.assertIn("--proxy-dir", result.stdout)
        self.assertIn("--diagnostics-dir", result.stdout)
        self.assertIn("--paired-cross-probe", result.stdout)

    def test_upstream_sheet_path_control_fixture_stages_all_sibling_documents(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            destination = root / "control"
            source.mkdir()
            filenames = (
                "issue10926_1.kicad_sch",
                "issue10926_1_subsheet_1.kicad_sch",
                "issue10926_1_subsheet_1_1.kicad_sch",
            )
            for index, filename in enumerate(filenames):
                (source / filename).write_text(f"fixture-{index}", encoding="utf-8")

            staged_root = smoke_real_kicad.stage_sheet_path_control_fixture(
                source / filenames[0], destination
            )

            self.assertEqual(staged_root, destination / filenames[0])
            self.assertEqual(
                [(destination / filename).read_text(encoding="utf-8") for filename in filenames],
                ["fixture-0", "fixture-1", "fixture-2"],
            )

    def test_upstream_sheet_path_control_fixture_rejects_missing_nested_sibling(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            destination = root / "control"
            source.mkdir()
            (source / "issue10926_1.kicad_sch").write_text("root", encoding="utf-8")
            (source / "issue10926_1_subsheet_1.kicad_sch").write_text("child", encoding="utf-8")

            with self.assertRaisesRegex(RuntimeError, "Missing sibling file.*issue10926_1_subsheet_1_1"):
                smoke_real_kicad.stage_sheet_path_control_fixture(
                    source / "issue10926_1.kicad_sch", destination
                )

    def test_sheet_path_control_returns_after_required_hierarchy_evidence(self) -> None:
        class FakeProcess:
            pid = 12345

            def __init__(self) -> None:
                self.returncode: int | None = None
                self.wait_called = False

            def poll(self) -> int | None:
                return self.returncode

            def wait(self, timeout: float | None = None) -> int:
                self.wait_called = True
                self.returncode = -15
                return self.returncode

        fake_process = FakeProcess()

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            log_file = root / "extension.log"
            output_log = root / "process.log"
            executable = root / "eeschema"

            def start_process(*args, **kwargs):
                Path(kwargs["env"]["KUA_SMOKE_LOG"]).write_text(
                    "initialize|editor=1|\n"
                    "sheet-path-control-ready|editor=1|path_count=7|shared_child_paths=2|nested_child_paths=4\n",
                    encoding="utf-8",
                )
                return fake_process

            with (
                mock.patch.object(smoke_real_kicad.subprocess, "Popen", side_effect=start_process),
                mock.patch.object(smoke_real_kicad.shutil, "which", return_value=None),
                mock.patch.object(smoke_real_kicad.os, "killpg", create=True),
            ):
                smoke_real_kicad.run_editor(
                    "Eeschema sheet path control",
                    1,
                    executable,
                    ["/workspace/issue10926_1.kicad_sch"],
                    log_file,
                    output_log,
                    timeout_seconds=120,
                    required_events=(
                        "initialize|editor=1|",
                        "sheet-path-control-ready|editor=1|",
                    ),
                )

            self.assertTrue(fake_process.wait_called)
            self.assertEqual(fake_process.returncode, -15)

    def test_native_ui_failure_record_stops_editor_wait_immediately(self) -> None:
        class FakeProcess:
            pid = 12345

            def __init__(self) -> None:
                self.returncode: int | None = None
                self.wait_called = False

            def poll(self) -> int | None:
                return self.returncode

            def wait(self, timeout: float | None = None) -> int:
                self.wait_called = True
                self.returncode = -15
                return self.returncode

        fake_process = FakeProcess()
        launched_commands: list[list[str]] = []

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            log_file = root / "extension.log"
            output_log = root / "process.log"
            executable = root / "eeschema"

            def start_process(*args, **kwargs):
                launched_commands.append(list(args[0]))
                Path(kwargs["env"]["KUA_SMOKE_LOG"]).write_text(
                    "initialize|editor=1|\n"
                    "window|editor=1|\n"
                    "overlay-ready|editor=1|\n"
                    "native-ui-failed|editor=1|modal_dialog=0|watchdog=1\n",
                    encoding="utf-8",
                )
                return fake_process

            with (
                mock.patch.object(smoke_real_kicad.subprocess, "Popen", side_effect=start_process),
                mock.patch.object(smoke_real_kicad.shutil, "which", return_value=None),
                mock.patch.object(smoke_real_kicad.os, "killpg", create=True),
            ):
                with self.assertRaisesRegex(
                    RuntimeError, r"reported native UI failure: native-ui-failed\|editor=1"
                ):
                    smoke_real_kicad.run_editor(
                        "Eeschema",
                        1,
                        executable,
                        [
                            "/workspace/tests/fixtures/modal_properties_smoke.kicad_sch",
                            "/workspace/tests/fixtures/modal_properties_smoke.kicad_pcb",
                        ],
                        log_file,
                        output_log,
                        timeout_seconds=120,
                    )

            self.assertTrue(fake_process.wait_called)
            self.assertEqual(fake_process.returncode, -15)
            self.assertEqual(
                launched_commands,
                [[
                    str(executable),
                    "/workspace/tests/fixtures/modal_properties_smoke.kicad_sch",
                    "/workspace/tests/fixtures/modal_properties_smoke.kicad_pcb",
                ]],
            )


    def test_settings_version_uses_kicad_cli_version(self) -> None:
        version_result = mock.Mock(returncode=0, stdout="10.99.0\\n", stderr="")
        with (
            mock.patch.object(smoke_real_kicad.shutil, "which", return_value="/usr/bin/kicad-cli"),
            mock.patch.object(smoke_real_kicad.subprocess, "run", return_value=version_result) as run_command,
        ):
            self.assertEqual(smoke_real_kicad._kicad_settings_version(Path("/usr/bin/eeschema")), "10.99")

        run_command.assert_called_once_with(
            ["/usr/bin/kicad-cli", "version"],
            capture_output=True,
            text=True,
            timeout=15,
            check=False,
        )

    def test_live_netlist_probe_runs_separately_and_persists_diagnostics(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            executable = root / "kua_live_schematic_netlist_probe"
            executable.touch()
            diagnostics = root / "diagnostics"
            diagnostics.mkdir()
            result = mock.Mock(
                returncode=10,
                stdout="live-api-netlist-probe|present=0|nets=24|query_may_rebuild_connectivity=1\n",
                stderr="",
            )

            with mock.patch.object(smoke_real_kicad.subprocess, "run", return_value=result) as run_probe:
                probe = smoke_real_kicad._run_live_schematic_netlist_probe(executable, diagnostics)

            self.assertEqual(probe["exit_code"], 10)
            evidence = Path(probe["evidence_path"]).read_text(encoding="utf-8")
            self.assertIn("exit_code=10", evidence)
            self.assertIn("live-api-netlist-probe|present=0|nets=24", evidence)
            self.assertIn("query_may_rebuild_connectivity=1", evidence)
            run_probe.assert_called_once_with(
                [str(executable), str(Path(tempfile.gettempdir()) / "kicad")],
                capture_output=True,
                text=True,
                timeout=20,
                check=False,
            )

    def test_live_netlist_probe_records_launch_failure_without_throwing(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            executable = root / "missing-probe"
            diagnostics = root / "diagnostics"
            diagnostics.mkdir()

            with mock.patch.object(
                smoke_real_kicad.subprocess, "run", side_effect=FileNotFoundError("probe executable missing")
            ):
                result = smoke_real_kicad._run_live_schematic_netlist_probe(executable, diagnostics)

            self.assertEqual(result["exit_code"], -1)
            evidence = Path(result["evidence_path"]).read_text(encoding="utf-8")
            self.assertIn("launch_error=FileNotFoundError", evidence)
            self.assertIn("probe executable missing", evidence)

    def test_cross_probe_profile_enables_native_api_logging_in_its_private_profile(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            config_home = Path(temporary) / "eeschema"
            common_file, editor_file = smoke_real_kicad._write_cross_probe_api_profile(
                config_home, "10.99", "eeschema"
            )
            settings_dir = config_home / "10.99"
            advanced_file = settings_dir / "kicad_advanced"

            self.assertTrue(json.loads(common_file.read_text(encoding="utf-8"))["api"]["enable_server"])
            self.assertTrue(json.loads(editor_file.read_text(encoding="utf-8"))["cross_probing"]["auto_highlight"])
            self.assertEqual(advanced_file.read_text(encoding="utf-8"), "EnableAPILogging=1\n")

    def test_cross_probe_netlist_preflight_uses_matching_editor_sibling_cli(self) -> None:
        netlist = (
            '(export\n'
            '  (nets\n'
            '    (net (code "1") (name "KUA_XPROBE_NET")\n'
            '      (node (ref "U1") (pin "3") (pintype "power_in"))\n'
            '      (node (ref "U2") (pin "3") (pintype "power_in")))\n'
            '  )\n'
            ')\n'
        )
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            bin_dir = root / "kicad-nightly" / "bin"
            bin_dir.mkdir(parents=True)
            editor = bin_dir / "eeschema"
            editor.touch()
            cli = bin_dir / "kicad-cli"
            cli.touch()
            schematic = root / "fixture.kicad_sch"
            schematic.write_text("(kicad_sch)", encoding="utf-8")
            output = root / "cross-probe.net"

            def export_netlist(command, **kwargs):
                self.assertEqual(command[0], str(cli))
                output.write_text(netlist, encoding="utf-8")
                return mock.Mock(returncode=0, stdout="", stderr="")

            with (
                mock.patch.object(smoke_real_kicad.shutil, "which", return_value=None),
                mock.patch.object(smoke_real_kicad.subprocess, "run", side_effect=export_netlist),
            ):
                result = smoke_real_kicad._validate_cross_probe_schematic_netlist(schematic, output, editor)

            self.assertEqual(result["node_count"], 2)

    def test_kicad_cli_prefers_the_matching_editor_installation(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            bin_dir = Path(temporary) / "kicad-nightly" / "bin"
            bin_dir.mkdir(parents=True)
            editor = bin_dir / "eeschema"
            editor.touch()
            cli = bin_dir / "kicad-cli"
            cli.touch()
            with mock.patch.object(smoke_real_kicad.shutil, "which", return_value="/usr/bin/kicad-cli"):
                self.assertEqual(smoke_real_kicad._locate_kicad_cli(editor), str(cli))

    def test_cross_probe_netlist_preflight_requires_two_pins_on_global_net(self) -> None:
        netlist = """(export
  (nets
    (net
      (code "1")
      (name "KUA_XPROBE_NET")
      (node
        (ref "U1")
        (pin "3")
        (pintype "power_in"))
      (node
        (ref "U2")
        (pin "3")
        (pintype "power_in")))
  )
)
"""
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            schematic = root / "fixture.kicad_sch"
            schematic.write_text("(kicad_sch)", encoding="utf-8")
            output = root / "cross-probe.net"

            def export_netlist(command, **kwargs):
                self.assertEqual(command[1:5], ["sch", "export", "netlist", "--format"])
                self.assertIn("kicadsexpr", command)
                self.assertIn(str(schematic), command)
                output.write_text(netlist, encoding="utf-8")
                return mock.Mock(returncode=0, stdout="", stderr="")

            with (
                mock.patch.object(smoke_real_kicad.shutil, "which", return_value="/usr/bin/kicad-cli"),
                mock.patch.object(smoke_real_kicad.subprocess, "run", side_effect=export_netlist),
            ):
                result = smoke_real_kicad._validate_cross_probe_schematic_netlist(schematic, output)

            self.assertEqual(result["net_name"], "KUA_XPROBE_NET")
            self.assertEqual(result["node_count"], 2)
            self.assertEqual(result["references"], ["U1", "U2"])
            self.assertTrue((root / "cross-probe-netlist-preflight.log").is_file())

    def test_cross_probe_netlist_preflight_rejects_root_local_label_name(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            schematic = root / "fixture.kicad_sch"
            schematic.write_text("(kicad_sch)", encoding="utf-8")
            output = root / "cross-probe.net"

            def export_netlist(command, **kwargs):
                output.write_text(
                    '(export\n  (nets\n'
                    '    (net (code "1") (name "/KUA_XPROBE_NET")\n'
                    '      (node (ref "U1") (pin "3") (pintype "power_in")))\n'
                    '  )\n)\n',
                    encoding="utf-8",
                )
                return mock.Mock(returncode=0, stdout="", stderr="")

            with (
                mock.patch.object(smoke_real_kicad.shutil, "which", return_value="/usr/bin/kicad-cli"),
                mock.patch.object(smoke_real_kicad.subprocess, "run", side_effect=export_netlist),
            ):
                with self.assertRaisesRegex(RuntimeError, "is absent from the native KiCad netlist"):
                    smoke_real_kicad._validate_cross_probe_schematic_netlist(schematic, output)

    def test_cross_probe_fixture_uses_global_label_and_two_connected_symbol_pins(self) -> None:
        schematic = (ROOT / "tests" / "fixtures" / "cross_probe_smoke.kicad_sch").read_text(
            encoding="utf-8"
        )
        self.assertIn('(global_label "KUA_XPROBE_NET"', schematic)
        self.assertNotIn('(label "KUA_XPROBE_NET"', schematic)
        self.assertIn("(xy 121.92 71.12) (xy 121.92 74.93)", schematic)
        self.assertIn("(xy 121.92 74.93) (xy 170.18 74.93)", schematic)

    def test_paired_runner_starts_pcbnew_after_eeschema_native_ui_ready(self) -> None:
        class FakeProcess:
            pid = 12345
            returncode = 0

            def poll(self) -> int:
                return self.returncode

        launched: list[str] = []
        launch_order: list[str] = []
        config_homes: list[Path] = []
        first_log: Path | None = None

        def start_process(command, **kwargs):
            nonlocal first_log
            executable = Path(command[0])
            editor = executable.name
            log_file = Path(kwargs["env"]["KUA_SMOKE_LOG"])
            config_home = Path(kwargs["env"]["KICAD_CONFIG_HOME"])
            self.assertEqual(Path(kwargs["env"]["KICAD_DOCUMENTS_HOME"]), config_home / "documents")
            settings_dir = config_home / "10.99"
            common_settings = json.loads((settings_dir / "kicad_common.json").read_text(encoding="utf-8"))
            self.assertTrue(common_settings["api"]["enable_server"])
            self.assertEqual(common_settings["meta"]["version"], 7)
            self.assertEqual(
                (settings_dir / "kicad_advanced").read_text(encoding="utf-8"), "EnableAPILogging=1\n"
            )

            editor_settings_file = settings_dir / f"{config_home.name}.json"
            editor_settings = json.loads(editor_settings_file.read_text(encoding="utf-8"))
            self.assertTrue(editor_settings["cross_probing"]["auto_highlight"])
            expected_schema = 4 if config_home.name == "eeschema" else 5
            self.assertEqual(editor_settings["meta"]["version"], expected_schema)
            config_homes.append(config_home)
            launched.append(editor)
            launch_order.append(f"launch:{editor}")

            if editor == "eeschema":
                first_log = log_file
                log_file.write_text(
                    "initialize|editor=1|\n"
                    "window|editor=1|\n"
                    "overlay-ready|editor=1|\n"
                    "native-ui-ready|editor=1|\n",
                    encoding="utf-8",
                )
            else:
                self.assertEqual(editor, "pcbnew")
                self.assertIsNotNone(first_log)
                assert first_log is not None
                self.assertIn("native-ui-ready|editor=1|", first_log.read_text(encoding="utf-8"))
                log_file.write_text(
                    "initialize|editor=2|\n"
                    "window|editor=2|\n"
                    "overlay-ready|editor=2|\n"
                    "native-ui-ready|editor=2|\n"
                    "cross-probe-ready|editor=2|\n"
                    "graceful-windows-close-requested|editor=2|\n"
                    "shutdown|editor=2|attached_stale=-1|detached_stale=-1\n",
                    encoding="utf-8",
                )
                assert first_log is not None
                with first_log.open("a", encoding="utf-8") as output:
                    output.write(
                        "cross-probe-ready|editor=1|\n"
                        "graceful-windows-close-requested|editor=1|\n"
                        "shutdown|editor=1|attached_stale=-1|detached_stale=-1\n"
                    )

            return FakeProcess()

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            specs = [
                ("_eeschema", root, root / "eeschema", 1, ["/workspace/fixture.kicad_sch"], "eeschema"),
                ("_pcbnew", root, root / "pcbnew", 2, ["/workspace/fixture.kicad_pcb"], "pcbnew"),
            ]

            with (
                mock.patch.object(smoke_real_kicad.subprocess, "Popen", side_effect=start_process),
                mock.patch.object(smoke_real_kicad.subprocess, "run") as run_command,
                mock.patch.object(smoke_real_kicad, "_validate_cross_probe_schematic_netlist", return_value={"node_count": 2}) as validate_netlist,
                mock.patch.object(smoke_real_kicad, "_kicad_settings_version", return_value="10.99"),
                mock.patch.object(smoke_real_kicad.shutil, "which", return_value=None),
                mock.patch.object(
                    smoke_real_kicad,
                    "_run_live_schematic_netlist_probe",
                    side_effect=lambda executable, diagnostics: (
                        launch_order.append("probe:live-netlist"),
                        {
                            "exit_code": 0,
                            "output": "live-api-netlist-probe|net=KUA_XPROBE_NET|present=1|sheets=1\\n",
                            "evidence_path": diagnostics / "live-schematic-netlist-probe.log",
                        },
                    )[1],
                ) as live_probe,
                mock.patch.dict(
                    smoke_real_kicad.os.environ,
                    {"KUA_LIVE_NETLIST_PROBE": "/tmp/kua_live_schematic_netlist_probe"},
                    clear=False,
                ),
            ):
                smoke_real_kicad.run_editor_pair(
                    specs, root, timeout_seconds=1.0, shutdown_timeout_seconds=1.0
                )
                run_command.assert_not_called()
                live_probe.assert_called_once_with(
                    Path("/tmp/kua_live_schematic_netlist_probe"), root
                )
                self.assertEqual(
                    launch_order, ["launch:eeschema", "probe:live-netlist", "launch:pcbnew"]
                )
                order_log = (root / "cross-probe-connectivity-init-order.log").read_text(encoding="utf-8")
                self.assertIn("stage=after-eeschema-native-ui-ready-before-pcb-launch|exit_code=0", order_log)
                self.assertIn("live-api-netlist-probe|net=KUA_XPROBE_NET|present=1", order_log)
                validate_netlist.assert_called_once_with(
                    Path("/workspace/fixture.kicad_sch"),
                    root / "cross-probe-schematic.net",
                    root / "eeschema",
                )

        self.assertEqual(launched, ["eeschema", "pcbnew"])
        self.assertEqual(len(config_homes), 2)
        self.assertNotEqual(config_homes[0], config_homes[1])
        self.assertTrue(all(not home.exists() for home in config_homes))

    def test_exact_source_workflow_runs_paired_cross_probe_smoke(self) -> None:
        workflow = (ROOT / ".github" / "workflows" / "native-loader.yml").read_text(encoding="utf-8")
        smoke_step = workflow.split(
            "name: Run paired Eeschema and PCB Editor cross-probe highlight/clear", 1
        )[1].split(
            "name: Validate paired cross-probe and live connectivity diagnostics", 1
        )[0]
        self.assertIn("--paired-cross-probe", smoke_step)
        self.assertIn("--graceful-exit", smoke_step)

if __name__ == "__main__":
    unittest.main()

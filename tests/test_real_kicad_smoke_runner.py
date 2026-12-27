from __future__ import annotations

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
        self.assertIn("--cpp-wx-example-extension", result.stdout)
        self.assertIn("--cpp-selection-subscription-example-extension", result.stdout)
        self.assertIn("--paired-cross-probe", result.stdout)



    def test_paired_cross_probe_profile_isolated_and_enables_native_api(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            config_home = Path(temporary) / "eeschema"
            common, editor = smoke_real_kicad._write_cross_probe_api_profile(
                config_home, "9.0", "eeschema"
            )

            common_data = __import__("json").loads(common.read_text(encoding="utf-8"))
            editor_data = __import__("json").loads(editor.read_text(encoding="utf-8"))
            self.assertTrue(common_data["api"]["enable_server"])
            self.assertTrue(editor_data["cross_probing"]["auto_highlight"])
            self.assertEqual(editor_data["meta"]["version"], 4)
            self.assertTrue((config_home / "9.0" / "kicad_advanced").is_file())
            self.assertEqual(
                (config_home / "9.0" / "kicad_advanced").read_text(encoding="utf-8"),
                "EnableAPILogging=1\n",
            )

    def test_cross_probe_schematic_preflight_requires_two_connected_pins(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            schematic = root / "cross_probe.kicad_sch"
            schematic.write_text("(kicad_sch)\n", encoding="utf-8")
            output = root / "netlist.net"
            netlist = """(export
  (nets
    (net
      (name "KUA_XPROBE_NET")
      (node (ref "J1") (pin "1"))
      (node (ref "J2") (pin "1"))
    )
  )
)
"""
            def fake_run(command, **_kwargs):
                output.write_text(netlist, encoding="utf-8")
                return subprocess.CompletedProcess(command, 0, "ok", "")

            with mock.patch.object(smoke_real_kicad, "_locate_kicad_cli", return_value="kicad-cli"), \
                 mock.patch.object(smoke_real_kicad.subprocess, "run", side_effect=fake_run):
                result = smoke_real_kicad._validate_cross_probe_schematic_netlist(
                    schematic, output
                )

            self.assertEqual(result["net_name"], "KUA_XPROBE_NET")
            self.assertEqual(result["node_count"], 2)
            evidence = output.with_name("cross-probe-netlist-preflight.log").read_text(
                encoding="utf-8"
            )
            self.assertIn("net=KUA_XPROBE_NET|nodes=2", evidence)

    def test_cross_probe_schematic_preflight_rejects_disconnected_net(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            schematic = root / "cross_probe.kicad_sch"
            schematic.write_text("(kicad_sch)\n", encoding="utf-8")
            output = root / "netlist.net"
            output.write_text(
                '(export (nets (net (name "KUA_XPROBE_NET") (node (ref "J1") (pin "1")))))\n',
                encoding="utf-8",
            )
            with mock.patch.object(smoke_real_kicad, "_locate_kicad_cli", return_value="kicad-cli"), \
                 mock.patch.object(
                     smoke_real_kicad.subprocess, "run",
                     return_value=subprocess.CompletedProcess(["kicad-cli"], 0, "", ""),
                 ):
                with self.assertRaisesRegex(RuntimeError, "at least two symbol pins"):
                    smoke_real_kicad._validate_cross_probe_schematic_netlist(
                        schematic, output
                    )

    def test_cpp_wx_lifecycle_requires_fallback_probe_before_both_editor_closes(self) -> None:
        for editor_kind in (1, 2):
            events = smoke_real_kicad.editor_required_events(editor_kind, cpp_wx_lifecycle_enabled=True)
            self.assertIsNotNone(events)
            self.assertEqual(
                events,
                (
                    f"initialize|editor={editor_kind}|",
                    f"window|editor={editor_kind}|",
                    f"overlay-ready|editor={editor_kind}|",
                    f"native-ui-ready|editor={editor_kind}|",
                    f"cpp-wx-shutdown-fallback-probe|editor={editor_kind}|",
                ),
            )

        self.assertIsNone(smoke_real_kicad.editor_required_events(1, cpp_wx_lifecycle_enabled=False))

    def test_cpp_wx_example_extension_is_staged_with_manifest_filename(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "build" / "kua_cpp_wxwidgets_example.so"
            source.parent.mkdir()
            source.write_bytes(b"test-module")
            destination_dir = root / "install" / "kicad-unstable-api" / "extensions"

            staged = smoke_real_kicad.stage_cpp_wx_example_extension(source, destination_dir)

            self.assertEqual(staged.name, "kua_cpp_wxwidgets_example.so")
            self.assertEqual(staged.read_bytes(), b"test-module")

    def test_cpp_wx_example_staging_refuses_wrong_module_name(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "not-the-manifest-module.so"
            source.write_bytes(b"test-module")
            with self.assertRaisesRegex(RuntimeError, "Expected a built kua_cpp_wxwidgets_example.so"):
                smoke_real_kicad.stage_cpp_wx_example_extension(source, root / "extensions")

    def test_cpp_wx_example_staging_refuses_to_overwrite_an_existing_module(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "kua_cpp_wxwidgets_example.so"
            source.write_bytes(b"new")
            destination_dir = root / "extensions"
            destination_dir.mkdir()
            existing = destination_dir / source.name
            existing.write_bytes(b"existing")
            with self.assertRaisesRegex(RuntimeError, "Refusing to overwrite"):
                smoke_real_kicad.stage_cpp_wx_example_extension(source, destination_dir)
            self.assertEqual(existing.read_bytes(), b"existing")

    def test_cpp_selection_subscription_extension_is_staged_with_manifest_filename(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "build" / "kua_cpp_selection_subscription_example.so"
            source.parent.mkdir()
            source.write_bytes(b"test-module")
            destination_dir = root / "install" / "kicad-unstable-api" / "extensions"

            staged = smoke_real_kicad.stage_cpp_selection_subscription_extension(source, destination_dir)

            self.assertEqual(staged.name, "kua_cpp_selection_subscription_example.so")
            self.assertEqual(staged.read_bytes(), b"test-module")

    def test_cpp_selection_subscription_staging_refuses_wrong_module_name(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "wrong-module.so"
            source.write_bytes(b"test-module")
            with self.assertRaisesRegex(RuntimeError, "Expected a built kua_cpp_selection_subscription_example.so"):
                smoke_real_kicad.stage_cpp_selection_subscription_extension(source, root / "extensions")

    def test_cpp_selection_subscription_staging_refuses_to_overwrite(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "kua_cpp_selection_subscription_example.so"
            source.write_bytes(b"new")
            destination_dir = root / "extensions"
            destination_dir.mkdir()
            existing = destination_dir / source.name
            existing.write_bytes(b"existing")
            with self.assertRaisesRegex(RuntimeError, "Refusing to overwrite"):
                smoke_real_kicad.stage_cpp_selection_subscription_extension(source, destination_dir)
            self.assertEqual(existing.read_bytes(), b"existing")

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


if __name__ == "__main__":
    unittest.main()

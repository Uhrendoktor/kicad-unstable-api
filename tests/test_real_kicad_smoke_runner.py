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
        self.assertIn("--proxy-dir", result.stdout)
        self.assertIn("--diagnostics-dir", result.stdout)
        self.assertIn("--paired-cross-probe", result.stdout)

    def test_paired_runner_starts_pcbnew_after_eeschema_native_ui_ready(self) -> None:
        class FakeProcess:
            pid = 12345
            returncode = 0

            def poll(self) -> int:
                return self.returncode

        launched: list[str] = []
        config_homes: list[Path] = []
        first_log: Path | None = None

        def start_process(command, **kwargs):
            nonlocal first_log
            executable = Path(command[0])
            editor = executable.name
            log_file = Path(kwargs["env"]["KUA_SMOKE_LOG"])
            config_home = Path(kwargs["env"]["KICAD_CONFIG_HOME"])
            settings_dir = config_home / "10.99"
            common_settings = json.loads((settings_dir / "kicad_common.json").read_text(encoding="utf-8"))
            self.assertTrue(common_settings["api"]["enable_server"])
            self.assertEqual(common_settings["meta"]["version"], 7)

            editor_settings_file = settings_dir / f"{config_home.name}.json"
            editor_settings = json.loads(editor_settings_file.read_text(encoding="utf-8"))
            self.assertTrue(editor_settings["cross_probing"]["auto_highlight"])
            expected_schema = 4 if config_home.name == "eeschema" else 5
            self.assertEqual(editor_settings["meta"]["version"], expected_schema)
            config_homes.append(config_home)
            launched.append(editor)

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
                mock.patch.object(smoke_real_kicad, "_kicad_settings_version", return_value="10.99"),
                mock.patch.object(smoke_real_kicad.shutil, "which", return_value=None),
                mock.patch.dict(smoke_real_kicad.os.environ, {}, clear=False),
            ):
                smoke_real_kicad.run_editor_pair(
                    specs, root, timeout_seconds=1.0, shutdown_timeout_seconds=1.0
                )
                run_command.assert_not_called()

        self.assertEqual(launched, ["eeschema", "pcbnew"])
        self.assertEqual(len(config_homes), 2)
        self.assertNotEqual(config_homes[0], config_homes[1])
        self.assertTrue(all(not home.exists() for home in config_homes))

    def test_exact_source_workflow_runs_paired_cross_probe_smoke(self) -> None:
        workflow = (ROOT / ".github" / "workflows" / "native-loader.yml").read_text(encoding="utf-8")
        smoke_step = workflow.split(
            "name: Run real Eeschema and PCB Editor GAL smoke with graceful KIFACE shutdown", 1
        )[1].split(
            "name: Validate native editor diagnostics and graceful KIFACE shutdown", 1
        )[0]
        self.assertIn("--paired-cross-probe", smoke_step)
        self.assertIn("--graceful-exit", smoke_step)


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

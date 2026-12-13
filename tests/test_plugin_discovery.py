from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

from kicad_unstable_api._plugin_process import (
    _linux_kicad_pids,
    _macos_kicad_pids,
    _windows_kicad_pids,
    discover_kicad_host,
)
from kicad_unstable_api._plugin_types import PluginInstallError


class KiCadHostDiscoveryTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_requires_kicad_ipc_launch_environment(self) -> None:
        with (
            mock.patch.dict(os.environ, {"KICAD_API_SOCKET": ""}),
            self.assertRaisesRegex(PluginInstallError, "KICAD_API_SOCKET"),
        ):
            discover_kicad_host()

    def test_discovers_launching_install_and_other_processes_from_same_install(self) -> None:
        suffix = ".dll" if os.name == "nt" else ".kiface"
        if os.name == "nt":
            executable_dir = self.root / "KiCad" / "bin"
            other_executable_dir = self.root / "OtherKiCad" / "bin"
            names = ("pcbnew.exe", "eeschema.exe", "pcbnew.exe")
        elif sys.platform == "darwin":
            executable_dir = self.root / "KiCad.app" / "Contents" / "MacOS"
            other_executable_dir = self.root / "OtherKiCad.app" / "Contents" / "MacOS"
            names = ("pcbnew", "eeschema", "pcbnew")
        else:
            executable_dir = self.root / "KiCad" / "bin"
            other_executable_dir = self.root / "OtherKiCad" / "bin"
            names = ("pcbnew", "eeschema", "pcbnew")

        if sys.platform == "darwin":
            install_dir = executable_dir.parent / "PlugIns"
            other_install_dir = other_executable_dir.parent / "PlugIns"
        else:
            install_dir = executable_dir
            other_install_dir = other_executable_dir

        install_dir.mkdir(parents=True)
        other_install_dir.mkdir(parents=True)
        for directory in (install_dir, other_install_dir):
            for module in ("_eeschema", "_pcbnew"):
                (directory / f"{module}{suffix}").write_bytes(b"KIFACE")

        executable_paths = {
            100: executable_dir / names[0],
            101: executable_dir / names[1],
            200: other_executable_dir / names[2],
        }
        from kicad_unstable_api import _plugin_process

        with (
            mock.patch.dict(os.environ, {"KICAD_API_SOCKET": "api.sock"}),
            mock.patch.object(os, "getppid", return_value=100),
            mock.patch.object(
                _plugin_process,
                "_enumerate_kicad_pids",
                return_value=(100, 101, 200),
            ),
            mock.patch.object(
                _plugin_process,
                "_process_executable",
                side_effect=lambda pid: executable_paths[pid],
            ),
        ):
            found_dir, hosts = discover_kicad_host()

        self.assertEqual(found_dir, install_dir.resolve())
        self.assertEqual(hosts.pids, (100, 101))
        self.assertEqual(hosts.expected_by_pid[100], executable_paths[100].resolve())
        self.assertEqual(hosts.expected_by_pid[101], executable_paths[101].resolve())

    def test_linux_process_parser_filters_unrelated_processes(self) -> None:
        proc_root = self.root / "proc"
        for pid, name in (
            (100, "kicad"),
            (101, "python"),
            (200, "pcbnew"),
            (300, "eeschema-nightl"),
        ):
            entry = proc_root / str(pid)
            entry.mkdir(parents=True)
            (entry / "comm").write_text(name, encoding="utf-8")
        self.assertEqual(_linux_kicad_pids(proc_root), (100, 200, 300))

    def test_macos_process_parser_filters_unrelated_processes(self) -> None:
        output = (
            " 100 /Applications/KiCad.app/Contents/MacOS/pcbnew\n"
            " 101 Python\n"
            " 200 eeschema\n"
        )
        with mock.patch(
            "kicad_unstable_api._plugin_process.subprocess.run",
            return_value=SimpleNamespace(returncode=0, stdout=output),
        ):
            self.assertEqual(_macos_kicad_pids(), (100, 200))

    def test_windows_process_parser_filters_unrelated_processes(self) -> None:
        output = (
            '"kicad.exe","100","Console","1","1 K"\n'
            '"python.exe","101","Console","1","2 K"\n'
            '"pcbnew.exe","200","Console","1","3 K"\n'
        )
        with mock.patch(
            "kicad_unstable_api._plugin_process.subprocess.run",
            return_value=SimpleNamespace(returncode=0, stdout=output),
        ):
            self.assertEqual(_windows_kicad_pids(), (100, 200))


if __name__ == "__main__":
    unittest.main()

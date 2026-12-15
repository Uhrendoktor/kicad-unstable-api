from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

import psutil

from kicad_unstable_api import _plugin_process
from kicad_unstable_api._plugin_process import (
    HostProcessSet,
    _enumerate_kicad_pids,
    _host_is_alive,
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
        if sys.platform == "darwin":
            executable_dir = self.root / "KiCad.app" / "Contents" / "MacOS"
            other_executable_dir = self.root / "OtherKiCad.app" / "Contents" / "MacOS"
            install_dir = executable_dir.parent / "PlugIns"
            other_install_dir = other_executable_dir.parent / "PlugIns"
            names = ("pcbnew", "eeschema", "pcbnew")
        else:
            executable_dir = self.root / "KiCad" / "bin"
            other_executable_dir = self.root / "OtherKiCad" / "bin"
            install_dir = executable_dir
            other_install_dir = other_executable_dir
            names = (
                ("pcbnew.exe", "eeschema.exe", "pcbnew.exe")
                if os.name == "nt"
                else ("pcbnew", "eeschema", "pcbnew")
            )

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

        def snapshot(pid: int):
            return SimpleNamespace(), executable_paths[pid], float(pid)

        with (
            mock.patch.dict(os.environ, {"KICAD_API_SOCKET": "api.sock"}),
            mock.patch.object(os, "getppid", return_value=100),
            mock.patch.object(_plugin_process, "_enumerate_kicad_pids", return_value=(100, 101, 200)),
            mock.patch.object(_plugin_process, "_process_snapshot", side_effect=snapshot),
        ):
            found_dir, hosts = discover_kicad_host()

        self.assertEqual(found_dir, install_dir.resolve())
        self.assertEqual(hosts.pids, (100, 101))
        self.assertEqual(hosts.expected_by_pid[100], executable_paths[100].resolve())
        self.assertEqual(hosts.expected_by_pid[101], executable_paths[101].resolve())
        self.assertEqual(hosts.start_times_by_pid, {100: 100.0, 101: 101.0})

    def test_psutil_inventory_filters_kicad_and_truncated_linux_names(self) -> None:
        processes = [
            SimpleNamespace(info={"pid": 100, "name": "kicad"}),
            SimpleNamespace(info={"pid": 101, "name": "python"}),
            SimpleNamespace(info={"pid": 200, "name": "pcbnew"}),
            SimpleNamespace(info={"pid": 300, "name": "eeschema-nightl"}),
        ]
        with mock.patch.object(psutil, "process_iter", return_value=processes):
            self.assertEqual(_enumerate_kicad_pids(), (100, 200, 300))

    def test_recorded_process_start_time_rejects_a_reused_pid(self) -> None:
        hosts = HostProcessSet((123,), process_start_times=((123, 10.0),))
        process = SimpleNamespace(create_time=lambda: 11.0)
        with mock.patch.object(psutil, "Process", return_value=process):
            self.assertFalse(_host_is_alive(hosts, 123))

    def test_worker_payload_requires_a_start_time_for_every_host(self) -> None:
        with self.assertRaisesRegex(PluginInstallError, "start time"):
            HostProcessSet.from_payload({
                "host_pids": [123],
                "expected_executables": {},
                "process_start_times": {},
            })


if __name__ == "__main__":
    unittest.main()

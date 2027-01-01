from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from kicad_unstable_api import modloader


class ModloaderTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.install_dir = self.root / "kicad" / "PlugIns"
        self.proxy_dir = self.root / "proxy"
        self.install_dir.mkdir(parents=True)
        self.proxy_dir.mkdir()
        for name in ("_eeschema", "_pcbnew"):
            (self.install_dir / f"{name}.kiface").write_bytes(f"original:{name}".encode())
            (self.proxy_dir / f"{name}.kiface").write_bytes(f"proxy:{name}".encode())

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_install_preserves_and_replaces_both_modules(self) -> None:
        result = modloader.install(self.install_dir, self.proxy_dir)
        self.assertEqual(result["state"], "installed")
        for name in ("_eeschema", "_pcbnew"):
            self.assertEqual((self.install_dir / f"{name}.kiface").read_bytes(), f"proxy:{name}".encode())
            self.assertEqual((self.install_dir / f"{name}.original.kiface").read_bytes(), f"original:{name}".encode())

    def test_uninstall_restores_originals(self) -> None:
        modloader.install(self.install_dir, self.proxy_dir)
        result = modloader.uninstall(self.install_dir)
        self.assertEqual(result["state"], "uninstalled")
        for name in ("_eeschema", "_pcbnew"):
            self.assertEqual((self.install_dir / f"{name}.kiface").read_bytes(), f"original:{name}".encode())
            self.assertFalse((self.install_dir / f"{name}.original.kiface").exists())

    def test_refuses_to_replace_existing_backup(self) -> None:
        (self.install_dir / "_eeschema.original.kiface").write_text("user data")
        with self.assertRaises(modloader.ModloaderError):
            modloader.install(self.install_dir, self.proxy_dir)

    def test_uninstall_refuses_modified_proxy(self) -> None:
        modloader.install(self.install_dir, self.proxy_dir)
        (self.install_dir / "_pcbnew.kiface").write_text("third-party replacement")
        with self.assertRaises(modloader.ModloaderError):
            modloader.uninstall(self.install_dir)
        self.assertEqual((self.install_dir / "_eeschema.original.kiface").read_bytes(), b"original:_eeschema")

    def test_failed_uninstall_restores_installed_proxies_without_original_bundle(self) -> None:
        modloader.install(self.install_dir, self.proxy_dir)
        manifest = self.install_dir / modloader.MANIFEST_NAME
        manifest_before = manifest.read_bytes()
        for name in ("_eeschema", "_pcbnew"):
            (self.proxy_dir / f"{name}.kiface").unlink()

        atomic_copy = modloader.atomic_copy

        def fail_second_restore(source: Path, destination: Path) -> None:
            if source.name == "_pcbnew.original.kiface":
                raise OSError("simulated second restore failure")
            atomic_copy(source, destination)

        with mock.patch.object(modloader, "atomic_copy", side_effect=fail_second_restore):
            with self.assertRaisesRegex(OSError, "simulated second restore failure"):
                modloader.uninstall(self.install_dir)

        self.assertEqual(manifest.read_bytes(), manifest_before)
        for name in ("_eeschema", "_pcbnew"):
            self.assertEqual((self.install_dir / f"{name}.kiface").read_bytes(), f"proxy:{name}".encode())
            self.assertEqual((self.install_dir / f"{name}.original.kiface").read_bytes(), f"original:{name}".encode())
        self.assertEqual(modloader.uninstall(self.install_dir)["state"], "uninstalled")

    def test_failed_uninstall_never_restores_modified_bundle_bytes(self) -> None:
        modloader.install(self.install_dir, self.proxy_dir)
        for name in ("_eeschema", "_pcbnew"):
            (self.proxy_dir / f"{name}.kiface").write_bytes(b"new unrelated package bytes")

        atomic_copy = modloader.atomic_copy

        def fail_second_restore(source: Path, destination: Path) -> None:
            if source.name == "_pcbnew.original.kiface":
                raise OSError("simulated second restore failure")
            atomic_copy(source, destination)

        with mock.patch.object(modloader, "atomic_copy", side_effect=fail_second_restore):
            with self.assertRaisesRegex(OSError, "simulated second restore failure"):
                modloader.uninstall(self.install_dir)

        for name in ("_eeschema", "_pcbnew"):
            self.assertEqual((self.install_dir / f"{name}.kiface").read_bytes(), f"proxy:{name}".encode())
        self.assertEqual(modloader.uninstall(self.install_dir)["state"], "uninstalled")

    def test_failed_uninstall_keeps_verified_snapshots_when_rollback_fails(self) -> None:
        modloader.install(self.install_dir, self.proxy_dir)
        manifest = self.install_dir / modloader.MANIFEST_NAME
        manifest_before = manifest.read_bytes()
        atomic_copy = modloader.atomic_copy

        def fail_restore_and_rollback(source: Path, destination: Path) -> None:
            if source.name == "_pcbnew.original.kiface":
                raise OSError("simulated second restore failure")
            if source.parent.name.startswith(".kua-uninstall-") and destination.name == "_eeschema.kiface":
                raise OSError("simulated rollback failure")
            atomic_copy(source, destination)

        with mock.patch.object(modloader, "atomic_copy", side_effect=fail_restore_and_rollback):
            with self.assertRaisesRegex(modloader.ModloaderError, "verified proxy snapshots retained"):
                modloader.uninstall(self.install_dir)

        self.assertEqual(manifest.read_bytes(), manifest_before)
        snapshots = list(self.install_dir.glob(".kua-uninstall-*"))
        self.assertEqual(len(snapshots), 1)
        for name in ("_eeschema", "_pcbnew"):
            self.assertEqual((snapshots[0] / f"{name}.kiface").read_bytes(), f"proxy:{name}".encode())
            self.assertEqual((self.install_dir / f"{name}.original.kiface").read_bytes(), f"original:{name}".encode())

    def test_install_is_idempotent_when_proxy_hashes_match(self) -> None:
        first = modloader.install(self.install_dir, self.proxy_dir)
        second = modloader.install(self.install_dir, self.proxy_dir)
        self.assertEqual(first, second)

    def test_rejects_unknown_module_names(self) -> None:
        with self.assertRaises(modloader.ModloaderError):
            modloader.install(self.install_dir, self.proxy_dir, modules=["_cvpcb"])

    def test_install_rejects_invalid_utf8_installation_manifest(self) -> None:
        manifest = self.install_dir / modloader.MANIFEST_NAME
        manifest.write_bytes(bytes((0xFF,)))

        with self.assertRaises(modloader.ModloaderError):
            modloader.install(self.install_dir, self.proxy_dir)

    def test_uninstall_rejects_non_object_installation_manifest(self) -> None:
        manifest = self.install_dir / modloader.MANIFEST_NAME
        manifest.write_text("[]", encoding="utf-8")

        with self.assertRaises(modloader.ModloaderError):
            modloader.uninstall(self.install_dir)

    def test_install_rejects_boolean_manifest_schema_version(self) -> None:
        manifest = self.install_dir / modloader.MANIFEST_NAME
        manifest.write_text('{"schema": true}', encoding="utf-8")

        with self.assertRaises(modloader.ModloaderError):
            modloader.install(self.install_dir, self.proxy_dir)

    def test_uninstall_rejects_manifest_targets_outside_install_directory(self) -> None:
        outside = self.install_dir.parent / "outside.kiface"
        outside.write_bytes(b"proxy data outside the install directory")
        backup = self.install_dir / "_eeschema.original.kiface"
        backup.write_bytes(b"original KIFACE backup")
        manifest = self.install_dir / modloader.MANIFEST_NAME
        manifest.write_text(
            json.dumps({
                "schema": 1,
                "state": "installed",
                "suffix": ".kiface",
                "modules": [{
                    "module": "_eeschema",
                    "target": "../outside.kiface",
                    "backup": backup.name,
                    "proxy_source": str(self.proxy_dir / "_eeschema.kiface"),
                    "original_sha256": modloader.sha256(backup),
                    "proxy_sha256": modloader.sha256(outside),
                }],
            }),
            encoding="utf-8",
        )

        with self.assertRaises(modloader.ModloaderError):
            modloader.uninstall(self.install_dir)
        self.assertEqual(outside.read_bytes(), b"proxy data outside the install directory")

    def test_process_wait_returns_only_after_child_exits(self) -> None:
        marker = self.root / "host-exited"
        child_code = (
            "import time; from pathlib import Path; "
            "time.sleep(0.25); Path(%r).write_text('done')" % str(marker)
        )
        host = subprocess.Popen([sys.executable, "-c", child_code])
        modloader.wait_for_process_exit(host.pid)
        self.assertEqual(host.poll(), 0)
        self.assertTrue(marker.is_file())
        self.assertEqual(marker.read_text(encoding="utf-8"), "done")


if __name__ == "__main__":
    unittest.main()

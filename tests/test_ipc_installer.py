"""Portable fixtures for KUA's opt-in Linux installer, with no live editor writes."""

import importlib.util
import json
import runpy
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "cmake/ipc_installer"


def load(name):
    spec = importlib.util.spec_from_file_location(name, TOOLS / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


@unittest.skipUnless(sys.platform == "linux", "Ubuntu PCM target")
class InstallerTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.build = load("build")
        self.deploy = load("deploy")
        self.editor = self.root / "editor"
        self.editor.mkdir()
        self.originals = {}
        for name in self.build.EDITORS:
            path = self.editor / f"_{name}.kiface"
            path.write_text(f"stock {name}")
            self.originals[name] = self.build.digest(path)

    def plugin(self, name="meter", mixed=False):
        root = self.root / name
        modules = root / "native/extensions"
        proxies = root / "native/proxy"
        modules.mkdir(parents=True)
        proxies.mkdir()
        for editor in self.originals:
            (proxies / f"_{editor}.kiface").write_text(f"proxy {editor}")
        self.build.write_json(root / "build.json", {"originals": self.originals})
        manifest = root / "kua-plugin.toml"
        manifest.write_text(f"""
[project]
name = "{name}"
version = "1.2.3"
license = "MIT"
authors = [{{ name = "Test team" }}]
[project.urls]
Homepage = "https://example.org"
[tool.kicad-unstable-api]
display-name = '{name} "Lab"'
manifest-version = 1
extension-id = "org.example.{name}"
kua-version = "0.1.4"
extension-modules = ["native/extensions/{name}"]
""" + ('python-entry = "plugin"\n' if mixed else ""))
        (modules / f"{name}.so").write_text("module")
        if mixed:
            (modules / "kua_python_host.so").write_text("shared")
            entry = root / "plugin.py"
            entry.write_text("")
            worker = root / "worker.py"
            worker.write_text("import sys, binding; print(binding.value, sys.argv[1])")
            package = runpy.run_path(str(ROOT / "cmake/package_python.py"))["package"]
            package(modules / f"{name}.python.zip", [entry], worker=worker, entry="plugin",
                    manifest=manifest, native_module=name, worker_bootstrap=True)
            wheels = root / "worker"
            wheels.mkdir()
            (wheels / "binding.py").write_text(f"value = '{name}'")
            self.build.write_json(wheels / "kua-worker.json", {"binding.py": self.build.digest(wheels / "binding.py")})
        self.deploy.ROOT = root
        return root

    def test_metadata_launcher_and_payload_integrity(self):
        root = self.plugin()
        output = self.root / "pcm"
        self.build.package(root, output, {"originals": self.originals})
        entry = output / "plugins"
        pcm = json.loads((output / "metadata.json").read_text())
        ipc = json.loads((entry / "plugin.json").read_text())
        self.assertEqual(pcm["identifier"], "org.example.meter.setup")
        self.assertEqual(pcm["identifier"], ipc["identifier"])
        self.assertEqual(ipc["name"], 'meter "Lab" Setup')
        self.assertEqual(pcm["versions"][0]["version"], "1.2.3")
        self.assertEqual(pcm["versions"][0]["runtime"], "ipc")
        self.assertEqual(pcm["versions"][0]["platforms"], ["linux"])
        self.assertEqual(ipc["runtime"]["type"], "python")
        action, = ipc["actions"]
        self.assertEqual(action["scopes"], ["schematic", "pcb"])
        self.assertFalse(action["show-button"])
        extract = runpy.run_path(str(entry / action["entrypoint"]))["extract"]
        archive = entry / "payload.zip"
        extract(archive, self.root / "out")
        self.assertTrue((self.root / "out/native/extensions/meter.so").is_file())
        archive.write_bytes(b"corrupt")
        with self.assertRaisesRegex(ValueError, "damaged"):
            extract(archive, self.root / "unsafe")
        self.assertFalse((self.root / "unsafe").exists())

    def test_payload_rechecked_after_authorization(self):
        archive = self.root / "payload.zip"
        proof = self.root / "applied"
        with ZipFile(archive, "w") as payload:
            payload.writestr("deploy.py", f"def apply(action): open({str(proof)!r}, 'w').write(action)")
        args = [sys.executable, "-I", "-B", "-c", self.deploy.VERIFIED_APPLY, "install",
                str(archive), self.build.digest(archive)]
        subprocess.run(args, check=True)
        self.assertEqual(proof.read_text(), "install")
        proof.unlink()
        with ZipFile(archive, "a") as payload:
            payload.writestr("extra", "modified after confirmation")
        result = subprocess.run(args, capture_output=True, text=True, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("package changed", result.stderr)
        self.assertFalse(proof.exists())

    def test_native_install_repair_and_remove(self):
        root = self.plugin()
        editor = self.editor / "_eeschema.kiface"
        editor.write_text("another KiCad build")
        with self.assertRaisesRegex(ValueError, "stock KiCad"):
            self.deploy.transact(self.editor, "install")
        editor.write_text("stock eeschema")
        self.assertEqual(self.deploy.transact(self.editor, "install")["kua_action"], "installed")
        (root / "native/extensions/meter.so").write_text("updated")
        self.assertEqual(self.deploy.transact(self.editor, "install")["kua_action"], "current")
        modules = self.editor / "kicad-unstable-api/extensions"
        self.assertEqual((modules / "meter.so").read_text(), "updated")
        self.assertEqual(list(modules.glob("*.so")), [modules / "meter.so"])
        self.assertFalse(self.deploy.worker_dir(self.editor).exists())
        self.deploy.transact(self.editor, "remove")
        self.assertFalse((modules / "meter.so").exists())
        self.assertEqual(editor.read_text(), "proxy eeschema")
        self.assertEqual((self.editor / "_eeschema.original.kiface").read_text(), "stock eeschema")

    def test_workers_are_isolated_and_rolled_back(self):
        roots = {}
        for name in ("meter", "scope"):
            roots[name] = self.plugin(name, mixed=True)
            self.deploy.transact(self.editor, "install")
        modules = self.editor / "kicad-unstable-api/extensions"
        for name, root in roots.items():
            self.deploy.ROOT = root
            result = subprocess.check_output(
                [sys.executable, "-I", modules / f"{name}.python.zip", "two words"], text=True)
            self.assertEqual(result.strip(), name + " two words")
        runtime = self.deploy.worker_dir(self.editor)
        with (
            patch.object(self.deploy, "install_plugin_now", side_effect=OSError("interrupted")),
            self.assertRaisesRegex(OSError, "interrupted"),
        ):
            self.deploy.transact(self.editor, "install")
        self.assertTrue((runtime / "binding.py").is_file())
        extra = runtime / "unrelated"
        extra.write_text("user data")
        with self.assertRaisesRegex(ValueError, "modified"):
            self.deploy.transact(self.editor, "remove")
        extra.unlink()
        self.deploy.transact(self.editor, "remove")
        self.assertFalse(runtime.exists())
        self.assertTrue((modules / "kua_python_host.so").exists())
        self.deploy.ROOT = roots["meter"]
        self.assertTrue(self.deploy.worker_dir(self.editor).is_dir())
        self.deploy.transact(self.editor, "remove")
        self.assertFalse((modules / "kua_python_host.so").exists())

"""Portable fixtures for KUA's desktop installer, with no live editor writes."""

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


class InstallerTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name).resolve()
        self.build = load("build")
        self.deploy = load("deploy")
        self.module = self.build.MODULE
        self.suffix = self.build.KIFACE
        self.editor = self.root / "editor"
        self.editor.mkdir()
        self.originals = {}
        for name in self.build.EDITORS:
            path = self.editor / f"_{name}{self.suffix}"
            path.write_text(f"stock {name}")
            self.originals[name] = self.build.digest(path)

    def plugin(self, name="meter", mixed=False, requirements=""):
        root = self.root / name
        modules = root / "native/extensions"
        proxies = root / "native/proxy"
        modules.mkdir(parents=True)
        proxies.mkdir()
        for editor in self.originals:
            (proxies / f"_{editor}{self.suffix}").write_text(f"proxy {editor}")
        self.build.write_json(root / "build.json", {"originals": self.originals, "device": self.build.device()})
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
        (modules / f"{name}{self.module}").write_text("module")
        if mixed:
            (modules / self.build.PYTHON_HOST_NAME).write_text("shared")
            entry = root / "plugin.py"
            entry.write_text("")
            worker = root / "worker.py"
            worker.write_text("import sys, binding; print(binding.value, sys.argv[1])")
            package = runpy.run_path(str(ROOT / "cmake/package_python.py"))["package"]
            deps = root / "requirements.txt"
            deps.write_text(requirements)
            package(modules / f"{name}.python.zip", [entry], worker=worker, entry="plugin",
                    manifest=manifest, native_module=name, worker_bootstrap=True, worker_requirements=deps)
            wheels = root / "worker"
            wheels.mkdir()
            (wheels / "binding.py").write_text(f"value = '{name}'")
            self.build.write_json(wheels / "kua-worker.json", {"binding.py": self.build.digest(wheels / "binding.py")})
        self.deploy.ROOT = root
        return root

    def test_offline_worker_kernel_and_python_requirements(self):
        for version, marker in ((4, ""), (3, 'binding; platform_release == "5"')):
            name = f"plugin{version}"
            root = self.plugin(name, mixed=True, requirements=marker)
            with ZipFile(root / f"native/extensions/{name}.python.zip") as archive:
                metadata = json.loads(archive.read("__kua__/plugin.json"))
                self.assertEqual(metadata["format_version"], version)
        device = self.build.device()
        record = {"device": device, "runtime": {"python_full_version": "0.1.2"}}
        with self.assertRaisesRegex(RuntimeError, "No matching installer"):
            load("setup").candidates({"payload.zip": record}, device)

    def test_metadata_launcher_and_payload_integrity(self):
        root = self.plugin()
        output = self.root / "pcm"
        self.build.package(root, output, {"originals": self.originals, "device": self.build.device()})
        entry = output / "plugins"
        pcm = json.loads((output / "metadata.json").read_text())
        ipc = json.loads((entry / "plugin.json").read_text())
        self.assertEqual(pcm["identifier"], "org.example.meter.setup")
        self.assertEqual(pcm["identifier"], ipc["identifier"])
        self.assertEqual(ipc["name"], 'meter "Lab" Setup')
        self.assertEqual(pcm["versions"][0]["version"], "1.2.3")
        self.assertEqual(pcm["versions"][0]["runtime"], "ipc")
        self.assertEqual(pcm["versions"][0]["platforms"], [self.build.device()["system"]])
        self.assertEqual(ipc["runtime"]["type"], "python")
        action, = ipc["actions"]
        self.assertEqual(action["scopes"], ["schematic", "pcb"])
        self.assertFalse(action["show-button"])
        extract = runpy.run_path(str(entry / action["entrypoint"]))["extract"]
        archive = entry / "payload.zip"
        extract(archive, self.root / "out")
        self.assertTrue((self.root / f"out/native/extensions/meter{self.module}").is_file())
        archive.write_bytes(b"corrupt")
        with self.assertRaisesRegex(ValueError, "damaged"):
            extract(archive, self.root / "unsafe")
        self.assertFalse((self.root / "unsafe").exists())

    def test_payload_rechecked_after_authorization(self):
        archive = self.root / "payload.zip"
        proof = self.root / "applied"
        with ZipFile(archive, "w") as payload:
            payload.writestr("deploy.py", f"def apply(action): open({str(proof)!a}, 'w').write(action)")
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
        editor = self.editor / f"_eeschema{self.suffix}"
        editor.write_text("another KiCad build")
        with self.assertRaisesRegex(ValueError, "stock KiCad"):
            self.deploy.transact(self.editor, "install")
        editor.write_text("stock eeschema")
        self.assertEqual(self.deploy.transact(self.editor, "install")["kua_action"], "installed")
        (root / f"native/extensions/meter{self.module}").write_text("updated")
        self.assertEqual(self.deploy.transact(self.editor, "install")["kua_action"], "current")
        modules = self.editor / "kicad-unstable-api/extensions"
        self.assertEqual((modules / f"meter{self.module}").read_text(), "updated")
        self.assertEqual(list(modules.glob(f"*{self.module}")), [modules / f"meter{self.module}"])
        self.assertFalse(self.deploy.worker_dir(self.editor).exists())
        self.deploy.transact(self.editor, "remove")
        self.assertFalse((modules / f"meter{self.module}").exists())
        self.assertEqual(editor.read_text(), "proxy eeschema")
        self.assertEqual((self.editor / f"_eeschema.original{self.suffix}").read_text(), "stock eeschema")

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
        self.assertTrue((modules / self.build.PYTHON_HOST_NAME).exists())
        self.deploy.ROOT = roots["meter"]
        self.assertTrue(self.deploy.worker_dir(self.editor).is_dir())
        self.deploy.transact(self.editor, "remove")
        self.assertFalse((modules / self.build.PYTHON_HOST_NAME).exists())

    def test_selects_six_desktop_targets_and_rejects_missing_or_duplicate_builds(self):
        root = self.plugin()
        (root / "deploy.py").write_text("# shared fixture")
        devices = [{"system": system, "machine": cpu, "python": list(sys.version_info[:2])}
                   for system in ("windows", "linux", "macos") for cpu in ("x86_64", "aarch64")]
        extras = []
        for i, device in enumerate(devices[1:]):
            (root / "deploy.py").write_bytes(b"# shared fixture" + (b"\r\n" if i % 2 else b"\n"))
            output = self.root / str(i)
            self.build.package(root, output, {"originals": self.originals, "device": device})
            (output / "BUILD.txt").write_text("fixture")
            package = self.root / f"{i}.zip"
            self.build.compress(output, package)
            extras.append(package)
        output = self.root / "multi"
        first = {"originals": self.originals, "device": devices[0]}
        self.build.package(root, output, first, extras)
        launcher = runpy.run_path(str(output / "plugins/setup.py"))
        targets = launcher["TARGETS"]
        self.assertEqual(len(targets), 6)
        for i, device in enumerate(devices):
            name, = launcher["candidates"](targets, device)
            extracted = self.root / f"result-{i}"
            launcher["extract"](output / "plugins" / name, extracted)
            self.assertEqual(json.loads((extracted / "build.json").read_text())["device"], device)
        with self.assertRaisesRegex(RuntimeError, "No matching installer"):
            launcher["candidates"](targets, dict(devices[0], machine="unknown"))
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            self.build.package(root, self.root / "duplicate", first, [*extras, extras[0]])
        versions = json.loads((output / "metadata.json").read_text())["versions"]
        self.assertEqual(versions[0]["platforms"], ["linux", "macos", "windows"])
        (self.root / "0/plugins/payload.zip").write_bytes(b"damaged")
        self.build.compress(self.root / "0", extras[0])
        with self.assertRaisesRegex(ValueError, "damaged"):
            self.build.package(root, self.root / "damaged", first, extras)

    def test_relocated_editor_requires_matching_stock_and_architecture(self):
        root = self.plugin()
        record = {"originals": self.originals, "device": self.build.device(), "packages": {},
                  "install_dir": str(self.root / "original-location")}
        self.build.write_json(root / "build.json", record)
        self.assertEqual(self.deploy.target(self.editor), self.editor)
        self.assertEqual(self.deploy.original_hashes(self.editor), self.originals)
        record["device"]["machine"] = "foreign"
        self.build.write_json(root / "build.json", record)
        with self.assertRaisesRegex(ValueError, "package requires"):
            self.deploy.target(self.editor)
        self.assertFalse((self.editor / "kicad-unstable-api").exists())

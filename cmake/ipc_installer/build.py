"""Generate and verify a setup-only PCM ZIP from one KUA extension target."""

from __future__ import annotations

import argparse
import ast
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

try:
    import tomllib
except ImportError:
    import tomli as tomllib

HERE = Path(__file__).resolve().parent
SDK = HERE.parents[1]
sys.path.insert(0, str(SDK))
from kicad_unstable_api import read_plugin_manifest
from kicad_unstable_api._ipc_device import compatible, device
from kicad_unstable_api._ipc_native import check_machine, inspect_module
from kicad_unstable_api._plugin_types import PYTHON_HOST_NAME, validate_kiface_suffix
from kicad_unstable_api.manifest import platform_extension_suffix

EDITORS = ("eeschema", "pcbnew")
KIFACE = validate_kiface_suffix(None)
MODULE = platform_extension_suffix()
DIALOG = "dialog.exe" if os.name == "nt" else "dialog"


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def validate(schema, path, definition):
    import jsonschema

    spec = json.loads(schema.read_text())
    spec["$ref"] = f"#/definitions/{definition}"
    jsonschema.Draft7Validator(spec).validate(json.loads(path.read_text()))


def files(directory):
    for item in sorted(directory.rglob("*")):
        if item.is_symlink():
            raise ValueError(f"Unexpected symlink in setup payload {item}")
        if item.is_file() and "__pycache__" not in item.parts and item.suffix != ".pyc":
            yield item


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def compress(source, archive):
    with ZipFile(archive, "w", compression=ZIP_DEFLATED, compresslevel=5) as bundle:
        for path in files(source):
            bundle.write(path, path.relative_to(source))


def descriptions(manifest):
    """Derive both KiCad identities and all labels from kua-plugin.toml."""
    document = tomllib.loads(manifest.path.read_text(encoding="utf-8"))
    project = document["project"]
    settings = document["tool"]["kicad-unstable-api"]
    name = settings.get("display-name", manifest.name)
    identifier = settings.get("ipc-identifier", manifest.extension_id + ".setup")
    if not manifest.kua_version or not isinstance(project.get("license"), str):
        raise ValueError("IPC packaging requires kua-version and a PCM-compatible project.license string.")
    urls = project.get("urls", {})
    author = next(iter(project.get("authors", [])), {})
    contact = {"web": urls["Homepage"]} if "Homepage" in urls else {}
    if "email" in author:
        contact["email"] = author["email"]
    common = {
        "identifier": identifier,
        "name": f"{name} Setup",
        "description": f"Install, update or remove native {name}.",
    }
    pcm = {
        **common, "type": "plugin",
        "description_full": (
            f"Open {name} Setup in the schematic or PCB editor. Close all KiCad windows after "
            "choosing an action. Setup checks the CPU, Python and exact KiCad editor binaries before installing."
        ),
        "author": {"name": author.get("name", manifest.name), "contact": contact},
        "license": project["license"], "resources": urls,
        "versions": [{"version": manifest.plugin_version, "status": "testing", "platforms": [device()["system"]],
                      "kicad_version": "10.0", "runtime": "ipc"}],
    }
    ipc = {
        **common, "runtime": {"type": "python"},
        "actions": [{
            "identifier": "manage", "name": f"{name} Setup…", "description": common["description"],
            "entrypoint": "setup.py", "scopes": ["schematic", "pcb"], "show-button": False,
        }],
    }
    return pcm, ipc, name


def stage_extension(payload, manifest, module):
    """Copy only declared modules and their required mixed-language sidecars."""
    if module.resolve() not in manifest.extension_modules:
        raise ValueError(f"{module} does not match the KUA manifest.")
    shutil.copyfile(manifest.path, payload / "kua-plugin.toml")
    for binary in manifest.extension_modules:
        if binary.suffix != MODULE:
            raise ValueError(f"Expected a {MODULE} module, got {binary}")
        sources = [binary]
        if manifest.python_entry:
            sources.extend([binary.with_suffix(".python.zip"), binary.with_name(PYTHON_HOST_NAME)])
        for source in sources:
            if source.is_symlink() or not source.is_file():
                raise ValueError(f"Missing or unsafe extension file {source}")
            if source.suffix == MODULE:
                check_machine(source, device()["machine"])
                inspect_module(source, python=bool(manifest.python_entry))
            dest = payload / source.relative_to(manifest.path.parent)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, dest)


def stage(payload, args, manifest, stock, install):
    proxies = args.proxies
    provenance = (proxies / "BUILD.txt").read_text(encoding="utf-8").splitlines()
    if not provenance or not provenance[0].startswith("KiCad package "):
        raise ValueError("Missing KiCad package identity in the proxy build record.")
    packages = {}
    if sys.platform == "linux" and os.environ.get("KICAD_NIGHTLY_PACKAGE_VERSION"):
        packages["kicad-nightly"] = os.environ["KICAD_NIGHTLY_PACKAGE_VERSION"]
        if provenance[0] != "KiCad package " + packages["kicad-nightly"]:
            raise ValueError("KUA and KiCad build identities do not match.")
        if os.environ.get("KUA_WX_SOURCE_VERSION"):
            packages["libwxgtk3.4-0"] = os.environ["KUA_WX_SOURCE_VERSION"]
    metadata = {
        "originals": {}, "device": device(), "packages": packages,
        "install_dir": str(install.resolve()), "build": provenance[0],
    }
    checksums = {}
    for line in (proxies / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
        checksum, filename = line.split(maxsplit=1)
        checksums[filename.removeprefix("*").removeprefix("./")] = checksum.lower()
    shutil.copyfile(HERE / "deploy.py", payload / "deploy.py")
    shutil.copytree(SDK / "kicad_unstable_api", payload / "kicad_unstable_api",
                    ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    (payload / "native/proxy").mkdir(parents=True)
    for name in EDITORS:
        binary = proxies / f"_{name}{KIFACE}"
        original = stock / binary.name
        for file in (binary, original):
            if file.is_symlink() or not file.is_file():
                raise ValueError(f"Unsafe or missing module {file}")
            check_machine(file, metadata["device"]["machine"])
        if checksums.get(binary.name) != digest(binary):
            raise ValueError(f"Missing or incorrect proxy checksum for {binary.name}")
        metadata["originals"][name] = digest(original)
        if metadata["originals"][name] == checksums[binary.name]:
            raise ValueError("The original KiCad module cannot be the proxy.")
        inspect_module(binary, proxy=True)
        shutil.copyfile(binary, payload / "native/proxy" / binary.name)
    stage_extension(payload, manifest, args.module)
    check_machine(args.dialog, metadata["device"]["machine"])
    shutil.copyfile(args.dialog, payload / DIALOG)
    pip = ["uv", "pip", "install", "--no-cache", "--python", sys.executable]
    with tempfile.TemporaryDirectory() as libs:
        subprocess.run([*pip, "--target", libs, "psutil==7.2.2", "portalocker==4.5.0",
                        "tomli>=2; python_version < '3.11'"], check=True)
        shutil.copytree(libs, payload, dirs_exist_ok=True)
    worker = payload / "worker"
    if args.worker_requirements:
        subprocess.run([*pip, "--target", worker, "-r", args.worker_requirements], check=True)
        hashes = {p.relative_to(worker).as_posix(): digest(p) for p in files(worker)}
        write_json(worker / "kua-worker.json", hashes)
    if manifest.python_entry:
        # Match the runtime's archive checks before changing an installation.
        with ZipFile(args.module.with_suffix(".python.zip")) as bundle:
            identity = json.loads(bundle.read("__kua__/plugin.json"))
        environment = identity["target_environment"]
        keys = ["python_full_version"]
        if identity["format_version"] != 4 or any(
            re.search(rb"platform[._](?:release|version)\b", path.read_bytes(), re.IGNORECASE)
            for path in worker.glob("*.dist-info/METADATA")
        ):
            keys.extend(["platform_release", "platform_version"])
        metadata["runtime"] = {key: environment[key] for key in keys}
        if not compatible(metadata, device()):
            raise ValueError("Rebuild the Python archive for the current packaging interpreter.")
    return metadata


def read_variant(other):
    # Read the generated literal without executing code from an input package.
    launcher = ast.parse(other.read("plugins/setup.py"))
    table, = [ast.literal_eval(node.value) for node in launcher.body if isinstance(node, ast.Assign)
              and any(isinstance(target, ast.Name) and target.id == "TARGETS" for target in node.targets)]
    if set(table) != {"payload.zip"}:
        raise ValueError("Include individual native packages, not combined installers.")
    data = other.read("plugins/payload.zip")
    if hashlib.sha256(data).hexdigest() != table["payload.zip"]["sha256"]:
        raise ValueError("The included installer payload is damaged.")
    return data


def package(payload, output, metadata, extra_packages=()):
    manifest = read_plugin_manifest(payload / "kua-plugin.toml")
    pcm, ipc, name = descriptions(manifest)
    write_json(payload / "build.json", {**metadata, "display_name": name})
    plugin = output / "plugins"
    plugin.mkdir(parents=True)
    write_json(plugin / "plugin.json", ipc)
    (plugin / "requirements.txt").write_text("# Setup uses only the standard library before extraction.\n")
    archive = plugin / "payload.zip"
    compress(payload, archive)
    targets = {}

    def add_variant(path, info):
        record = {"device": info["device"], "originals": info["originals"], "runtime": info.get("runtime", {})}
        if any(all(other[key] == value for key, value in record.items()) for other in targets.values()):
            raise ValueError("Duplicate KiCad installer target.")
        targets[path.name] = {**record, "sha256": digest(path)}

    add_variant(archive, metadata)
    for index, package_file in enumerate(extra_packages, 1):
        with ZipFile(package_file) as other:
            if json.loads(other.read("plugins/plugin.json")) != ipc:
                raise ValueError("Cannot combine different IPC actions.")
            data = read_variant(other)
            with ZipFile(io.BytesIO(data)) as variant:
                def matches(path):
                    return variant.read(path.name).decode().splitlines() == path.read_text(encoding="utf-8").splitlines()

                if not matches(manifest.path):
                    raise ValueError("Cannot combine different KUA manifests.")
                if not matches(payload / "deploy.py"):
                    raise ValueError("All installer variants must use the same SDK deployment code.")
                info = json.loads(variant.read("build.json"))
            file = plugin / f"payload-{index}.zip"
            file.write_bytes(data)
            add_variant(file, info)
            (output / f"BUILD-{index}.txt").write_bytes(other.read("BUILD.txt"))
    pcm["versions"][0]["platforms"] = sorted({item["device"]["system"] for item in targets.values()})
    write_json(output / "metadata.json", pcm)
    launcher = (HERE / "setup.py").read_text(encoding="utf-8")
    launcher = launcher.replace("from kicad_unstable_api._ipc_device import compatible, device",
                                (SDK / "kicad_unstable_api/_ipc_device.py").read_text(encoding="utf-8"))
    (plugin / "setup.py").write_text(launcher.replace("TARGETS = {}", f"TARGETS = {targets!r}"), encoding="utf-8")


def notices(args, output, manifest):
    source = args.kicad_source
    shutil.copyfile(HERE / "LICENSE", output / "INSTALLER-LICENSE")
    for name in ("LICENSE", "LICENSE.GPLv3"):
        shutil.copyfile(source / name, output / f"KICAD-{name}")
    for directory in (args.source_dir, args.source_dir.parent):
        if (directory / "LICENSE").is_file():
            shutil.copyfile(directory / "LICENSE", output / "PLUGIN-LICENSE")
            break
    revision = subprocess.run(["git", "rev-parse", "HEAD"], cwd=args.source_dir,
                              text=True, capture_output=True, check=False)
    provenance = (args.proxies / "BUILD.txt").read_text()
    (output / "BUILD.txt").write_text(
        f"{provenance}{manifest.extension_id} {manifest.plugin_version} {revision.stdout.strip()}\n"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("manifest", "module", "source-dir", "output", "proxies", "kicad-source", "dialog"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--worker-requirements")
    parser.add_argument("--include-package", type=Path, action="append", default=[])
    args = parser.parse_args()
    for key in ("KUA_STOCK_KIFACE_DIR", "KUA_EESCHEMA_INSTALL_DIR", "KUA_PCBNEW_INSTALL_DIR"):
        if not os.environ.get(key):
            parser.error(f"Set {key} to the exact nightly build directory before packaging.")
    stock = Path(os.environ["KUA_STOCK_KIFACE_DIR"])
    install = Path(os.environ["KUA_EESCHEMA_INSTALL_DIR"])
    if install != Path(os.environ["KUA_PCBNEW_INSTALL_DIR"]):
        raise ValueError("Both editors must share a module directory.")
    manifest = read_plugin_manifest(args.manifest)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as temporary:
        root = Path(temporary)
        payload, output = root / "payload", root / "pcm"
        payload.mkdir()
        metadata = stage(payload, args, manifest, stock, install)
        package(payload, output, metadata, args.include_package)
        notices(args, output, manifest)
        validate(args.kicad_source / "api/schemas/api.v1.schema.json", output / "plugins/plugin.json", "Plugin")
        for schema in ("pcm.v1.schema.json", "pcm.v2.schema.json"):
            validate(args.kicad_source / "kicad/pcm/schemas" / schema, output / "metadata.json", "Package")
        subprocess.run([sys.executable, "-I", "-B", HERE / "verify.py", output, stock], check=True)
        archive = root / "installer.zip"
        compress(output, archive)
        archive.replace(str(args.output) + ".zip")


if __name__ == "__main__":
    main()

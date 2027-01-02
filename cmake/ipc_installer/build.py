"""Generate and verify a setup-only PCM ZIP from one KUA extension target."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shlex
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

EDITORS = ("eeschema", "pcbnew")
PACKAGES = {
    "kicad-nightly": "202612241626+984d9ebb91~194~ubuntu26.04.1",
    "libwxgtk3.4-0": "3.4.0+dfsg-2~kicad26.04.1",
}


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
            f"choosing an action. Requires Ubuntu 26.04 amd64 and kicad-nightly {PACKAGES['kicad-nightly']}."
        ),
        "author": {"name": author.get("name", manifest.name), "contact": contact},
        "license": project["license"], "resources": urls,
        "versions": [{"version": manifest.plugin_version, "status": "testing", "platforms": ["linux"],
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
        if binary.suffix != ".so":
            raise ValueError(f"Expected a Linux module, got {binary}")
        sources = [binary]
        if manifest.python_entry:
            sources.extend([binary.with_suffix(".python.zip"), binary.with_name("kua_python_host.so")])
        for source in sources:
            if source.is_symlink() or not source.is_file():
                raise ValueError(f"Missing or unsafe extension file {source}")
            if source.suffix == ".so":
                deps = subprocess.check_output(["ldd", source], text=True)
                python = f"libpython{sys.version_info.major}.{sys.version_info.minor}"
                if "not found" in deps or (manifest.python_entry and python not in deps):
                    raise ValueError(f"Unresolved or incompatible native dependency in {source}\n{deps}")
            dest = payload / source.relative_to(manifest.path.parent)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, dest)


def stage(payload, args, manifest, stock, install):
    proxies = args.proxies
    if not (proxies / "BUILD.txt").read_text().startswith("KiCad package " + PACKAGES["kicad-nightly"] + "\n"):
        raise ValueError("KUA and KiCad build identities do not match.")
    subprocess.run(["sha256sum", "--check", "SHA256SUMS"], cwd=proxies, check=True)
    metadata = {
        "originals": {name: digest(stock / f"_{name}.kiface") for name in EDITORS},
        "install_dir": str(install.resolve()),
        "packages": PACKAGES, "python": list(sys.version_info[:2]),
    }
    shutil.copyfile(HERE / "deploy.py", payload / "deploy.py")
    shutil.copytree(SDK / "kicad_unstable_api", payload / "kicad_unstable_api",
                    ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    (payload / "native/proxy").mkdir(parents=True)
    for name in EDITORS:
        binary = proxies / f"_{name}.kiface"
        symbols = subprocess.check_output(["nm", "-D", "--defined-only", binary], text=True)
        if "KUA_TestToolStep" in symbols or "KIFACE_1" not in symbols:
            raise ValueError("Only production KUA proxies may be shipped.")
        shutil.copyfile(binary, payload / "native/proxy" / binary.name)
    stage_extension(payload, manifest, args.module)
    wx = shlex.split(subprocess.check_output(["wx-config", "--cxxflags", "--libs", "core,base"], text=True))
    subprocess.run(["c++", "-std=c++17", "-O2", HERE / "dialog.cpp", "-o", payload / "dialog", *wx], check=True)
    pip = ["uv", "pip", "install", "--no-cache", "--only-binary", ":all:", "--python", "/usr/bin/python3"]
    with tempfile.TemporaryDirectory() as libs:
        subprocess.run([*pip, "--target", libs, "psutil==7.2.2", "portalocker==4.5.0"], check=True)
        shutil.copytree(libs, payload, dirs_exist_ok=True)
    if args.worker_requirements:
        worker = payload / "worker"
        subprocess.run([*pip, "--target", worker, "-r", args.worker_requirements], check=True)
        hashes = {p.relative_to(worker).as_posix(): digest(p) for p in files(worker)}
        write_json(worker / "kua-worker.json", hashes)
    return metadata


def package(payload, output, metadata):
    manifest = read_plugin_manifest(payload / "kua-plugin.toml")
    pcm, ipc, name = descriptions(manifest)
    write_json(payload / "build.json", {**metadata, "display_name": name})
    plugin = output / "plugins"
    plugin.mkdir(parents=True)
    write_json(output / "metadata.json", pcm)
    write_json(plugin / "plugin.json", ipc)
    (plugin / "requirements.txt").write_text("# Setup uses only the standard library before extraction.\n")
    archive = plugin / "payload.zip"
    compress(payload, archive)
    launcher = (HERE / "setup.py").read_text(encoding="utf-8")
    (plugin / "setup.py").write_text(launcher.replace("@SHA256@", digest(archive)), encoding="utf-8")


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
    for name in ("manifest", "module", "source-dir", "output", "proxies", "kicad-source"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--worker-requirements")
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
        package(payload, output, metadata)
        notices(args, output, manifest)
        validate(args.kicad_source / "api/schemas/api.v1.schema.json", output / "plugins/plugin.json", "Plugin")
        for schema in ("pcm.v1.schema.json", "pcm.v2.schema.json"):
            validate(args.kicad_source / "kicad/pcm/schemas" / schema, output / "metadata.json", "Package")
        subprocess.run(["/usr/bin/python3", "-I", "-B", HERE / "verify.py", output, stock], check=True)
        archive = root / "installer.zip"
        compress(output, archive)
        archive.replace(str(args.output) + ".zip")


if __name__ == "__main__":
    main()

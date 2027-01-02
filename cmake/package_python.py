"""Build a deterministic, isolated Python import archive for one KUA extension.

Plugin dependencies are resolved from a checked-in uv.lock for the exact build
interpreter. Only universal pure-Python wheels are accepted; native extensions
share process-global state and are not assumed to be subinterpreter-safe.
"""

import argparse
from email.parser import Parser
import json
import os
import platform
import re
from pathlib import Path, PurePosixPath
import shutil
import struct
import subprocess
import sys
import tempfile
from zipfile import ZipFile, ZipInfo

try:
    import tomllib
except ImportError:  # Python 3.10 builds use the pinned tomli dependency.
    import tomli as tomllib


UV_VERSION = "0.13.15"
KUA_PYTHON_API_VERSION = 1
_NATIVE_SUFFIXES = {".pyd", ".so", ".dylib", ".dll", ".pth", ".pyc", ".pyo", ".exe"}


def _uv_executable() -> str:
    """Return the pinned uv executable or explain the required tool version."""
    uv = shutil.which("uv")
    if not uv:
        raise ValueError(f"Building locked Python packages requires uv=={UV_VERSION}")
    try:
        version_output = subprocess.check_output([uv, "--version"], text=True).strip()
    except (OSError, subprocess.CalledProcessError) as error:
        raise ValueError(f"Cannot execute the uv dependency installer: {error}") from error
    match = re.search(r"\buv\s+(\d+\.\d+\.\d+)\b", version_output)
    actual = match.group(1) if match else "unknown"
    if actual != UV_VERSION:
        raise ValueError(f"Building locked Python packages requires uv=={UV_VERSION}; found {actual}")
    return uv


def target_environment() -> dict:
    """Describe the interpreter and native target used to resolve PEP 508 markers."""
    cache_tag = sys.implementation.cache_tag
    implementation = sys.implementation.version
    implementation_version = f"{implementation.major}.{implementation.minor}.{implementation.micro}"
    if implementation.releaselevel != "final":
        implementation_version += implementation.releaselevel[0] + str(implementation.serial)
    if not isinstance(cache_tag, str) or not cache_tag:
        raise ValueError("KUA plugin archives require a CPython implementation cache tag")
    return {
        # All 11 base marker variables exposed by the pinned uv-pep508
        # MarkerEnvironment, plus the CPython ABI cache tag and pointer width.
        "implementation_name": sys.implementation.name,
        "implementation_version": implementation_version,
        "os_name": os.name,
        "platform_machine": platform.machine(),
        "platform_python_implementation": platform.python_implementation(),
        "platform_release": platform.release(),
        "platform_system": platform.system(),
        "platform_version": platform.version(),
        "python_full_version": platform.python_version(),
        "python_version": ".".join(platform.python_version_tuple()[:2]),
        "sys_platform": sys.platform,
        "python_cache_tag": cache_tag,
        "pointer_bits": struct.calcsize("P") * 8,
    }


def validate_plugin_project(project: Path, entry: str, extras: list[str]) -> dict:
    """Validate KUA-specific metadata without duplicating standard PEP 621 fields.

    `requires-python` and optional dependency groups remain standard
    `[project]` metadata. `[tool.kua]` adds only the Python SDK API version
    and the Python entry module that must match the native extension.
    """
    if project.name != "pyproject.toml" or not project.with_name("uv.lock").is_file():
        raise ValueError("PLUGIN_PROJECT requires pyproject.toml with an adjacent uv.lock")
    try:
        document = tomllib.loads(project.read_text(encoding="utf-8"))
    except (OSError, tomllib.TOMLDecodeError) as error:
        raise ValueError(f"Cannot read plugin project metadata from {project}: {error}") from error

    metadata = document.get("project")
    if not isinstance(metadata, dict):
        raise ValueError("PLUGIN_PROJECT must contain a [project] table")
    for key in ("name", "version", "requires-python"):
        value = metadata.get(key)
        if not isinstance(value, str) or not value.strip():
            raise ValueError(f"PLUGIN_PROJECT [project] requires a non-empty {key!r} field")

    tool = document.get("tool")
    kua = tool.get("kua") if isinstance(tool, dict) else None
    if not isinstance(kua, dict):
        raise ValueError("PLUGIN_PROJECT must contain [tool.kua] metadata")
    unknown = set(kua) - {"api-version", "python-entry"}
    if unknown:
        raise ValueError(f"Unsupported [tool.kua] keys: {', '.join(sorted(unknown))}")

    api_version = kua.get("api-version")
    if type(api_version) is not int or api_version != KUA_PYTHON_API_VERSION:
        raise ValueError(
            f"Unsupported KUA Python API version {api_version!r}; "
            f"this host supports {KUA_PYTHON_API_VERSION}"
        )
    python_entry = kua.get("python-entry")
    if not isinstance(python_entry, str) or not python_entry.isascii() or not python_entry.isidentifier():
        raise ValueError("[tool.kua].python-entry must be an ASCII module identifier")
    if entry != python_entry:
        raise ValueError(
            f"[tool.kua].python-entry is {python_entry!r}, but the native extension entry is {entry!r}"
        )

    optional = metadata.get("optional-dependencies", {})
    if not isinstance(optional, dict):
        raise ValueError("[project.optional-dependencies] must be a table of named groups")
    missing = sorted(set(extras) - set(optional))
    if missing:
        raise ValueError(f"Unknown plugin dependency extras: {', '.join(missing)}")
    if any(not isinstance(requirements, list) or not all(isinstance(item, str) for item in requirements)
           for requirements in optional.values()):
        raise ValueError("Every [project.optional-dependencies] group must be a list of requirement strings")
    return {
        "name": metadata["name"],
        "version": metadata["version"],
        "python_entry": python_entry,
        "requires_python": metadata["requires-python"],
    }


def _normalized_distribution_name(name: str) -> str:
    """Apply PEP 503 normalization before comparing the two project tables."""
    return re.sub(r"[-_.]+", "-", name).lower()


def validate_plugin_manifest(
    manifest: Path,
    native_module: str,
    plugin_metadata: dict | None,
    python_entry: str | None,
) -> dict:
    """Tie distribution, native target and Python entry to the canonical manifest."""
    if manifest.name != "kua-plugin.toml":
        raise ValueError("KUA mixed-language builds require the canonical kua-plugin.toml manifest")
    try:
        document = tomllib.loads(manifest.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, tomllib.TOMLDecodeError) as error:
        raise ValueError(f"Cannot read canonical KUA plugin manifest {manifest}: {error}") from error

    project = document.get("project")
    tool = document.get("tool")
    kua = tool.get("kicad-unstable-api") if isinstance(tool, dict) else None
    if not isinstance(project, dict) or not isinstance(kua, dict):
        raise ValueError("KUA plugin manifest requires [project] and [tool.kicad-unstable-api]")
    manifest_version = kua.get("manifest-version")
    if type(manifest_version) is not int or manifest_version != 1:
        raise ValueError("Unsupported KUA plugin manifest version; expected manifest-version = 1")
    distribution_name = project.get("name")
    distribution_version = project.get("version")
    extension_id = kua.get("extension-id")
    modules = kua.get("extension-modules")
    manifest_python_entry = kua.get("python-entry")
    if not isinstance(distribution_name, str) or not distribution_name.strip():
        raise ValueError("KUA plugin manifest [project].name must be a non-empty string")
    if not isinstance(distribution_version, str) or not distribution_version.strip():
        raise ValueError("KUA plugin manifest [project].version must be a non-empty string")
    if not isinstance(extension_id, str) or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}", extension_id):
        raise ValueError("KUA plugin manifest extension-id is invalid")
    if not isinstance(native_module, str) or not native_module.isidentifier():
        raise ValueError("The CMake native module target must be a Python identifier")
    if not isinstance(manifest_python_entry, str) or not manifest_python_entry.isascii() or not manifest_python_entry.isidentifier():
        raise ValueError(
            "KUA plugin manifest python-entry must be a simple Python module identifier"
        )
    if not isinstance(python_entry, str) or not python_entry.isascii() or not python_entry.isidentifier():
        raise ValueError("The CMake Python ENTRY must be an ASCII module identifier")
    if manifest_python_entry != python_entry:
        raise ValueError(
            f"KUA plugin manifest python-entry {manifest_python_entry!r} does not match "
            f"native ENTRY {python_entry!r}"
        )
    if not isinstance(modules, list) or not all(isinstance(item, str) and item.strip() for item in modules):
        raise ValueError("KUA plugin manifest extension-modules must be a non-empty array of relative paths")
    matching_modules = [
        item for item in modules
        if PurePosixPath(item.replace("\\", "/")).stem == native_module
    ]
    if len(matching_modules) != 1:
        raise ValueError(
            f"KUA plugin manifest extension-modules must identify exactly one native module {native_module!r}"
        )

    if plugin_metadata is not None:
        if plugin_metadata["python_entry"] != manifest_python_entry:
            raise ValueError(
                "PLUGIN_PROJECT [tool.kua].python-entry does not match "
                "kua-plugin.toml [tool.kicad-unstable-api].python-entry"
            )
        if _normalized_distribution_name(plugin_metadata["name"]) != _normalized_distribution_name(distribution_name):
            raise ValueError(
                "PLUGIN_PROJECT [project].name does not match kua-plugin.toml [project].name"
            )
        if plugin_metadata["version"] != distribution_version:
            raise ValueError(
                "PLUGIN_PROJECT [project].version does not match kua-plugin.toml [project].version"
            )

    return {
        "manifest_version": manifest_version,
        "extension_id": extension_id,
        "native_module": native_module,
        "distribution_name": distribution_name,
        "distribution_version": distribution_version,
        "python_entry": manifest_python_entry,
    }


def _universal_wheel_tag(tag: str) -> bool:
    """Accept only wheel tags portable across the supported CPython platforms."""
    parts = tag.split("-")
    if len(parts) != 3:
        return False
    python_tag, abi_tag, platform_tag = parts
    return (
        abi_tag == "none"
        and platform_tag == "any"
        and set(python_tag.split(".")) <= {"py2", "py3"}
        and "py3" in python_tag.split(".")
    )


def validate_pure_python_wheels(target: Path) -> None:
    """Reject native or platform-specific wheels before adding them to a ZIP import root."""
    for wheel_file in sorted(target.glob("*.dist-info/WHEEL")):
        metadata = Parser().parsestr(wheel_file.read_text(encoding="utf-8"))
        if (metadata.get("Root-Is-Purelib") or "").strip().lower() != "true":
            raise ValueError(f"Native wheel cannot be imported from a KUA Python archive: {wheel_file.parent.name}")
        tags = metadata.get_all("Tag", [])
        if not tags or any(not _universal_wheel_tag(tag.strip()) for tag in tags):
            raise ValueError(f"Platform-specific wheel cannot be imported from a KUA Python archive: {wheel_file.parent.name}")


def locked_dependencies(project: Path, extras: list[str], work: Path) -> Path:
    """Export the checked-in lock for this interpreter; UV_OFFLINE=1 uses only cached wheels."""
    if project.name != "pyproject.toml" or not project.with_name("uv.lock").is_file():
        raise ValueError("PYPROJECT requires pyproject.toml with an adjacent uv.lock")
    uv = _uv_executable()
    requirements = work / "requirements.txt"
    target = work / "packages"
    target.mkdir(parents=True)
    subprocess.run(
        [
            uv, "export", "--locked", "--no-default-groups", "--no-emit-project", "--no-build",
            "--python", sys.executable, "--output-file", str(requirements), "--quiet",
            *(argument for extra in extras for argument in ("--extra", extra)),
        ],
        cwd=project.parent,
        check=True,
    )
    exported = requirements.read_text(encoding="utf-8").splitlines()
    has_requirements = any(line.strip() and not line.lstrip().startswith("#") for line in exported)
    if has_requirements:
        subprocess.run(
            [
                uv, "pip", "install", "--target", str(target), "--python", sys.executable,
                "--require-hashes", "--only-binary", ":all:", "--no-deps", "-r", str(requirements),
            ],
            cwd=project.parent,
            check=True,
        )
    validate_pure_python_wheels(target)
    return target


def package(
    output: Path,
    sources: list[Path],
    project: Path | None = None,
    extras=(),
    worker: Path | None = None,
    plugin_project: Path | None = None,
    plugin_extras=(),
    entry: str | None = None,
    manifest: Path | None = None,
    native_module: str | None = None,
    worker_bootstrap: bool = False,
    worker_requirements: Path | None = None,
) -> None:
    """Build the plugin archive and atomically replace the last known-good output."""
    entries = {}
    reserved = {"kua", "__kua__", output.name.removesuffix(".python.zip")}

    def add(path: Path, base: Path, name: str | None = None) -> None:
        key = name or path.relative_to(base).as_posix()
        if path.is_symlink() or not path.resolve().is_relative_to(base.resolve()):
            raise ValueError(f"File outside package: {path}")
        if key in entries or key.split("/", 1)[0].removesuffix(".py") in reserved:
            raise ValueError(f"Duplicate or reserved Python module: {key}")
        if path.suffix.lower() in _NATIVE_SUFFIXES:
            raise ValueError(f"Unsupported native dependency or startup file: {key}")
        contents = path.read_bytes()
        if path.suffix == ".py":
            compile(contents, key, "exec")
        entries[key] = contents

    if entry is not None and (not entry.isascii() or not entry.isidentifier()):
        raise ValueError(f"Python ENTRY must be a simple module identifier: {entry!r}")
    if plugin_extras and not plugin_project:
        raise ValueError("PLUGIN_EXTRAS requires PLUGIN_PROJECT")
    plugin_metadata = None
    if plugin_project:
        if not entry:
            raise ValueError("PLUGIN_PROJECT requires the matching Python ENTRY module")
        plugin_metadata = validate_plugin_project(plugin_project, entry, list(plugin_extras))
    if (manifest is None) != (native_module is None):
        raise ValueError("--manifest and --native-module must be supplied together")
    manifest_metadata = None
    if manifest is not None:
        manifest_metadata = validate_plugin_manifest(manifest, native_module, plugin_metadata, entry)
    if project and plugin_project and project.resolve() == plugin_project.resolve():
        raise ValueError("Use PLUGIN_PROJECT or PYPROJECT for a project, not both")

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        work = Path(temp)
        if plugin_project:
            root = locked_dependencies(plugin_project, list(plugin_extras), work / "plugin")
            for path in root.rglob("*"):
                if path.is_file() and path.relative_to(root).parts[0] not in {"bin", "Scripts"}:
                    add(path, root)
        if project:
            root = locked_dependencies(project, list(extras), work / "dependencies")
            for path in root.rglob("*"):
                if path.is_file() and path.relative_to(root).parts[0] not in {"bin", "Scripts"}:
                    add(path, root)
        elif extras:
            raise ValueError("EXTRAS requires PYPROJECT")
        if worker:
            if worker.suffix != ".py":
                raise ValueError("WORKER must be a Python script")
            if worker_bootstrap:
                if not manifest_metadata:
                    raise ValueError("Offline workers require a KUA manifest")
                bootstrap = Path(__file__).with_name("worker_bootstrap.py")
                add(bootstrap, bootstrap.parent, "__main__.py")
                add(worker, worker.parent, "__kua_worker__.py")
            else:
                add(worker, worker.parent, "__main__.py")
        names = set()
        for source in sources:
            name = source.name if source.is_dir() else source.stem
            if not name.isidentifier() or name in names:
                raise ValueError(f"Invalid or duplicate plugin module name: {source}")
            names.add(name)
            if source.is_dir():
                if not (source / "__init__.py").is_file():
                    raise ValueError(f"Python package is missing __init__.py: {source}")
                for path in source.rglob("*.py"):
                    add(path, source.parent)
            elif source.suffix == ".py":
                add(source, source.parent)
            elif source.suffix.lower() in _NATIVE_SUFFIXES:
                raise ValueError(f"Unsupported native dependency or startup file: {source.name}")
            else:
                raise ValueError(f"Expected a Python file or package: {source}")

        if entry:
            if f"{entry}.py" not in entries and f"{entry}/__init__.py" not in entries:
                raise ValueError(f"Python entry module {entry!r} is not present in the plugin archive")
            metadata = {
                "format_version": 3 if manifest_metadata else 2,
                "api_version": KUA_PYTHON_API_VERSION,
                "python_entry": entry,
                "target_environment": target_environment(),
            }
            if worker_bootstrap and worker_requirements and manifest_metadata:
                # Kernel build strings differ even between machines using the
                # same distribution packages. Keep exact markers if they can
                # affect resolution, including markers on transitive wheels.
                inputs = [worker_requirements]
                for path in (project, plugin_project):
                    if path:
                        inputs.extend([path, path.with_name("uv.lock")])
                kernel_marker = re.compile(rb"platform[._](?:release|version)\b", re.IGNORECASE)
                if not any(kernel_marker.search(path.read_bytes()) for path in inputs) and not any(
                    kernel_marker.search(data) for name, data in entries.items() if name.endswith(".dist-info/METADATA")
                ):
                    metadata["format_version"] = 4
            if plugin_metadata:
                metadata.update({
                    "requires_python": plugin_metadata["requires_python"],
                })
            if manifest_metadata:
                metadata.update(manifest_metadata)
            entries["__kua__/plugin.json"] = json.dumps(
                metadata, sort_keys=True, separators=(",", ":"), ensure_ascii=True
            ).encode("utf-8")

        staged = work / "bundle.zip"
        with ZipFile(staged, "w") as archive:
            for key, contents in sorted(entries.items()):
                info = ZipInfo(key)
                info.create_system = 3
                archive.writestr(info, contents)
        os.replace(staged, output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("sources", type=Path, nargs="+")
    parser.add_argument("--project", type=Path, help="Additional pure-Python dependency project")
    parser.add_argument("--extra", action="append", default=[], help="Optional group from --project")
    parser.add_argument("--plugin-project", type=Path, help="The plugin's own PEP 621 project and [tool.kua] metadata")
    parser.add_argument("--plugin-extra", action="append", default=[], help="Optional group from --plugin-project")
    parser.add_argument("--entry", help="Python module name compiled into the native extension")
    parser.add_argument("--manifest", type=Path, help="Canonical kua-plugin.toml shared with the native target")
    parser.add_argument("--native-module", help="CMake target name listed by extension-modules in --manifest")
    parser.add_argument("--worker", type=Path)
    parser.add_argument("--worker-bootstrap", action="store_true")
    parser.add_argument("--worker-requirements", type=Path)
    args = parser.parse_args()
    package(
        args.output.resolve(), args.sources, args.project, args.extra, args.worker,
        args.plugin_project, args.plugin_extra, args.entry, args.manifest, args.native_module, args.worker_bootstrap,
        args.worker_requirements,
    )

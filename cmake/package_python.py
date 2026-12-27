"""Build the import archive for one mixed extension using its target CPython."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile, ZipInfo

UV_VERSION = "0.13.15"


def locked_dependencies(project: Path, extras: list[str], work: Path) -> Path:
    """Export the checked-in lock for this interpreter. UV_OFFLINE=1 uses only cached wheels."""
    if project.name != "pyproject.toml" or not project.with_name("uv.lock").is_file():
        raise ValueError("PYPROJECT requires pyproject.toml with an adjacent uv.lock")
    uv = shutil.which("uv")
    if not uv or subprocess.check_output([uv, "--version"], text=True).split()[1] != UV_VERSION:
        raise ValueError(f"Building locked Python packages requires uv=={UV_VERSION}")
    requirements = work / "requirements.txt"
    target = work / "packages"
    target.mkdir()
    subprocess.run(
        [uv, "export", "--locked", "--no-default-groups", "--no-emit-project", "--no-build",
         "--python", sys.executable, "--output-file", str(requirements), "--quiet",
         *(arg for extra in extras for arg in ("--extra", extra))],
        cwd=project.parent, check=True,
    )
    subprocess.run(
        [uv, "pip", "install", "--target", str(target), "--python", sys.executable,
         "--require-hashes", "--only-binary", ":all:", "--no-deps", "-r", str(requirements)],
        cwd=project.parent, check=True,
    )
    for wheel in target.glob("*.dist-info/WHEEL"):
        if "root-is-purelib: true" not in wheel.read_text(encoding="utf-8").lower().splitlines():
            raise ValueError(f"Native wheel cannot be imported from a KUA Python archive: {wheel.parent.name}")
    return target


def package(output: Path, sources: list[Path], project: Path | None = None, extras=(), worker: Path | None = None) -> None:
    entries = {}
    reserved = {"kua", output.name.removesuffix(".python.zip")}

    def add(path: Path, base: Path, name: str | None = None) -> None:
        key = name or path.relative_to(base).as_posix()
        if path.is_symlink() or not path.resolve().is_relative_to(base.resolve()):
            raise ValueError(f"File outside package: {path}")
        if key in entries or key.split("/", 1)[0].removesuffix(".py") in reserved:
            raise ValueError(f"Duplicate or reserved Python module: {key}")
        if path.suffix.lower() in {".pyd", ".so", ".dylib", ".dll", ".pth"}:
            raise ValueError(f"Unsupported native dependency or startup file: {key}")
        contents = path.read_bytes()
        if path.suffix == ".py":
            compile(contents, key, "exec")
        entries[key] = contents

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        work = Path(temp)
        if project:
            root = locked_dependencies(project, extras, work)
            for path in root.rglob("*"):
                if path.is_file() and path.relative_to(root).parts[0] not in {"bin", "Scripts"}:
                    add(path, root)
        elif extras:
            raise ValueError("EXTRAS requires PYPROJECT")
        if worker:
            if worker.suffix != ".py":
                raise ValueError("WORKER must be a Python script")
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
            else:
                raise ValueError(f"Expected a Python file or package: {source}")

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
    parser.add_argument("--project", type=Path)
    parser.add_argument("--worker", type=Path)
    parser.add_argument("--extra", action="append", default=[])
    args = parser.parse_args()
    package(args.output.resolve(), args.sources, args.project, args.extra, args.worker)

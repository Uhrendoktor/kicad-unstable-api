"""Build a deterministic, importable archive containing only Python sources."""

import argparse
from pathlib import Path
from zipfile import ZipFile, ZipInfo


def package(output: Path, sources: list[Path]) -> None:
    entries = {}
    for source in sources:
        name = source.name if source.is_dir() else source.stem
        if not name.isidentifier() or name == "kua" or name == output.name.removesuffix(".python.zip"):
            raise ValueError(f"Invalid or reserved plugin module name: {source}")
        if source.is_dir():
            if not (source / "__init__.py").is_file():
                raise ValueError(f"Python package is missing __init__.py: {source}")
            files = sorted(source.rglob("*.py"))
        elif source.suffix == ".py":
            files = [source]
        else:
            raise ValueError(f"Expected a Python file or package: {source}")
        for path in files:
            if not path.resolve().is_relative_to(source.resolve()):
                raise ValueError(f"File outside package: {path}")
            key = path.relative_to(source.parent).as_posix()
            if key in entries:
                raise ValueError(f"Duplicate Python source: {key}")
            contents = path.read_bytes()
            compile(contents, key, "exec")
            entries[key] = contents

    output.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(output, "w") as archive:
        for key, contents in sorted(entries.items()):
            info = ZipInfo(key)
            info.create_system = 3
            archive.writestr(info, contents)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("sources", type=Path, nargs="+")
    args = parser.parse_args()
    package(args.output, args.sources)

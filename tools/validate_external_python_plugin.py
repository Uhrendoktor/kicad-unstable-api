#!/usr/bin/env python3
"""Build a tiny out-of-tree plugin against KuaPythonExtensions.cmake."""

from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import sys


def run(command: list[str]) -> None:
    print("+", " ".join(command), flush=True)
    subprocess.run(command, check=True)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source-root", required=True, type=Path)
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--runtime-dir", required=True, type=Path)
    parser.add_argument("--python", type=Path, default=Path(sys.executable))
    args = parser.parse_args()

    source_root = args.source_root.resolve()
    build_dir = args.build_dir.resolve()
    runtime_dir = args.runtime_dir.resolve()
    host_suffix = ".dll" if sys.platform == "win32" else ".dylib" if sys.platform == "darwin" else ".so"
    module_suffix = ".dll" if sys.platform == "win32" else ".dylib" if sys.platform == "darwin" else ".so"
    host = runtime_dir / f"kua_python_host{host_suffix}"
    if not host.is_file():
        raise FileNotFoundError(f"built KUA Python host was not found: {host}")

    pybind11_dir = subprocess.check_output(
        [str(args.python), "-m", "pybind11", "--cmakedir"], text=True
    ).strip()
    fixture = source_root / "tests" / "fixtures" / "python-external-plugin"
    run([
        "cmake", "-S", str(fixture), "-B", str(build_dir),
        f"-DKUA_SOURCE_ROOT={source_root}",
        f"-DKUA_PYTHON_HOST_LIBRARY={host}",
        f"-DPython3_EXECUTABLE={args.python.resolve()}",
        f"-Dpybind11_DIR={pybind11_dir}",
        "-DCMAKE_BUILD_TYPE=Release",
    ])
    run(["cmake", "--build", str(build_dir), "--config", "Release",
         "--target", "kua_external_python_build_test"])

    output = build_dir / "plugins" / "kua_external_python_build_test" / "native" / "extensions"
    expected = (
        output / f"kua_external_python_build_test{module_suffix}",
        output / "kua_external_python_build_test.python.zip",
        output / f"kua_python_host{host_suffix}",
    )
    missing = [str(path) for path in expected if not path.is_file()]
    if missing:
        raise RuntimeError("external plugin build did not stage all runtime files: " + ", ".join(missing))
    print("PASS: external plugin CMake consumer built and staged the shared host and Python archive.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

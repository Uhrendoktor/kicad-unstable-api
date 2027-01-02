"""Check the architecture, loader dependencies and exports of native installer inputs."""

import struct
import subprocess
import sys


def architectures(binary):
    """Read ELF, PE, and thin or universal Mach-O machine identifiers without loading code."""
    with binary.open("rb") as stream:
        header = stream.read(64)
        if sys.platform == "win32" and header[:2] == b"MZ":
            stream.seek(struct.unpack_from("<I", header, 60)[0])
            if stream.read(4) == b"PE\0\0":
                return {struct.unpack("<H", stream.read(2))[0]}
        elif sys.platform == "linux" and header[:6] == b"\x7fELF\x02\x01":
            return {struct.unpack_from("<H", header, 18)[0]}
        elif sys.platform == "darwin":
            magic = header[:4]
            if magic == b"\xcf\xfa\xed\xfe":
                return {struct.unpack_from("<I", header, 4)[0]}
            if magic in (b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"):
                count = struct.unpack_from(">I", header, 4)[0]
                if count <= 32:
                    size = 20 if magic[-1] == 190 else 32
                    stream.seek(8)
                    return {struct.unpack_from(">I", stream.read(size))[0] for _ in range(count)}
    raise ValueError(f"Unrecognized native module {binary}")


def check_machine(binary, machine):
    codes = {
        "linux": {"x86_64": 62, "aarch64": 183},
        "win32": {"x86_64": 0x8664, "aarch64": 0xAA64},
        "darwin": {"x86_64": 0x01000007, "aarch64": 0x0100000C},
    }
    if codes[sys.platform][machine] not in architectures(binary):
        raise ValueError(f"{binary.name} does not contain {machine} code.")


def inspect_module(binary, *, proxy=False, python=False):
    major, minor = sys.version_info[:2]
    if sys.platform == "win32":
        import pefile

        with pefile.PE(str(binary)) as pe:
            symbols = {s.name.decode() for s in getattr(pe, "DIRECTORY_ENTRY_EXPORT", ()).symbols
                       if s.name} if proxy and hasattr(pe, "DIRECTORY_ENTRY_EXPORT") else set()
            libs = [record.dll.decode().lower() for record in getattr(pe, "DIRECTORY_ENTRY_IMPORT", [])]
        python_linked = f"python{major}{minor}.dll" in libs
    elif sys.platform == "darwin":
        names = subprocess.check_output(["nm", "-gU", binary], text=True) if proxy else ""
        symbols = {line.split()[-1].removeprefix("_") for line in names.splitlines() if line.strip()}
        libs = subprocess.check_output(["otool", "-L", binary], text=True)
        python_linked = f"libpython{major}.{minor}" in libs or f"/Versions/{major}.{minor}/Python" in libs
    else:
        names = subprocess.check_output(["nm", "-D", "--defined-only", binary], text=True) if proxy else ""
        symbols = {line.split()[-1].split("@")[0] for line in names.splitlines() if line.strip()}
        libs = subprocess.check_output(["ldd", binary], text=True)
        if "not found" in libs:
            raise ValueError(f"Unresolved dependency in {binary.name}\n{libs}")
        python_linked = f"libpython{major}.{minor}" in libs
    if proxy and ("KIFACE_1" not in symbols or "KUA_TestToolStep" in symbols):
        raise ValueError("Only production KUA proxies may be shipped.")
    if python and not python_linked:
        raise ValueError(f"{binary.name} must link to Python {major}.{minor}.")

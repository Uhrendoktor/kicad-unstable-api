#!/usr/bin/env python3
"""Load the Rust cdylib using the same exported C ABI symbol as the host."""
from __future__ import annotations
import argparse
import ctypes
from pathlib import Path

class HostApiPrefix(ctypes.Structure):
    pass

LOG_CALLBACK = ctypes.CFUNCTYPE(None, ctypes.c_int32, ctypes.c_char_p)
HostApiPrefix._fields_ = [
    ("abi_version", ctypes.c_uint32),
    ("struct_size", ctypes.c_uint32),
    ("host_build_tag", ctypes.c_char_p),
    ("editor_kind", ctypes.c_uint32),
    ("user_data", ctypes.c_void_p),
    ("log", LOG_CALLBACK),
]

class ExtensionApi(ctypes.Structure):
    pass

INITIALIZE = ctypes.CFUNCTYPE(ctypes.c_int32, ctypes.POINTER(HostApiPrefix))
WINDOW_CREATED = ctypes.CFUNCTYPE(None, ctypes.c_void_p)
EDITOR_RESET = ctypes.CFUNCTYPE(None, ctypes.c_uint32)
SHUTDOWN = ctypes.CFUNCTYPE(None)
ExtensionApi._fields_ = [
    ("abi_version", ctypes.c_uint32),
    ("struct_size", ctypes.c_uint32),
    ("extension_id", ctypes.c_char_p),
    ("initialize", INITIALIZE),
    ("on_editor_window_created", WINDOW_CREATED),
    ("on_editor_reset", EDITOR_RESET),
    ("shutdown", SHUTDOWN),
]

def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--library", required=True, type=Path)
    args = parser.parse_args()
    library = ctypes.CDLL(str(args.library.resolve()))
    get_extension = library.KUA_GetExtension
    get_extension.argtypes = [ctypes.c_uint32]
    get_extension.restype = ctypes.POINTER(ExtensionApi)
    assert not get_extension(999), "unsupported ABI version must return null"
    descriptor_pointer = get_extension(1)
    assert descriptor_pointer, "supported ABI version must return a descriptor"
    descriptor = descriptor_pointer.contents
    assert descriptor.abi_version == 1
    assert descriptor.struct_size == ctypes.sizeof(ExtensionApi)
    assert descriptor.extension_id == b"org.kicad.kua.rust-smoke"
    assert bool(descriptor.initialize)
    assert bool(descriptor.shutdown)
    messages: list[tuple[int, bytes]] = []
    @LOG_CALLBACK
    def log(level: int, message: bytes) -> None:
        messages.append((level, message))
    host = HostApiPrefix(
        abi_version=1,
        struct_size=ctypes.sizeof(HostApiPrefix),
        host_build_tag=b"rust-abi-test",
        editor_kind=1,
        user_data=None,
        log=log,
    )
    assert descriptor.initialize(ctypes.byref(host)) == 1
    assert messages == [(1, b"Rust cdylib extension initialized")]
    descriptor.shutdown()
    print("Rust cdylib ABI smoke passed")

if __name__ == "__main__":
    main()

"""Use UAC for a system Python in Program Files, never a user virtualenv."""

import ctypes
import subprocess
import sys
from ctypes import wintypes as win
from pathlib import Path


class _ShellExecuteInfo(ctypes.Structure):
    _fields_ = [
        ("cbSize", win.DWORD), ("fMask", win.ULONG), ("hwnd", win.HWND),
        ("lpVerb", win.LPCWSTR), ("lpFile", win.LPCWSTR), ("lpParameters", win.LPCWSTR),
        ("lpDirectory", win.LPCWSTR), ("nShow", ctypes.c_int), ("hInstApp", win.HINSTANCE),
        ("lpIDList", win.LPVOID), ("lpClass", win.LPCWSTR), ("hkeyClass", win.HKEY),
        ("dwHotKey", win.DWORD), ("hIcon", win.HANDLE), ("hProcess", win.HANDLE),
    ]


def run_elevated(args):
    shell = ctypes.WinDLL("shell32", use_last_error=True)
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    path = ctypes.create_unicode_buffer(260)
    # CSIDL_PROGRAM_FILES comes from Windows, independent of the action's environment.
    if shell.SHGetFolderPathW(None, 0x0026, None, 0, path) != 0:
        raise RuntimeError("Cannot locate Program Files.")
    python = Path(sys.base_prefix, "python.exe").resolve(strict=True)
    if not python.is_relative_to(Path(path.value).resolve()):
        raise RuntimeError("Use a writable KiCad installation or a system Python installed in Program Files.")
    request = _ShellExecuteInfo(
        cbSize=ctypes.sizeof(_ShellExecuteInfo), fMask=0x40, lpVerb="runas",
        lpFile=str(python), lpParameters=subprocess.list2cmdline(args), lpDirectory=str(python.parent), nShow=0,
    )
    if not shell.ShellExecuteExW(ctypes.byref(request)):
        raise ctypes.WinError(ctypes.get_last_error())
    handle = win.HANDLE(request.hProcess)
    try:
        code = win.DWORD()
        if kernel.WaitForSingleObject(handle, -1) != 0 or not kernel.GetExitCodeProcess(handle, ctypes.byref(code)):
            raise ctypes.WinError(ctypes.get_last_error())
        if code.value:
            raise RuntimeError("Administrator setup failed. Check the KiCad build and installation permissions.")
    finally:
        kernel.CloseHandle(handle)

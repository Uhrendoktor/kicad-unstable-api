"""Build the real PCM target on each native runner with disposable editor fixtures.

No KiCad installation, graphical session, privilege prompt or production
proxies are involved. Fixture packages are temporary and never published.
"""

import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from zipfile import ZipFile

SDK = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SDK))
from kicad_unstable_api._ipc_device import device
from kicad_unstable_api._plugin_types import validate_kiface_suffix
from kicad_unstable_api.manifest import platform_extension_suffix


def build(root):
    source, output, proxies, stock = [root / name for name in ("source", "build", "proxy", "editor")]
    for directory in (source, proxies, stock):
        directory.mkdir()
    (source / "CMakeLists.txt").write_text("""
cmake_minimum_required(VERSION 3.20)
project(desktop_probe LANGUAGES C)
include("${SDK}/cmake/KuaExtension.cmake")
kua_add_extension(probe STAGE SOURCES probe.c)
""")
    (source / "probe.c").write_text("""
#include <stdio.h>
#ifdef _WIN32
__declspec(dllexport)
#endif
int KIFACE_1(void) { return puts("Disposable test fixture"); }
""")
    (source / "kua-plugin.toml").write_text("""
[project]
name = "probe"
version = "1.0.0"
license = "MIT"
[tool.kicad-unstable-api]
manifest-version = 1
extension-id = "org.example.probe"
kua-version = "0.1.4"
extension-modules = ["native/extensions/probe"]
""")
    # Tiny schema fixtures exercise validation dispatch. The live job uses
    # KiCad's source schemas and tests the actual wxWidgets setup executable.
    for path in ("api/schemas/api.v1.schema.json", "kicad/pcm/schemas/pcm.v1.schema.json",
                 "kicad/pcm/schemas/pcm.v2.schema.json"):
        schema = source / path
        schema.parent.mkdir(parents=True, exist_ok=True)
        schema.write_text(json.dumps({"definitions": {
            "Plugin": {"required": ["actions"]}, "Package": {"required": ["versions"]},
        }}))
    for license_name in ("LICENSE", "LICENSE.GPLv3"):
        (source / license_name).write_text("Fixture")
    subprocess.run(["cmake", "-S", source, "-B", output, "-DCMAKE_BUILD_TYPE=Release",
                    f"-DSDK={SDK.as_posix()}", f"-DPython3_EXECUTABLE={sys.executable}",
                    f"-DKUA_IPC_PROXY_DIR={proxies}", f"-DKUA_KICAD_SOURCE_DIR={source}",
                    f"-DKUA_IPC_DIALOG={Path(sys.executable).resolve()}"], check=True)
    command = ["cmake", "--build", output, "--config", "Release", "--target"]
    subprocess.run([*command, "probe"], check=True)
    assert not (output / "pcm/probe.zip").exists()
    filename = "probe" + platform_extension_suffix()
    binary = (output / "native/extensions" / filename).read_bytes()
    checksums = []
    for editor in ("eeschema", "pcbnew"):
        name = f"_{editor}{validate_kiface_suffix(None)}"
        (proxies / name).write_bytes(binary)
        (stock / name).write_bytes(Path(sys.executable).read_bytes())
        checksums.append(f"{hashlib.sha256(binary).hexdigest()}  {name}")
    (proxies / "BUILD.txt").write_text("KiCad package fixture\n")
    (proxies / "SHA256SUMS").write_text("\n".join(checksums))
    env = dict(os.environ, KUA_STOCK_KIFACE_DIR=str(stock), KUA_EESCHEMA_INSTALL_DIR=str(stock),
               KUA_PCBNEW_INSTALL_DIR=str(stock))
    env.pop("KICAD_NIGHTLY_PACKAGE_VERSION", None)
    subprocess.run([*command, "probe_ipc_installer"], env=env, check=True)
    with ZipFile(output / "pcm/probe.zip") as pcm:
        assert pcm.testzip() is None
        assert json.loads(pcm.read("metadata.json"))["versions"][0]["platforms"] == [device()["system"]]
    print("Verified native PCM packaging and disposable transactions on", device())


if __name__ == "__main__":
    if len(sys.argv) > 1 and device()["machine"] != sys.argv[1]:
        raise RuntimeError(f"Runner architecture mismatch: {device()}")
    with tempfile.TemporaryDirectory(prefix="KUA test ") as directory:
        build(Path(directory).resolve())

"""Start the worker with its own installed wheels, outside embedded CPython."""

import json
import runpy
import sys
from pathlib import Path
from zipfile import ZipFile

archive = Path(sys.argv[0]).resolve()
with ZipFile(archive) as bundle:
    identity = json.loads(bundle.read("__kua__/plugin.json"))["extension_id"]
runtime = archive.parent.parent / f"{identity}.worker"
if (runtime / "kua-worker.json").is_file():
    sys.dont_write_bytecode = True
    sys.path.insert(1, str(runtime))
runpy.run_module("__kua_worker__", run_name="__main__")

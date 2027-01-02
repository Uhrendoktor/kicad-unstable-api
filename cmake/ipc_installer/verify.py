"""Check the extracted IPC installer on disposable copies of both original KIFACEs."""

import runpy
import shutil
import sys
import tempfile
from pathlib import Path


def main(output, stock):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=sys.platform == "win32") as work:
        root = Path(work) / "setup"
        plugin = output / "plugins"
        runpy.run_path(str(plugin / "setup.py"))["extract"](plugin / "payload.zip", root)
        sys.path.insert(0, str(root))
        import deploy

        deploy.target()
        folder = Path(work) / "editor"
        folder.mkdir()
        for editor in ("eeschema", "pcbnew"):
            name = f"_{editor}{deploy.KIFACE}"
            shutil.copyfile(stock / name, folder / name)
        deploy.target(folder.resolve())
        deploy.verify_originals(folder, deploy.build()["originals"])
        first = deploy.transact(folder, "install")
        assert first["kua_action"] == "installed"
        installed = folder / "kicad-unstable-api"
        worker = deploy.worker_dir(folder)
        for name in first["extensions"]:
            assert (installed / "extensions" / name).is_file()
        if (root / "worker").exists():
            assert worker.is_dir()
            deploy.check_runtime(worker)
        else:
            assert not worker.exists()
        assert deploy.transact(folder, "install")["kua_action"] == "current"
        deploy.transact(folder, "remove")
        assert not worker.exists() and not deploy.registration(folder).exists()
        assert all(not (installed / "extensions" / name).exists() for name in first["extensions"])
        assert (folder / f"_eeschema.original{deploy.KIFACE}").is_file()
        assert (folder / f"_pcbnew.original{deploy.KIFACE}").is_file()
        print("Verified installer, repair and uninstall with shared KUA retained.")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))

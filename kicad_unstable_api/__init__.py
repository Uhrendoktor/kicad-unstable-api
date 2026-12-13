"""Python integration package for KUA-backed KiCad IPC add-ons.

Keep plugin metadata in kua-plugin.toml, inspect KUA state with
get_installation_info, and use schedule_plugin_install or
schedule_plugin_uninstall while KiCad is running. These functions defer file
changes until all supplied KiCad processes have exited.

Example::

    from pathlib import Path
    from kicad_unstable_api import schedule_plugin_install

    result = schedule_plugin_install(
        install_dir=plugin_directory,
        proxy_dir=Path(__file__).parent / "native" / "matching-kicad-build",
        kua_version="0.1.0",
        plugin_manifest=Path(__file__).with_name("kua-plugin.toml"),
        host_pids=[eeschema_pid, pcbnew_pid],
    )
    if result.scheduled:
        request_graceful_kicad_shutdown()
"""

from .manifest import PluginManifest, PluginManifestError, read_plugin_manifest, write_plugin_metadata_header
from .plugin import (
    PluginInstallError,
    PluginInstallSchedule,
    get_installation_info,
    install_plugin_now,
    schedule_plugin_install,
    schedule_plugin_uninstall,
    verify_kicad_process,
)

__all__ = [
    "PluginInstallError",
    "PluginInstallSchedule",
    "PluginManifest",
    "PluginManifestError",
    "read_plugin_manifest",
    "write_plugin_metadata_header",
    "get_installation_info",
    "install_plugin_now",
    "schedule_plugin_install",
    "schedule_plugin_uninstall",
    "verify_kicad_process",
]

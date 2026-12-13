"""Python integration package for KUA-backed KiCad IPC add-ons.

For standard IPC add-ons, register_plugin and unregister_plugin discover the
current KiCad installation and visible KiCad processes using it. Supply an
explicit KiCadHostAdapter only for custom installation or process layouts.
The worker changes files only after all matching KiCad processes exit.
"""

from .manifest import PluginManifest, PluginManifestError, read_plugin_manifest, write_plugin_metadata_header
from .plugin import (
    KiCadHostAdapter,
    PluginInstallError,
    PluginInstallSchedule,
    get_installation_info,
    install_plugin_now,
    register_plugin,
    schedule_plugin_install,
    schedule_plugin_uninstall,
    unregister_plugin,
    verify_kicad_process,
)

__all__ = [
    "KiCadHostAdapter",
    "PluginInstallError",
    "PluginInstallSchedule",
    "PluginManifest",
    "PluginManifestError",
    "read_plugin_manifest",
    "write_plugin_metadata_header",
    "get_installation_info",
    "install_plugin_now",
    "register_plugin",
    "schedule_plugin_install",
    "schedule_plugin_uninstall",
    "unregister_plugin",
    "verify_kicad_process",
]

"""Python integration package for KUA-backed KiCad IPC add-ons.

Keep plugin metadata in kua-plugin.toml. Use KiCadHostAdapter to provide the
exact KIFACE directory, complete KiCad process set, and graceful-shutdown
callback from the IPC integration, then call register_plugin or
unregister_plugin. The low-level schedule_* functions remain available for
integrations that need direct control over shutdown.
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

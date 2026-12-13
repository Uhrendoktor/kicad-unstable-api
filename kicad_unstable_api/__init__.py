"""Python bootstrap helpers for KUA-backed KiCad plugins."""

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

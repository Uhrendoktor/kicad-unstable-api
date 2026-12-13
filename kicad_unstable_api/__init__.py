"""Python bootstrap helpers for KUA-backed KiCad plugins."""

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
    "get_installation_info",
    "install_plugin_now",
    "schedule_plugin_install",
    "schedule_plugin_uninstall",
    "verify_kicad_process",
]

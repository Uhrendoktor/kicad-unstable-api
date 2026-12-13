"""Public Python API for safe KUA installation from an IPC add-on.

The public layer is intentionally small. It validates user inputs, determines
whether files need changing, stages a detached operation, and returns a
schedule result. File transactions, process inspection, and worker protocol
live in focused internal modules.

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
        request_graceful_kicad_shutdown()  # Use IPC; never terminate KiCad.
"""

from __future__ import annotations

import os
from pathlib import Path
from typing import Iterable, Mapping, Sequence

from ._plugin_installation import (
    get_installation_info as _get_installation_info,
    has_extension_installation,
    install_plugin_now as _install_plugin_now,
    installation_needs_update,
    ensure_no_other_extension_owners,
)
from ._plugin_process import HostProcessSet, verify_kicad_process as _verify_kicad_process
from ._plugin_types import (
    NumericVersion,
    PluginInstallError,
    PluginInstallSchedule,
    load_plugin_bundle,
    validate_kiface_modules,
    validate_kiface_suffix,
)
from ._plugin_worker import (
    RestartOptions,
    spawn_worker,
    stage_install_request,
    stage_uninstall_request,
)


def _restart_options(
    command: Sequence[str] | None,
    cwd: os.PathLike[str] | str | None,
) -> RestartOptions:
    if command is None:
        if cwd is not None:
            raise PluginInstallError("restart_cwd requires restart_command.")
        return RestartOptions()

    arguments = tuple(command)
    if not arguments or any(not isinstance(argument, str) or not argument for argument in arguments):
        raise PluginInstallError("restart_command must be a non-empty argument list.")

    working_directory = Path(cwd).expanduser().resolve() if cwd is not None else None
    return RestartOptions(arguments, working_directory)


def get_installation_info(install_dir: os.PathLike[str] | str) -> dict[str, object]:
    """Return KUA installation status after verifying proxy and backup hashes.

    Example::

        from kicad_unstable_api import get_installation_info

        state = get_installation_info("/path/to/kicad/plugins")
        if state["installed"]:
            print("KUA version:", state["version"])

    Args:
        install_dir: Directory containing the KiCad KIFACE modules.

    Returns:
        A mapping with installed, version, install_dir, and (when installed)
        modules.

    Raises:
        PluginInstallError: If installation state or file hashes are invalid.
    """
    return _get_installation_info(install_dir)


def install_plugin_now(
    *,
    install_dir: os.PathLike[str] | str,
    proxy_dir: os.PathLike[str] | str,
    kua_version: str,
    plugin_manifest: os.PathLike[str] | str,
    modules: Sequence[str] = ("_eeschema", "_pcbnew"),
    suffix: str | None = None,
) -> dict[str, object]:
    """Synchronously install KUA and this plugin's native extension modules.

    This operation does not inspect or wait for KiCad processes. Use it only
    when every process using the target KIFACE files has already exited.
    Running IPC add-ons should use schedule_plugin_install instead.

    Example::

        install_plugin_now(
            install_dir="/path/to/kicad/plugins",
            proxy_dir="/path/to/matching-proxies",
            kua_version="0.1.0",
            plugin_manifest="/path/to/plugin/kua-plugin.toml",
        )

    Args:
        install_dir: Directory containing the target KIFACE modules.
        proxy_dir: Directory containing matching KUA proxy binaries.
        kua_version: Dotted numeric version of the KUA proxy distribution.
        plugin_manifest: Canonical kua-plugin.toml for this add-on.
        modules: KIFACE basenames to manage; only _eeschema and _pcbnew are
            supported.
        suffix: KIFACE suffix, normally .dll on Windows and .kiface elsewhere.

    Returns:
        A mapping describing the KUA action and deployed extension.

    Raises:
        PluginInstallError: If metadata, source files, ownership, or the
            existing installation cannot be validated safely.
    """
    return _install_plugin_now(
        install_dir=install_dir,
        proxy_dir=proxy_dir,
        kua_version=kua_version,
        plugin_manifest=plugin_manifest,
        modules=modules,
        suffix=suffix,
    )


def verify_kicad_process(
    pid: int,
    expected_executable: os.PathLike[str] | str | None = None,
) -> Path:
    """Verify that a PID is KiCad manager, Eeschema, or PCB Editor.

    Supplying expected_executable also requires an exact resolved-path match.

    Example::

        executable = verify_kicad_process(
            eeschema_pid,
            expected_executable="/usr/bin/eeschema",
        )
    """
    return _verify_kicad_process(pid, expected_executable)


def schedule_plugin_install(
    *,
    install_dir: os.PathLike[str] | str,
    proxy_dir: os.PathLike[str] | str,
    kua_version: str,
    plugin_manifest: os.PathLike[str] | str,
    host_pids: int | Iterable[int],
    modules: Sequence[str] = ("_eeschema", "_pcbnew"),
    suffix: str | None = None,
    expected_executables: Mapping[int, os.PathLike[str] | str] | None = None,
    restart_command: Sequence[str] | None = None,
    restart_cwd: os.PathLike[str] | str | None = None,
    log_path: os.PathLike[str] | str | None = None,
) -> PluginInstallSchedule:
    """Schedule KUA installation/update and this add-on's native deployment.

    The caller must pass every KiCad process which may have the target KIFACE
    modules loaded. PIDs are verified before scheduling and revalidated by the
    detached worker. The worker waits for all surviving hosts before changing
    files. When scheduled is true, the add-on must request a graceful shutdown
    through its IPC API; it must not terminate KiCad itself.

    Example::

        from pathlib import Path
        from kicad_unstable_api import schedule_plugin_install

        result = schedule_plugin_install(
            install_dir=plugin_directory,
            proxy_dir=Path(__file__).parent / "native" / "matching-kicad-build",
            kua_version="0.1.0",
            plugin_manifest=Path(__file__).with_name("kua-plugin.toml"),
            host_pids=[eeschema_pid, pcbnew_pid],
            expected_executables={
                eeschema_pid: "/usr/bin/eeschema",
                pcbnew_pid: "/usr/bin/pcbnew",
            },
            restart_command=["/usr/bin/kicad"],
        )
        if result.scheduled:
            request_graceful_kicad_shutdown()

    Args:
        install_dir: Directory containing the KIFACE modules to manage.
        proxy_dir: Directory containing matching KUA proxy binaries.
        kua_version: Dotted numeric version of the requested proxy build.
        plugin_manifest: Canonical TOML metadata for the add-on and its native
            modules.
        host_pids: Every running KiCad manager/editor process using this
            installation; accepts one PID or an iterable of PIDs.
        modules: KIFACE basenames to manage (_eeschema and/or _pcbnew).
        suffix: KIFACE suffix; defaults to .dll on Windows and .kiface on
            macOS/Linux.
        expected_executables: Optional mapping from PID to exact executable
            path to guard against PID reuse or the wrong KiCad build.
        restart_command: Optional argument vector for starting KiCad normally
            after the transaction succeeds. It is not executed through a shell.
        restart_cwd: Optional working directory for restart_command.
        log_path: Optional detached-worker log path.

    Returns:
        PluginInstallSchedule. scheduled is false when KUA and the plugin's
        deployed binaries are already current.

    Raises:
        PluginInstallError: If a PID, manifest, version, file, ownership
            record, or existing installation fails validation.
    """
    requested_version = NumericVersion.parse(kua_version)
    bundle = load_plugin_bundle(plugin_manifest)
    hosts = HostProcessSet.verify(host_pids, expected_executables)
    install_path = Path(install_dir).expanduser().resolve()
    proxy_path = Path(proxy_dir).expanduser().resolve()
    kiface_modules = validate_kiface_modules(tuple(modules))
    kiface_suffix = validate_kiface_suffix(suffix)
    restart = _restart_options(restart_command, restart_cwd)

    needs_kua, needs_extensions = installation_needs_update(
        install_path,
        str(requested_version.components[0]) + (
            "." + ".".join(str(part) for part in requested_version.components[1:])
            if len(requested_version.components) > 1 else ""
        ),
        bundle,
        kiface_modules,
    )
    if not needs_kua and not needs_extensions:
        return PluginInstallSchedule(
            scheduled=False,
            reason="KUA and this plugin's native modules are already up to date.",
        )

    request_path = stage_install_request(
        install_dir=install_path,
        proxy_dir=proxy_path,
        kua_version=kua_version,
        bundle=bundle,
        modules=kiface_modules,
        suffix=kiface_suffix,
        hosts=hosts,
        restart=restart,
        include_proxies=needs_kua,
    )
    helper_pid = spawn_worker(
        request_path,
        Path(log_path).expanduser().resolve() if log_path is not None else None,
    )
    return PluginInstallSchedule(
        scheduled=True,
        helper_pid=helper_pid,
        reason="Install/update scheduled after KiCad exits.",
    )


def schedule_plugin_uninstall(
    *,
    install_dir: os.PathLike[str] | str,
    plugin_manifest: os.PathLike[str] | str,
    host_pids: int | Iterable[int],
    uninstall_kua: bool = False,
    expected_executables: Mapping[int, os.PathLike[str] | str] | None = None,
    restart_command: Sequence[str] | None = None,
    restart_cwd: os.PathLike[str] | str | None = None,
    log_path: os.PathLike[str] | str | None = None,
) -> PluginInstallSchedule:
    """Schedule removal of this add-on's owned files after KiCad exits.

    KUA is retained by default because other add-ons may depend on it. Setting
    uninstall_kua true restores original KIFACE modules and is refused while
    ownership manifests for any other plugin remain.

    Example::

        from pathlib import Path
        from kicad_unstable_api import schedule_plugin_uninstall

        result = schedule_plugin_uninstall(
            install_dir=plugin_directory,
            plugin_manifest=Path(__file__).with_name("kua-plugin.toml"),
            host_pids=[eeschema_pid, pcbnew_pid],
            uninstall_kua=False,
        )
        if result.scheduled:
            request_graceful_kicad_shutdown()

    Args:
        install_dir: Directory containing managed KIFACE modules.
        plugin_manifest: The same canonical TOML manifest used at install time.
            Its extension ID identifies the native files owned by this add-on.
        host_pids: Every running KiCad process using this installation.
        uninstall_kua: Also restore the original KIFACE modules, only when no
            other plugin ownership manifests remain.
        expected_executables: Optional mapping from PID to expected executable.
        restart_command: Optional argument vector for restarting KiCad after
            successful removal.
        restart_cwd: Optional working directory for restart_command.
        log_path: Optional detached-worker log path.

    Returns:
        PluginInstallSchedule. scheduled is false when nothing owned by this
        plugin exists and KUA removal was not requested.

    Raises:
        PluginInstallError: If process identity, ownership, or KUA uninstall
            preconditions cannot be verified.
    """
    bundle = load_plugin_bundle(
        plugin_manifest,
        require_module_files=False,
    )
    hosts = HostProcessSet.verify(host_pids, expected_executables)
    install_path = Path(install_dir).expanduser().resolve()
    extension_dir = install_path / "kicad-unstable-api" / "extensions"
    restart = _restart_options(restart_command, restart_cwd)

    has_plugin_files = has_extension_installation(
        extension_dir,
        bundle.extension_id,
    )
    if not has_plugin_files and not uninstall_kua:
        return PluginInstallSchedule(
            scheduled=False,
            reason="This plugin has no managed native extensions.",
        )

    if uninstall_kua:
        info = get_installation_info(install_path)
        if not info["installed"]:
            raise PluginInstallError(
                "Cannot uninstall KUA because no managed installation exists."
            )
        ensure_no_other_extension_owners(extension_dir, bundle.extension_id)

    request_path = stage_uninstall_request(
        install_dir=install_path,
        extension_id=bundle.extension_id,
        uninstall_kua=uninstall_kua,
        hosts=hosts,
        restart=restart,
    )
    helper_pid = spawn_worker(
        request_path,
        Path(log_path).expanduser().resolve() if log_path is not None else None,
    )
    return PluginInstallSchedule(
        scheduled=True,
        helper_pid=helper_pid,
        reason="Uninstall scheduled after KiCad exits.",
    )

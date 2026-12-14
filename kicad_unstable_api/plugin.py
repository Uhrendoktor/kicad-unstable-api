"""Public Python API for safe KUA installation from an IPC add-on.

The normal registration path discovers the KiCad process that launched the IPC
add-on and all visible KiCad manager/editor processes from the same installation.
File transactions and detached-worker coordination remain in focused modules.

Example::

    from pathlib import Path
    from kicad_unstable_api import register_plugin

    result = register_plugin(plugin_dir=Path(__file__).parent)
    if result.cancelled:
        print("Restart cancelled; no files were changed.")
    elif result.scheduled:
        print(result.reason)  # Ask the user to close KiCad normally.
"""

from __future__ import annotations

import os
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Iterable, Mapping, Sequence

from ._plugin_installation import (
    get_installation_info as _get_installation_info,
    has_extension_installation,
    install_plugin_now as _install_plugin_now,
    installation_needs_update,
    ensure_no_other_extension_owners,
)
from ._plugin_process import (
    HostProcessSet,
    discover_kicad_host,
    verify_kicad_process as _verify_kicad_process,
)
from ._plugin_restart import (
    confirm_kicad_restart,
    discover_kicad_restart_command,
    ensure_graceful_close_supported,
)
from ._plugin_types import (
    NumericVersion,
    PluginInstallError,
    PluginInstallSchedule,
    load_plugin_bundle,
    validate_kiface_modules,
    validate_kiface_suffix,
)
from .manifest import PluginManifestError, read_plugin_manifest
from ._plugin_worker import (
    RestartOptions,
    spawn_worker,
    stage_install_request,
    stage_uninstall_request,
)


@dataclass(frozen=True, slots=True)
class KiCadHostAdapter:
    """Explicit override for custom KiCad installation or process layouts.

    Standard IPC add-ons do not need to construct this object: register_plugin
    discovers the launching KiCad installation and all visible KiCad processes
    using that same KIFACE directory.
    """

    install_dir: os.PathLike[str] | str
    host_pids: int | Iterable[int]
    expected_executables: Mapping[int, os.PathLike[str] | str] | None = None

    @classmethod
    def from_current_process(cls) -> KiCadHostAdapter:
        """Build an adapter from the KiCad IPC host that launched this process.

        Returns:
            An adapter containing the discovered KIFACE directory, verified
            host PIDs, and their executable paths.

        Raises:
            PluginInstallError: If this process was not launched by KiCad IPC,
                or the host installation and process set cannot be verified.
        """
        install_dir, hosts = discover_kicad_host()
        return cls(
            install_dir=install_dir,
            host_pids=hosts.pids,
            expected_executables=hosts.expected_by_pid,
        )


def _registration_manifest(
    plugin_dir: os.PathLike[str] | str,
    *,
    require_module_files: bool,
):
    root = Path(plugin_dir).expanduser().resolve()
    manifest_path = root / "kua-plugin.toml"
    try:
        manifest = read_plugin_manifest(
            manifest_path,
            require_module_files=require_module_files,
        )
    except PluginManifestError as exc:
        raise PluginInstallError(str(exc)) from exc
    return root, manifest_path, manifest


def _validate_host_adapter(host: KiCadHostAdapter) -> None:
    try:
        install_dir = os.fspath(host.install_dir)
    except (AttributeError, TypeError) as exc:
        raise PluginInstallError(
            "KiCad host adapter requires a valid KIFACE installation directory."
        ) from exc
    if not isinstance(install_dir, str) or not install_dir.strip():
        raise PluginInstallError(
            "KiCad host adapter requires a non-empty KIFACE installation directory."
        )


def register_plugin(
    *,
    plugin_dir: os.PathLike[str] | str,
    host: KiCadHostAdapter | None = None,
    proxy_dir: os.PathLike[str] | str | None = None,
    modules: Sequence[str] = ("_eeschema", "_pcbnew"),
    suffix: str | None = None,
    prompt_for_restart: bool = False,
    restart_command: Sequence[str] | None = None,
    restart_cwd: os.PathLike[str] | str | None = None,
) -> PluginInstallSchedule:
    """Install or update this IPC add-on and deploy its native extension modules.

    The standard KiCad-launched path needs only plugin_dir: KUA discovers the
    launching KiCad installation and visible manager/editor processes using
    the same KIFACE directory. Pass host only for custom layouts or controlled
    integrations. The manifest is discovered as <plugin_dir>/kua-plugin.toml;
    proxy binaries default to <plugin_dir>/native/proxy.

    By default this function is non-interactive. If work is required, it starts
    a detached worker and returns instructions for the add-on to ask the user
    to close KiCad normally. In this
    mode, keep the target installation closed until the worker has finished;
    the worker waits only for the process IDs captured at scheduling time.
    Set prompt_for_restart=True to show a built-in confirmation dialog. On
    acceptance, the worker requests a normal close of every affected KiCad
    window, waits for all recorded processes to exit, applies the update, and
    starts the KiCad project manager again. KiCad's save prompts remain under
    the user's control. Linux Wayland uses Sway or Hyprland IPC, or a wdotool
    backend that advertises PID matching and window-close support. Automatic
    Wayland close requires one unambiguous toplevel per process; ambiguous
    windows fail before any close request. A verified XWayland/X11 fallback
    may be used when available. Otherwise, close KiCad manually and keep it
    closed until the worker finishes.

    Example::

        from pathlib import Path
        from kicad_unstable_api import register_plugin

        result = register_plugin(
            plugin_dir=Path(__file__).resolve().parent,
            prompt_for_restart=True,
        )
        if result.cancelled:
            logger.info("The user cancelled; no files were changed.")
        elif result.scheduled:
            logger.info("Installer worker PID: %s", result.helper_pid)

    Args:
        plugin_dir: Directory containing this add-on's kua-plugin.toml manifest.
        host: Optional explicit host adapter for custom KiCad layouts.
        proxy_dir: Directory containing matching KUA proxy binaries. Defaults
            to native/proxy below plugin_dir.
        modules: KIFACE modules managed by KUA; defaults to Eeschema and PCB Editor.
        suffix: Optional platform-specific KIFACE suffix override.
        prompt_for_restart: Show a yes/no dialog and request graceful close and
            restart after the user accepts. Defaults to False.
        restart_command: Optional KiCad launcher command. When omitted in
            prompt mode, KUA discovers the manager executable. Pass an argument
            sequence for custom builds; commands are never run through a shell.
        restart_cwd: Optional working directory for restart_command.

    Returns:
        PluginInstallSchedule. scheduled means only that a detached worker was
        launched; it is not a live completion status. cancelled is true when
        the user declined the confirmation dialog.

    Raises:
        PluginInstallError: If host discovery, metadata validation, restart
            discovery, or safe scheduling checks fail.
    """
    selected_host = host or KiCadHostAdapter.from_current_process()
    _validate_host_adapter(selected_host)
    root, manifest_path, manifest = _registration_manifest(
        plugin_dir,
        require_module_files=True,
    )
    if not manifest.kua_version:
        raise PluginInstallError(
            "The plugin manifest must set [tool.kicad-unstable-api].kua-version "
            "to the version of the matching KUA proxy binaries."
        )
    NumericVersion.parse(manifest.kua_version)
    selected_proxy_dir = (
        Path(proxy_dir).expanduser().resolve()
        if proxy_dir is not None
        else root / "native" / "proxy"
    )
    result = schedule_plugin_install(
        install_dir=selected_host.install_dir,
        proxy_dir=selected_proxy_dir,
        kua_version=manifest.kua_version,
        plugin_manifest=manifest_path,
        host_pids=selected_host.host_pids,
        modules=modules,
        suffix=suffix,
        expected_executables=selected_host.expected_executables,
        restart_command=restart_command,
        restart_cwd=restart_cwd,
        confirm_restart=(
            (lambda: confirm_kicad_restart(
                "Installing or updating KUA and this add-on's native modules"
            ))
            if prompt_for_restart
            else None
        ),
        close_kicad=prompt_for_restart,
    )
    return result


def unregister_plugin(
    *,
    plugin_dir: os.PathLike[str] | str,
    host: KiCadHostAdapter | None = None,
    uninstall_kua: bool = False,
    prompt_for_restart: bool = False,
    restart_command: Sequence[str] | None = None,
    restart_cwd: os.PathLike[str] | str | None = None,
) -> PluginInstallSchedule:
    """Uninstall this add-on's native files and optionally remove KUA itself.

    KUA is retained by default because other add-ons may depend on it. Set
    uninstall_kua=True only when no other installed extension uses KUA.

    Set prompt_for_restart=True to ask before requesting a graceful close of
    all KiCad windows using the target installation. After every affected
    process exits and removal succeeds, the worker restarts the KiCad project
    manager. The default is False: the user closes KiCad manually and keeps it
    closed until the worker finishes. Automatic Linux Wayland close has the
    same Sway/Hyprland and capability-checked wdotool requirements as
    register_plugin, including the one-unambiguous-toplevel safety check and
    verified XWayland fallback.

    Example::

        from pathlib import Path
        from kicad_unstable_api import unregister_plugin

        result = unregister_plugin(
            plugin_dir=Path(__file__).resolve().parent,
            prompt_for_restart=True,
            uninstall_kua=False,
        )
        if result.cancelled:
            logger.info("The user cancelled; no files were changed.")
        elif result.scheduled:
            logger.info("Uninstaller worker PID: %s", result.helper_pid)

    Args:
        plugin_dir: Directory containing this add-on's kua-plugin.toml manifest.
        host: Optional explicit host adapter for custom KiCad layouts.
        uninstall_kua: Also restore the original KIFACE modules, only when no
            other plugin ownership records remain.
        prompt_for_restart: Ask for confirmation before close/remove/restart.
        restart_command: Optional custom KiCad launcher argument sequence.
            In prompt mode, the manager executable is discovered when omitted.
        restart_cwd: Optional working directory for restart_command.

    Returns:
        An immutable PluginInstallSchedule result. A declined prompt sets
        cancelled=True; scheduled=True means only that the worker was launched.
    """
    selected_host = host or KiCadHostAdapter.from_current_process()
    _validate_host_adapter(selected_host)
    _root, manifest_path, _manifest = _registration_manifest(
        plugin_dir,
        require_module_files=False,
    )
    return schedule_plugin_uninstall(
        install_dir=selected_host.install_dir,
        plugin_manifest=manifest_path,
        host_pids=selected_host.host_pids,
        uninstall_kua=uninstall_kua,
        expected_executables=selected_host.expected_executables,
        restart_command=restart_command,
        restart_cwd=restart_cwd,
        confirm_restart=(
            (lambda: confirm_kicad_restart(
                "Removing this add-on's native modules"
                + (
                    " and restoring the original KiCad KIFACE modules"
                    if uninstall_kua
                    else ""
                )
            ))
            if prompt_for_restart
            else None
        ),
        close_kicad=prompt_for_restart,
    )


def _restart_options(
    command: Sequence[str] | None,
    cwd: os.PathLike[str] | str | None,
) -> RestartOptions:
    if command is None:
        if cwd is not None:
            raise PluginInstallError("restart_cwd requires restart_command.")
        return RestartOptions()

    if isinstance(command, (str, bytes)):
        raise PluginInstallError("restart_command must be a sequence of arguments, not a string.")
    arguments = tuple(command)
    if not arguments or any(not isinstance(argument, str) or not argument for argument in arguments):
        raise PluginInstallError("restart_command must be a non-empty argument list.")

    working_directory = Path(cwd).expanduser().resolve() if cwd is not None else None
    return RestartOptions(arguments, working_directory)


def get_installation_info(
    install_dir: os.PathLike[str] | str | None = None,
) -> dict[str, object]:
    """Return verified KUA installation state.

    When called from a KiCad-launched IPC add-on, omit install_dir to discover
    the current KiCad installation automatically. Supply a path for offline
    inspection or a custom installation.

    Example::

        from kicad_unstable_api import get_installation_info

        state = get_installation_info()
        if state["installed"]:
            print("KUA version:", state["version"])

    Args:
        install_dir: Optional directory containing KiCad's KIFACE modules.
            Omit it only when running inside a KiCad-launched IPC add-on.

    Returns:
        A mapping with installed, version, install_dir, and (when installed)
        modules.

    Raises:
        PluginInstallError: If the host cannot be discovered or installation
            state and file hashes cannot be verified.
    """
    if install_dir is None:
        install_dir, _hosts = discover_kicad_host()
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
    """Verify that a PID belongs to a recognized KiCad process.

    Recognized executables are the KiCad project manager, Eeschema, and PCB
    Editor. When ``expected_executable`` is supplied, its resolved path must
    exactly match the operating-system-reported executable path.

    Example::

        executable = verify_kicad_process(
            eeschema_pid,
            expected_executable="/usr/bin/eeschema",
        )

    Args:
        pid: Positive process ID to inspect.
        expected_executable: Optional executable path that must match exactly
            after path resolution and platform case normalization.

    Returns:
        The executable path reported by the operating system.

    Raises:
        PluginInstallError: If the PID is invalid, cannot be inspected, does
            not identify KiCad, or does not match ``expected_executable``.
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
    confirm_restart: Callable[[], bool] | None = None,
    close_kicad: bool = False,
) -> PluginInstallSchedule:
    """Schedule KUA installation/update and this add-on's native deployment.

    The caller must pass every KiCad process which may have the target KIFACE
    modules loaded. PIDs are verified before scheduling and revalidated by the
    detached worker. By default the worker waits for the caller to close those
    hosts normally; keep KiCad closed until the worker has finished. Set
    close_kicad=True only with a confirmation callback; the worker then requests
    a normal window close before waiting and never kills a KiCad process.

    confirm_restart is an optional zero-argument callback. It is called only
    when a file change is actually needed and before the worker is launched.
    Returning False cancels scheduling without changing any files. Setting
    close_kicad=True requires this callback; it cannot request automatic close
    without explicit consent. The high-level register_plugin(...,
    prompt_for_restart=True) helper supplies the built-in desktop dialog.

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
        if result.cancelled:
            print("Restart cancelled; no files were changed.")
        elif result.scheduled:
            print(result.reason)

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
        restart_cwd: Optional working directory for restart_command. It requires
            an explicit restart_command.
        log_path: Optional detached-worker log path.
        confirm_restart: Optional callback invoked only when an update is
            needed. Returning False cancels without launching the worker.
        close_kicad: Ask the worker to request graceful GUI closure before
            waiting. Requires confirm_restart to obtain explicit consent; it
            never terminates KiCad processes.

    Returns:
        PluginInstallSchedule. scheduled is true only when the detached worker
        was launched; it is not a completion indicator. cancelled is true when
        confirm_restart declined the operation. scheduled is false with
        cancelled false when everything is already current.

    Raises:
        PluginInstallError: If a PID, manifest, version, file, ownership
            record, or existing installation fails validation.
    """
    NumericVersion.parse(kua_version)
    bundle = load_plugin_bundle(plugin_manifest)
    hosts = HostProcessSet.verify(host_pids, expected_executables)
    install_path = Path(install_dir).expanduser().resolve()
    proxy_path = Path(proxy_dir).expanduser().resolve()
    kiface_modules = validate_kiface_modules(tuple(modules))
    kiface_suffix = validate_kiface_suffix(suffix)
    restart = _restart_options(restart_command, restart_cwd)

    needs_kua, needs_extensions = installation_needs_update(
        install_path,
        kua_version,
        bundle,
        kiface_modules,
        kiface_suffix,
    )
    if not needs_kua and not needs_extensions:
        return PluginInstallSchedule(
            scheduled=False,
            reason="KUA and this plugin's native modules are already up to date.",
        )

    if close_kicad:
        if confirm_restart is None:
            raise PluginInstallError(
                "close_kicad=True requires a confirmation callback; use "
                "register_plugin(prompt_for_restart=True) for the built-in dialog."
            )
        ensure_graceful_close_supported(hosts)
        if restart.command is None:
            restart = RestartOptions(discover_kicad_restart_command(install_path, hosts))
    if confirm_restart is not None and not confirm_restart():
        return PluginInstallSchedule(
            scheduled=False,
            reason="Restart declined by the user; no files were changed.",
            cancelled=True,
        )

    request_path = stage_install_request(
        install_dir=install_path,
        proxy_dir=proxy_path,
        kua_version=kua_version,
        bundle=bundle,
        modules=kiface_modules,
        suffix=kiface_suffix,
        hosts=hosts,
        close_kicad=close_kicad,
        restart=restart,
    )
    helper_pid = spawn_worker(
        request_path,
        Path(log_path).expanduser().resolve() if log_path is not None else None,
    )
    return PluginInstallSchedule(
        scheduled=True,
        helper_pid=helper_pid,
        reason=(
            "Install/update scheduled. The detached worker will request a "
            "normal KiCad window close and restart the project manager after "
            "the update succeeds."
            if close_kicad
            else
            "Install/update scheduled. Close every KiCad manager/editor "
            "window using this installation normally; the worker will apply "
            "the files after those processes exit."
        ),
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
    confirm_restart: Callable[[], bool] | None = None,
    close_kicad: bool = False,
) -> PluginInstallSchedule:
    """Schedule removal of this add-on's owned files after KiCad exits.

    KUA is retained by default because other add-ons may depend on it. Setting
    uninstall_kua true restores original KIFACE modules and is refused while
    ownership manifests for any other plugin remain. close_kicad requests
    normal GUI close events only after the caller has obtained user consent.
    confirm_restart is invoked only when owned files actually need removal;
    returning False cancels without starting the worker. close_kicad=True
    requires a confirmation callback and is rejected without one. In manual
    mode, keep KiCad closed until the worker has finished.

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
            print(result.reason)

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
        restart_cwd: Optional working directory for restart_command. It requires
            an explicit restart_command.
        log_path: Optional detached-worker log path.
        confirm_restart: Optional callback invoked only when owned files need
            removal. Returning False cancels without launching the worker.
        close_kicad: Request a graceful close before waiting; requires
            confirm_restart to obtain user consent.

    Returns:
        PluginInstallSchedule. scheduled is true only when the detached worker
        was launched; it does not reflect eventual completion. cancelled is
        true when confirm_restart declined. scheduled is false with cancelled
        false when no removal is needed.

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

    if close_kicad:
        if confirm_restart is None:
            raise PluginInstallError(
                "close_kicad=True requires a confirmation callback; use "
                "unregister_plugin(prompt_for_restart=True) for the built-in dialog."
            )
        ensure_graceful_close_supported(hosts)
        if restart.command is None:
            restart = RestartOptions(discover_kicad_restart_command(install_path, hosts))
    if confirm_restart is not None and not confirm_restart():
        return PluginInstallSchedule(
            scheduled=False,
            reason="Restart declined by the user; no files were changed.",
            cancelled=True,
        )

    request_path = stage_uninstall_request(
        install_dir=install_path,
        extension_id=bundle.extension_id,
        uninstall_kua=uninstall_kua,
        hosts=hosts,
        close_kicad=close_kicad,
        restart=restart,
    )
    helper_pid = spawn_worker(
        request_path,
        Path(log_path).expanduser().resolve() if log_path is not None else None,
    )
    return PluginInstallSchedule(
        scheduled=True,
        helper_pid=helper_pid,
        reason=(
            "Uninstall scheduled. The detached worker will request a "
            "normal KiCad window close and restart the project manager after "
            "removal succeeds."
            if close_kicad
            else
            "Uninstall scheduled. Close every KiCad manager/editor window "
            "using this installation normally; the worker will remove files "
            "after those processes exit."
        ),
    )

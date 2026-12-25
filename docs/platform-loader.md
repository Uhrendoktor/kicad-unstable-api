# KIFACE proxy installation and cross-platform mechanics

## Mechanism

This prototype replaces the editor KIFACE module at the path KiCad already loads. The original module is preserved next to it with the filename:

- Windows: `_eeschema.original.dll`, `_pcbnew.original.dll`
- Linux: `_eeschema.original.kiface`, `_pcbnew.original.kiface`
- macOS: `_eeschema.original.kiface`, `_pcbnew.original.kiface`

The proxy module exports the same C entry point, `KIFACE_1`. It opens the preserved original module by absolute path, resolves that module's own `KIFACE_1`, calls the original getter and returns a forwarding KIFACE implementation to KIWAY. Every KIFACE virtual method is forwarded. The original module handle is kept alive for the process lifetime. Extension window callbacks are filtered to the primary `FRAME_SCH` or `FRAME_PCB_EDITOR`; symbol editors, viewers, choosers and dialogs are still forwarded to the original KIFACE but are not exposed as the main editor frame.

The real KiCad suffix is configured in source:
- Windows uses `CMAKE_SHARED_MODULE_SUFFIX` (normally `.dll`).
- Linux and macOS use `.kiface`.

The original module must remain in the same directory as the proxy because its dependent libraries are resolved relative to KiCad's installed layout.

## Install and uninstall from a running IPC plugin

A KIFACE module is already loaded by KiCad while the IPC Python plugin is running. Do not replace an in-use module in place.

The intended end-user flow is:
1. The Python add-on asks the native modloader to prepare an install or uninstall request.
2. A detached helper waits for the KiCad process to exit.
3. The helper atomically applies the staged replacements/restoration.
4. The user starts KiCad normally; no special launcher or startup arguments are required.

The low-level implementation lives once in `kicad_unstable_api/modloader.py`; it provides atomic KIFACE backup/swap/restore primitives, hash verification and rollback. The reusable package separates concerns: `plugin.py` is the public IPC add-on facade, `_plugin_installation.py` owns typed manifests and extension file transactions, `_plugin_process.py` verifies and waits for all supplied KiCad processes, and `_plugin_worker.py` owns the detached-worker protocol. Use the high-level scheduler from a running add-on; see [Python IPC plugin bootstrap](api/python-plugin-bootstrap.md) for the API, module responsibilities and examples. There is no separate `tools/modloader.py` implementation or wrapper.

The package verifies that every supplied PID belongs to a recognized KiCad process and waits for all supplied PIDs before changing files. The IPC add-on must still enumerate and pass every process using the target installation, request a graceful KiCad shutdown, and must not replace a loaded KIFACE module in place. Optional `restart_command` starts the normal KiCad executable after the helper succeeds; no special startup flags are added. The repository does not contain the downstream live IPC add-on itself, so the package is the reusable integration surface for that add-on rather than a hard-coded plugin modification.

The install directory is commonly protected:
- Windows may require elevation for Program Files installations.
- Linux package-managed paths may require root and AppImage/Flatpak paths may be immutable.
- macOS /Applications may require administrator authorization.

The installer currently requires write permission. It refuses to overwrite an existing backup and verifies hashes on installation and removal.

## macOS

The proxy changes files inside `KiCad.app/Contents/PlugIns`, invalidating the original application signature. This project does not currently require Developer ID signing or notarization for a local prototype, but a modified bundle must still satisfy macOS code-signing checks before it can load reliably. For a disposable CI bundle, an ad-hoc identity (`-`) can test local loadability; it does not restore Developer ID trust and is not notarization.

Do not use `codesign --deep` as a signing shortcut. The pinned KiCad `SignMacOS.cmake` explicitly warns that `--deep` is not a suitable signing strategy and signs nested frameworks, dylibs, plug-ins, executables and app bundles in a defined order. Follow that upstream sequence, then verify the completed bundle with `codesign --verify --deep --strict --verbose=3`. Hardened runtime requires a non-ad-hoc signing identity. Official distribution/Gatekeeper acceptance remains a separate Developer ID and notarization requirement; it has not been validated by the current KUA workflow.

## Windows

The official source has an optional `KICAD_WIN32_VERIFY_CODESIGN` build flag; current upstream CMake defaults it OFF. A vendor build enabling it may reject the unsigned proxy before loading it. The installer must inspect the actual build or surface the load failure and restore the original.

## Linux

The proxy is loaded with `dlopen(..., RTLD_NOW | RTLD_GLOBAL)`. The preserved original is also loaded using an absolute path and the same global visibility mode. This needs testing across distro packages, AppImage and Flatpak. Immutable package images are not supported by the in-place installer prototype.

## ABI compatibility

The forwarding class must be compiled against the exact KiCad `include/kiway.h` and matching generated headers. The KIFACE header explicitly states that virtual function order establishes the vtable sequence. A change in method order/signature or compiler ABI invalidates the proxy.

The proxy source overrides all KIFACE slots in the inspected source revision. The real-proxy CMake target includes the supplied source tree's `kiway.h`, so the compiler checks override signatures against that header. On Windows the proxy exports its own `KIFACE_1` declaration; it deliberately does not define `BUILD_KIWAY_DLL`, which would make `kiway.h` emit a second import/export-decorated declaration. This is not a generic ABI-stable loader and must be rebuilt for each supported KiCad build. A verified source/build fingerprint gate and runtime compatibility check are still required before production use.

## What CI proves

The cross-platform unit test compiles the production `KIFACE_PROXY` adapter against a narrow test-only projection of KiCad's KIFACE signatures. It does not build a separate fake KUA proxy or stand-in native API implementation. On Windows, macOS and Linux it tests:
- forwarding every KIFACE virtual slot through the production adapter implementation;
- propagating original-module load and `OnKifaceStart` failures;
- forwarding lifecycle callbacks and preserving their KiCad context/arguments;
- notifying the extension runtime only after successful native startup and non-null frame creation;
- compiling the public extension C ABI header as C and checking its append-only layout;
- Python install/restore transaction checks against a temporary fake KiCad plugin directory, including hash verification, rollback refusal and deferred installation.

The pinned Linux production workflow configures the matching KiCad source/build, compiles both production KIFACE proxies against real editor compile flags, builds the matching Eeschema and PCB Editor executables, and runs a reversible Xvfb smoke. A representative successful run is [48652965868](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48652965868). It exercised document/view/selection, native wx windows and controls, notebook and sizer operations, AUI pane state and lifecycle, menu insertion/dispatch/unbinding, and Properties-grid typed values and changing-event callbacks. Both editors exited normally through KiCad OnExit/OnKifaceEnd, stale handles were rejected, and the original KIFACE modules were restored. This is historical validation evidence, not a claim that the linked run is the latest result. The live smoke proves API calls and graceful shutdown, not pixel-level rendering or full input pass-through.

The live smoke does not provide pixel-level GAL rendering or full input pass-through proof. macOS Gatekeeper and Windows vendor signature-verification builds remain untested.

The current Windows/macOS production-proxy validation gap, native build strategy, platform import/load checks and exact acceptance matrix are documented in [the native cross-platform validation proposal](native-cross-platform-validation-proposal.md).

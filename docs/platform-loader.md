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

The [maintainer documentation map](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/README.md#validation-and-support-boundaries) separates portable CI,
exact-source production checks and full platform-production acceptance. These levels are not
interchangeable:

- **Portable cross-platform checks** exercise the production `KIFACE_PROXY` forwarding adapter
  against a narrow test-only projection of KiCad's KIFACE signatures, the public C ABI layout,
  the native module loader, unit tests and Python install/restore transactions. They do not build
  and load the complete production proxy inside KiCad on Windows or macOS.
- **Exact-source Linux checks** compile both complete KIFACE proxies against the matching pinned
  KiCad production headers and editor build flags, then run reversible Eeschema and PCB Editor
  smoke tests with diagnostics and graceful-shutdown checks. Dated run evidence is kept in the
  [native validation history](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/native-validation-history.md). The live smoke proves the exercised
  API paths and lifecycle behavior; it does not prove pixel-level GAL rendering or full native
  input pass-through.
- **Windows/macOS production acceptance** still requires native-toolchain production builds,
  module loading in both real editors, runtime diagnostics and platform-specific signing/load
  checks. See the [native cross-platform validation proposal](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/native-cross-platform-validation-proposal.md).

Do not infer full Windows/macOS production support from a passing portable adapter matrix. The
[native-loader workflow](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/.github/workflows/native-loader.yml) is the canonical CI definition;
use its latest runs and the validation-history links for current evidence rather than treating an
older run ID in this mechanics guide as the latest result.

# KiCad Unstable API

A research prototype for a cross-platform, in-process native extension runtime for KiCad.

KUA exposes a versioned C-compatible function table (KUA_HostApi) to native extension modules loaded inside the editor process. It is not an external IPC/RPC server or client; wire transport and typed conversion remain separate future work.

The goal is to expose narrow calls into existing KiCad and wxWidgets behavior—document/view access, selection, GAL overlays, windows, menus, docking, notebooks, and Properties-grid operations. Plugins retain their own UI, workflows, data models, persistence, and business logic.

## Architecture

KUA proxies the editor KIFACE modules already loaded by KiCad. The proxy loads the preserved original module, forwards the complete KIFACE interface, and manages the KUA extension runtime at editor lifecycle boundaries.

This requires no custom KiCad executable, special command-line arguments, LD_PRELOAD, or runtime process injection. Installation does replace the installed KIFACE modules, so it remains experimental and reversible.

## Important limits

- KIFACE, KiCad C++ object layouts, and wxWidgets internals are not stable ABIs. Build against the exact KiCad source/build matching the target installation.
- Cross-platform CI validates KIFACE forwarding, the public C ABI, module loading, and Python installer behavior. The complete production proxy and native API have pinned Linux production-header and live-editor coverage; equivalent Windows and macOS production-build/signing validation remains outstanding.
- The pinned live-editor smoke exercises API behavior and graceful shutdown. Pixel-level GAL rendering and full native input pass-through remain separate validation gates.
- **Current wxWidgets 3.4 candidate is not fully accepted:** exact-source run [#51760727107](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51760727107) passed the matched 3.4 toolchain, proxy build and shared-screen sheet-path control. Instrumented Eeschema smoke then confirmed that native `DefaultPane()` leaves a position-1 center pane unchanged (`default=0`); the run stopped before PCB and graceful-shutdown validation. The temporary-coordinate workaround is now implemented on open PRs [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) and [#172](https://github.com/Uhrendoktor/kicad-unstable-api/pull/172), but has not yet passed live-editor validation; their exact-source runs are still building the matching wxWidgets 3.4 development packages. See the [dated validation record](docs/native-validation-history.md#temporary-coordinate-implementation-pending-live-validation-2026-12-25). See the [dated validation record](docs/native-validation-history.md#current-wxwidgets-34-candidate--aui-preset-acceptance-remains-open-2026-12-25) and [PR #149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149). Do not use the older wxWidgets 3.2 AUI run as proof of wxWidgets 3.4 compatibility.
- The reported host build tag is provenance metadata, not an independent runtime compatibility check. Do not treat it as one.
- The in-process C ABI does not imply a stable or safe cross-process wire protocol.

## Documentation

- [Native extension developer guide](docs/api/README.md)
- [Native C11 and C++/wxWidgets examples](examples/README.md)
- [Complete host API reference](docs/api/reference.md)
- [C11 capability ABI and native C++ extension architecture (ADR 0001)](docs/adr/0001-c11-capability-abi-native-cpp-sdk.md)
- [Python IPC plugin bootstrap](docs/api/python-plugin-bootstrap.md)
- [Current capability catalogue and implementation gaps](docs/api-capability-catalog.md)
- [Historical native validation evidence](docs/native-validation-history.md)
- [KiCad loader and ABI research](docs/research.md)
- [Native Eeschema sheet-navigation proposal](docs/native-schematic-sheet-navigation-proposal.md)
- [Implementation plan](docs/implementation-plan.md)
- [KIFACE installation and platform mechanics](docs/platform-loader.md)
- [Native Windows and macOS production-proxy validation proposal](docs/native-cross-platform-validation-proposal.md)

## Build and test

Requires CMake 3.20+ and a C++17 compiler.

    cmake -S . -B build
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure
    python -m unittest discover -s tests -p "test_*.py" -v

For the exact-source KiCad proxy build and reversible Eeschema/PCB Editor smoke, follow the commands in the KIFACE platform mechanics guide. Run those tests only against a disposable KiCad installation or build tree. Do not patch a production installation.

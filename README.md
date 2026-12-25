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
- **Current wxWidgets 3.4 AUI validation:** the `DefaultPane()`-after-`CenterPane()` fix is merged in [PR #149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) and passed exact-source Eeschema + PCB Editor smoke on the pinned KiCad `984d9ebb` / wxWidgets 3.4.0 build in [run #51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557). Both editors report `default=1`, `advanced=1`, the expected caption/border/close flags, and preserved center geometry `(4,0,0,1)` after manager update; native diagnostics and graceful KIFACE shutdown passed in both. See the [dated validation record](docs/native-validation-history.md#exact-source-validation-passed-on-wxwidgets-34-2026-12-25). The Windows/macOS full production-proxy build/load/signing gate remains separate and outstanding.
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

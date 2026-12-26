# KiCad Unstable API

A research prototype for a cross-platform, in-process native extension runtime for KiCad.

KUA exposes a versioned C-compatible function table (`KUA_HostApi`) to native extension modules loaded inside the editor process. It is not an external IPC/RPC server or client; wire transport and typed conversion remain separate future work.

The goal is to expose narrow calls into existing KiCad and wxWidgets behavior—document/view access, selection, GAL overlays, windows, menus, docking, notebooks, and Properties-grid operations. Plugins retain their own UI, workflows, data models, persistence, and business logic.

## Architecture

KUA proxies the editor KIFACE modules already loaded by KiCad. The proxy loads the preserved original module, forwards the complete KIFACE interface, and manages the KUA extension runtime at editor lifecycle boundaries.

This requires no custom KiCad executable, special command-line arguments, LD_PRELOAD, or runtime process injection. Installation does replace the installed KIFACE modules, so it remains experimental and reversible.

## Important limits

- KIFACE, KiCad C++ object layouts, and wxWidgets internals are not stable ABIs. Build against the exact KiCad source/build matching the target installation.
- Cross-platform CI validates KIFACE forwarding, the public C ABI, module loading, and Python installer behavior. The complete production proxy and native API have pinned Linux production-header and live-editor coverage; equivalent Windows and macOS production-build/signing validation remains outstanding.
- The pinned live-editor smoke exercises API behavior and graceful shutdown. Pixel-level GAL rendering and full native input pass-through remain separate validation gates.
- **Current wxWidgets 3.4 Linux production validation is accepted.** The exact-source Eeschema and PCB Editor runs passed the matching build/runtime checks, both production proxies, live smoke, native diagnostics, graceful shutdown, and the AUI DEFAULT preset geometry regression. The dated evidence and remaining follow-up work are recorded in the [native validation history](docs/native-validation-history.md).
- The reported host build tag is provenance metadata, not an independent runtime compatibility check. Do not treat it as one.
- The in-process C ABI does not imply a stable or safe cross-process wire protocol.

## Documentation

The public API reference is generated exclusively from Doxygen comments attached to the C/C++ declarations in `include/kicad_unstable_api/`. Doxygen builds the landing page, capability-group overviews, type/member pages, related-type graphs and symbol search; Doxygen Awesome supplies the presentation. CI uploads the searchable HTML as the `kua-plugin-developer-docs` artifact. No external Markdown pages are consumed by the generated API site. The [maintainer documentation map](docs/README.md) remains separate and indexes architecture, source audits and native integration proposals. The [capability catalogue](docs/api-capability-catalog.md) is the source of truth for implementation status; [outstanding native integration gates](docs/native-integration-gates.md) track open acceptance boundaries.

## Build and test

Requires CMake 3.20+ and a C++17 compiler.

    cmake -S . -B build
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure
    python -m pip install ".[test]"
    python -m unittest discover -s tests -p "test_*.py" -v

For the exact-source KiCad proxy build and reversible Eeschema/PCB Editor smoke, follow the commands in the [KIFACE platform mechanics guide](docs/platform-loader.md). Run those tests only against a disposable KiCad installation or build tree. Do not patch a production installation.

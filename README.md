# KiCad Unstable API

A research prototype for a private, cross-platform in-process native extension runtime for stock KiCad installations.

The current prototype exposes a versioned C-compatible function table (`KUA_HostApi`) to native extension modules loaded inside KiCad. It is not an out-of-process IPC/RPC server or client. External transport and typed wire conversion remain unimplemented.

The longer-term goal is to make existing KiCad and wxWidgets behavior reachable to independently maintained plugins beyond what KiCad's current IPC add-on API exposes: GAL overlays, native tool/move actions, wxWindow/dialog creation and ownership, menu insertion, AUI docking, notebook-page insertion, property-grid operations, selection and document/object access. Plugins such as Blocks, JLCPCB Interface and Clippy keep their own UI, workflows, data models and business logic; KUA exposes native calls only.

## Proposed bootstrap

Proxy the editor KIFACE modules that KiCad already loads:

- Eeschema: the platform-specific _eeschema KIFACE module.
- PCB Editor: the platform-specific _pcbnew KIFACE module.

KiCad's existing KIWAY loader loads the editor module, resolves KIFACE_1, calls OnKifaceStart(), and later calls CreateKiWindow(). A proxy can load the preserved original module, return a forwarding KIFACE object, and load our independent native extension modules at the editor lifecycle boundary.

This requires no custom KiCad executable, no special command-line arguments, no LD_PRELOAD, and no runtime process injection. Users start KiCad normally. Installation does modify the installed KIFACE modules and is therefore experimental and reversible.

## Important limits

This is not a stable KiCad C++ ABI. KIFACE's virtual interface and C++ object layouts can change. Public headers are not proof that all implementations are exported from KiCad's shared libraries. The cross-platform unit test compiles the production KIFACE forwarding adapter against a narrow test-only projection of KiCad's KIFACE signature. The projection is a declaration-only compile aid for this adapter unit test; it is not used to compile or run any native HostApi implementation. It does not include stand-in implementations of the KUA HostApi; the production proxy and native API modules are built against the exact KiCad headers and binary ABI.

Cross-platform CI compiles and exercises the same `KIFACE_PROXY` forwarding adapter used in production, using a signature-only test projection for KiCad's KIFACE vtable. Separate tests compile the extension-facing C ABI header and exercise reversible installer transactions against temporary files. The pinned Linux job configures the exact KiCad source/build, builds its shared GAL library, compiles both complete production proxy faces with the real Eeschema/PCB Editor flags and generated headers from `compile_commands.json`, then loads them in both real editors under Xvfb. The proxies link `libkigal` explicitly and carry a build-tree-relative RUNPATH; the editor launcher itself does not load the GAL shared library.

This live-editor evidence supersedes earlier GAL-only validation notes. The latest pinned production validation ([48675882352](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48675882352), final tested branch commit `5ea6f00`) used KiCad source `b7066f886375b186ca8fa469de3a6382f6bba400`. It includes the PropertyGrid helper/event extraction and the stateful AUI mutation extraction; both production proxy faces compiled, live Eeschema/PCB smoke passed, native diagnostics were validated, and both editors completed graceful KIFACE shutdown. It compiled both complete production proxy modules against the matching headers and `libkigal`, built the live smoke extension, then passed in both Eeschema and PCB Editor. The `native-ui-ready` diagnostics cover document/view/selection APIs, native windows and controls, notebook pages and sizers, AUI panes, menus, and Properties-grid editing and pre-change callbacks. Both editors then exited normally through `OnExit`/`OnKifaceEnd`; stale handles were rejected and the original KIFACE modules were restored. Pixel-level rendering and mouse-event pass-through remain separate, unverified gates.

## Repository map

- docs/research.md — KiCad loader, exported symbols, and C++ API boundaries.
- docs/library-browser-provider-proposal.md — pinned KiCad library-tree/chooser/preview source audit and generic upstream provider API proposal.
- docs/symbol-editor-lifecycle-proposal.md — pinned KIWAY/Symbol Editor lifecycle audit, native LIB_ID open path, save-state limits and KUA wrapper proposal.
- docs/native-preview-renderer-proposal.md — pinned symbol/footprint preview renderer audit, export/ownership limits and independent preview-context design proposal.
- docs/native-gal-hit-test-proposal.md — pinned GAL query, EDA_ITEM hit-test, visibility/order audit and safe native item-picking contract proposal.
- docs/native-cross-probe-proposal.md — pinned KIWAY/CROSS_PROBE_CLIENT transport audit, native HighlightNets semantics, response asymmetry and safe value-only wrapper proposal.
- docs/use-case-matrix.md — requirements derived from kicad-blocks, kicad-jlcpcb-interface and kicad-clippy.
- docs/api/rust.md — Rust-only extension authoring guide and safe SDK entrypoint.
- docs/api/README.md — historical C ABI prototype guide retained while the Rust migration is in progress.
- docs/api/python-plugin-bootstrap.md — install/update KUA and deploy plugin-owned native modules from a running IPC add-on.
- kicad_unstable_api/ and pyproject.toml — reusable Python bootstrap package, pyproject-style TOML plugin-manifest reader and native metadata-header generator for IPC plugins.
- docs/api/reference.md — function-by-function reference for every current KUA_HostApi member and the shared ABI contracts.
- docs/api-capability-catalog.md — architecture/capability roadmap for windows, menus, AUI docking, notebooks, Properties grids, objects and tools; it distinguishes implemented bindings from open gaps.
- docs/platform-loader.md — platform mechanics, installation, recovery and validation plan.
- tests/native/test_kiface_contract.hpp — signature-only KIFACE projection used to compile the production forwarding adapter unit test; it does not emulate editor APIs.
- tests/native/test_extension_services.cpp — native service registry lifecycle, ownership, version lookup and reentrant notification tests.
- include/kicad_unstable_api/extension_api.h — C ABI for privately maintained native extension modules.
- src/kiface_proxy.cpp — proxy KIFACE, host API table and central UI handle/ownership registry; frame cleanup and native owner teardown stay here.
- src/extension_runtime.cpp — original KIFACE acquisition, extension discovery, ABI validation and extension lifecycle.
- src/extension_services.h/.cpp — host-managed, versioned extension service registry, owner-scoped registration and availability notifications.
- src/kiface_adapter.cpp and src/module_loader.cpp — KIFACE forwarding adapter and move-only platform module loader.
- src/editor_api.cpp — document, selection and GAL view bindings.
- src/aui_api.cpp, src/menu_api.cpp and src/window_api.cpp — AUI pane state/mutations, stateless menu-item operations, window/control and notebook operations.
- src/property_grid_api.cpp and src/property_grid_event_api.cpp — typed PropertyGrid data operations and native event callback binding/dispatch.
- src/overlay_api.cpp — stateless GAL overlay drawing/style operations; src/utf8_buffer.h — shared UTF-8 output-buffer helpers.
- kicad_unstable_api/plugin.py — small public IPC plugin bootstrap facade.
- cmake/KuaExtension.cmake — one-call native extension build and generated plugin identity header.
- include/kicad_unstable_api/plugin_metadata.h — one-line C/C++ plugin descriptor and entry-point macros.
- kicad_unstable_api/_plugin_types.py — immutable plugin, version, and schedule value types.
- kicad_unstable_api/_plugin_installation.py — typed installation manifests, ownership checks, and reversible file transactions.
- kicad_unstable_api/_plugin_process.py — platform process identity checks and multi-host waiting.
- kicad_unstable_api/_plugin_worker.py — validated detached-worker protocol and staging.
- kicad_unstable_api/modloader.py — single low-level reversible KIFACE file implementation.
- tools/build_real_kicad_proxy.py — production proxy compilation using an exact KiCad build's compilation database.
- tools/smoke_real_kicad.py — reversible Linux Eeschema/PCB Editor and native API smoke test.
- docs/implementation-plan.md — capability API, project acceptance tests, platform matrix and delivery gates.
- tests/ and .github/workflows/native-loader.yml — cross-platform KIFACE adapter/C ABI/installer tests and a pinned real-header Linux compile/live-editor job.

## Build and test

Requires CMake 3.20+ and a C++17 compiler.

    cmake -S . -B build
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure

Installer and proof-tool tests:

    python -m unittest discover -s tests -p "test_*.py" -v

## Production KiCad build and runtime smoke test

Configure the exact KiCad source checkout used to build the target editor binaries with CMake/Ninja and export its compilation database. The production proxy builder requires the source tree and that build directory:

    cmake -S /path/to/kicad -B /path/to/kicad-build -G Ninja \
      -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DKICAD_USE_PCH=OFF
    cmake --build /path/to/kicad-build --target gal
    python tools/build_real_kicad_proxy.py \
      --kicad-source /path/to/kicad \
      --kicad-build /path/to/kicad-build \
      --output-dir build/real-kicad

Build the probe extension:

    cmake -S . -B build
    cmake --build build --target kua_real_smoke_extension

On a disposable Linux KiCad build tree, the Eeschema and PCB Editor KIFACE modules and executables are in separate directories. Run the reversible smoke test under X11 (or `xvfb-run`):

    xvfb-run -a python tools/smoke_real_kicad.py \
      --eeschema-install-dir /path/to/kicad-build/eeschema \
      --pcbnew-install-dir /path/to/kicad-build/pcbnew \
      --proxy-dir build/real-kicad \
      --smoke-extension build/kua_real_smoke_extension.so \
      --eeschema /path/to/kicad-build/eeschema/eeschema \
      --pcbnew /path/to/kicad-build/pcbnew/pcbnew

The smoke runner refuses an existing managed install or an existing extension directory unless explicitly allowed. It backs up both original KIFACE modules and restores them after the run. Do not run it against a production installation.

## Status

Prototype stage. The cross-platform KIFACE adapter, C ABI and installer test matrix passes on Windows, macOS and Linux. The latest pinned production run [48675882352](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48675882352) compiled both real KIFACE proxies against KiCad source `b7066f886375b186ca8fa469de3a6382f6bba400` and passed native UI smoke in Eeschema and PCB Editor, including document/view/selection, windows/controls/notebooks/sizers, AUI, menus and Properties-grid operations. Both editors completed normal KIFACE shutdown and the runner restored the original modules. Pixel-level rendering and mouse-event pass-through, Windows production-header/signature-policy validation, and macOS production/Gatekeeper validation remain separate gates. The proxy disables queued host-to-extension GUI callbacks before invoking extension shutdown; native extension modules remain mapped until process exit to avoid dangling vtables and RTTI references. Do not install into a production KiCad installation.

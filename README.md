# KiCad Unstable API

[![Native loader CI](https://github.com/Uhrendoktor/kicad-unstable-api/actions/workflows/native-loader.yml/badge.svg?branch=main)](https://github.com/Uhrendoktor/kicad-unstable-api/actions/workflows/native-loader.yml)

**Experimental and unofficial.** KUA is a build-coupled native extension project, not an official KiCad API or a stable binary-compatibility promise.

KiCad Unstable API (KUA) is an experimental in-process extension runtime for KiCad. It is intended for developers building native extensions that need selected editor and UI capabilities without depending directly on KiCad's internal C++ classes.

KUA uses an experimental KIFACE proxy to preserve and forward the Eeschema and PCB Editor host modules. The proxy loads native extension modules inside the KiCad process and exposes KiCad functionality through a fixed-layout, versioned C capability ABI.

## What it provides

- **A versioned C ABI (v1).** A C11 interface built around a host descriptor, capability tables, opaque handles and documented operation contracts.
- **A small C++ convenience layer.** Non-owning helpers for common handle and window operations, layered over the C ABI. It does not turn KiCad's C++ implementation classes into a public ABI.
- **Native extension build support.** CMake helpers and a TOML manifest keep a plugin's identity consistent between its native module and optional IPC add-on.
- **Python bootstrap utilities.** Helpers for registering, installing and updating KUA-backed native modules from a KiCad IPC add-on. These utilities deploy native modules; they are not Python bindings to the in-process C API.
- **Optional embedded Python runtime.** Mixed extensions can share a CPython host and use generated SDK bindings in separate interpreters.
- **Buildable examples and tests.** C, C++ and mixed Python example extensions, portable ABI/adapter tests, module-loader tests and Python installer tests.

The current host ABI is organized into eight capability tables:

| Capability table | Area |
| --- | --- |
| **KUA_CoreApi** | Host-level services and diagnostics |
| **KUA_DispatchApi** | Scheduling work on the KiCad GUI thread |
| **KUA_EditorApi** | Editor, document, view and selection operations |
| **KUA_WindowsApi** | Native windows, controls and layouts |
| **KUA_MenusApi** | Menus and menu event handling |
| **KUA_DockingApi** | AUI docking panes and related state |
| **KUA_PropertiesApi** | Native PropertyGrid operations and events |
| **KUA_GraphicsApi** | Canvas, GAL graphics and overlays |

These are capability families, not a claim that every possible KiCad operation is exposed or that every operation is validated on every platform and KiCad build. The declarations in the public header define the actual ABI and each operation's result, threading, ownership and lifetime rules.

## Architecture at a glance

1. **KiCad loads the KIFACE proxy.** KUA's proxy forwards the original Eeschema or PCB Editor KIFACE behavior while providing the extension host.
2. **The host loads native modules.** Extensions are native C or C++ modules loaded into the KiCad process.
3. **The extension receives the KUA host descriptor.** It checks the ABI version and uses the capability tables available to that host.
4. **The extension owns its plugin experience.** Extensions implement their own features, windows, panels, menus, persistence and business logic. KUA supplies selected native capabilities; it is not a plugin framework that implements those workflows.

Most editor and UI operations are GUI-thread-only. Extensions should use the dispatch capability for queued GUI work and follow the documented rules for opaque handles, borrowed native objects, callback-scoped data and shutdown.

## What KUA is not

- It is **not** an official KiCad project or a stable KiCad C++ SDK.
- It does **not** expose KiCad's internal C++ object model as a supported cross-version ABI.
- It is **not** an out-of-process IPC/RPC server or client. The native extension API runs inside the KiCad process.
- The IPC bootstrap package only deploys and manages extensions. In-process Python callbacks run through the optional native host.
- It does **not** own the plugin's UI or business logic.

## Compatibility and safety

KUA depends on interfaces that KiCad does not promise to keep stable. In particular, KIFACE, KiCad C++ layouts and wxWidgets internals can change between builds.

**Build against the exact KiCad source/build and wxWidgets binary configuration used by the target installation.** Do not assume that a module built for one KiCad nightly or development build will work with another. C++ extensions that create their own UI must reuse the wxWidgets runtime already loaded by KiCad; an arbitrary system wxWidgets installation is not an equivalent substitute.

The KUA proxy replaces installed KIFACE modules. Work only with a disposable KiCad installation or build tree, keep the original modules available, and verify the rollback path before testing. Do not experiment on an installation that you cannot afford to restore.

Portable CI and local CTest runs exercise important ABI, adapter, loader and sample-lifecycle boundaries. They do not prove that the production proxy builds and loads correctly in every KiCad installation or on every platform. Changes that depend on real KiCad or wxWidgets behavior need exact-build and live-editor validation.

## Repository layout

| Path | Contents |
| --- | --- |
| [include/kicad_unstable_api/](include/kicad_unstable_api/) | Public C ABI and C++ convenience headers |
| [src/](src/) | Native proxy, extension runtime and capability implementations |
| [src/python/](src/python/) | Optional embedded CPython host and interpreter lifecycle runtime |
| [cmake/KuaExtension.cmake](cmake/KuaExtension.cmake) | CMake helper for building native extensions |
| [examples/c/](examples/c/) | C11 extension examples |
| [examples/cpp/](examples/cpp/) | C++ extension examples |
| [examples/python/](examples/python/) | Mixed C++/Python extension examples |
| [kicad_unstable_api/](kicad_unstable_api/) | Python manifest and installer/bootstrap package |
| [tests/](tests/) | Native and Python tests |
| [tests/native/python/](tests/native/python/) | Embedded runtime lifecycle and native bridge probes |
| [tools/](tools/) | Build, validation and live-KiCad test utilities |
| [docs/Doxyfile](docs/Doxyfile) | Doxygen configuration for the source-generated API reference |

## Build and run the portable checks

The default build is useful for developing and testing the portable parts of KUA. It does not install the proxy into KiCad or build the production proxy against a KiCad checkout.

### Requirements

- CMake 3.20 or newer
- A C11 and C++17 compiler
- Python 3.10 or newer
- The Python package dependencies declared in pyproject.toml

### Configure, build and test

Run these commands from the repository root:

~~~sh
python -m pip install -e ".[test]"

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure

python -m unittest discover -s tests -p "test_*.py" -v
~~~

The CMake build includes the portable C ABI and C++ helper checks, KIFACE forwarding-adapter tests, native module-loader tests and compiled C example lifecycle tests. The Python suite covers the manifest and installer/bootstrap behavior as well as repository validation checks.

### Build and test the optional mixed C++/Python runtime

The embedded runtime is part of the main CMake project but remains opt-in so native-only builds do not require CPython development files. It requires CPython 3.12+, pybind11 3.1.0, uv 0.13.15, and the pinned declaration-to-binding generator dependencies.

~~~sh
python -m pip install -r tools/python-sdk-codegen-requirements.txt pybind11==3.1.0
cmake -S . -B build/python -DCMAKE_BUILD_TYPE=Release -DKUA_BUILD_PYTHON_RUNTIME=ON
cmake --build build/python --config Release --parallel
ctest --test-dir build/python -C Release -L python --output-on-failure
~~~

The Python SDK binding header and `kua.pyi` stub are generated from [python_sdk.hpp](include/kicad_unstable_api/python_sdk.hpp). Runtime parity checks compare the complete generated surface with the loaded `kua` module. External plugin projects can use [KuaPythonExtensions.cmake](cmake/KuaPythonExtensions.cmake) and supply a compatible `KUA_PYTHON_HOST_LIBRARY` when sharing an already-built host.

A mixed-language plugin provides a canonical `kua-plugin.toml` and may provide its own `pyproject.toml` with an adjacent `uv.lock` through `kua_add_python_extension(... PLUGIN_PROJECT path/to/pyproject.toml)`. The native manifest's `[tool.kicad-unstable-api].python-entry`, CMake `ENTRY`, and (when present) `[tool.kua].python-entry` must all identify the same ASCII importable module; CMake validates the manifest while generating the native identity header, and the archive packager rejects mismatches before dependency resolution. The `[tool.kua]` table requires `api-version = 1` and `python-entry = "module_name"`; ordinary PEP 621 `[project]` dependencies and optional groups remain authoritative. Add `PLUGIN_EXTRAS` to select optional groups. KUA packages dependencies into the plugin's interpreter-local ZIP import root, using hash-verified universal pure-Python wheels only. Each archive embeds `__kua__/plugin.json`; the runtime validates its archive format, KUA Python SDK API version, canonical manifest extension ID/native target/distribution name/version and Python entry, the applicable PEP 508 marker values and CPython ABI/architecture identity before importing the Python entry. The generated native binding exposes the manifest-derived Python entry as well as identity metadata, so a tampered or mismatched archive is rejected before plugin initialization. Previously installed format-2 archives remain loadable using their API, entry and target-environment checks; formats 3 and 4 carry full canonical manifest linkage. Format 4 permits different OS kernel release and build strings for offline workers when dependency resolution is independent of those values. The Python version and architecture must still match. Platform-specific or compiled native wheels are rejected because subinterpreters do not isolate process-global native-library state. Set `UV_OFFLINE=1` to resolve from the local uv cache. A failed archive build leaves the last working ZIP unchanged. The buildable example under [examples/python/blocks/](examples/python/blocks/) demonstrates the metadata contract.

### Mixed-plugin lifecycle and UI ownership

A mixed plugin uses one native library with both the KUA extension entry point and the plugin's CPython import entry point. The C++ side owns KiCad integration and native UI; the Python side owns higher-level plugin policy and business logic. A minimal build looks like:

```cmake
kua_add_python_extension(kua_block_selection
    ENTRY blocks/blocks.py
    BINDINGS blocks/selection.cpp
    PLUGIN_PROJECT blocks/pyproject.toml)
```

The packaged `kua-plugin.toml`, `pyproject.toml` and adjacent `uv.lock` are one identity contract. The build rejects mismatched extension IDs, native targets, distribution names/versions or Python entry modules. KUA loads the native library first, validates the KUA ABI and canonical manifest identity, creates one CPython subinterpreter for that plugin, validates the private Python archive, imports the plugin's native binding from the same library, and only then imports the Python entry module and calls its optional `initialize(native)` hook.

The editor lifecycle is ordered as follows:

1. **Editor creation:** KUA publishes `kua.current_editor` and the session-scoped SDK before calling `on_editor_created()`. Selection and canvas callbacks are activated in that plugin's subinterpreter.
2. **Editor reset/replacement:** KUA revokes native subscriptions and pending GUI callbacks first, clears `kua.current_editor`, then calls `on_editor_reset()`. If `on_editor_created()` fails after partially creating UI, KUA revokes the partial session and invokes `on_editor_reset()` as rollback before reporting the original failure.
3. **Plugin unload:** KUA revokes the active editor session, calls the Python plugin's optional `shutdown()` hook, removes its imported modules and SDK state, collects interpreter-owned Python objects, and destroys the plugin subinterpreter. The native module is released with the plugin record; the shared CPython host is finalized after the last plugin unloads.

Create and retain native windows, controls, menus and AUI panes in C++ through the KUA capability clients. Python callbacks should exchange copied values and opaque SDK handles, not retain KiCad or wxWidgets object pointers. **wxPython is not required:** the Python package uses the generated `kua` SDK and plugin-owned native bindings; native UI and event ownership remain in C++. Pure-Python dependencies are isolated per plugin. Compiled/native wheels remain unsupported because subinterpreters do not isolate process-global native-library state.

The [Blocks mixed-plugin example](examples/python/blocks/) demonstrates this split: [blocks.py](examples/python/blocks/blocks.py) implements the Python editor hooks, while [selection.cpp](examples/python/blocks/selection.cpp) creates and updates the native pane through the C++ SDK. The corresponding lifecycle and callback rollback cases are exercised by [subinterpreter_probe.cpp](tests/native/python/subinterpreter_probe.cpp).

### Build KUA for stock KiCad

Compile KUA once for the exact stock KiCad package, platform and wxWidgets ABI. Every extension uses that installed proxy pair. At runtime KUA supplies the native preview widgets and forwards editor startup to KiCad’s original modules. Symbol Editor opens through KiCad’s own tools. There is no KiCad source checkout, compiler or custom editor build required on the user's machine.

The Linux build tool compiles KiCad model, widget and tool implementation objects into the private adapters using the pinned source as an SDK. This can take as long as building the editor libraries. It creates only the two KUA entry points for deployment. Supply the matching compiler, wxWidgets and KiCad build dependencies, and use an empty output directory separate from the installation.

```sh
python3 tools/build_real_kicad_proxy.py --kicad-source "$KICAD_SOURCE" \
    --kicad-build "$KUA_BUILD" --output-dir "$KUA_PROXY_DIR"
```

For Linux x86_64, run the [Native loader prototype workflow](.github/workflows/native-loader.yml) with `stock_services` enabled to build and test both proxies on the pinned Ubuntu 26.04 nightly package. The `kua-stock-proxies-linux-amd64` artifact contains the two modules, `BUILD.txt` and `SHA256SUMS`. Check the package version in `BUILD.txt` against your installation and run `sha256sum -c SHA256SUMS` from the extracted directory. The archive contains only the shared KUA host. Install each desired extension separately.

Use the reversible installer on a disposable copy of the matching package. Preserve the stock editor modules and uninstall the proxies before upgrading KiCad. Extensions that require native previews on stock KiCad should declare `kua-version = "0.1.4"` in their plugin manifest so an older installation upgrades both proxies. The optional `--core-only` mode is for forwarding and ABI checks without the model and widget services.

The main entry points are:

- [tools/export_wx_build_config.py](tools/export_wx_build_config.py) and [tools/export_wx_build_config_native_cmake.py](tools/export_wx_build_config_native_cmake.py) — export wxWidgets build metadata.
- [tools/build_real_kicad_proxy.py](tools/build_real_kicad_proxy.py) — build the proxy against a matching KiCad source/build.
- [tools/smoke_real_kicad.py](tools/smoke_real_kicad.py) — run the real-editor smoke checks.

Use the exact target build and follow the validation requirements for the editor and platform being tested. A successful portable build is not a substitute for this integration step.

## API reference and examples

The public C ABI contract starts in [extension_api.h](include/kicad_unstable_api/extension_api.h). Plugin entry-point and identity conventions are in [plugin_metadata.h](include/kicad_unstable_api/plugin_metadata.h). The C++ helpers are documented beside their declarations:

- [Core and typed Editor document clients](include/kicad_unstable_api/core_client.hpp)
- [Typed handles](include/kicad_unstable_api/typed_handles.hpp)
- [Window client](include/kicad_unstable_api/window_client.hpp)
- [Menu client](include/kicad_unstable_api/menu_client.hpp)
- [AUI client](include/kicad_unstable_api/aui_client.hpp)
- [Properties client](include/kicad_unstable_api/properties_client.hpp)
- [Canvas client](include/kicad_unstable_api/canvas_client.hpp)
- [Graphics client](include/kicad_unstable_api/graphics_client.hpp)
- [Canvas input client](include/kicad_unstable_api/canvas_input_client.hpp)
- [Python SDK declaration source](include/kicad_unstable_api/python_sdk.hpp)
- [GUI callback adapter and typed Dispatch client](include/kicad_unstable_api/gui_callback_adapter.hpp)
- [C++ convenience header](include/kicad_unstable_api/kua.hpp)

The native canvas-input C++ client wraps the existing pointer/keyboard subscription API with a move-only, GUI-thread-affine RAII owner and copied event snapshots. It adds no C ABI entries and exposes no KiCad or GAL pointers.

A failed unsubscribe keeps the callback context until removal is confirmed. The C ABI uses the same failure result for stale tokens and wrong-thread calls, so the C++ owner does not free callback state based on that result alone; a destructor that cannot confirm removal conservatively retains the context.
Move-assignment also remains non-destructive if the destination cannot unsubscribe: both source and destination owners keep their original tokens so removal can be retried.

Start with the compiled [C examples](examples/c/) or [C++ examples](examples/cpp/). Their source comments and the public declarations are the API documentation source of truth; this README is a project overview, not a replacement API reference.

### Generate the Doxygen reference locally

The generated reference is built from comments beside the public declarations and compiled examples.

~~~sh
sudo apt-get install doxygen graphviz
mkdir -p build
git clone https://github.com/jothepro/doxygen-awesome-css.git build/doxygen-awesome
git -C build/doxygen-awesome checkout 46483f1e5a70ffb9ecd3b82d0a1cd1b24edf13da

python -m pip install -r tools/python-sdk-codegen-requirements.txt
python tools/generate_python_sdk.py \\
  --header include/kicad_unstable_api/python_sdk.hpp \\
  --output-header build/docs/python-sdk-generated/kua_python_sdk_bindings.generated.hpp \\
  --output-stub build/docs/python-sdk-generated/kua.pyi
python tools/generate_doxygen_field_docs.py build/plugin-api-fields.dox
doxygen docs/Doxyfile
~~~

Open build/docs/html/index.html after generation. The Doxygen field-summary file is generated output; do not edit or commit it.

## Contributing

Issues and pull requests are welcome. For bug reports or compatibility problems, include the KiCad version and source revision, operating system, compiler, wxWidgets build configuration, the affected editor (Eeschema or PCB Editor), and a reproducible description or log. For changes to native behavior, include focused tests and distinguish portable test evidence from exact-build/live-editor evidence.

Run the portable build and test commands above before submitting changes. Keep public API contracts and examples beside the declarations and implementations they describe so that the generated reference remains synchronized with the code.

For repository maintenance or automated contributions that change code, tests, workflows or maintainer records, read [AGENTS.md](AGENTS.md) first. It defines repository-specific ownership, documentation and validation rules.

## License

There is currently no LICENSE file in this repository. The repository is publicly visible, but that alone does not grant permission to use, modify or redistribute its contents. A license must be added by the project owner before downstream users can rely on an open-source license grant.

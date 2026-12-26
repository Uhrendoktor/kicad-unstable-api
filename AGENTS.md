# Agent instructions

This file is for coding agents and maintainers, not plugin authors. Public
plugin/API documentation is authored in Doxygen comments beside the actual
declarations, implementations and compiled examples. Do not create copied
Markdown API manuals or README example walkthroughs.

Maintainer-only Markdown records are intentionally retained under `docs/`:
acceptance ledgers, dated validation history, ADRs, source audits, implementation
plans and native integration proposals. These are not plugin-author manuals and
must not be added to Doxygen INPUT. Small Markdown source-reference stubs may
remain to keep durable issue links resolvable; they must point to the owning
source comments and must not duplicate API contracts.

## Project boundary

KUA is an experimental in-process native extension runtime for KiCad. A proxy
preserves and forwards the Eeschema and PCB Editor KIFACE modules and exposes a
fixed-layout, versioned C capability ABI to native extensions loaded inside the
KiCad process.

The C header `include/kicad_unstable_api/extension_api.h` is the authoritative
ABI v1 contract: exact struct layout, field order, callback types, function
pointer signatures and per-operation comments. `plugin_metadata.h` defines
the exported module macros. The small C++ convenience headers are layered
over the C ABI; they do not expose KiCad C++ implementation classes or own
native objects. Python IPC add-ons may deploy a native extension but do not
become an in-process callback transport.

KIFACE, KiCad C++ layouts and wxWidgets internals are not stable ABIs. Build
against the exact KiCad source/build and wxWidgets binary configuration used by
the target installation. Test only in disposable KiCad install/build trees.
The installer replaces KIFACE modules and must remain reversible.

## Documentation policy

- Put documentation directly beside the declaration or implementation it
  describes. Use Doxygen `@brief`, `@details`, `@param`, `@return`,
  `@see`, `@example`, `@ingroup` and `@page` comments.
- Put each example walkthrough in the actual compiled `.c` or `.cpp` file.
  Keep source comments concise and synchronized with the implementation.
- Use Doxygen groups for capability families, `@see` for related types, and
  real class/member declarations for inheritance/member navigation. Do not
  invent C++ interfaces or relationships that do not exist in the source.
- The API validator parses the public C header and checks the 188 capability
  operations, parameter names/order, return documentation, example paths and
  the C ABI type/enum/callback/macro inventory. Do not weaken it to make a site
  build pass.
- The Doxygen field-summary generator reads the same source comments through
  the validator's AST parser. Its `build/plugin-api-fields.dox` output is
  generated during CI and must never be edited or committed by hand.
- Do not add `*.md` files to Doxygen INPUT. The public website must be
  reproducible solely from source comments and buildable examples.
- Keep maintainer acceptance/provenance records and issue-linked source audits
  under `docs/`; these are separate from the plugin-author site. Do not delete
  them as part of source-only API documentation migration.

## Build and validation

Portable development checks:

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python -m unittest discover -s tests -p "test_*.py" -v
python tools/validate_public_api_docs.py
PYTHONPATH=. python tools/validate_cpp_sdk_docs.py
```

Generate the styled site from the repository root:

```sh
sudo apt-get install doxygen graphviz
python -m pip install -r docs/requirements.txt
git clone https://github.com/jothepro/doxygen-awesome-css.git build/doxygen-awesome
git -C build/doxygen-awesome checkout 46483f1e5a70ffb9ecd3b82d0a1cd1b24edf13da
python tools/generate_doxygen_field_docs.py build/plugin-api-fields.dox
doxygen docs/Doxyfile
```

Open `build/docs/html/index.html`. The `Plugin developer documentation`
GitHub Actions workflow runs the validators, generates member summaries,
builds the site and uploads the HTML artifact. It does not publish to GitHub
Pages.

Portable ABI/adapter CI does not prove a full production proxy build and load
inside every platform's KiCad installation. Exact-source live-editor checks
must use the matching KiCad build and a disposable installation. Do not report
a capability as accepted merely because its declaration, example or portable
test exists. Pixel-level GAL rendering, complete native input pass-through,
authoritative visible/topmost item picking and platform signing/deployment
are separate acceptance boundaries.

## Active ownership and coordination

Check GitHub Issues and open PRs before changing shared code or documentation.
Preserve concurrent work by fetching the latest branch head and using
expected-SHA guarded updates. A maintainer/root-task instruction may explicitly
authorize taking over, synchronizing or repairing any branch; when authorized,
preserve all functional changes, resolve dependencies, and validate the new
head rather than treating historical ownership labels as a block.

- [#3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3) is the
  root acceptance ledger.
- [#31](https://github.com/Uhrendoktor/kicad-unstable-api/issues/31) tracks
  consumer selection/document notifications.
- [#117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117)
  tracks C++ SDK and callback semantic depth.
- [#148](https://github.com/Uhrendoktor/kicad-unstable-api/issues/148)
  is the supervisor coordination ledger.

Important coupled workstreams (coordination metadata, not permission barriers):
- PR [#195](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195)
  changes the shared native-loader/live-runner workflow.
- PR [#223](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223)
  adds the C++ RAII selection-subscription implementation and live tests.
- Project net-class, document-field and cross-probe work is sequenced in
  PRs [#201](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201),
  [#138](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138), and
  [#145](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145). PR #139
  is a superseded duplicate.

The selection observer close-veto lifecycle remains an integration gap. KUA
revokes selection observers at close-begin before KiCad makes its close/veto
decision. The public C window-event API exposes SHOWN/HIDDEN/DESTROYING but no
close-cancelled event, so an extension cannot reliably know when to re-subscribe
after a veto. A C++ plugin can technically investigate wxWidgets event binding
through a borrowed `wxWindow*`, but this is not a documented or validated
close-outcome mechanism until exact wxWidgets 3.4.0 ordering and borrowed-window
lifetime safety are proven. During KIFACE shutdown, host revocation happens
before extension shutdown; a stale RAII token returning -1 is distinct from a
failed live-token unsubscribe. Do not invent a KUA-owned close state machine.

Acceptance status is live in Issues [#3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3),
[#31](https://github.com/Uhrendoktor/kicad-unstable-api/issues/31) and
[#117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117). Do not
copy static checklist counts into this instruction file; read the current
issue bodies before reporting status.


## Optional mixed C++/Python runtime validation

The CPython runtime is integrated into the root CMake project and is opt-in. For its portable tests, install CPython 3.12+, pybind11 3.1.0 and the pinned generator dependencies, then run:

```sh
python -m pip install -r tools/python-sdk-codegen-requirements.txt pybind11==3.1.0
cmake -S . -B build/python -DKUA_BUILD_PYTHON_RUNTIME=ON \
  -DPython3_EXECUTABLE="$(command -v python)" \
  -Dpybind11_DIR="$(python -m pybind11 --cmakedir)"
cmake --build build/python --target kua_python_examples kua_subinterpreter_probe kua_bridge_probe
ctest --test-dir build/python -R "kua_python_native_bridge|kua_embedded_python_subinterpreters" --output-on-failure
```

The Python SDK generator reads declarations from `include/kicad_unstable_api/python_sdk.hpp`; generated bindings and `kua.pyi` are build outputs. The subinterpreter probe checks their complete API parity against the imported module. Keep this optional runtime check separate from exact-source live-editor acceptance.

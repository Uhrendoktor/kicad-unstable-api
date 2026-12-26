# Agent instructions for kicad-unstable-api

This file is for coding agents and maintainers. It is not plugin-author documentation.
All human-facing API and developer documentation is authored in source comments and
rendered by the Doxygen/Doxygen Awesome workflow. Do not add a separate Markdown
manual, API table, example walkthrough or copied signature reference.

## Project boundary

KUA is an experimental in-process native extension runtime for KiCad. A proxy
preserves and forwards the existing Eeschema and PCB Editor KIFACE modules, then
exposes a fixed-layout, versioned C capability ABI to native extension modules
loaded inside the KiCad process.

The C header `include/kicad_unstable_api/extension_api.h` is the authoritative
ABI v1 contract: exact struct layout, field order, callback types, function
pointer signatures and per-operation comments. `plugin_metadata.h` defines
the exported module macros. The small C++ convenience headers are layered over
the C ABI; they do not expose KiCad C++ implementation classes or own native
objects. Python IPC add-ons may deploy a native extension but do not become an
in-process callback transport.

KIFACE, KiCad C++ layouts and wxWidgets internals are not stable ABIs. Build
against the exact KiCad source/build and wxWidgets binary configuration used by
the target installation. Test only in disposable KiCad install/build trees.
The installer replaces KIFACE modules and must remain reversible.

## Documentation policy

- Put documentation directly beside the declaration or implementation it
  describes. Use Doxygen `@brief`, `@details`, `@param`, `@return`,
  `@see`, `@example`, `@ingroup`, and `@page` comments.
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
- Markdown is reserved for AI-agent instructions. Keep this file and the brief
  root README; do not reintroduce user-facing Markdown manuals or README
  walkthroughs. The site workflow must not include `*.md` as Doxygen input.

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
GitHub Actions workflow runs the validators, generates the member summaries,
builds the site and uploads the HTML artifact. It does not publish to GitHub
Pages.

Portable ABI/adapter CI does not prove a full production proxy build and load
inside every platform's KiCad installation. Exact-source live-editor checks
must use the matching KiCad build and disposable installation. Do not report a
capability as accepted merely because its declaration, example or portable
test exists. Pixel-level GAL rendering, complete native input pass-through,
authoritative visible/topmost item picking and platform signing/deployment are
separate acceptance boundaries.

## Active ownership and coordination

Check GitHub Issues and open PRs before changing shared code or documentation.
Avoid modifying branches owned by other agents; stack an independent follow-up
rather than rebasing or pushing onto an active branch.

- Issue [#3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3) is the
  root acceptance ledger.
- Issue [#31](https://github.com/Uhrendoktor/kicad-unstable-api/issues/31) tracks
  consumer selection/document notifications.
- Issue [#117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117)
  tracks C++ SDK and callback semantic depth.
- Issue [#148](https://github.com/Uhrendoktor/kicad-unstable-api/issues/148)
  is the supervisor coordination ledger.

Owner-controlled workstreams:
- PR [#195](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) owns
  the shared native-loader/live-runner workflow.
- PR [#223](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) owns
  the C++ RAII selection-subscription implementation and its real-editor tests.
- The project net-class, document-field and cross-probe feature sequence is
  tracked by PRs [#201](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201),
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
failed live-token unsubscribe. See source history and Issues #31/#117 rather than
inventing a KUA-owned close state machine.

At the latest recorded checkpoint, root acceptance was 67/75, consumer
acceptance 33/59, and SDK acceptance 18/35. These counts can change; re-read
the issue bodies before reporting status.

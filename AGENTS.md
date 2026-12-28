# Agent instructions

Read this file before changing code, tests, workflows, or maintainer records. For the project overview and build workflows, see [README.md](README.md).

## Scope and invariants

KUA is an experimental in-process native extension runtime for KiCad. It forwards the Eeschema and PCB Editor KIFACE modules and exposes a versioned C capability ABI to native extensions loaded inside KiCad.

- [`extension_api.h`](include/kicad_unstable_api/extension_api.h) is the authoritative ABI v1 contract: layouts, field order, callbacks, function pointers and operation semantics. [`plugin_metadata.h`](include/kicad_unstable_api/plugin_metadata.h) defines module metadata exports.
- KiCad C++ implementation types and object pointers are not an extension ABI. Keep volatile KiCad integration inside the exact-build KUA host adapter. The C++ SDK is a thin facade over the C ABI; the only documented native pointer exception is the borrowed wxWidgets parent described by [ADR 0001](docs/adr/0001-c11-capability-abi-native-cpp-sdk.md).
- Build against the exact KiCad source/build and wxWidgets binary configuration used by the target installation. Test only in disposable KiCad install/build trees; the installer must remain reversible.

## Documentation rules

- Author public API contracts beside their declarations and implementations with Doxygen comments. Keep runnable examples in the compiled `.c`/`.cpp` files. Do not create copied Markdown API manuals or README walkthroughs.
- Do not add Markdown to Doxygen INPUT. The website and field summaries must be reproducible from source comments and buildable examples. Generated bindings, stubs and site outputs are build artifacts; do not edit or commit them by hand.
- `docs/` is maintainer documentation, not the plugin-author site. Preserve ADRs, acceptance ledgers, dated validation evidence, source audits and integration proposals. Use [docs/README.md](docs/README.md) for navigation. The small `docs/api/*.md` pages are legacy source-reference stubs retained for issue/provenance links; do not turn them into duplicate API manuals.

## Validation and evidence

Run the portable checks relevant to the change:

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python -m unittest discover -s tests -p "test_*.py" -v
python tools/validate_public_api_docs.py
PYTHONPATH=. python tools/validate_cpp_sdk_docs.py
```

Portable ABI/adapter tests do not prove a production proxy build or load inside KiCad. Use the matching KiCad source, compiler and wxWidgets build for exact-source/live-editor validation. A declaration, source audit, mock or portable test alone does not accept a native capability. Keep rendered GAL behavior, authoritative visible/topmost picking, interactive move/commit and platform signing/deployment separate from their upstream or production acceptance gates.

## Coordination and current records

Before editing shared code or documentation, inspect current Issues and open PRs, preserve concurrent work, and update from the latest branch head with SHA-guarded operations.

- [Issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3) is the root acceptance ledger.
- [Issue #31](https://github.com/Uhrendoktor/kicad-unstable-api/issues/31) tracks Blocks-facing native API gaps.
- [Issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117) tracks the C ABI and C++ SDK.
- Read the live issue bodies before reporting status. Do not copy checklist counts or transient PR ownership into this file.

Use the maintained records for detail: [capability catalogue](docs/api-capability-catalog.md) for operation status, [integration gates](docs/native-integration-gates.md) for outstanding acceptance boundaries, [validation history](docs/native-validation-history.md) for dated evidence, and [native integration audits](docs/native-integration-boundaries.md) / [UI and platform audits](docs/native-ui-platform-audits.md) for source-backed proposals.

Selection-observer lifecycle is implemented and exact-source accepted in [PR #223](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223), with the paired Eeschema/PCB run [#52113383064](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/52113383064). At primary-frame close-begin, the host pauses sampling but preserves the observer token through KiCad's close decision; a veto resumes the same token from a fresh snapshot, while accepted frame destruction revokes it. The C++ `kua::selection_subscription` owns the token, not callback `user_data`; keep callback state alive until reset succeeds and any in-flight callback returns. KIFACE shutdown revokes the host before extension shutdown; distinguish a stale token from a failed live-token unsubscribe. The embedded Python SDK also exposes `EditorContext.subscribe_selection(callback)`, returning a `SelectionSubscription` with explicit `reset()`; `examples/python/blocks/blocks.py` and the Python SDK smoke exercise that owner lifecycle.

For the Blocks GAL integration, `.github/workflows/native-loader.yml` pins `BLOCKS_REVISION` to the exact consumer commit tested by `kicad-blocks` CI. Advance that pin only with the corresponding Blocks integration revision; the live capture is a separate acceptance gate from portable/package CI.

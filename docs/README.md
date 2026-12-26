# Maintainer records and audit map

This directory contains maintainer-only records. It is not part of the public
plugin-author site. Public API and example documentation is generated from
Doxygen comments in the actual declarations, implementations and compiled
examples; see [AGENTS.md](../AGENTS.md) for the documentation contract.

## Acceptance and evidence

- [Outstanding native integration gates](native-integration-gates.md) — current
  acceptance state, dependency boundaries and required live-editor evidence.
- [Native validation history](native-validation-history.md) — dated CI,
  production-build and live-editor evidence.
- [Capability catalogue](api-capability-catalog.md) — operation-to-native
  behavior mapping and implementation/acceptance status.
- [Public contract inventory](api/public-contract-inventory.md) — source-AST
  inventory and documentation audit rules.
- [Root acceptance issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3),
  [consumer issue #31](https://github.com/Uhrendoktor/kicad-unstable-api/issues/31),
  and [SDK issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117)
  remain the live project checklists.

## Architecture and implementation

- [ADR 0001: C11 capability ABI and native C++ SDK](adr/0001-c11-capability-abi-native-cpp-sdk.md)
- [Implementation plan](implementation-plan.md)
- [Use-case matrix](use-case-matrix.md)
- [Research notes](research.md)
- [Platform loader mechanics](platform-loader.md)

## Native integration proposals and source audits

These records describe requested KiCad-owned services and acceptance boundaries.
They are proposals/audits, not evidence that KUA implements the behavior.

- [Native tool dispatch](native-tool-dispatch-proposal.md)
- [KIFACE request boundary](native-kiface-api-request-boundary.md)
- [Native document operations](native-document-operations-proposal.md)
- [Schematic sheet navigation](native-schematic-sheet-navigation-proposal.md)
- [Cross-probe and highlight](native-cross-probe-proposal.md)
- [GAL hit testing](native-gal-hit-test-proposal.md)
- [Native preview rendering](native-preview-renderer-proposal.md)
- [Library-browser provider](library-browser-provider-proposal.md)
- [Symbol Editor lifecycle](symbol-editor-lifecycle-proposal.md)
- [Symbol Editor document state](symbol-editor-document-state-audit.md)
- [Selection observer close-veto lifecycle](native-selection-observer-close-veto-proposal.md)
- [Cross-platform production validation](native-cross-platform-validation-proposal.md)

## Public source contracts

The public C ABI and C++ helper contracts live with the code:

- [C ABI](../include/kicad_unstable_api/extension_api.h)
- [Typed handles](../include/kicad_unstable_api/typed_handles.hpp)
- [C++ window client](../include/kicad_unstable_api/window_client.hpp)
- [C++ menu client](../include/kicad_unstable_api/menu_client.hpp)
- [C++ AUI client](../include/kicad_unstable_api/aui_client.hpp)
- [C++ Properties client](../include/kicad_unstable_api/properties_client.hpp)
- [GUI callback adapter](../include/kicad_unstable_api/gui_callback_adapter.hpp)

## Validation commands

Install the optional test dependencies before running the Python suite:

```sh
python -m pip install ".[test]"
python -m unittest discover -s tests -p "test_*.py" -v
```

Do not add these maintainer records to Doxygen INPUT or replace them with copied
plugin-facing manuals. Keep issue links and provenance durable when reorganizing
this directory.

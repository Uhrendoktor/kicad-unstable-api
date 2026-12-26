# Maintainer documentation index

This directory contains maintainer-facing architecture decisions, implementation records, source audits and validation evidence. It is not a second plugin-author manual.

For the project overview, build instructions and contributor entry point, start with the [repository README](../README.md). For the normative extension contract and examples, use the public declarations and the generated Doxygen reference. The small pages under api/ are retained only where existing issue and provenance links depend on their paths.

## Current implementation and acceptance

- [Native integration gates](native-integration-gates.md) — current cross-platform, live-editor and capability acceptance boundaries.
- [Native validation history](native-validation-history.md) — dated CI, production-build and live-editor evidence.
- [Capability catalogue](api-capability-catalog.md) — operation-to-native behavior mapping and implementation status.
- [Public contract inventory](api/public-contract-inventory.md) — automated declaration and documentation coverage.

The live project checklists remain [root issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3), [consumer issue #31](https://github.com/Uhrendoktor/kicad-unstable-api/issues/31) and [SDK issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117).

## Architecture and requirements

- [ADR 0001: C11 capability ABI and native C++ SDK](adr/0001-c11-capability-abi-native-cpp-sdk.md)
- [Implementation plan and use-case requirements](implementation-plan.md) — includes the original point-in-time requirements matrix.
- [Research notes](research.md) — historical feasibility and loader research snapshot.
- [Platform loader compatibility record](platform-loader.md)

## Native integration audits and proposals

These records describe specific KiCad-owned services, source boundaries and acceptance tests. A proposal is not evidence that KUA implements or has validated the behavior.

- [Native action discovery and dispatch](native-tool-dispatch-proposal.md)
- [KIFACE internal API-request boundary](native-kiface-api-request-boundary.md)
- [Native document operations and project state](native-document-operations-proposal.md)
- [Schematic sheet navigation](native-schematic-sheet-navigation-proposal.md)
- [Cross-probe and net highlight](native-cross-probe-proposal.md)
- [GAL item hit-testing](native-gal-hit-test-proposal.md)
- [Native preview rendering](native-preview-renderer-proposal.md)
- [Library-browser provider](library-browser-provider-proposal.md)
- [Symbol Editor lifecycle and document state](symbol-editor-lifecycle-proposal.md)
- [Selection observer close-veto lifecycle](native-selection-observer-close-veto-proposal.md)
- [Cross-platform production validation](native-cross-platform-validation-proposal.md)

## Source of truth

The public C ABI is declared in [extension_api.h](../include/kicad_unstable_api/extension_api.h). C++ convenience contracts live beside their declarations in [include/kicad_unstable_api/](../include/kicad_unstable_api/). API and example documentation is generated from source comments; do not add copied Markdown API manuals or add these maintainer records to Doxygen INPUT.

## Validation commands

Install the optional test dependencies before running the Python suite:

~~~sh
python -m pip install ".[test]"
python -m unittest discover -s tests -p "test_*.py" -v
~~~

Keep this index focused on navigation. Detailed acceptance evidence belongs in the relevant ledger or source audit.

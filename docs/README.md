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

The detailed source audits are grouped into two maintained volumes:

- [Native integration boundaries and source audits](native-integration-boundaries.md) — KIFACE request dispatch, native actions, document operations, sheet navigation, cross-probe, Symbol Editor lifecycle and selection-observer teardown.
- [Native UI and platform source audits](native-ui-platform-audits.md) — GAL hit-testing, preview rendering, library-browser providers and Windows/macOS production validation.

## Source of truth

The public C ABI is declared in [extension_api.h](../include/kicad_unstable_api/extension_api.h). C++ convenience contracts live beside their declarations in [include/kicad_unstable_api/](../include/kicad_unstable_api/). API and example documentation is generated from source comments; do not add copied Markdown API manuals or add these maintainer records to Doxygen INPUT.

## Validation commands

Install the optional test dependencies before running the Python suite:

~~~sh
python -m pip install ".[test]"
python -m unittest discover -s tests -p "test_*.py" -v
~~~

Keep this index focused on navigation. Detailed acceptance evidence belongs in the relevant ledger or source audit.

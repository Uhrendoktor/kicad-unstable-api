# Maintainer documentation

This directory contains maintainer records, not a second plugin-author API manual. Read only the page or section needed for the task; the large audit and history volumes are not general onboarding material.

For project overview and build instructions, start with the [repository README](../README.md). The public contract is the [C ABI header](../include/kicad_unstable_api/extension_api.h), the C++ contracts live beside their declarations under [include/kicad_unstable_api](../include/kicad_unstable_api/), and the generated Doxygen site is the public reference. The small `docs/api/*.md` pages are legacy source-reference stubs retained for issue/provenance links.

## Current contracts and status

- [ADR 0001](adr/0001-c11-capability-abi-native-cpp-sdk.md) — accepted C11 ABI, C++ SDK and wxWidgets boundary.
- [Capability catalogue](api-capability-catalog.md) — operation-to-native mapping and merged API inventory. Check the live PRs before treating an unmerged change as accepted.
- [Native integration gates](native-integration-gates.md) — technical acceptance boundaries. Its dated continuation sections are historical snapshots; current acceptance and ownership live in [root issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3), [consumer issue #31](https://github.com/Uhrendoktor/kicad-unstable-api/issues/31) and [SDK issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117).
- [Public contract inventory](api/public-contract-inventory.md) — API documentation coverage checks.

## Source audits and validation evidence

These are large, feature-specific records. Open only the relevant heading and its newest re-verification; do not read an entire volume for general status.

- [Native integration boundaries](native-integration-boundaries.md) — KIFACE request routing, action dispatch, documents, sheet navigation, cross-probe, Symbol Editor and lifecycle boundaries.
- [Native UI and platform audits](native-ui-platform-audits.md) — GAL picking, preview/provider integration and native Windows/macOS validation.
- [Native validation history](native-validation-history.md) — chronological CI, production-build and live-editor evidence. It is an archive, not current status.

## Historical and compatibility records

- [Implementation plan](implementation-plan.md) — original use-case and delivery-plan snapshot; not the live implementation checklist.
- [Research notes](research.md) — initial KiCad source/feasibility snapshot from 2026-11-23; later feature-specific audits above are the current source analysis.
- [Platform loader](platform-loader.md) — compatibility stub; current loader/build instructions are in the platform audit, validation history and [native-loader workflow](../.github/workflows/native-loader.yml).

## Validation

Install optional test dependencies before running the Python suite:

```sh
python -m pip install ".[test]"
python -m unittest discover -s tests -p "test_*.py" -v
```

Keep this index navigational. Public API documentation belongs beside source declarations; do not add copied Markdown API manuals or maintainer records to Doxygen INPUT.

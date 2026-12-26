# Maintainer documentation map

Plugin authors should use the generated Doxygen API site, built exclusively from the Doxygen comments attached to public C/C++ declarations. Its landing page, capability overviews, type/member pages, related-type links, examples and symbol search are generated from source comments; no external Markdown pages are inputs to that site. The `kua-plugin-developer-docs` GitHub Actions artifact contains the searchable HTML.

This page is the maintainer-oriented documentation map. It routes maintainers to the contract, validation evidence, architecture records and source-backed integration proposals. The [root README](../README.md) provides the short project overview; the [capability catalogue](api-capability-catalog.md) is the authoritative status inventory.

## Start here

| Goal | Start with |
| --- | --- |
| Understand what KUA is and its safety/compatibility limits | [Project overview](../README.md) |
| Write a native C11 extension | Public declaration comments in [extension_api.h](../include/kicad_unstable_api/extension_api.h), then the canonical C11 examples in [examples](../examples/README.md) |
| Build a working extension example | [Examples guide](../examples/README.md) |
| Use C++ and wxWidgets for extension-owned UI | [C++/wxWidgets section of the developer guide](api/README.md#c-and-wxwidgets) and the [C++ example source](../examples/cpp/wx_panel_extension.cpp) |
| Integrate a Python IPC add-on with native extension deployment | [Python plugin bootstrap](api/python-plugin-bootstrap.md) |
| Build, install, diagnose or roll back the KIFACE proxy | [Platform and loader mechanics](platform-loader.md) |
| Check whether a capability is implemented and what evidence exists | [API capability catalogue](api-capability-catalog.md) and [validation history](native-validation-history.md) |
| Understand an unfinished native integration | The relevant proposal under [native integration proposals](#native-integration-and-open-boundaries) |

## Public API and extension authoring

- [Native extension developer guide](api/README.md) — ABI v1 usage, initialization and shutdown, extension identity, CMake integration, C11 examples, direct wxWidgets use and the companion Python deployment helper.
- [Public C ABI declarations](../include/kicad_unstable_api/extension_api.h) — the sole source for the C function tables, structures, enums, parameter/return contracts and canonical example links. The generated Doxygen site renders the member/type indexes from these comments.
- [C11 and C++/wxWidgets examples](../examples/README.md) — example catalogue and build instructions.
- [C++/wxWidgets sample source](../examples/cpp/wx_panel_extension.cpp) — a native C++ extension using the borrowed wxWindow helper and KiCad's wxWidgets build configuration, with build guidance in the [examples guide](../examples/README.md).
- [Python IPC plugin bootstrap](api/python-plugin-bootstrap.md) — process-safe registration/unregistration and native module deployment for a separate Python add-on.

The public [C ABI header](../include/kicad_unstable_api/extension_api.h) and the
C++ SDK headers are the declaration-level documentation source. Doxygen turns
the comments attached to those declarations into the developer reference; there
is no separate Markdown function index to update.

## Native integration and open boundaries

These documents record source audits, required host-side services, and acceptance
criteria. A proposal or source audit is **not** an implemented KUA capability;
check the capability catalogue and merged/live validation evidence before relying
on any operation.

| Area | Document |
| --- | --- |
| Remaining integration gates, ownership and acceptance evidence | [Outstanding native integration gates](native-integration-gates.md) |
| Typed action dispatch, toolbar services and native tool execution | [Native tool dispatch proposal](native-tool-dispatch-proposal.md) |
| KIFACE request forwarding and the limits of the existing request hook | [KIFACE API request boundary](native-kiface-api-request-boundary.md) |
| Document, object, field, hierarchy, project, commit and analysis operations | [Native document operations](native-document-operations-proposal.md) |
| Exact Eeschema sheet-instance navigation | [Native schematic sheet-navigation proposal](native-schematic-sheet-navigation-proposal.md) |
| Cross-probe and net highlight lifecycle | [Native cross-probe proposal](native-cross-probe-proposal.md) |
| GAL hit testing and exact visible/topmost item identity | [Native GAL hit-test proposal](native-gal-hit-test-proposal.md) |
| Native preview rendering | [Native preview renderer proposal](native-preview-renderer-proposal.md) |
| Symbol Editor document state and lifecycle | [Symbol Editor document-state audit](symbol-editor-document-state-audit.md) and [Symbol Editor lifecycle proposal](symbol-editor-lifecycle-proposal.md) |
| Native library-browser provider integration | [Library-browser provider proposal](library-browser-provider-proposal.md) |

## Architecture and planning

- [ADR 0001: C11 capability ABI and native C++ SDK](adr/0001-c11-capability-abi-native-cpp-sdk.md) — architectural decisions and ABI boundary.
- [Implementation plan](implementation-plan.md) — planned implementation slices and dependencies.
- [Use-case matrix](use-case-matrix.md) — consuming-plugin needs and capability mapping.
- [Research notes](research.md) — KiCad loader, KIFACE and native API research.
- [Cross-platform validation proposal](native-cross-platform-validation-proposal.md) — production-header, module-load, toolchain and signing requirements for Windows/macOS.

## Validation and support boundaries

Run the repository checks from its root:

~~~sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python -m pip install ".[test]"
python -m unittest discover -s tests -p "test_*.py" -v
~~~

The Python unit suite focuses on behavioral, integration, fixture-integrity,
tooling, and structured public-API documentation checks. It does not assert raw
source fragments or private implementation layout. The [public API contract
audit](api/public-contract-inventory.md) parses the C declarations into an AST,
checks Doxygen parameter/return/example metadata on all capability operations,
and audits the public C type, field, enum, callback and macro inventories. It
does not depend on a parallel Markdown function index. Native API and lifecycle
behavior remains validated by compiled C/C++ tests and exact-source checks,
including **tests/native/test_c11_sample_lifecycle.cpp** and the production
KIFACE proxy build against matching KiCad headers.

Validation evidence has distinct levels. Do not treat them as interchangeable:

1. **Portable adapter/ABI checks** exercise the C ABI, KIFACE forwarding,
   module-loader logic and installer behavior on the configured CI platforms.
2. **Exact-source production checks** compile the complete proxy against a
   pinned KiCad build and run the native Eeschema/PCB smoke tests on that
   production runtime.
3. **Platform production checks** must validate the complete native proxy,
   module loading and platform-specific runtime/signing behavior on each
   supported platform. Portable adapter checks do not substitute for this.

The current validation boundary and dated run evidence are maintained in
[Native validation history](native-validation-history.md) and the
[platform validation proposal](native-cross-platform-validation-proposal.md).
The [native-loader workflow](../.github/workflows/native-loader.yml) is the
canonical repository CI workflow. Do not add a competing push-triggered workflow
for the same validation.

The KIFACE proxy replaces files in KiCad's installation. Follow the
[platform loader guide](platform-loader.md), use a disposable KiCad installation
or build tree for experiments, and preserve a rollback path. Do not patch a
production installation.

## Documentation maintenance rules

When changing the public surface or its status:

- Update the Doxygen comments beside the affected public declarations, the
  related-type/group comments in the public headers, the relevant
  [capability catalogue](api-capability-catalog.md), and canonical examples
  where they clarify usage. The generated API site is rebuilt from those comments.
- For each C/C++ API operation, document purpose, every parameter, exact return
  behavior, ownership/lifetime, threading and editor context, side effects, and
  an example or link to a canonical example.
- Keep claims proportional to evidence. Declarations and synthetic unit tests
  do not prove live KiCad behavior. Record the pinned KiCad source/build and
  exact Actions run when a native capability is accepted.
- Distinguish discovery metadata from execution/mutation, geometric candidates
  from visible-pixel/topmost hits, and read-only document queries from native
  navigation or commit operations.
- Keep the capability catalogue and the project tracking issue synchronized.
  The root scope is tracked in [Issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3).

If a source audit identifies a behavior that KiCad does not expose through a
safe, frame-scoped service, document the required upstream contract rather than
reaching into private implementation symbols or exporting borrowed native
pointers through the KUA ABI.

# Native library-browser integration point

**Status:** source audit and upstream API proposal; no KUA browser/provider API is implemented by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400) (the same pinned source used by the repository's exact-source validation workflow).  
**Scope:** #31, section 7 — native library-browser integration.

## Decision

KiCad has reusable library-tree, search, chooser and preview implementations, but the inspected source does **not** expose a complete, safe provider extension point for a separately loaded KUA native extension.

Do not directly bind KUA to `LIB_TREE`, `LIB_TREE_MODEL_ADAPTER`, `PANEL_SYMBOL_CHOOSER`, `PANEL_FOOTPRINT_CHOOSER`, `PANEL_DESIGN_BLOCK_CHOOSER`, the editor-specific tree adapters, or `SYMBOL_PREVIEW_WIDGET`. Their declarations are visible in source headers, but the classes are not marked with an export annotation and their out-of-line implementation is built into KiCad's hidden-visibility `common` or editor KIFACE targets. A public header is not proof that the corresponding constructor, vtable or methods are dynamically linkable.

There are two useful, narrower source-level building blocks:

- `LIB_TREE_ITEM` is marked `APIEXPORT` and defines a generic library-item metadata interface. It does not register a provider, own a browser model, or solve item identity and lifetime across an extension boundary. Its virtual interface uses KiCad/wxWidgets C++ types and therefore is not a version-independent binary contract.
- `FOOTPRINT_PREVIEW_PANEL_BASE` is marked `APIEXPORT` and has a Kiway-backed factory. It is a footprint-renderer interface, not a generic library provider; its virtual interface exposes native C++ objects such as `BOARD` and `FOOTPRINT`. The higher-level `FOOTPRINT_PREVIEW_WIDGET` itself is not marked for export.

The appropriate next step is an **upstream KiCad-owned provider interface** for library-browser records, query/search, previews and item actions. KUA should bind that interface only after KiCad exposes and documents it. KUA should not create a parallel library model or a KUA-owned shared provider registry.

## 1. Source audit

### Visibility and build boundary

The audited KiCad top-level CMake configuration sets `CMAKE_CXX_VISIBILITY_PRESET` to `hidden` and hides inline visibility. The `kicommon` target also explicitly sets hidden visibility. Exported classes/functions must therefore opt in through an export macro such as `APIEXPORT` or `KICOMMON_API`.

The generic `lib_tree_model_adapter.cpp` and `design_block_tree_model_adapter.cpp` implementations are listed in KiCad's `common` sources. Symbol chooser and symbol preview implementations are in `EESCHEMA_WIDGETS`, which is compiled into the Eeschema KIFACE object/module. These are native application implementation units, not an installed plug-in SDK.

| Component | Source observation | Reuse decision |
|---|---|---|
| `LIB_TREE_ITEM` | `APIEXPORT` abstract mix-in for library-item name, description, `LIB_ID`, fields and search terms. | Useful design precedent for item metadata only. Not sufficient for provider registration or a stable KUA-facing ABI. |
| `LIB_TREE_MODEL_ADAPTER` | No export annotation. Implements the `wxDataViewModel` search/model behavior; its public methods use `LIB_TREE_NODE`, `LIB_TREE_ITEM*`, `std::function` and other KiCad C++ types. | Do not call or subclass across the KUA module boundary. |
| `LIB_TREE` | No export annotation; a concrete `wxPanel` with an out-of-line constructor/destructor and direct dependencies on the adapter and internal tree nodes. | Do not construct or bind directly. Reuse its behavior only through a future upstream host-owned facade. |
| `PANEL_SYMBOL_CHOOSER`, `SYMBOL_TREE_MODEL_ADAPTER` | No export annotation; tied to `SCH_BASE_FRAME`, `SYMBOL_LIBRARY_ADAPTER`, symbol history, field editing and Eeschema-specific callbacks. | Eeschema implementation, not a general provider API. |
| `SYMBOL_PREVIEW_WIDGET` | No export annotation; compiled with the Eeschema KIFACE sources and takes `KIWAY`, `LIB_ID` and `LIB_SYMBOL` inputs. | Do not instantiate or link directly from KUA. |
| `PANEL_FOOTPRINT_CHOOSER`, `FP_TREE_MODEL_ADAPTER` | PCB-editor-specific chooser and tree adapter; no generic provider registration surface. | PCB Editor implementation, not a shared provider API. |
| `FOOTPRINT_PREVIEW_WIDGET` | The widget class is not marked for export. Its lower-level `FOOTPRINT_PREVIEW_PANEL_BASE` is marked `APIEXPORT` and can create a native footprint preview through Kiway. | A possible future footprint-preview backend after exact binary/export and lifecycle validation; not a provider API. |
| `PANEL_DESIGN_BLOCK_CHOOSER`, `DESIGN_BLOCK_TREE_MODEL_ADAPTER` | Reuse the same library tree, but bind it to the native design-block library adapter, design-block pane, tool context menu and KiCad's own design-block records. | Useful upstream implementation example, not a plug-in-supplied generic provider. |

### Why the exported item interface is not enough

`LIB_TREE_ITEM` is the strongest candidate in the current code: its interface already describes a library-browser row, including a library identity, display metadata, chooser fields and search terms. However, the browser model around it is not exported. `LIB_TREE_MODEL_ADAPTER::DoAddLibrary()` accepts vectors of native `LIB_TREE_ITEM*`, but the adapter/model/node lifetime and the concrete view remain internal. The data interface also exposes `LIB_ID`, `wxString`, `std::vector<SEARCH_TERM>` and virtual C++ methods; those are not an ABI-neutral contract for independently built extensions.

Likewise, exported `LIBRARY_MANAGER_ADAPTER` is a library-table/IO loading abstraction. The symbol and footprint adapters derive from it inside their respective editor implementations. It does not provide browser-provider registration or a way to insert arbitrary plugin-owned result records into the native chooser.

The source-level annotations above identify candidates, not a promise that a symbol is exported by every packaged KiCad binary. Any future attempt to reuse an exported C++ surface still requires a package-specific dynamic-symbol check and exact-version compile/runtime validation.

### Existing KIAPI library data commands are not a browser-provider extension point

The library API is a useful complement to the metadata interfaces above, but it solves a different problem from native browser provider registration. KiCad's common `API_HANDLER_LIBRARIES` registers `GetLibraryItems`, `GetLibraryStatuses`, `ReloadLibrary` and `GetItemsFromLibrary`. The latter returns serialized library item values using `google.protobuf.Any`; symbol and footprint variants are supplied by editor-KIFACE-specific adapter handlers, while the common design-block instance coordinates broader library loading.

These commands query and load entries from KiCad's existing library adapters. They do **not** accept arbitrary provider-owned records, expose `LIB_TREE_MODEL_ADAPTER::DoAddLibrary()` as a stable extension interface, register a plug-in with the native chooser, or provide provider-scoped lifecycle/unregistration. The C++ `LIBRARY_MANAGER_ADAPTER` and its editor-specific subclasses are not a version-independent C ABI.

KUA can reuse these data requests after a KiCad-owned in-process handler dispatcher exists, translating the returned `Any` values into a bounded C DTO set. That is separate from the proposed provider service below, which requires unique provider/item identities, provider-owned search results, previews/actions and automatic cleanup when a provider or editor unloads.

### A generic extension-service registry is not the native browser-provider API

The generic extension-service registry proposed separately in [PR #103](https://github.com/Uhrendoktor/kicad-unstable-api/pull/103) solves extension-to-extension API discovery: a provider extension publishes a versioned callback table under a service ID, consumers find or observe availability, and the registry scopes registrations and borrowed API-table lifetime to extension owners. That mechanism can help two extensions discover one another's services, but it does not connect a provider to KiCad's native library browser.

These are three different layers:

| Mechanism | What it provides | What it does not provide |
|---|---|---|
| Existing native library KIAPI | Query/status/reload and serialized content for items in KiCad's configured library tables. | Arbitrary extension-owned records, provider registration or browser UI integration. |
| Generic KUA extension-service registry (PR #103) | Versioned in-process callback-table discovery and availability notifications between loaded KUA extensions. | A KiCad-owned consumer in LIB_TREE, native chooser rows, common search presentation, native preview contexts or provider context actions. |
| Required native library-browser provider service | KiCad-owned registration and lifecycle for provider records; search, result snapshots, native preview integration and context actions in the actual chooser/tree. | It should not define product-specific business policy or turn each extension into a native KiCad C++ object provider. |

Even if the generic service registry is merged, it must not be used as evidence that the #31 native browser-provider bullet is implemented. A future design could use a generic service table as an internal transport between extension modules, but KiCad still needs an explicit, owned bridge from that table to the native browser's query/presentation/preview/action lifecycle. The native browser contract remains KiCad-owned; do not make LIB_TREE_MODEL_ADAPTER consume arbitrary service registrations directly or expose its model pointers.

Pinned references: [common library handler registration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_libraries.cpp#L46-L65), [library names/status/reload/content queries](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_libraries.cpp#L81-L525), [symbol adapter handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch_libraries.cpp), and [footprint adapter handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_fp_libraries.cpp).

## 2. Proposed upstream provider API

KiCad should own the provider registry and the browser UI integration. The proposed contract is deliberately generic and should support symbol, footprint, design-block and future item kinds without embedding a Blocks/JLCPCB/Clippy data model.

### Provider registration and identity

A provider registers a descriptor and a versioned callback table with the host's library-browser service. Registration returns an opaque token. The token scopes all requests, results, previews and actions to that provider.

Each record has a namespaced identity:

`(provider_id, item_id)`

`item_id` is an opaque, provider-stable string, not a pointer, row index, display name or `LIB_ID`. A record may optionally include a native KiCad `LIB_ID` when it really represents a normal KiCad library item; external/plugin-owned records must not be forced into that namespace.

The descriptor should declare provider ID, display name, API version, supported item kinds, capabilities and optional priority/category metadata. Provider IDs must be unique within the host registry. Multiple providers may expose the same visible name without colliding.

### Search and result snapshots

The host sends a query request containing the search string, supported filters, requested page size and an opaque request ID. The provider returns a result snapshot containing:

- namespaced item IDs and item kind;
- group/category, display name and description;
- searchable terms and a bounded set of named display fields;
- optional native-library identity and a typed preview descriptor;
- an opaque next-page token when more results are available.

Queries should support cancellation and pagination. A result must be tied to the request/snapshot that produced it so a late response from a cancelled query cannot replace newer search results. The host owns global sorting, grouping and presentation policy; providers supply content and may expose optional ranking hints without taking over the shared search UI.

Provider callbacks that may perform IO or remote work must not block the GUI thread. The host must marshal result application and all wxWidgets/GAL mutations onto the owning editor GUI thread.

### Preview content

The provider returns a typed preview descriptor rather than a native widget or renderer pointer. The first supported descriptor kinds should be:

1. a native-library reference that KiCad can resolve using its own library manager; or
2. a versioned, bounded native-content payload that KiCad's own symbol/footprint/design-block preview service can parse and render in an isolated preview context.

The host creates and owns the preview context, renderer, theme/render settings and cleanup. Preview rendering must not mutate the active project, document, editor view, selection or undo stack. Unsupported or malformed preview payloads produce a bounded placeholder/error state rather than a crash.

This separates provider-owned content from KiCad-owned rendering. It also leaves room for a later generic preview representation without making provider implementations depend on `SYMBOL_PREVIEW_WIDGET`, `FOOTPRINT_PREVIEW_WIDGET` or their internal child panels.

### Context actions

A provider may return action descriptors for an item: provider-local action ID, label, enabled/disabled state and optional presentation metadata. The host builds the native context menu and passes the namespaced item ID plus an editor/document context snapshot to the provider when the action is invoked.

No `wxMenu*`, `LIB_TREE_NODE*`, `LIB_SYMBOL*`, `FOOTPRINT*` or editor C++ pointer crosses the provider ABI. A provider can request a supported host operation through a separate typed capability; the browser action callback is not a back door to mutate KiCad objects.

### Lifetime, coexistence and shutdown

- Registration and unregistration are explicit and idempotent.
- Unregister cancels outstanding queries, prevents new callbacks, invalidates provider item/preview/action tokens and waits for in-flight callbacks to finish before the extension module can unload.
- Closing an editor, switching project or disabling an extension revokes the relevant editor/project-scoped provider state.
- Preview widgets and context menus are destroyed or detached before their provider token is revoked.
- Each provider owns its backing data and business rules. The host owns only registration, search orchestration, presentation, native preview contexts and safe callback dispatch.
- The host isolates provider errors and bounds result counts, field sizes, preview payload sizes and callback durations.

### C-facing bridge for KUA extensions

If the upstream host chooses to support KUA-loaded native modules, the provider contract should be exposed through an append-only, size-checked C callback table, not by sharing KiCad C++ object layouts. The callback table should include provider metadata, query/cancel, item detail, preview payload, action enumeration/invocation and user-data lifetime hooks. Registration returns an opaque provider handle; all strings/bytes use explicit lengths; all results are value snapshots.

KiCad owns the authoritative provider registry. KUA may forward registration, cancellation and callback dispatch through its existing extension ABI once an upstream service exists, but must not build its own parallel registry or expose internal browser C++ pointers.

## 3. Acceptance tests for a future implementation

The upstream provider extension point should not be considered complete until these behaviors are exercised in real Eeschema and PCB Editor processes:

1. Register two independent providers that both return an item with the same display name; search, selection, context actions and preview remain namespaced and deterministic.
2. Return multi-page search results, cancel a query, and prove that late results from the cancelled request are ignored.
3. Render a native symbol and footprint preview and a provider-supplied preview payload; verify that preview interactions do not change the active design, selection, editor view or undo stack.
4. Invoke and dismiss provider actions; unregister while a menu is open and verify no callback reaches an unloaded extension.
5. Switch projects, close one editor while another remains open, disable one provider and shut down KIFACE; verify that only the correct provider scopes are invalidated.
6. Destroy a preview parent while a query or render is pending; verify stale handles are rejected and no callback touches a destroyed window.
7. Exercise provider failures, oversized/malformed results and callback reentrancy without hanging or crashing the editor.
8. Build the public C contract on Windows, macOS and Linux and run exact-source live-editor checks. Any reused exported KiCad C++ helper must be checked against the actual platform binaries, not inferred from a header annotation alone.

## 4. Recommended implementation boundary

| Layer | Responsibility |
|---|---|
| KiCad upstream | Public provider contract, authoritative registry, native search/tree UI, preview rendering and menu integration, provider lifetime and multi-editor/project scope. |
| KUA | Versioned C ABI bridge to an upstream provider service, if/when one exists; opaque handles, callback safety and GUI-thread dispatch. |
| Consuming plugin | Provider data, query policy, metadata, persistence, item-specific actions and product workflows. |

Until the upstream contract exists, the safe KUA deliverable is this source-backed proposal and a documented capability gap. Do not claim that the current native library tree or preview widgets are already available to KUA extensions.

## Source references (pinned KiCad revision)

- [Top-level visibility defaults](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)
- [kicommon hidden-visibility target](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/CMakeLists.txt#L470-L491)
- [common library-tree model source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/CMakeLists.txt#L1008-L1010)
- [Eeschema chooser/preview source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L348-L360)
- [Eeschema KIFACE object and module targets](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L685-L752)
- [APIEXPORT visibility macro](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/import_export.h)
- [LIB_TREE_ITEM](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/lib_tree_item.h)
- [LIB_TREE_MODEL_ADAPTER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/lib_tree_model_adapter.h)
- [LIB_TREE](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/widgets/lib_tree.h)
- [PANEL_SYMBOL_CHOOSER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/panel_symbol_chooser.h)
- [SYMBOL_TREE_MODEL_ADAPTER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_tree_model_adapter.h)
- [SYMBOL_PREVIEW_WIDGET](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/symbol_preview_widget.h)
- [FOOTPRINT_PREVIEW_WIDGET and exported FOOTPRINT_PREVIEW_PANEL_BASE](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/widgets/footprint_preview_widget.h)
- [PANEL_DESIGN_BLOCK_CHOOSER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/widgets/panel_design_block_chooser.h)
- [DESIGN_BLOCK_TREE_MODEL_ADAPTER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/design_block_tree_model_adapter.h)
- [Exported LIBRARY_MANAGER_ADAPTER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_manager.h)


## Candidate-source re-verification (2026-12-25)

The native browser/provider boundary was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

The key export/build facts remain unchanged:

- [`LIB_TREE_ITEM`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/lib_tree_item.h#L36-L60) remains `APIEXPORT`, but its virtual API exposes `LIB_ID`, `wxString`, `std::map`, `std::vector<SEARCH_TERM>` and C++ object lifetime. It is a metadata mix-in, not an ABI-neutral provider callback table.
- [`LIB_TREE_MODEL_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/lib_tree_model_adapter.h#L103-L125), [`LIB_TREE`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/widgets/lib_tree.h#L43-L66), [`PANEL_SYMBOL_CHOOSER`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/panel_symbol_chooser.h#L74-L98), and [`SYMBOL_TREE_MODEL_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_tree_model_adapter.h#L33-L57) remain unannotated implementation classes. The global hidden-visibility build remains enabled.
- [`SYMBOL_PREVIEW_WIDGET`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/symbol_preview_widget.h#L36-L70) remains unannotated, and the exported footprint preview base remains a native C++ API rather than a provider ABI.

### New native library-table commands (not a provider extension)

The current source adds native library-table operations compared with the earlier `b7066f886375b186ca8fa469de3a6382f6bba400` audit:
- `GetLibraryTable`
- `AddLibraryTableEntry`
- `UpdateLibraryTableEntry`
- `DeleteLibraryTableEntry`
- `CreateLibrary`

They are registered only when `API_HANDLER_LIBRARIES` is constructed for the `DESIGN_BLOCK` dispatcher ([registration and routing rationale](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L47-L72)). The add/update/delete handlers edit a configured global or project `LIBRARY_TABLE` row, save the table and reload the affected table scope ([add](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L378-L455), [update](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L459-L543), [delete](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L546-L627)). `CreateLibrary` creates a backing native library through the library-manager adapter ([handler](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L630-L705)).

This expands configuration-management coverage but does **not** make a plugin an arbitrary browser provider: these commands modify KiCad's configured library-table entries and backing native library files; they do not register extension-owned result records, add custom provider items to `LIB_TREE_MODEL_ADAPTER`, provide provider-scoped search snapshots/actions, or solve preview/provider lifetime. They are also in the broad native handler registry, not routed through the narrow per-KIFACE `HandleInternalApiRequest` allow-list described by the [request-boundary audit](native-kiface-api-request-boundary.md).

Therefore the original upstream requirement remains: KiCad must own the provider registry and native chooser/search/presentation/preview/action lifecycle. KUA can bridge it only after a stable KiCad-owned service exists. This addendum is source audit only; no provider API or root checklist item is marked implemented.


## 8. Latest upstream-master re-verification (2026-12-25)

The accepted production source pin and the newest upstream source are separate evidence sets:

- **Accepted production pin used by KUA exact-source validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest KiCad source mirror audited here:** [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond the accepted production pin.

This is a source-only audit of upstream master. It is not evidence that KUA has built or live-tested that newer KiCad revision; the accepted production pin remains the runtime evidence boundary.

### 8.1 Native library commands manage configured tables and their contents

The current native `API_HANDLER_LIBRARIES` registers `GetLibraryItems`, `GetLibraryStatuses`, `ReloadLibrary` and `GetItemsFromLibrary`. Its `DESIGN_BLOCK` dispatcher additionally registers `GetLibraryTable`, `AddLibraryTableEntry`, `UpdateLibraryTableEntry`, `DeleteLibraryTableEntry` and `CreateLibrary` ([handler registration and routing rationale](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/api/api_handler_libraries.cpp), [command schemas](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/commands/library_commands.proto)).

These operations query loaded contents and statuses, reload configured libraries, and edit global/project library-table entries. They do not register an extension-owned browser provider or contribute custom result/tree nodes. The same proto file contains a `SearchLibraries` message, but the latest source has no `registerHandler<SearchLibraries>` registration or corresponding `API_HANDLER_LIBRARIES` implementation; the message declaration alone is not an implemented callable command.

The typed `PlaceSymbolFromLibrary` and `PlaceFootprintFromLibrary` requests are also native API-server handlers ([Eeschema handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp), [PCB handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp), [schematic/board command schemas](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto)). They place an item by `LIB_ID` through the configured symbol/footprint library adapters. This is useful native placement capability, but it does not let a third-party plugin supply a virtual library or custom browser provider.

### 8.2 Distinguish IO-format plugins from browser providers

The exported `LIBRARY_MANAGER_ADAPTER` is documented as the interface used by KiCad classes that load native library IO plugins and return concrete symbol/footprint/design-block objects ([adapter declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/libraries/library_manager.h)). It is a same-build C++ library-loading abstraction; the current source provides no extension-facing provider registration contract for `LIB_TREE_MODEL_ADAPTER`, symbol chooser/tree UI, search result lifecycle or provider-owned actions. The API-server library handlers are also separate from the KIFACE `HandleApiRequest` allow-list ([request-boundary audit](native-kiface-api-request-boundary.md#7-additional-upstream-master-re-verification-2026-12-25)).

### 8.3 Updated disposition

The current master adds useful library-table management and configured-`LIB_ID` placement operations, but does not change the provider gap. KiCad still needs to own the authoritative provider registry, chooser/search/tree presentation, preview and action lifecycle, and multi-provider/project/editor cleanup contract. KUA can bridge that service through opaque handles and copied values once a supported native contract exists; it must not pretend that editing a library-table row or implementing an IO plugin is equivalent to registering a third-party browser provider.

No KUA provider API, runtime behavior, source pin or root checklist item changes in this audit.


## 9. Current KiCad master re-verification — d51e9b (2026-12-25)

The previous library-browser source audit ended at **0ddb26684c89ade26b0667bcb0920ddc01bd20d7**. Current KiCad source mirror master is **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**. The accepted production/runtime source pin used by KUA exact-source validation remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from 0ddb266 to d51e9b is **three commits / 33 changed paths**: tuning-pattern generator cleanup in PCB transactions, field URL resolution in UI/property presentation, and the PCB via-stack generator's member requirement. **None of the changed paths touches the native library-browser/provider boundary.** Specifically unchanged are:

- `include/lib_tree_item.h`, `include/lib_tree_model_adapter.h`, `include/widgets/lib_tree.h`, and `common/lib_tree_model_adapter.cpp`;
- `common/api/api_handler_libraries.cpp` and `api/proto/common/commands/library_commands.proto`;
- the Eeschema symbol chooser/tree/preview implementation sources and their CMake source-list entries;
- the common design-block chooser/tree adapter and the PCB footprint chooser/tree source-list entries.

### 9.1 Library API handler registration remains unchanged

Current `API_HANDLER_LIBRARIES` registration still includes `GetLibraryItems`, `GetLibraryStatuses`, `ReloadLibrary` and `GetItemsFromLibrary`; the `DESIGN_BLOCK` dispatcher additionally registers `LoadAllLibraries`, `GetLibraryTable`, `AddLibraryTableEntry`, `UpdateLibraryTableEntry`, `DeleteLibraryTableEntry` and `CreateLibrary`.

The protobuf file still declares a `SearchLibraries` message, but current `api_handler_libraries.cpp` has **no `registerHandler<SearchLibraries>`** and no corresponding handler implementation. A message declaration alone is not a callable native command.

The table-management operations still modify KiCad's configured global/project library-table rows, save those tables and reload their configured scopes. The existing `GetLibraryItems` / `GetItemsFromLibrary` routes still query/load content through KiCad's configured native library adapters. They do not accept extension-owned result records or register an arbitrary provider with the native tree/chooser.

### 9.2 Export and provider-lifetime boundary remains unchanged

- `LIB_TREE_ITEM` remains explicitly `APIEXPORT`, but is a native C++ metadata mix-in whose virtual methods expose `LIB_ID`, `wxString`, `std::map` and `std::vector<SEARCH_TERM>`. It does not own registration, model lifetime or provider unregistration.
- `LIB_TREE_MODEL_ADAPTER`, `LIB_TREE`, `PANEL_SYMBOL_CHOOSER`, `SYMBOL_TREE_MODEL_ADAPTER`, `PANEL_FOOTPRINT_CHOOSER` and the design-block tree/chooser remain implementation classes without an extension-facing provider callback table.
- KiCad's hidden C++ visibility and the placement of these implementations in `common` or editor KIFACE targets continue to make a source header insufficient evidence of an independently loadable extension ABI.
- The separate exported footprint preview base remains a native C++ preview seam, not a generic provider registration route. The current delta introduces no additional preview/provider factory.

The earlier recommendation is unchanged: KiCad must own the authoritative provider registry, search/tree presentation, preview and action lifecycle, and multi-provider/project/editor cleanup. KUA may bridge that service through opaque handles and copied values only after a stable KiCad-owned provider contract exists. Do not equate native library-table CRUD, native IO-format plugins or configured-`LIB_ID` placement with plugin-supplied browser-provider registration.

This is source-only re-verification. It does not change the accepted production pin, KUA ABI/runtime, or root #3 / consumer #31 acceptance state. The native library-browser/provider capability remains unimplemented; no claim is made that KUA has built or live-tested KiCad master `d51e9b`.


## 10. Current KiCad master re-verification — `1ed62b5` (2026-12-26)

The previous library-browser audit ended at KiCad source-mirror master
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current upstream master is
[`1ed62b5336bb1915348f6e3bf1c2b564a0921b46`](https://github.com/KiCad/kicad-source-mirror/tree/1ed62b5336bb1915348f6e3bf1c2b564a0921b46).
The accepted KUA production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison from `b720909` to `1ed62b5`](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46)
contains **18 commits / 37 changed paths**. One adjacent Eeschema change,
in `eeschema/eeschema_jobs_handler.cpp`, waits for the configured symbol
library adapter before applying CLI job variants. It corrects library
resolution for export jobs; it does not add a provider callback, native
browser result, search registration, or chooser lifecycle.

**None of the 37 changed paths touches the native library-browser/provider
surface**: `include/lib_tree_item.h`,
`include/lib_tree_model_adapter.h`, `include/widgets/lib_tree.h`,
`common/lib_tree_model_adapter.cpp`,
`common/api/api_handler_libraries.cpp`,
`api/proto/common/commands/library_commands.proto`, the Eeschema symbol
chooser/tree adapter, the PCB footprint chooser/tree adapter, the common
design-block chooser/tree adapter, or their relevant CMake source lists.
The previous finding therefore remains unchanged: native library-table CRUD
and configured-library item queries are not extension-owned provider
registration. A protobuf message declaration without a registered handler
is not a callable search API.

### 10.1 Disposition unchanged

KiCad still needs to own the authoritative provider registry and define:
provider registration/unregistration; stable provider and item identity;
copied search/result metadata; common chooser/tree/search integration;
provider-scoped previews and actions; and project/editor/plugin shutdown
ordering with multiple providers. KUA can bridge such a service only after
that native contract exists, using opaque handles and copied values.

This is source-only re-verification against KiCad master `1ed62b5`. It adds
no KUA provider API or runtime behavior, changes no accepted source pin,
and changes no root #3 / consumer #31 acceptance status.

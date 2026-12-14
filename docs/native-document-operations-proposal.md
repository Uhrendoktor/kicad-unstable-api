# Native document operations, project state and analysis dispatch boundary

**Status:** pinned-source audit and upstream integration proposal. This document does not add a KUA C ABI or change the native C++ implementation.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** issue #3 document/object, project settings, library and transaction/analysis operations; issue #31 Symbol Editor load/save and document operations.

## Executive summary

KiCad already implements much of the behavior these roadmap bullets ask KUA to expose. The native KIAPI has typed editor handlers for document create/update/delete, begin/end commit, schematic netlist retrieval, ERC/DRC tasks, and Symbol Editor open/save/revert operations. These handlers already perform document validation, busy checks, native transaction ownership, library permission checks, async task scheduling and command-specific error reporting.

The missing boundary is not another implementation of `SCH_COMMIT`, `BOARD_COMMIT`, ERC, DRC or symbol/footprint IO inside KUA. The existing concrete editor handlers and per-editor library adapters are compiled into the Eeschema/PCB KIFACE modules and are not exported extension interfaces. The exported common API server and handler base types do not provide a public in-process dispatch call that lets an extension select the handler owned by a particular live editor frame.

**Recommended next integration:** add a KiCad-owned, in-process, frame/document-scoped dispatch service which routes value-only requests into the already-registered native editor KIAPI handlers on the owning GUI thread and returns value-only responses. KUA can then wrap a small, versioned subset in its C ABI. Do not make a local API socket or raw native C++ object the implicit extension boundary.

## 1. What is already public, and what is not

### 1.1 Exported common foundations

The pinned source contains several useful common interfaces:

- [`SETTINGS_MANAGER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/settings/settings_manager.h#L47-L60) is exported from kicommon. It can load/unload projects, enumerate open projects and retrieve the loaded common settings. It is the project manager, not a safe C ABI for exposing arbitrary settings object graphs.
- [`PROJECT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project.h#L62-L85) is exported. Its header explicitly says the neutral program top is not linked to subsidiary DSOs and therefore functions on that interface must be virtual. `GetProjectFile()` and `GetLocalSettings()` are virtual project-owned accessors.
- [`PROJECT_FILE`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/project_file.h#L94-L125) is exported and owns persistent project settings. Its public data includes schematic ERC/schematic settings, optional board design settings, net settings and component-class settings. Those values do not all have the same lifetime: schematic settings are managed by SCHEMATIC, and board settings may be null until PCB Editor loads a board.
- [`NET_SETTINGS`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/net_settings.h#L52-L120) is exported and exposes netclass/assignment state through C++ containers and shared pointers. Exporting the class does not make those C++ containers a stable extension ABI.
- [`LIBRARY_MANAGER` and `LIBRARY_MANAGER_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_manager.h#L105-L157) are exported common classes. The base adapter exposes library-table metadata such as global/project tables, rows, nicknames and descriptions. [`LIBRARY_TABLE` and `LIBRARY_TABLE_ROW`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_table.h#L85-L100) are also exported value/configuration models.
- [`API_HANDLER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_handler.h#L58-L82), [`KICAD_API_SERVER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_server.h#L55-L83) and [`KICAD_API_CLIENT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_client.h#L34-L56) are exported common API infrastructure.

These are useful native foundations. They do not expose a blanket safe C interface to project settings, libraries, handlers, document transactions or analysis task objects.

### 1.2 Editor implementations remain KIFACE-private

The following concrete types are not declared with the common shared-library export annotation:

- `API_HANDLER_EDITOR` in `include/api/api_handler_editor.h`;
- `API_HANDLER_SCH` in `eeschema/api/api_handler_sch.h`;
- `API_HANDLER_PCB` in `pcbnew/api/api_handler_pcb.h`;
- `API_HANDLER_SYMBOL` in `eeschema/api/api_handler_symbol.h`;
- `SCH_COMMIT` and `BOARD_COMMIT`;
- `SYMBOL_LIBRARY_ADAPTER` and `FOOTPRINT_LIBRARY_ADAPTER`.

Their implementation sources are part of the Eeschema or PCB Editor KIFACE source lists, rather than a common exported library: [Eeschema CMake source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L545-L565) and [PCB Editor CMake source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/CMakeLists.txt#L502-L522). A matching header declaration is not evidence that an extension can dynamically link an out-of-line editor implementation symbol.

### 1.3 Why the exported API server is not yet an in-process bridge

`KICAD_API_SERVER` publicly exposes `RegisterHandler(API_HANDLER*)` and `DeregisterHandler(API_HANDLER*)`. It documents that handlers are non-owned and must be deregistered before destruction. Internally, the server stores a private set of handler pointers and dispatches incoming socket requests to them. The server constructor auto-starts only when the user's `api.enable_server` preference is enabled.

`API_HANDLER::Handle(ApiRequest&)` is public on the exported base class, but an extension does not receive the private `API_HANDLER_SCH`, `API_HANDLER_PCB` or `API_HANDLER_SYMBOL` object associated with the target editor frame. `KICAD_API_CLIENT` can send a request through the local IPC socket, but that is still IPC and depends on the API server being enabled and running. It is not a deterministic in-process C ABI service.

The seam therefore needs to be added by KiCad: provide an in-process dispatch method or an editor/KIFACE-owned service which targets the registered handler for a specified live frame/document. It must not expose the handler pointer or native object to the extension.

## 2. Existing native operations to reuse

### 2.1 Document mutation already uses native transactions

The common `API_HANDLER_EDITOR` registers `BeginCommit`, `EndCommit`, `CreateItems`, `UpdateItems` and `DeleteItems`. Its implementation validates the document header and busy state, creates a concrete editor commit, stores it in a per-client map, returns an opaque commit KIID, and stages item mutations inside that owned commit. On `CMA_COMMIT` it checks the ID, pushes the native commit and removes the active-client entry; on `CMA_DROP` it reverts the commit and removes the entry.

See [`API_HANDLER_EDITOR`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_handler_editor.h#L43-L114), [begin/end implementation](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_editor.cpp#L37-L190) and [the KIAPI command definitions](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L135-L190).

The concrete commit classes remain editor-private:

- [`SCH_COMMIT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_commit.h#L53-L75) stages schematic items and owns schematic-specific connectivity/undo behavior. Its header warns that staged edits invalidate the connectivity facade until the commit ends in Push/Revert or the caller explicitly recalculates.
- [`BOARD_COMMIT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/board_commit.h#L44-L72) stages board items and owns PCB-specific undo/commit behavior.

KUA should reuse this transaction engine through the editor handler. It should not construct either commit class itself, retain a `COMMIT*`, or let callers sequence native Stage/Push/Revert calls. The service should issue a KUA-owned transaction token bound to the extension owner, frame handle, document identity and document generation. It should automatically drop an outstanding transaction on extension unload, editor close or document switch.

The existing KIAPI client-name key is not a sufficient KUA lifetime owner by itself: multiple plugins must not accidentally share one transaction identity. A KiCad-owned bridge should scope the underlying API client identity/token to the KUA extension owner and frame.

### 2.2 Document/object reads and schematic hierarchy are already typed, but not yet wrapped by KUA

The same editor KIAPI surface already contains value-based read requests, so the document/object roadmap is not starting from zero:

- **Eeschema `GetItems`:** validates the schematic `ItemHeader` and busy state, accepts a type allowlist (defaulting to the supported schematic types), and can filter to one supplied sheet-instance path. Without a sheet filter it walks the schematic hierarchy and serializes supported items. Symbols and sheet symbols use specialized packers so their value representation can include schematic instance context.
- **Eeschema `GetItemsById`:** resolves requested KIIDs either inside the supplied sheet path or across the loaded hierarchy, and returns typed value payloads. Missing/unsupported IDs are rejected when none of the requested IDs resolve.
- **PCB Editor `GetItems`:** accepts a board-item type filter (defaulting to its supported allowlist) and enumerates board collections. The API does not claim every internal object type; for example, the board-context handler currently leaves 3D bodies unsupported.
- **PCB `GetItemsById`:** resolves board item KIIDs and serializes the matching board values; an empty/unresolved set is a bad request.
- **Schematic hierarchy:** `GetSchematicHierarchy` validates the schematic document and returns value-based top-level `SheetInstance` entries. `GetSchematicNetlist` is a separate connectivity result; neither operation changes the active sheet in the editor.

The common KIAPI schema defines `GetItems`, `GetItemsById` and `GetItemsResponse`: the response carries an overall `ItemRequestStatus` and repeated `google.protobuf.Any` values. The schema explicitly notes that an `IRS_OK` response can contain no retrieved items. That means an eventual KUA wrapper must preserve the difference between a valid empty query and an invalid/unhandled query, rather than treating an empty `Any` list as proof of failure.

This provides a source-backed basis for the #3 document/object bullet, but it does **not** make KUA's object/field/hierarchy API complete. The current KUA C ABI exposes narrow operations such as item class/identity/bounds/focus and active sheet path; it does not yet expose broad `GetItems` / `GetItemsById` snapshots or a hierarchy DTO. Nor does KIAPI's generic item response promise a uniform get/set-field schema for every native object. The first KUA layer should map a bounded set of supported KIAPI value messages into explicit C DTOs, preserve document UUID + schematic sheet-instance path or PCB board identity, and reject unsupported object types clearly. Keep protobuf `Any`, item pointers and native C++ containers inside the host.

Explicit sheet switching remains a separate operation: enumerating items across hierarchy or returning sheet-instance values is not proof that the active Eeschema sheet changed, and must not silently mutate the editor's active path.

Pinned implementations: [Eeschema item enumeration and ID lookup](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L676-L858), [PCB item enumeration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L500-L610), [PCB ID lookup](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_board.cpp#L782-L818), [common item query messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L252-L300), [schematic hierarchy handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2074-L2115) and [hierarchy response message](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_commands.proto#L29-L44).

### 2.3 Netlist, ERC and DRC already have typed native requests

- Eeschema registers [`GetSchematicNetlist`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L180-L190). Its request is project/schematic-scoped and returns a value response containing schematic net data. See [the protobuf request/response](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_commands.proto#L35-L62).
- Eeschema registers `StartErcTask` and `GetErcTaskResult`. Start validates the document, checks the busy state and returns an asynchronous task token; result polling returns busy while the task is running, an error for failed/cancelled/unknown tasks, and typed violations when complete. See [the handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch_tasks.cpp#L197-L272) and [ERC task messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_tasks.proto#L30-L76).
- PCB Editor registers `StartDrcTask` and `GetDrcTaskResult`. The start request includes `report_all_track_errors`, `test_schematic_parity` and `require_zones_filled`; it returns a token and the result handler has equivalent running/failed/completed semantics. See [the handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb_tasks.cpp#L583-L672) and [DRC task messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/board/board_tasks.proto#L42-L92).

The KUA bridge should preserve async task tokens and status semantics instead of blocking the GUI thread until analysis completes. It should return copied results/violations and owner-scoped task handles, and cancel/revoke them safely on unload or editor shutdown where the underlying scheduler supports cancellation.

### 2.4 Project settings: access exists, but it is not a generic extension schema

`SETTINGS_MANAGER` and `PROJECT` provide exported project lifetime/access. `PROJECT_FILE` exposes project-owned settings including `m_ErcSettings`, `m_SchematicSettings`, `m_BoardSettings` and `m_NetSettings`. The source comments state that schematic settings are lifecycle-managed by SCHEMATIC and that `m_BoardSettings` may be null until PCB Editor loads a board. `NET_SETTINGS` has exported C++ methods for reading/writing netclass maps and assignments.

The extension ABI must not expose `PROJECT_FILE*`, `SCHEMATIC_SETTINGS*`, `BOARD_DESIGN_SETTINGS*`, `NET_SETTINGS*`, shared pointers, raw parameter objects or arbitrary JSON-settings keys. Those objects have different ownership/lifetime rules and can change across KiCad versions.

A first settings slice should be explicit and typed: select a documented subset of settings, return copied scalar/string/list snapshots, and expose narrowly scoped setters which validate the owning project and persist through the native settings owner. Do not promise a generic get/set path for every `NESTED_SETTINGS` member. Board-only settings must return a clear unavailable/not-loaded result when no board settings object exists.

### 2.5 Library metadata and library content are different boundaries

The common exported `LIBRARY_MANAGER_ADAPTER` can enumerate nicknames and access library-table metadata: global/project tables, rows, descriptions, enabled state and table URIs. The exported `LIBRARY_TABLE`/row classes represent configuration entries, not the library contents.

The concrete symbol/footprint adapters live in their respective editor KIFACE modules:

- [`SYMBOL_LIBRARY_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/libraries/symbol_library_adapter.h#L52-L150) loads and saves `LIB_SYMBOL` objects. `SaveSymbol` transfers a `unique_ptr` into the library manager and has a `SAVE_OK`/`SAVE_SKIPPED` result plus IO errors.
- [`FOOTPRINT_LIBRARY_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_library_adapter.h#L42-L180) loads and saves `FOOTPRINT` objects, with explicit UUID-preservation rules for library/editor versus board placement, overwrite/skip outcomes and read-only checks.

The C ABI should carry a value `LIB_ID` (library nickname + item name) and copied item fields, never a `LIB_SYMBOL*`, `FOOTPRINT*`, adapter pointer or ownership-bearing smart pointer. Keep metadata operations (list libraries, get a row, query URI/description) separate from content operations (load, save, delete) because they have different side effects and failure cases. Content save must report read-only, missing library/item, conflict/skip and IO failures distinctly.

### 2.6 Symbol Editor load/save already has a response-bearing KIAPI handler

An important distinction from the legacy `MAIL_SCH_EDIT_LIBID` path: the Symbol Editor also constructs and registers an internal `API_HANDLER_SYMBOL` on `KICAD_API_SERVER`. It registers `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument`.

The pinned `OpenLibraryItem` handler checks the document type, unpacks and validates the requested `LIB_ID`, calls `SYMBOL_EDITOR_CONTEXT::LoadSymbol()` and returns an error response if loading fails. `SaveDocument` validates the current Symbol Editor document and busy state, calls `SYMBOL_EDITOR_CONTEXT::SaveSymbol()`, and returns an error if the symbol has no library or the save fails (including read-only library cases). `SaveCopyOfDocument` and `RevertDocument` are also explicit request handlers.

See [`API_HANDLER_SYMBOL`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L66-L284), [`SYMBOL_EDITOR_CONTEXT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L35-L130) and [the `OpenLibraryItem` request](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L35-L52).

This is already a response-bearing native API path, so the KUA design should reuse it. The remaining blocker is that `API_HANDLER_SYMBOL` is an editor-KIFACE implementation class and the current `KICAD_API_SERVER` exposes socket dispatch, not a public in-process dispatch method to an extension. The legacy `MAIL_SCH_EDIT_LIBID` receiver still discards `LoadSymbol()`'s bool; it must not be used as if it returned load confirmation. The existing KIAPI handler removes the need to change that legacy mail path for the first KUA load/save bridge.

## 3. Recommended in-process dispatch boundary

Add a KiCad-owned service associated with a live primary editor frame (and a Symbol Editor player where applicable). It should invoke the native registered handler for that frame, or route a narrow typed operation to the equivalent frame context. It should not return the handler pointer to KUA.

A viable service contract needs these properties:

1. **Frame/document scope:** every request carries a KUA opaque frame handle plus document identity/generation. The host resolves the owning KIWAY/editor service and rejects stale, non-primary, mismatched-project or closed-document handles.
2. **GUI-thread dispatch:** native editor handlers and wxWidgets operations execute on the owning frame's GUI thread. Background ERC/DRC tasks keep their native scheduler behavior and return task tokens rather than blocking.
3. **Value-only request/response:** protobuf/Any and KiCad C++ types remain inside the host. The extension sees the KUA versioned C ABI, fixed-width values, UTF-8 buffers and copied result structs only.
4. **Existing semantics:** preserve document validation, busy checks, commit/undo behavior, library permissions, native preferences, task errors and command-specific return statuses. A wrapper must not reimplement these rules in KUA.
5. **Explicit ownership:** commit and task tokens are owned by extension + frame + document generation; extension unload or frame/document close drops or revokes the associated tokens. No raw native commit/task/library/document pointer crosses the ABI.
6. **No preference-dependent IPC:** do not make a KUA in-process binding depend on `api.enable_server` or a local socket. A socket client remains useful for external KIAPI clients, but it is not the in-process extension service.

Implementation options for KiCad are a public in-process dispatch entry point on the API server with explicit frame/document targeting, or a KIFACE/editor-owned virtual service which forwards to the existing frame-bound handler. The API server currently has a private handler set and no public direct-dispatch function; whichever option is chosen must preserve multiple editor/player contexts and avoid choosing an arbitrary handler by message type alone.

## 4. Suggested KUA slices after the upstream seam exists

| Slice | Value-only KUA shape | Required result semantics |
|---|---|---|
| Document item CRUD | existing typed item DTOs + document/sheet identity + operation token | per-item create/update/delete status; invalid type, missing identity and transaction failure are explicit |
| Native transaction | `begin(document) -> token`, `stage(token, op, DTO)`, `end(token, commit/drop, message)` | one native undo group; drop reverts; push commits; stale/wrong-owner tokens rejected |
| Project settings | explicit typed get/set snapshots for selected settings groups | distinguish missing project, settings not loaded, invalid value and save failure |
| Library metadata | enumerate libraries and return copied row metadata by type/scope | nickname/URI/description/enabled state; no library row pointers |
| Library content | load/save/delete by `LIB_ID` and copied item DTOs | not-found, read-only, validation, overwrite/skip, parse and IO outcomes |
| Schematic netlist | project/document-scoped request with optional item-type filter | immutable copied net/sheet/item response; no SCH object pointers |
| ERC/DRC tasks | start + poll + cancel/query with owner-scoped task handle | busy/running/completed/failed/cancelled states and copied violations |
| Symbol Editor | open/reuse player, `OpenLibraryItem`, `SaveDocument`, `SaveCopyOfDocument`, `RevertDocument` | load identity confirmation and per-command save/revert errors; document lifecycle notifications remain separate |

Do not bundle these into a generic `call_native_api(method, json)` escape hatch. Each C ABI operation should have a bounded schema, explicit ownership and documented return values.

## 5. Acceptance tests before closing the related issue bullets

### Transactions and documents

- Run CRUD and multi-operation sequences in both Eeschema and PCB Editor inside a single native commit; confirm one undo restores the entire operation and redo reapplies it.
- Drop a commit and verify no item or document-modified state changes; commit another and verify modified state and undo history.
- Reject duplicate BeginCommit, wrong/stale commit token, extension-owner mismatch, frame mismatch, document/sheet mismatch, busy editor and editor/frame shutdown with no partial mutation.
- Exercise root-sheet and hierarchical-sheet identities separately; exercise root BOARD and child board item identities.

### Project and libraries

- Query project settings before/after a project switch; reject stale project handles and board settings that are not loaded.
- Enumerate global and project library tables and return copied metadata only.
- Load an existing symbol and footprint by `LIB_ID`; test missing nickname/item, malformed ID, read-only library, overwrite=false/skip, save failure and stable identity after reload.
- Verify library metadata edits and content edits report their distinct persistence outcomes.

### Analysis jobs and Symbol Editor

- Fetch schematic netlist from a real multi-sheet design and verify stable copied sheet-instance paths.
- Start ERC and DRC, poll running/completed/failed states, check error results and revoke/cancel outstanding task handles when supported at teardown.
- Open a specific Symbol Editor library item through the existing KIAPI handler and verify the loaded identity; verify invalid/missing ID errors.
- Save writable and read-only symbols, save a new copy, revert changes, and distinguish command success from later document-saved/changed notifications.
- Repeat with two project/KIWAY contexts and confirm no frame, project, commit, task or library handle crosses contexts.

## Explicit status

- Existing native KIAPI operations: **present in KiCad** for document CRUD/commit, schematic netlist, ERC, DRC and Symbol Editor open/save/revert.
- KUA in-process dispatch to those editor-owned handlers: **not implemented**; a KiCad-owned frame-scoped bridge is the proposed prerequisite.
- KUA project settings and library metadata/content wrappers: **not implemented**; common exported foundations exist, while type-specific content adapters remain editor-private.
- Native transaction/analysis ownership and lifecycle wrappers: **not implemented**.
- This is a source-boundary/design audit only. It does not mark any implementation checkbox in #3 or #31 complete.

## Pinned source references

- [Settings manager](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/settings/settings_manager.h#L47-L60)
- [Eeschema item enumeration and ID lookup](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L676-L858)
- [PCB item enumeration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L500-L610)
- [PCB item ID lookup](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_board.cpp#L782-L818)
- [Common GetItems/GetItemsById value messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L252-L300)
- [Schematic hierarchy handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2074-L2115)
- [Schematic hierarchy value response](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_commands.proto#L29-L44)
- [Project interface and virtual project accessors](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project.h#L62-L85)
- [Project file and project-owned settings](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/project_file.h#L94-L260)
- [Net settings](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/net_settings.h#L52-L120)
- [Library manager/adapter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_manager.h#L105-L157)
- [Symbol library adapter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/libraries/symbol_library_adapter.h#L52-L150)
- [Footprint library adapter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_library_adapter.h#L42-L180)
- [Library tables](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_table.h#L85-L100)
- [API handler base](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_handler.h#L58-L82)
- [API server and handler registration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_server.h#L55-L83)
- [Editor transaction handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_editor.cpp#L37-L190)
- [Schematic netlist handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L180-L190)
- [ERC task handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch_tasks.cpp#L197-L272)
- [DRC task handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb_tasks.cpp#L583-L672)
- [Symbol Editor handler registration and operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L66-L284)
- [Symbol Editor API context](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L35-L130)
- [OpenLibraryItem request](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L35-L52)

# API catalog {#api-catalog}

The public ABI is organized as eight host-owned capability tables. A plugin receives one root descriptor, then uses the capability pointers it needs. Each capability group has its own overview and a full member index.

During initialization, the host passes the plugin a pointer to \ref KUA_HostApi. The plugin's exported lifecycle descriptor is \ref KUA_ExtensionApi. A NULL capability pointer means that capability is unavailable. The fixed ABI version selects the complete table layout.

## Capability groups

- \ref kua_core_api — host identity and diagnostics.
- \ref kua_dispatch_api — deferred work on the editor GUI thread.
- \ref kua_editor_api — editor, document, view, selection, action metadata and schematic context.
- \ref kua_windows_api — native windows, controls, sizers and notebooks.
- \ref kua_menus_api — menus and menu-bar ownership.
- \ref kua_docking_api — AUI managers, panes and docking state.
- \ref kua_properties_api — native PropertyGrid operations and event callbacks.
- \ref kua_graphics_api — GAL overlays, canvas input, view state and geometry queries.

## Runtime and language helpers

- \ref kua_host_runtime — the root host descriptor, extension descriptor and editor lifecycle context.
- \ref kua_cpp_sdk — the small C++ borrowed-window helper.

## Reading a type page

Every capability-table page has a declaration overview followed by its documented members. Use the member list to jump to an operation, then read the detailed contract for its exact parameter, return, ownership, thread and side-effect rules. The Related types links and collaboration diagrams show actual type references; they are not claims of inheritance or interface implementation.

## ABI design notes

The API is a C ABI, not a hierarchy of C++ interfaces. Capability tables are C structs containing function pointers. The C++ SDK currently exposes a single final convenience class, kua::borrowed_wx_window, and does not define KiCad C++ base classes or virtual interfaces. Where there is no real inheritance relation, the reference shows related types and table dependencies instead of inventing an "implements" list.


/** @defgroup kua_capability_tables Capability tables
 * @brief The eight append-only host capability tables in ABI v1.
 * @details Each table is host-owned and immutable for the loaded process lifetime. The root
 * @ref KUA_HostApi contains a pointer to each table; a NULL pointer denotes an unavailable
 * capability. All tables are part of the fixed ABI v1 layout.
 */

/** @defgroup kua_core_api Core
 * @ingroup kua_capability_tables
 * @brief Host identity and diagnostic logging.
 * @details The core table exposes the ABI version, host build provenance, current editor kind,
 * opaque host context and diagnostic logging. The core pointer is required by ABI v1.
 * @see KUA_HostApi
 */

/** @defgroup kua_dispatch_api GUI-thread dispatch
 * @ingroup kua_capability_tables
 * @brief Queue extension work for delivery on the editor GUI thread.
 * @details Dispatch is deferred: a successful queue result is not callback completion.
 * The host does not take ownership of the callback's user-data pointer, and queued delivery
 * may be suppressed during shutdown.
 * @see KUA_GuiCallback
 */

/** @defgroup kua_editor_api Editor and document
 * @ingroup kua_capability_tables
 * @brief Editor context, document/view state, selection and action metadata.
 * @details This table contains editor-scoped and document-scoped operations. Handles are
 * tied to their owning editor; read each member contract for editor-specific support,
 * return conventions, threading and side effects.
 * @see KUA_EditorContext
 * @see KUA_UiActionDescriptor
 */

/** @defgroup kua_windows_api Native windows and controls
 * @ingroup kua_capability_tables
 * @brief Inspect and manage native windows, controls, sizers and notebook pages.
 * @details Window handles are opaque and owner-scoped. The host manages native editor
 * windows; extensions own only the native resources explicitly created for them.
 * Read the member contracts for parent/child requirements and destroy-versus-detach behavior.
 */

/** @defgroup kua_menus_api Menus
 * @ingroup kua_capability_tables
 * @brief Create and manage extension-owned native menus and menu bars.
 * @details Menu ownership is explicit. Borrowed, attached, detached and submenu handles
 * have different operation constraints; the individual member contracts describe which
 * forms are accepted and when an operation transfers ownership.
 */

/** @defgroup kua_docking_api Docking and AUI panes
 * @ingroup kua_capability_tables
 * @brief Integrate extension-owned windows with KiCad's wxAuiManager.
 * @details The options type is input to pane creation; state and details types are copied
 * value snapshots returned by query operations. They do not expose pointers into the
 * manager's internal pane array.
 * @see KUA_AuiPaneOptions
 * @see KUA_AuiPaneState
 * @see KUA_AuiPaneDetails
 */

/** @defgroup kua_properties_api PropertyGrid
 * @ingroup kua_capability_tables
 * @brief Create and manage native PropertyGrid content and callbacks.
 * @details PropertyGrid event callbacks run synchronously on the GUI thread. Vetoable
 * pre-change callbacks accept an edit only when they return exactly 1; ownership and
 * callback-token lifetime are documented per member.
 */

/** @defgroup kua_graphics_api GAL graphics and canvas
 * @ingroup kua_capability_tables
 * @brief Work with GAL overlays, view state and native canvas input.
 * @details Canvas coordinates are reported in distinct screen-pixel, client-pixel and
 * KiCad world-space internal-unit coordinate systems. Event snapshots are callback-scoped.
 * Geometric candidate queries are not a substitute for KiCad's native tool manager.
 * @see KUA_UiCanvasInputEvent
 */

/** @defgroup kua_host_runtime Host and extension lifecycle
 * @brief Root ABI descriptors and editor lifecycle context.
 * @details KUA_HostApi is the root passed to extension initialization. KUA_ExtensionApi is
 * the static descriptor exported by a module. KUA_EditorContext is a callback-scoped value
 * describing an editor frame; copy its opaque window handle if it must be retained.
 * @see KUA_HostApi
 * @see KUA_ExtensionApi
 * @see KUA_EditorContext
 */

/** @defgroup kua_cpp_sdk C++ convenience SDK
 * @brief Small non-owning C++ helpers layered over the C ABI.
 * @details The current public C++ helper provides a borrowed wxWindow reference for
 * extension-owned wxWidgets UI. It is not a wrapper around KiCad's C++ implementation API
 * and does not change native window ownership.
 * @see kua::borrowed_wx_window
 */

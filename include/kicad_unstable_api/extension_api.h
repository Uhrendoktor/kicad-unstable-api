/**
 * @mainpage KUA native extension API
 *
 * @brief An in-process, versioned C capability ABI for KiCad native extensions.
 *
 * KUA loads native extension modules into the KiCad process through its
 * experimental KIFACE proxy. Extensions use the C ABI for KiCad functionality
 * and may use the wxWidgets runtime already loaded by KiCad for extension-owned
 * UI. KUA does not expose KiCad C++ implementation classes as a stable ABI and
 * is not an out-of-process IPC/RPC server or client.
 *
 * @section kua_main_start Start here
 *
 * 1. Read the @ref KUA_HostApi descriptor and its linked capability tables.
 * 2. Implement the @ref KUA_ExtensionApi entry point using
 *    @ref KUA_DEFINE_PLUGIN or @ref KUA_DEFINE_PLUGIN_WITH_INIT.
 * 3. Use @ref kua::borrowed_wx_window when a C++ extension needs a borrowed
 *    editor parent window for plugin-owned wxWidgets UI.
 * 4. Study the buildable examples under the Examples navigation.
 *
 * @section kua_main_api API map
 *
 * The @ref KUA_HostApi descriptor points to nine immutable capability tables:
 * @ref KUA_CoreApi, @ref KUA_DispatchApi, @ref KUA_EditorApi, @ref KUA_PreviewApi,
 * @ref KUA_WindowsApi, @ref KUA_MenusApi, @ref KUA_DockingApi,
 * @ref KUA_PropertiesApi and @ref KUA_GraphicsApi. Each table documents its
 * purpose, members and exact operation contracts.
 *
 * @section kua_main_contract Contract and lifetime
 *
 * All public structures have a fixed ABI v1 layout. The host owns the
 * capability tables and keeps their pointers valid for the loaded process
 * lifetime. Opaque handles are owner-scoped and must not be interpreted as
 * native pointers. Each callback, operation and member describes its exact
 * thread, ownership, return-value and lifetime requirements. Do not treat
 * every nonzero integer as generic success. Migrated operations use the
 * fixed-width KUA_Status contract; operations that still return int32_t keep
 * their member-specific count, index, Boolean, status or UTF-8 length domain.
 *
 * @section kua_main_build Build compatibility
 *
 * KIFACE, KiCad C++ object layouts and wxWidgets internals are not stable ABIs.
 * Build the proxy and extension against the exact KiCad source/build and
 * wxWidgets binary configuration used by the target installation. Validate
 * changes in a disposable KiCad installation or build tree. The experimental
 * proxy replaces installed KIFACE modules and must be treated as reversible.
 *
 * @section kua_main_navigation Browse
 *
 * Doxygen generates the type index, per-type member summaries, all-member
 * index, capability groups, header references, collaboration diagrams and
 * symbol search from the comments beside declarations. There is no separate
 * hand-maintained API signature or member reference.
 */

/** @file
 * @brief Fixed-layout C ABI v1 for KUA native extensions.
 *
 * @details The documented field order and operation contracts are the ABI
 * source of truth for native extension modules. All editor-facing operations
 * are represented through opaque handles and owner-scoped capability tables.
 */

/**
 * @page kua_behavior_contract Operation, ownership and threading contract
 *
 * @brief Normative rules shared by the KUA v1 capability tables.
 *
 * @section kua_threading GUI-thread rules
 *
 * Except for core logging and GUI work submission, native UI/editor operations
 * are GUI-thread-only. Call them from an editor lifecycle callback or from work
 * queued with KUA_DispatchApi::post_to_gui. A queued callback is not invoked
 * inline. A successful queue result means accepted for delivery, not completed.
 * The host may suppress a queued callback after GUI dispatch is disabled during
 * shutdown; the host does not copy or own the extension's user_data.
 *
 * @section kua_handles Opaque handles and ownership
 *
 * Handles are opaque uint64_t tokens, not pointers. Zero is generally invalid,
 * but the precise result is operation-specific. Handles are scoped to their
 * owning editor/window. Native destruction invalidates affected handles and
 * subscriptions. Do not retain or use a handle after its owner is destroyed or
 * from another editor context. Borrowed native objects are never owned by the
 * extension and must not be deleted.
 *
 * @section kua_strings UTF-8 and callback data
 *
 * Input C strings are UTF-8 and are read only for the duration of the call.
 * Callback-provided string pointers are callback-scoped; copy them before
 * returning. Output functions document whether they return the required UTF-8
 * byte length excluding NUL or a status such as 1/-1, whether NULL with zero
 * capacity is a valid length query, and whether a supplied buffer is truncated.
 *
 * @section kua_results Operation-specific results
 *
 * KUA_Status is the standard fixed-width host-operation result type: zero means
 * success and the negative KUA_STATUS_* values identify stable failures. The
 * Dispatch operation below is the first capability member migrated to this
 * type. Other ABI-v1 operations that still declare int32_t retain their
 * operation-specific result domains until migrated. Do not cast every integer
 * result to Boolean or assume every nonzero value means success. Common legacy
 * patterns are:
 *
 * - Status operations commonly return 1 for an applied native operation, 0
 *   when a valid request is not applied (for example an absent item or native
 *   veto), and -1 for invalid arguments, stale/wrong-type handles or wrong
 *   thread. The member contract defines exceptions.
 * - Boolean queries commonly return 1 for true, 0 for false, and -1 for an
 *   invalid handle or unsupported type.
 * - Count/index queries return a count or zero-based index; negative results
 *   represent an invalid query or missing selection where documented.
 * - Handle-producing functions return a nonzero opaque handle on success and
 *   0 on failure.
 * - String/output functions return either required byte length or a
 *   documented status. Each member describes its exact buffer contract.
 * - Void notifications return no value.
 *
 * @section kua_exceptions Exception containment
 *
 * Exceptions thrown by KUA_GetExtension or an extension lifecycle callback are
 * caught by the host and logged. An entry-point exception rejects the module;
 * void notifications are contained; value-returning callbacks receive a
 * value-initialized fallback (zero for integer values, NULL for pointers).
 * A throwing initializer rejects the extension, and a throwing PropertyGrid
 * pre-change callback vetoes the edit.
 *
 * @section kua_compatibility Experimental compatibility boundary
 *
 * KUA is a research prototype, not a stable KiCad C++ ABI, a public KiCad SDK,
 * or an external IPC/RPC interface. KIFACE, KiCad C++ object layouts and
 * wxWidgets internals can change between builds. Build against the exact
 * KiCad source/build and wxWidgets binary configuration used by the target
 * installation. Portable adapter/ABI CI does not prove a complete production
 * proxy build and load inside every platform's KiCad installation.
 *
 * @see KUA_HostApi
 * @see KUA_ExtensionApi
 */

/**
 * @page kua_native_extension_guide Developing a KUA native extension
 *
 * @brief Implement the fixed-layout C ABI v1 from a native C11 or C++ extension module.
 *
 * KUA loads extension modules inside the KiCad process through its experimental
 * KIFACE proxy. Use the versioned C capability ABI for KiCad functionality.
 * A direct KiCad C++ dependency is exceptional and requires an explicitly
 * exported, low-churn public API plus exact-build coupling. C++ extensions may
 * use the wxWidgets runtime already loaded by KiCad for their own UI.
 *
 * Define exactly one exported KUA_GetExtension entry point using
 * @ref KUA_DEFINE_PLUGIN_WITH_INIT or @ref KUA_DEFINE_PLUGIN. Validate the
 * host ABI version and required capability-table pointers during initialize.
 * Register editor-dependent UI from the editor lifecycle callback and queue
 * worker-to-GUI work through @ref KUA_DispatchApi::post_to_gui.
 *
 * The host owns capability tables for the loaded process lifetime. Opaque
 * handles are owner-scoped; borrowed native windows and callback-scoped strings
 * must not be deleted or retained past their documented lifetime. All editor
 * and UI operations are GUI-thread-only unless a member explicitly says otherwise.
 *
 * For a first extension, study the @ref kua_examples page, then the plugin
 * identity and native build instructions on @ref kua_plugin_manifest.
 * For Python IPC add-ons that deploy a small native module, see
 * @ref kua_python_plugin_bootstrap.
 *
 * @see KUA_HostApi
 * @see KUA_ExtensionApi
 */

/** @defgroup kua_cpp_sdk C++ convenience SDK
 * @brief Small non-owning C++ helpers layered over the C capability ABI.
 * @details The helper API adds type-safe convenience for handles and borrowed
 * native windows. It does not expose KiCad C++ implementation classes, own
 * native objects, or provide a separate runtime.
 * @see kua::borrowed_wx_window
 */

/** @defgroup kua_capability_tables Capability tables
 * @brief The eight append-only host capability tables in ABI v1.
 * @details Each table is host-owned and immutable for the loaded process lifetime.
 * The root @ref KUA_HostApi contains a pointer to each table; a NULL pointer
 * denotes an unavailable capability. All tables are part of the fixed ABI v1 layout.
 */

/** @defgroup kua_core_api Core
 * @ingroup kua_capability_tables
 * @brief Host identity and diagnostic logging.
 * @details The core table exposes the ABI version, host build provenance, current
 * editor kind, opaque host context and diagnostic logging. The core pointer is
 * required by ABI v1.
 * @see KUA_HostApi
 */

/** @defgroup kua_dispatch_api GUI-thread dispatch
 * @ingroup kua_capability_tables
 * @brief Queue extension work for delivery on the editor GUI thread.
 * @details Dispatch is deferred: a successful queue result is not callback
 * completion. The host does not take ownership of the callback's user-data
 * pointer, and queued delivery may be suppressed during shutdown.
 * @see KUA_GuiCallback
 */

/** @defgroup kua_editor_api Editor and document
 * @ingroup kua_capability_tables
 * @brief Editor context, document/view state, selection and action metadata.
 * @details This table contains editor-scoped and document-scoped operations.
 * Handles are tied to their owning editor; read each member contract for
 * editor-specific support, return conventions, threading and side effects.
 * @see KUA_EditorContext
 * @see KUA_UiActionDescriptor
 */

/** @defgroup kua_windows_api Native windows and controls
 * @ingroup kua_capability_tables
 * @brief Inspect and manage native windows, controls, sizers and notebook pages.
 * @details Window handles are opaque and owner-scoped. The host manages native
 * editor windows; extensions own only the native resources explicitly created
 * for them. Read member contracts for parent/child requirements and destroy-versus-detach behavior.
 */

/** @defgroup kua_menus_api Menus
 * @ingroup kua_capability_tables
 * @brief Create and manage extension-owned native menus and menu bars.
 * @details Menu ownership is explicit. Borrowed, attached, detached and submenu
 * handles have different operation constraints; the individual member contracts
 * describe which forms are accepted and when an operation transfers ownership.
 */

/** @defgroup kua_docking_api Docking and AUI panes
 * @ingroup kua_capability_tables
 * @brief Integrate extension-owned windows with KiCad's wxAuiManager.
 * @details The options type is input to pane creation; state and details types
 * are copied value snapshots returned by query operations. They do not expose
 * pointers into the manager's internal pane array.
 * @see KUA_AuiPaneOptions
 * @see KUA_AuiPaneState
 * @see KUA_AuiPaneDetails
 */

/** @defgroup kua_properties_api PropertyGrid
 * @ingroup kua_capability_tables
 * @brief Create and manage native PropertyGrid content and callbacks.
 * @details PropertyGrid event callbacks run synchronously on the GUI thread.
 * Vetoable pre-change callbacks accept an edit only when they return exactly 1;
 * ownership and callback-token lifetime are documented per member.
 */

/** @defgroup kua_graphics_api GAL graphics and canvas
 * @ingroup kua_capability_tables
 * @brief Work with GAL overlays, view state and native canvas input.
 * @details Canvas coordinates are reported in screen-pixel, client-pixel and
 * KiCad world-space internal-unit coordinate systems. Event snapshots are
 * callback-scoped. Geometric candidate queries are not a substitute for KiCad's
 * native tool manager.
 * @see KUA_UiCanvasInputEvent
 */

/** @defgroup kua_host_runtime Host and extension lifecycle
 * @brief Root ABI descriptors and editor lifecycle context.
 * @details KUA_HostApi is the root passed to extension initialization.
 * KUA_ExtensionApi is the static descriptor exported by a module.
 * KUA_EditorContext is a callback-scoped value describing an editor frame.
 * Copy its opaque window handle if it must be retained.
 * @see KUA_HostApi
 * @see KUA_ExtensionApi
 * @see KUA_EditorContext
 */

#ifndef KICAD_UNSTABLE_API_EXTENSION_API_H
#define KICAD_UNSTABLE_API_EXTENSION_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief First supported fixed-layout native extension ABI version. */
#define KUA_EXTENSION_ABI_V1 1u

    /**
     * @brief Fixed-width signed result code returned by migrated KUA host operations.
     * @details KUA_Status is exactly int32_t. Success is zero and defined errors
     * are negative. Not every operation can return every status. ABI v1
     * operations that still declare int32_t retain their member-specific result
     * contract until they are migrated to this type.
     * @see KUA_DispatchApi::post_to_gui
     */
    typedef int32_t KUA_Status;

    /**
     * @brief Standard KUA host-operation status values.
     * @details These stable values are shared across capability tables. A member
     * documents which statuses it can return; callers must not assume every
     * operation uses every value.
     */
    enum
    {
        /** @brief The operation completed successfully or work was accepted as documented. */
        KUA_STATUS_OK = 0,
        /** @brief One or more caller-supplied arguments are invalid. */
        KUA_STATUS_INVALID_ARGUMENT = -1,
        /** @brief A supplied opaque handle is zero, stale, foreign or of the wrong resource type. */
        KUA_STATUS_INVALID_HANDLE = -2,
        /** @brief The operation was invoked from a thread other than the required thread. */
        KUA_STATUS_WRONG_THREAD = -3,
        /** @brief The host build does not support the requested operation. */
        KUA_STATUS_UNSUPPORTED = -4,
        /** @brief The operation does not apply to the current editor or document context. */
        KUA_STATUS_NOT_APPLICABLE = -5,
        /** @brief The requested native object or value does not exist. */
        KUA_STATUS_NOT_FOUND = -6,
        /** @brief A caller-owned output buffer is too small for the required result. */
        KUA_STATUS_INSUFFICIENT_BUFFER = -7,
        /** @brief The native operation or request was explicitly cancelled. */
        KUA_STATUS_CANCELLED = -8,
        /** @brief The host is shutting down and no longer accepts the operation. */
        KUA_STATUS_SHUTTING_DOWN = -9,
        /** @brief An unexpected host-side failure prevented the operation. */
        KUA_STATUS_INTERNAL_ERROR = -10,
        /** @brief A required host subsystem or runtime is not currently available. */
        KUA_STATUS_UNAVAILABLE = -11
    };

    /** @brief Identifies the editor context that owns an extension callback or native handle. */
    typedef enum KUA_EditorKind
    {
        /** @brief Editor kind is unavailable or not one of the supported editor frames. */
        KUA_EDITOR_UNKNOWN = 0,
        /** @brief Primary Eeschema editor. */
        KUA_EDITOR_SCHEMATIC = 1,
        /** @brief Primary PCB Editor. */
        KUA_EDITOR_PCB = 2,
        /** @brief Native Symbol Editor KIWAY player created by the Eeschema KIFACE. */
        KUA_EDITOR_SYMBOL_EDITOR = 3
    } KUA_EditorKind;

    /**
     * @brief Identifies the editor delivered to an extension lifecycle callback.
     * @details The editor is represented by its kind and a borrowed KUA handle
     * for the root wxWindow. Use the C window capability for native window
     * operations or the C++ SDK accessor to obtain a borrowed wxWindow* for
     * plugin-owned wxWidgets UI. The handle is invalidated when the root
     * window is destroyed.
     */
    typedef struct KUA_EditorContext
    {
        /** @brief Editor identifier from KUA_EditorKind. */
        uint32_t editor_kind;
        /** @brief Borrowed KUA window handle for the editor root; owner-scoped and invalidated on destruction. */
        uint64_t editor_window;
    } KUA_EditorContext;

    /**
     * @brief Void callback used for menu commands and work queued with post_to_gui.
     * @details Use when the host must notify extension code without a return decision. The host catches C++ exceptions;
     * callbacks execute on the editor GUI thread.
     * @param user_data Extension-owned context pointer forwarded unchanged to the callback.
     * @return No value.
     * @example examples/c/gui-dispatch/gui_dispatch.c
     */
    typedef void (*KUA_GuiCallback)(void* user_data);
    /**
     * @brief Receives shown, hidden and destroying notifications for native editor windows.
     * @details Use after ui_window_observe when an extension needs to track editor-created dialogs or child windows.
     * Invoked synchronously on the GUI thread; keep it short and do not retain the callback-scoped handle for
     * DESTROYING.
     * @param window Opaque handle for the window generating the notification.
     * @param event_kind KUA_UiWindowEventKind value describing the lifecycle event.
     * @param user_data Extension-owned context pointer supplied to ui_window_observe.
     * @return No value.
     * @example examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    typedef void (*KUA_UiWindowEventCallback)(uint64_t window, uint32_t event_kind, void* user_data);
    /**
     * @brief Callback for coalesced native selection-snapshot changes on an editor frame.
     * @details Invoked synchronously on the GUI thread when the 100 ms sampled selection snapshot changes. Multiple
     * changes inside one sampling interval may coalesce; this is not a TOOL_MANAGER message subscription.
     * @param editor_frame Opaque KUA editor-frame handle; valid while the frame is alive.
     * @param event_kind The KUA_UI_SELECTION_CHANGED value.
     * @param selection_count Current native selection count sampled on the GUI thread after a selected item or the
     * primary selected item changes.
     * @param user_data Extension-owned context pointer supplied to ui_selection_observe().
     * @return No value.
     * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    typedef void (*KUA_UiSelectionEventCallback)(uint64_t editor_frame, uint32_t event_kind, int32_t selection_count,
                                                 void* user_data);
    /* property_name is UTF-8 data valid only for the duration of this GUI-thread callback. */
    /**
     * @brief Receives non-vetoable notification events from a native PropertyGrid.
     * @details Use with ui_property_grid_bind_event to react to selection, value, page, label or column events. Runs
     * synchronously on the GUI thread; property_name is callback-scoped UTF-8.
     * @param grid Opaque handle to the emitting PropertyGrid.
     * @param event_kind KUA_UiPropertyGridEventKind value identifying the event.
     * @param property_name UTF-8 property name valid only for this callback; may be empty when the event has no
     * property.
     * @param user_data Extension-owned context pointer supplied when subscribing.
     * @return No value.
     * @example examples/c/property-grid-profile/property_grid_profile.c
     */
    typedef void (*KUA_UiPropertyGridEventCallback)(uint64_t grid, uint32_t event_kind, const char* property_name,
                                                    void* user_data);
    /*
     * Called synchronously before a user edit is committed. Both strings are
     * callback-scoped UTF-8. Return 1 to accept the pending value; any other
     * return value vetoes the change.
     */
    /**
     * @brief Decides whether a pending PropertyGrid edit is accepted.
     * @details Use with ui_property_grid_bind_changing_event to validate user edits before KiCad commits them. Runs
     * synchronously on the GUI thread; both strings are callback-scoped UTF-8. Return exactly 1 to accept; any other
     * value or a thrown exception vetoes the edit.
     * @param grid Opaque handle to the emitting PropertyGrid.
     * @param property_name UTF-8 name of the property being edited.
     * @param proposed_value UTF-8 text representation of the pending value.
     * @param user_data Extension-owned context pointer supplied when subscribing.
     * @return Exactly 1 to accept the edit; all other values veto it.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    typedef int32_t (*KUA_UiPropertyGridChangingCallback)(uint64_t grid, const char* property_name,
                                                          const char* proposed_value, void* user_data);

    /** @brief Notification kinds emitted by the native Properties wxPropertyGrid.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    typedef enum KUA_UiPropertyGridEventKind
    {
        /** @brief A property was selected. */
        KUA_UI_PROPERTY_GRID_SELECTED = 1,
        /** @brief A property value changed. */
        KUA_UI_PROPERTY_GRID_CHANGED = 2,
        /** @brief A property was highlighted. */
        KUA_UI_PROPERTY_GRID_HIGHLIGHTED = 3,
        /** @brief The user right-clicked a property. */
        KUA_UI_PROPERTY_GRID_RIGHT_CLICK = 4,
        /** @brief The property grid's page changed. */
        KUA_UI_PROPERTY_GRID_PAGE_CHANGED = 5,
        /** @brief A property category/item was collapsed. */
        KUA_UI_PROPERTY_GRID_ITEM_COLLAPSED = 6,
        /** @brief A property category/item was expanded. */
        KUA_UI_PROPERTY_GRID_ITEM_EXPANDED = 7,
        /** @brief The user double-clicked a property. */
        KUA_UI_PROPERTY_GRID_DOUBLE_CLICK = 8,
        /** @brief Inline property-label editing is beginning. */
        KUA_UI_PROPERTY_GRID_LABEL_EDIT_BEGIN = 9,
        /** @brief Inline property-label editing is ending. */
        KUA_UI_PROPERTY_GRID_LABEL_EDIT_ENDING = 10,
        /** @brief A property-grid column drag is beginning. */
        KUA_UI_PROPERTY_GRID_COLUMN_BEGIN_DRAG = 11,
        /** @brief A property-grid column is being dragged. */
        KUA_UI_PROPERTY_GRID_COLUMN_DRAGGING = 12,
        /** @brief A property-grid column drag has ended. */
        KUA_UI_PROPERTY_GRID_COLUMN_END_DRAG = 13
    } KUA_UiPropertyGridEventKind;

    /** @brief Supported native wxWidgets window/control classes accepted by ui_window_create. */
    typedef enum KUA_UiWindowKind
    {
        /** @brief wxPanel child container. */
        KUA_UI_WINDOW_PANEL = 1,
        /** @brief wxDialog top-level dialog window. */
        KUA_UI_WINDOW_DIALOG = 2,
        /** @brief wxFrame top-level frame window. */
        KUA_UI_WINDOW_FRAME = 3,
        /** @brief wxNotebook page container. */
        KUA_UI_WINDOW_NOTEBOOK = 4,
        /** @brief wxStaticText label control. */
        KUA_UI_WINDOW_STATIC_TEXT = 5,
        /** @brief wxButton push button. */
        KUA_UI_WINDOW_BUTTON = 6,
        /** @brief wxTextCtrl editable text control. */
        KUA_UI_WINDOW_TEXT_CTRL = 7,
        /** @brief wxCheckBox Boolean control. */
        KUA_UI_WINDOW_CHECK_BOX = 8,
        /** @brief wxChoice drop-down selection control. */
        KUA_UI_WINDOW_CHOICE = 9,
        /** @brief wxListCtrl in report mode, suitable for native tabular lists. */
        KUA_UI_WINDOW_LIST_CTRL = 10
    } KUA_UiWindowKind;

/*
 * Window notifications are delivered synchronously on the KiCad GUI thread.
 * The handle passed for DESTROYING is valid only during the callback.
 * Observers must return promptly and must not consume or replace wx events.
 */
    /** @brief Window lifecycle notifications delivered to ui_window_observe callbacks. */
    typedef enum KUA_UiWindowEventKind
    {
        /** @brief Window became visible. */
        KUA_UI_WINDOW_SHOWN = 1,
        /** @brief Window became hidden. */
        KUA_UI_WINDOW_HIDDEN = 2,
        /** @brief Window destruction is beginning; its event handle is valid only during this callback. */
        KUA_UI_WINDOW_DESTROYING = 3
    } KUA_UiWindowEventKind;

    /**
     * @brief Native input event kinds observed on an editor's GAL canvas subtree.
     * @details Events are delivered synchronously before the target wxWidgets handler processes them. The callback may
     * consume an event explicitly; all other callback return values preserve normal KiCad event processing.
     */
    typedef enum KUA_UiCanvasInputEventKind
    {
        /** @brief The pointer entered a canvas or one of its native child windows. */
        KUA_UI_CANVAS_POINTER_ENTER = 1,
        /** @brief The pointer left a canvas or one of its native child windows. */
        KUA_UI_CANVAS_POINTER_LEAVE = 2,
        /** @brief The pointer moved within a canvas or one of its native child windows. */
        KUA_UI_CANVAS_POINTER_MOVE = 3,
        /** @brief The left mouse button was pressed. */
        KUA_UI_CANVAS_LEFT_DOWN = 4,
        /** @brief The left mouse button was released. */
        KUA_UI_CANVAS_LEFT_UP = 5,
        /** @brief The native double-click event for the left mouse button. */
        KUA_UI_CANVAS_LEFT_DOUBLE_CLICK = 6,
        /** @brief The middle mouse button was pressed. */
        KUA_UI_CANVAS_MIDDLE_DOWN = 7,
        /** @brief The middle mouse button was released. */
        KUA_UI_CANVAS_MIDDLE_UP = 8,
        /** @brief The native double-click event for the middle mouse button. */
        KUA_UI_CANVAS_MIDDLE_DOUBLE_CLICK = 9,
        /** @brief The right mouse button was pressed. */
        KUA_UI_CANVAS_RIGHT_DOWN = 10,
        /** @brief The right mouse button was released. */
        KUA_UI_CANVAS_RIGHT_UP = 11,
        /** @brief The native double-click event for the right mouse button. */
        KUA_UI_CANVAS_RIGHT_DOUBLE_CLICK = 12,
        /** @brief The mouse wheel was rotated. */
        KUA_UI_CANVAS_WHEEL = 13,
        /** @brief A keyboard key was pressed. */
        KUA_UI_CANVAS_KEY_DOWN = 14,
        /** @brief A keyboard key was released. */
        KUA_UI_CANVAS_KEY_UP = 15,
        /** @brief A translated character event was received. */
        KUA_UI_CANVAS_KEY_CHAR = 16,
        /** @brief A character-hook event was received before normal key processing. */
        KUA_UI_CANVAS_KEY_CHAR_HOOK = 17
    } KUA_UiCanvasInputEventKind;

    /** @brief Modifier flags carried by a native canvas input event. */
    typedef enum KUA_UiCanvasInputModifier
    {
        /** @brief Shift was held while the event was generated. */
        KUA_UI_CANVAS_MOD_SHIFT = 1u << 0,
        /** @brief Control was held while the event was generated. */
        KUA_UI_CANVAS_MOD_CONTROL = 1u << 1,
        /** @brief Alt was held while the event was generated. */
        KUA_UI_CANVAS_MOD_ALT = 1u << 2,
        /** @brief Meta/Command was held while the event was generated. */
        KUA_UI_CANVAS_MOD_META = 1u << 3
    } KUA_UiCanvasInputModifier;

    /** @brief Mouse-button state flags carried by a native canvas input event. */
    typedef enum KUA_UiCanvasInputButton
    {
        /** @brief The left mouse button is down. */
        KUA_UI_CANVAS_BUTTON_LEFT = 1u << 0,
        /** @brief The middle mouse button is down. */
        KUA_UI_CANVAS_BUTTON_MIDDLE = 1u << 1,
        /** @brief The right mouse button is down. */
        KUA_UI_CANVAS_BUTTON_RIGHT = 1u << 2
    } KUA_UiCanvasInputButton;

    /**
     * @brief Copied coordinates and input state for one native canvas event.
     * @details The struct is owned by the host and valid only for the duration of the callback. screen_x/screen_y are
     * desktop screen pixels; canvas_x/canvas_y are client pixels relative to the owning GAL canvas; world_x/world_y are
     * KiCad world coordinates in internal units (IU). Keyboard events use the current pointer position for their
     * coordinate context. Button flags are populated for mouse events; key events report no mouse-button flags.
     */
    typedef struct KUA_UiCanvasInputEvent
    {
        /** @brief KUA_UiCanvasInputEventKind value identifying the native event. */
        uint32_t event_kind;
        /** @brief Bitwise OR of KUA_UiCanvasInputModifier values active for the event. */
        uint32_t modifiers;
        /** @brief Bitwise OR of KUA_UiCanvasInputButton values currently down for a mouse event. */
        uint32_t buttons;
        /** @brief Desktop screen X coordinate in pixels. */
        int32_t screen_x;
        /** @brief Desktop screen Y coordinate in pixels. */
        int32_t screen_y;
        /** @brief X coordinate in pixels relative to the owning GAL canvas client area. */
        int32_t canvas_x;
        /** @brief Y coordinate in pixels relative to the owning GAL canvas client area. */
        int32_t canvas_y;
        /** @brief KiCad world-space X coordinate in internal units (IU). */
        double world_x;
        /** @brief KiCad world-space Y coordinate in internal units (IU). */
        double world_y;
        /** @brief Native wheel rotation for KUA_UI_CANVAS_WHEEL; otherwise zero. */
        int32_t wheel_rotation;
        /** @brief Native wheel delta for KUA_UI_CANVAS_WHEEL; otherwise zero. */
        int32_t wheel_delta;
        /** @brief wxWidgets key code for a keyboard event; otherwise zero. */
        int32_t key_code;
    } KUA_UiCanvasInputEvent;

    /**
     * @brief Receives a native event before KiCad's canvas child handler processes it.
     * @details Runs synchronously on the GUI thread. The event snapshot is borrowed and valid only until the callback
     * returns. Return exactly 1 to consume the native event; every other value allows normal wxWidgets/KiCad
     * processing. All subscriptions matching the same event are notified in token order; the event is consumed if any
     * returns 1. Keep the callback short and do not block the editor.
     * @param editor_frame Opaque handle for the primary editor frame that owns the canvas subscription.
     * @param event Borrowed coordinate/input snapshot valid only for this callback.
     * @param user_data Extension-owned context supplied when subscribing.
     * @return Exactly 1 to consume the event; all other values pass it through to normal KiCad processing.
     * @example examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c
     */
    typedef int32_t (*KUA_UiCanvasInputCallback)(uint64_t editor_frame, const KUA_UiCanvasInputEvent* event,
                                                 void* user_data);

    /** @brief Coalesced changes to a native editor's selected-item identity snapshot. */
    typedef enum KUA_UiSelectionEventKind
    {
        /** @brief The selected item set or native primary selected item changed since the previous sample. */
        KUA_UI_SELECTION_CHANGED = 1
    } KUA_UiSelectionEventKind;

    /** @brief Native sizer layout types supported by ui_sizer_create. */
    typedef enum KUA_UiSizerKind
    {
        /** @brief Box sizer; orientation selects horizontal or vertical layout. */
        KUA_UI_SIZER_BOX = 1,
        /** @brief Flexible grid sizer. */
        KUA_UI_SIZER_FLEX_GRID = 2
    } KUA_UiSizerKind;

    /** @brief Native menu item styles accepted by menu append/insert operations. */
    typedef enum KUA_UiMenuItemKind
    {
        /** @brief Ordinary command item. */
        KUA_UI_MENU_NORMAL = 0,
        /** @brief Checkable menu item. */
        KUA_UI_MENU_CHECK = 1,
        /** @brief Radio menu item. */
        KUA_UI_MENU_RADIO = 2,
        /** @brief Separator item; returned by ui_menu_get_item_details, not accepted by append/insert. */
        KUA_UI_MENU_SEPARATOR = 3
    } KUA_UiMenuItemKind;

    /** @brief Native KiCad action scope values copied from TOOL_ACTION::GetScope(). */
    typedef enum KUA_UiActionScope
    {
        /** @brief Action is available only in the owning tool's context. */
        KUA_UI_ACTION_SCOPE_CONTEXT = 1,
        /** @brief Action is available while its owning editor tools are active. */
        KUA_UI_ACTION_SCOPE_ACTIVE = 2,
        /** @brief Action has global editor scope. */
        KUA_UI_ACTION_SCOPE_GLOBAL = 3
    } KUA_UiActionScope;

    /** @brief Bit mask values copied from TOOL_ACTION activation/notification flags. */
    typedef enum KUA_UiActionFlags
    {
        /** @brief Action activates or switches to a tool. */
        KUA_UI_ACTION_FLAG_ACTIVATION = 1u << 0,
        /** @brief Action is a broadcast notification rather than an interactive command. */
        KUA_UI_ACTION_FLAG_NOTIFICATION = 1u << 1
    } KUA_UiActionFlags;

    /** @brief Bit mask values describing how an action is configured for native toolbars. */
    typedef enum KUA_UiActionToolbarState
    {
        /** @brief Action is hidden from the toolbar. */
        KUA_UI_ACTION_TOOLBAR_HIDDEN = 1u << 0,
        /** @brief Action is displayed as a toggle button. */
        KUA_UI_ACTION_TOOLBAR_TOGGLE = 1u << 1,
        /** @brief Action can be cancelled by clicking its toolbar button again. */
        KUA_UI_ACTION_TOOLBAR_CANCEL = 1u << 2
    } KUA_UiActionToolbarState;

    /**
     * @brief Caller-sized snapshot of inline TOOL_ACTION metadata.
     * @details All fields are copied values. icon_id is the numeric KiCad BITMAPS identifier for this build; it is not
     * image data or a stable cross-version identifier. action_id may be negative when KiCad has not registered the
     * action. The action name and optional group name are returned separately as UTF-8 strings. Translated
     * labels/descriptions, arbitrary ki::any parameters, native action pointers and dispatch functions are deliberately
     * not exposed.
     */
    typedef struct KUA_UiActionDescriptor
    {
        /** @brief Native action scope from KUA_UiActionScope. */
        uint32_t scope;
        /** @brief KUA_UI_ACTION_FLAG_* bit mask. */
        uint32_t flags;
        /** @brief KUA_UI_ACTION_TOOLBAR_* bit mask. */
        uint32_t toolbar_state;
        /** @brief Numeric KiCad BITMAPS identifier, or zero when no icon is assigned. */
        uint32_t icon_id;
        /** @brief Native TOOL_ACTION identifier; may be negative before registration. */
        int32_t action_id;
        /** @brief Native UI command identifier returned by TOOL_ACTION::GetUIId(). */
        int32_t ui_id;
        /** @brief Nonzero when an explicit UI identifier was assigned. */
        int32_t has_custom_ui_id;
        /** @brief Default primary hotkey key code, or zero when none is configured. */
        int32_t default_hotkey;
        /** @brief Default alternate hotkey key code, or zero when none is configured. */
        int32_t default_hotkey_alt;
        /** @brief Current primary hotkey key code after user settings are applied. */
        int32_t hotkey;
        /** @brief Current alternate hotkey key code after user settings are applied. */
        int32_t hotkey_alt;
        /** @brief Reserved for append-only descriptor growth; returned as zero. */
        uint32_t reserved[4];
    } KUA_UiActionDescriptor;

    /**
     * @brief Initial or reported wxAuiManager pane docking directions.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    typedef enum KUA_AuiDirection
    {
        /** @brief Dock pane at the left side. */
        KUA_AUI_LEFT = 0,
        /** @brief Dock pane at the right side. */
        KUA_AUI_RIGHT = 1,
        /** @brief Dock pane at the top. */
        KUA_AUI_TOP = 2,
        /** @brief Dock pane at the bottom. */
        KUA_AUI_BOTTOM = 3,
        /** @brief Place pane in the central dock area. */
        KUA_AUI_CENTER = 4,
        /** @brief Place pane in a floating frame. */
        KUA_AUI_FLOATING = 5
    } KUA_AuiDirection;

    /**
     * @brief Convenience layouts accepted by ui_aui_pane_apply_preset.
     * @details Values are copied across the ABI; no wxAuiPaneInfo pointer is exposed.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    typedef enum KUA_AuiPanePreset
    {
        /** @brief Reset the pane to the native default-pane layout. */
        KUA_AUI_PANE_PRESET_DEFAULT = 0,
        /** @brief Configure the pane as a toolbar. */
        KUA_AUI_PANE_PRESET_TOOLBAR = 1,
        /** @brief Configure the pane as the central pane. */
        KUA_AUI_PANE_PRESET_CENTER = 2
    } KUA_AuiPanePreset;

/**
 * @brief Bit mask values controlling native wxAuiPaneInfo buttons, borders, movement and docking behavior.
 * @see examples/c/aui-pane-profile/aui_pane_profile.c
 */
enum
{
    /** @brief Show the pane close button. */
    KUA_AUI_CLOSE_BUTTON = 1u << 0,
    /** @brief Show the pane pin button. */
    KUA_AUI_PIN_BUTTON = 1u << 1,
    /** @brief Show the pane caption. */
    KUA_AUI_CAPTION_VISIBLE = 1u << 2,
    /** @brief Draw the pane border. */
    KUA_AUI_PANE_BORDER = 1u << 3,
    /** @brief Allow the pane to be moved. */
    KUA_AUI_MOVABLE = 1u << 4,
    /** @brief Allow the pane to be resized. */
    KUA_AUI_RESIZABLE = 1u << 5,
    /** @brief Allow the pane to be detached into a floating frame. */
    KUA_AUI_FLOATABLE = 1u << 6,
    /** @brief Allow docking in the four directional dock areas. */
    KUA_AUI_DOCKABLE = 1u << 7,
    /** @brief Show the pane maximize button. */
    KUA_AUI_MAXIMIZE_BUTTON = 1u << 8,
    /** @brief Show the pane minimize button. */
    KUA_AUI_MINIMIZE_BUTTON = 1u << 9,
    /** @brief Show the pane gripper. */
    KUA_AUI_GRIPPER = 1u << 10,
    /** @brief Place the pane gripper at the top. */
    KUA_AUI_GRIPPER_TOP = 1u << 11,
    /** @brief Destroy the pane window when its close action is accepted. */
    KUA_AUI_DESTROY_ON_CLOSE = 1u << 12,
    /** @brief Fix the pane's dock position. */
    KUA_AUI_DOCK_FIXED = 1u << 13,
    /** @brief Allow docking at the top. */
    KUA_AUI_TOP_DOCKABLE = 1u << 14,
    /** @brief Allow docking at the bottom. */
    KUA_AUI_BOTTOM_DOCKABLE = 1u << 15,
    /** @brief Allow docking at the left. */
    KUA_AUI_LEFT_DOCKABLE = 1u << 16,
    /** @brief Allow docking at the right. */
    KUA_AUI_RIGHT_DOCKABLE = 1u << 17
};

/**
 * @brief Input options for adding an existing native window to a wxAuiManager.
 * @details Use when an extension contributes a dockable panel or toolbar. Pass a fully initialized KUA_AuiPaneOptions
 * value; strings are UTF-8 and are consumed during the call.
 * @see examples/c/aui-pane-profile/aui_pane_profile.c
 */
typedef struct KUA_AuiPaneOptions
{
    /** @brief UTF-8 unique pane name within the AUI manager; used to identify serialized pane state. */
    const char* name;
    /** @brief Optional UTF-8 caption displayed by the native pane; NULL uses the pane name as the caption. */
    const char* caption;
    /** @brief Initial dock direction from KUA_AuiDirection. */
    uint32_t direction;
    /** @brief AUI dock layer in which the pane is placed. */
    int32_t layer;
    /** @brief AUI dock row within the selected layer. */
    int32_t row;
    /** @brief AUI position within the selected row. */
    int32_t position;
    /** @brief Preferred pane width in pixels; use -1 together with best_height=-1 for wxDefaultSize. */
    int32_t best_width;
    /** @brief Preferred pane height in pixels; use -1 together with best_width=-1 for wxDefaultSize. */
    int32_t best_height;
    /** @brief Minimum pane width in pixels; use -1 with min_height=-1 for wxDefaultSize. */
    int32_t min_width;
    /** @brief Minimum pane height in pixels; use -1 with min_width=-1 for wxDefaultSize. */
    int32_t min_height;
    /** @brief Bitwise KUA_AUI_* pane flags controlling buttons, border, mobility, resizing and docking behavior. */
    uint32_t flags;
} KUA_AuiPaneOptions;

/**
 * @brief Relative insertion levels accepted by ui_aui_insert_pane.
 * @see examples/c/aui-pane-profile/aui_pane_profile.c
 */
typedef enum KUA_AuiInsertLevel
{
    /** @brief Insert at the same docking level as the reference pane. */
    KUA_AUI_INSERT_PANE = 0,
    /** @brief Insert into the reference pane's docking row. */
    KUA_AUI_INSERT_ROW = 1,
    /** @brief Insert into the reference dock. */
    KUA_AUI_INSERT_DOCK = 2
} KUA_AuiInsertLevel;

/* Value snapshot of a wxAuiPaneInfo. Does not expose a pointer into the manager's
   internal pane array, whose references can be invalidated by docking operations. */
/**
 * @brief Basic value snapshot of a native AUI pane's state and docking position.
 * @details Use after pane creation or docking changes to inspect visibility, docking mode, flags and location without
 * exposing wxAuiPaneInfo storage. The getter writes the complete fixed v1 state structure.
 * @see examples/c/aui-pane-profile/aui_pane_profile.c
 */
typedef struct KUA_AuiPaneState
{
    /** @brief 1 when wxAuiPaneInfo represents a valid managed pane; otherwise 0. */
    int32_t is_ok;
    /** @brief 1 when the pane is currently shown; otherwise 0. */
    int32_t is_shown;
    /** @brief 1 when the pane is docked; otherwise 0. */
    int32_t is_docked;
    /** @brief 1 when the pane is floating in its own frame; otherwise 0. */
    int32_t is_floating;
    /** @brief 1 when docking position/size is fixed; otherwise 0. */
    int32_t is_fixed;
    /** @brief 1 when the user may move the pane; otherwise 0. */
    int32_t is_movable;
    /** @brief 1 when the pane may be resized; otherwise 0. */
    int32_t is_resizable;
    /** @brief 1 when the pane may be floated; otherwise 0. */
    int32_t is_floatable;
    /** @brief 1 when the pane may be docked; otherwise 0. */
    int32_t is_dockable;
    /** @brief Current pane direction from KUA_AuiDirection; KUA_AUI_FLOATING denotes a floating pane and -1 means
     * unknown. */
    int32_t direction;
    /** @brief AUI dock layer in which the pane is placed. */
    int32_t layer;
    /** @brief AUI dock row within the selected layer. */
    int32_t row;
    /** @brief AUI position within the selected row. */
    int32_t position;
} KUA_AuiPaneState;

/* Extended value snapshot of wxAuiPaneInfo. Size pairs may be (-1,-1), which
   denotes wxDefaultSize. Floating position is in screen pixels. */
/**
 * @brief Extended value snapshot of AUI pane sizing, floating geometry and presentation flags.
 * @details Use when restoring or displaying detailed pane configuration. The fixed v1 structure contains all fields
 * returned by this getter.
 * @see examples/c/aui-pane-profile/aui_pane_profile.c
 */
typedef struct KUA_AuiPaneDetails
{
    /** @brief Preferred pane width in pixels; use -1 together with best_height=-1 for wxDefaultSize. */
    int32_t best_width;
    /** @brief Preferred pane height in pixels; use -1 together with best_width=-1 for wxDefaultSize. */
    int32_t best_height;
    /** @brief Minimum pane width in pixels; use -1 with min_height=-1 for wxDefaultSize. */
    int32_t min_width;
    /** @brief Minimum pane height in pixels; use -1 with min_width=-1 for wxDefaultSize. */
    int32_t min_height;
    /** @brief Maximum pane width in pixels; use -1 with max_height=-1 for wxDefaultSize. */
    int32_t max_width;
    /** @brief Maximum pane height in pixels; use -1 with max_width=-1 for wxDefaultSize. */
    int32_t max_height;
    /** @brief Floating frame X position in screen pixels. */
    int32_t floating_x;
    /** @brief Floating frame Y position in screen pixels. */
    int32_t floating_y;
    /** @brief Floating frame width in screen pixels. */
    int32_t floating_width;
    /** @brief Floating frame height in screen pixels. */
    int32_t floating_height;
    /** @brief 1 when this pane is maximized; otherwise 0. */
    int32_t is_maximized;
    /** @brief 1 when the pane caption is visible; otherwise 0. */
    int32_t caption_visible;
    /** @brief 1 when the pane has a gripper; otherwise 0. */
    int32_t has_gripper;
    /** @brief 1 when the gripper is placed at the top; otherwise 0. */
    int32_t gripper_top;
    /** @brief 1 when the pane border is enabled; otherwise 0. */
    int32_t pane_border;
    /** @brief 1 when the pane has a close button; otherwise 0. */
    int32_t close_button;
    /** @brief 1 when the pane has a maximize button; otherwise 0. */
    int32_t maximize_button;
    /** @brief 1 when the pane has a minimize button; otherwise 0. */
    int32_t minimize_button;
    /** @brief 1 when the pane has a pin button; otherwise 0. */
    int32_t pin_button;
    /** @brief 1 when closing the pane destroys its window; otherwise 0. */
    int32_t destroy_on_close;
    /** @brief 1 when the pane's dock position is fixed; otherwise 0. */
    int32_t dock_fixed;
    /** @brief 1 when the pane can dock at the top; otherwise 0. */
    int32_t top_dockable;
    /** @brief 1 when the pane can dock at the bottom; otherwise 0. */
    int32_t bottom_dockable;
    /** @brief 1 when the pane can dock at the left; otherwise 0. */
    int32_t left_dockable;
    /** @brief 1 when the pane can dock at the right; otherwise 0. */
    int32_t right_dockable;
    /** @brief Appended field: 1 when this pane is a toolbar; part of the fixed ABI v1 details snapshot. */
    int32_t is_toolbar;
    /** @brief Appended field: 1 when the pane currently has an icon; part of the fixed ABI v1 details snapshot. */
    int32_t has_icon;
} KUA_AuiPaneDetails;

/*
 * Overlay coordinates are KiCad world coordinates (internal units), not pixels.
 * Handles are host-owned and must only be used on the editor GUI thread.
 */
/**
 * @brief Versioned function table exposing the native capabilities supplied by the KUA host.
 * @details The host passes a process-lifetime pointer to this table during extension initialization. Use it instead of
 * linking against KiCad/KUA C++ symbols. The table is append-only: check abi_version before using the fixed layout. All
 * UI/editor entries except log and post_to_gui are GUI-thread-only. Handles are opaque and owner-scoped; output strings
 * and return codes follow each operation's documented contract. Integer results are operation-specific: status,
 * boolean, count/index and output-length functions do not share one universal success convention; consult the member
 * contract and API reference for its exact sentinels.
 */

/* Capability tables are fixed-layout for ABI v1 and are host-owned/read-only. */
/**
 * @brief Core capability table for ABI v1.
 * @details This table is host-owned, immutable and valid for the loaded
 * process lifetime. Its corresponding pointer in KUA_HostApi is NULL only
 * when the capability is unavailable.
 */
typedef struct KUA_CoreApi
{
    /** @brief ABI version of this host function table; compare with KUA_EXTENSION_ABI_V1 before using it. */
    uint32_t abi_version;
    /** @brief UTF-8 identifier for the host proxy build; read-only and host-owned. */
    const char* host_build_tag;
    /** @brief Editor identifier from KUA_EditorKind for the current callback or host instance. */
    uint32_t editor_kind;
    /** @brief Reserved host context pointer. Treat as opaque; do not modify or retain. */
    void* user_data;
    /**
     * @brief Write a diagnostic message to the host log.
     * @param level Host diagnostic severity level.
     * @param message Diagnostic message written to the host log.
     * @return No value.
     * @example examples/c/action-inventory/action_inventory.c
     */
    void (*log)(int32_t level, const char* message);
} KUA_CoreApi;

/**
 * @brief Dispatch capability table for ABI v1.
 * @details This table is host-owned, immutable and valid for the loaded
 * process lifetime. Its corresponding pointer in KUA_HostApi is NULL only
 * when the capability is unavailable.
 */
typedef struct KUA_DispatchApi
{
    /**
     * @brief Queue deferred extension work for the editor GUI thread.
     * @details The host schedules the callback through the wxWidgets event loop; it is not invoked inline by this
     * operation. KUA_STATUS_OK confirms that the callback was queued, not that it has completed. The host does not
     * copy or own user_data. A queued callback may be suppressed if GUI dispatch is disabled before delivery,
     * including during shutdown; there is no cancellation token.
     * @param callback Non-NULL extension callback invoked asynchronously on the editor GUI thread while dispatch
     * remains enabled.
     * @param user_data Extension-owned context pointer passed unchanged to the callback. Keep the pointed-to state
     * alive until the callback runs or shutdown has made further delivery impossible.
     * @return KUA_STATUS_OK when queued; KUA_STATUS_INVALID_ARGUMENT for a NULL callback;
     * KUA_STATUS_UNAVAILABLE when wxTheApp is unavailable; KUA_STATUS_SHUTTING_DOWN when GUI callback dispatch is
     * disabled; KUA_STATUS_INTERNAL_ERROR when wx event-loop queueing throws.
     * @see examples/c/gui-dispatch/gui_dispatch.c
     */
    KUA_Status (*post_to_gui)(KUA_GuiCallback callback, void* user_data);
} KUA_DispatchApi;

/**
 * @brief Copied explicit electrical values from one project net class.
 * @details The snapshot contains only nine PCB routing dimensions. It deliberately omits schematic wire/bus widths,
 * descriptions, colors, line style, priority and all other NETCLASS metadata. Dimension values are raw internal units
 * (IU), not inherited or resolved effective values. A value of -1 means the net class does not explicitly define that
 * property. No KiCad NETCLASS pointer is exposed.
 */
typedef struct KUA_NetClassProperties
{
    /** @brief 1 for the project default class, otherwise 0. */
    int32_t is_default;
    /** @brief Explicit copper clearance in IU, or -1 when unspecified. */
    int32_t clearance_iu;
    /** @brief Explicit track width in IU, or -1 when unspecified. */
    int32_t track_width_iu;
    /** @brief Explicit via diameter in IU, or -1 when unspecified. */
    int32_t via_diameter_iu;
    /** @brief Explicit via drill diameter in IU, or -1 when unspecified. */
    int32_t via_drill_iu;
    /** @brief Explicit microvia diameter in IU, or -1 when unspecified. */
    int32_t microvia_diameter_iu;
    /** @brief Explicit microvia drill diameter in IU, or -1 when unspecified. */
    int32_t microvia_drill_iu;
    /** @brief Explicit differential-pair width in IU, or -1 when unspecified. */
    int32_t diff_pair_width_iu;
    /** @brief Explicit differential-pair gap in IU, or -1 when unspecified. */
    int32_t diff_pair_gap_iu;
    /** @brief Explicit differential-pair via gap in IU, or -1 when unspecified. */
    int32_t diff_pair_via_gap_iu;
} KUA_NetClassProperties;

/**
 * @brief Selects one renderer implemented by a native preview widget.
 * @details These values are KUA-owned identifiers, not KiCad frame or internal enum ordinals.
 */
typedef enum KUA_PreviewKind
{
    /** @brief A library symbol rendered by the native Eeschema symbol-preview widget. */
    KUA_PREVIEW_SYMBOL = 1,
    /** @brief A root schematic and its hierarchical sheets rendered by an Eeschema preview widget. */
    KUA_PREVIEW_SCHEMATIC = 2,
    /** @brief One library footprint rendered by the native PCB footprint-preview panel. */
    KUA_PREVIEW_FOOTPRINT = 3,
    /** @brief A private PCB board/layout snapshot rendered by a native PCB preview widget. */
    KUA_PREVIEW_PCB_LAYOUT = 4
} KUA_PreviewKind;

/**
 * @brief Stable body-style choice for a symbol preview.
 * @details These values are KUA-owned and must be mapped by the host to KiCad's native symbol body style.
 */
typedef enum KUA_PreviewSymbolBodyStyle
{
    /** @brief Display the normal/default symbol body. */
    KUA_PREVIEW_SYMBOL_BODY_NORMAL = 0,
    /** @brief Display the De Morgan alternate body when the symbol provides one. */
    KUA_PREVIEW_SYMBOL_BODY_DEMORGAN = 1
} KUA_PreviewSymbolBodyStyle;

/**
 * @brief Renderer-neutral native preview creation options.
 * @details Initialize struct_size to sizeof(KUA_PreviewOptions). ABI v1 defines no nonzero flags. The host copies this
 * value synchronously and retains no pointer.
 */
typedef struct KUA_PreviewOptions
{
    /** @brief Size of the structure in bytes; set to sizeof(KUA_PreviewOptions). */
    uint32_t struct_size;
    /** @brief Reserved renderer-neutral option flags; must be zero in ABI v1. */
    uint32_t flags;
} KUA_PreviewOptions;

/**
 * @brief Copied camera state for one preview-owned GAL view.
 * @details Coordinates are world internal units (IU), not screen pixels. scale is the native GAL world-to-screen
 * factor. Center and scale belong only to this preview and never refer to the active editor camera.
 * Initialize struct_size to sizeof(KUA_PreviewViewport) before get/set operations.
 */
typedef struct KUA_PreviewViewport
{
    /** @brief Size of the structure in bytes; set to sizeof(KUA_PreviewViewport). */
    uint32_t struct_size;
    /** @brief Horizontal center of the native preview view in world IU. */
    double center_x_iu;
    /** @brief Vertical center of the native preview view in world IU. */
    double center_y_iu;
    /** @brief Positive native GAL world-to-screen scale factor. */
    double scale;
} KUA_PreviewViewport;

/**
 * @brief Stable KUA keys for raw built-in fields on placed schematic symbols and PCB footprints.
 * @details These values are KUA-owned identifiers; they are not KiCad FIELD_T enum ordinals. Reference, Value,
 * Datasheet and Description are available on both supported item types. Footprint is a stored SCH_SYMBOL field only;
 * a PCB FOOTPRINT's library identifier is separate metadata, not a PCB_FIELD. Custom user fields and
 * instance/variant-resolved values are not part of this initial snapshot API.
 */
typedef enum KUA_UiDocumentFieldKind
{
    /** @brief Built-in reference field. */
    KUA_UI_DOCUMENT_FIELD_REFERENCE = 1,
    /** @brief Built-in value field. */
    KUA_UI_DOCUMENT_FIELD_VALUE = 2,
    /** @brief Built-in footprint field (schematic symbols only). */
    KUA_UI_DOCUMENT_FIELD_FOOTPRINT = 3,
    /** @brief Built-in datasheet field. */
    KUA_UI_DOCUMENT_FIELD_DATASHEET = 4,
    /** @brief Built-in description field. */
    KUA_UI_DOCUMENT_FIELD_DESCRIPTION = 5
} KUA_UiDocumentFieldKind;

/** @brief Raw custom schematic field, valid only during the symbol visitor. */
typedef struct KUA_SymbolFieldView
{
    /** @brief Untranslated UTF-8 field name. */
    const char* name;
    /** @brief Raw UTF-8 text including any variable expressions. */
    const char* value;
} KUA_SymbolFieldView;

/** @brief A borrowed view of one placed schematic symbol. All strings are UTF-8. */
typedef struct KUA_SchematicSymbolView
{
    /** @brief Root schematic filename, even on a nested sheet. */
    const char* root_file;
    /** @brief Symbol library nickname. */
    const char* library;
    /** @brief Library item name, independent of the displayed Value. */
    const char* name;
    /** @brief Active occurrence reference, or stored reference if not annotated. */
    const char* reference;
    /** @brief Ordered user fields, possibly NULL when empty. */
    const KUA_SymbolFieldView* fields;
    /** @brief Number of entries in fields. */
    uint32_t field_count;
} KUA_SchematicSymbolView;

/**
 * @brief Copy the supplied schematic values before returning to the host.
 * @param symbol Call-scoped borrowed values. Do not retain any pointer.
 * @param user_data Opaque value supplied to ui_schematic_read_symbol.
 * @return 1 on success, 0 to reject. Do not throw or reenter the host.
 * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
 */
typedef int32_t (*KUA_SchematicSymbolVisitor)(const KUA_SchematicSymbolView* symbol, void* user_data);

/**
 * @brief Editor capability table for ABI v1.
 * @details This table is host-owned, immutable and valid for the loaded
 * process lifetime. Its corresponding pointer in KUA_HostApi is NULL only
 * when the capability is unavailable.
 */
typedef struct KUA_EditorApi
{
    /**
     * @brief Return required UTF-8 path length and copy a truncated active-document path when a buffer is supplied.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Required UTF-8 byte count excluding the terminating NUL; a supplied buffer receives a NUL-terminated
     * prefix when capacity is nonzero. Returns -1 for invalid arguments or handles.
     * @example examples/c/schematic-sheet-paths/sheet_paths.c
     */
    int32_t (*ui_document_get_path)(uint64_t editor_frame, char* buffer, uint32_t capacity);
    /**
     * @brief Query the active editor document's modified state.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the document has unsaved changes, `0` when it is clean, and `-1` when the editor
     * frame/screen cannot be resolved or the call is made from the wrong thread.
     * @see examples/c/schematic-sheet-paths/sheet_paths.c
     */
    int32_t (*ui_document_is_modified)(uint64_t editor_frame);
    /**
     * @brief Copy the active schematic sheet-instance path to a UTF-8 buffer.
     * @details Uses the same live full KIID path as selection, even for instances that share one screen.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns the required UTF-8 byte length excluding the terminating NUL; a null buffer with zero capacity is
     * a valid length query. Returns `-1` for an invalid buffer/capacity or editor handle, a non-schematic editor, an
     * empty or unavailable active instance path, or a calling-thread violation.
     * @see examples/c/schematic-sheet-paths/sheet_paths.c
     */
    int32_t (*ui_schematic_get_current_sheet_path)(uint64_t editor_frame, char* buffer, uint32_t capacity);
    /**
     * @brief Copy the native PCB board's footprint, track-item, drawing and zone counts.
     * @details This operation applies only to PCB Editor; Eeschema returns -1. The four counts are copied from the
     * board's native collections and are written only after the board is resolved successfully. Output pointers must
     * be non-NULL and pairwise distinct; aliased pointers are rejected so one count cannot overwrite another.
     * @param editor_frame Live primary PCB Editor frame handle for the board being queried.
     * @param footprint_count Required output pointer receiving the number of board footprints.
     * @param track_item_count Required output pointer receiving the number of board track items.
     * @param drawing_count Required output pointer receiving the number of board drawings.
     * @param zone_count Required output pointer receiving the number of board zones.
     * @return Returns 1 after writing all four 64-bit counts. Returns -1 for a null or aliased output pointer, an
     * invalid/stale editor frame, an unavailable board, Eeschema, or a call off the GUI thread. All outputs remain
     * unchanged on failure.
     * @example examples/c/capability_extension.c
     */
    int32_t (*ui_board_get_item_counts)(uint64_t editor_frame, uint64_t* footprint_count, uint64_t* track_item_count,
                                        uint64_t* drawing_count, uint64_t* zone_count);
    /**
     * @brief Return the number of items in the active native selection.
     * @details Reads the current selection size for the supplied primary editor frame. This query does not expose an
     * item index and does not change selection membership, hover state, the editor view, or document-modified state.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle for the active selection.
     * @return Returns the number of items currently selected, including zero when the selection is empty. Returns -1
     * when the frame, active document identity, or selection context cannot be resolved, when the count exceeds the
     * supported 32-bit result range, or when called off the GUI thread.
     * @example examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_selection_get_count)(uint64_t editor_frame);
    /**
     * @brief Copy the selected item's UUID/class, root document UUID and unambiguous Eeschema sheet path.
     * @details The four caller-owned output buffer byte ranges must be pairwise non-overlapping. Every validation error
     * leaves all four buffers unchanged; the function does not perform partial copies.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the editor's current native selection; the value must be less than the
     * selection count.
     * @param item_uuid Required destination buffer for a UTF-8 selection identity field. Its matching capacity includes
     * the NUL; all output buffers must be large enough before any are written.
     * @param item_uuid_capacity Destination buffer capacity in bytes, including space for the terminating NUL when the
     * operation writes a C string.
     * @param item_class Required destination buffer for a UTF-8 selection identity field. Its matching capacity
     * includes the NUL; all output buffers must be large enough before any are written.
     * @param item_class_capacity Destination buffer capacity in bytes, including space for the terminating NUL when the
     * operation writes a C string.
     * @param document_uuid Required destination buffer for a UTF-8 selection identity field. Its matching capacity
     * includes the NUL; all output buffers must be large enough before any are written.
     * @param document_uuid_capacity Destination buffer capacity in bytes, including space for the terminating NUL when
     * the operation writes a C string.
     * @param sheet_path Required destination buffer for a UTF-8 selection identity field. Its matching capacity
     * includes the NUL; all output buffers must be large enough before any are written.
     * @param sheet_path_capacity Destination buffer capacity in bytes, including space for the terminating NUL when the
     * operation writes a C string.
     * @return Returns `1` after populating the requested item-identity outputs; returns `-1` for invalid output
     * buffers/capacities, editor or selection handles, an invalid item index, or a missing/ambiguous schematic
     * sheet-instance path. This member does not use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_selection_get_item_identity)(uint64_t editor_frame, uint32_t index, char* item_uuid,
                                              uint32_t item_uuid_capacity, char* item_class,
                                              uint32_t item_class_capacity, char* document_uuid,
                                              uint32_t document_uuid_capacity, char* sheet_path,
                                              uint32_t sheet_path_capacity);
    /**
     * @brief Subscribe to coalesced native selection-snapshot changes for one editor frame.
     * @details While at least one observer is active, the host samples selected item UUID/pointer identities and
     * KiCad's primary (last-added) selected item every 100 ms on the GUI thread. It emits KUA_UI_SELECTION_CHANGED when
     * that snapshot differs from the previous sample. Several changes inside one interval may coalesce; a change that
     * is reverted before the next sample is not reported. This is not a TOOL_MANAGER message subscription and does not
     * distinguish point-selected, added, removed, cleared or property-modified events. It never mutates selection or
     * consumes editor input. The callback may unregister itself or other observers; the host snapshots tokens and
     * rechecks them before each callback. At primary-frame close-begin the host pauses sampling before KiCad
     * document teardown but retains observer tokens. If the close is vetoed, the same tokens remain valid and sampling
     * resumes automatically from a fresh snapshot after a delayed close decision.
     * If the close is accepted, the delayed weak-frame check prevents
     * resumption; frame destruction revokes the tokens and stops the timer.
     * The timer also stops after the last unsubscription.
     * @param editor_frame Live primary editor-frame handle.
     * @param callback Extension callback for KUA_UI_SELECTION_CHANGED. Query ui_selection_get_count() and
     * ui_selection_get_item_identity() during the callback to read the current copied selection snapshot.
     * @param user_data Extension-owned context pointer passed unchanged to each notification. Callbacks may occur
     * repeatedly while subscribed. Keep it alive until unobserve and any
     * callback already in progress has returned. Accepted frame destruction
     * revokes the token, while a vetoed close preserves it.
     * @return Nonzero observer token on success; returns 0 for a null callback, invalid frame, timer-start failure,
     * or a call off the GUI thread.
     * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    uint64_t (*ui_selection_observe)(uint64_t editor_frame, KUA_UiSelectionEventCallback callback, void* user_data);
    /**
     * @brief Remove a native selection observer token.
     * @param observer_token Live token returned by ui_selection_observe().
     * @return Returns 1 when the observer is removed; returns -1 for an unknown/stale token or a call off the GUI
     * thread. It never returns 0.
     * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    int32_t (*ui_selection_unobserve)(uint64_t observer_token);
    /**
     * @brief Return the root UUID of the active editor document, independent of selection.
     * @details Eeschema returns the root schematic screen UUID (the first UUID of a non-root sheet instance); PCB
     * Editor returns the active BOARD UUID. Pair this value with the supplied editor-frame handle to distinguish the
     * same document opened in multiple editor frames. The UUID is a copied value, not a document handle. UTF-8
     * length/copy semantics match ui_document_get_path(): a null buffer with zero capacity is a valid length query, and
     * a supplied buffer is NUL-terminated and truncated to capacity minus one.
     * @param editor_frame Live primary editor-frame handle for the document to identify.
     * @param document_uuid Optional UTF-8 output buffer for the root document UUID; NULL is allowed only with capacity
     * 0.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL.
     * @return Returns the required UTF-8 byte length excluding NUL; a null buffer with zero capacity is a valid length
     * query, and a supplied buffer is NUL-terminated and truncated to capacity minus one. Returns -1 for an invalid
     * frame, unavailable document UUID, a null buffer with nonzero capacity, or a calling-thread violation.
     * @see examples/c/schematic-sheet-paths/sheet_paths.c
     */
    int32_t (*ui_document_get_identity)(uint64_t editor_frame, char* document_uuid, uint32_t capacity);
    /**
     * @brief Copy the native bounding box of one selected item in world-space internal units (IU).
     * @details The item is resolved from the current native selection at the supplied zero-based index. No EDA_ITEM
     * pointer or KiCad geometry object crosses the C ABI. If the item's GetBoundingBox() is uninitialized,
     * has_bounds is written as 0 and all four coordinates are written as 0.0; otherwise has_bounds is 1 and the
     * left/top/right/bottom coordinates are copied from the native BOX2I. Output pointers must refer to distinct,
     * non-overlapping storage; no output is modified on failure.
     * @param editor_frame Live primary editor-frame handle for the selection to query.
     * @param index Zero-based index into the editor's current native selection.
     * @param has_bounds Required output receiving 1 when the item has a valid geometric bounding box, otherwise 0.
     * @param left Required output receiving the left world-space coordinate in internal units (IU).
     * @param top Required output receiving the top world-space coordinate in internal units (IU).
     * @param right Required output receiving the right world-space coordinate in internal units (IU).
     * @param bottom Required output receiving the bottom world-space coordinate in internal units (IU).
     * @return Returns 1 after copying the selected item's bounds-availability flag and all four world-space IU
     * coordinates; items without an initialized native bounding box receive has_bounds=0 and zero coordinates.
     * Returns -1 for invalid arguments, editor/selection handles, an invalid index/item, overlapping output storage,
     * or a calling-thread violation. No output is modified on failure.
     * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    int32_t (*ui_selection_get_item_bounds)(uint64_t editor_frame, uint32_t index, int32_t* has_bounds, double* left,
                                            double* top, double* right, double* bottom);
    /**
     * @brief Set one native item's selected state using its document-scoped UUID.
     * @details The document UUID must match the root schematic/board identity. Eeschema also requires the full,
     * unambiguous sheet-instance path, and the item must belong to the currently displayed sheet; PCB Editor
     * requires an empty sheet_path. The host updates the native SELECTION group, SELECTED flags, and GAL highlight
     * visibility. It does not invoke the native selection tool, dispatch TOOL_MANAGER item-selection events, or
     * enter/exit group editing; use ui_selection_observe() to receive coalesced snapshots of the resulting
     * selection state. Repeating the current selected state is successful and does not add a duplicate selection.
     * @param editor_frame Live primary editor-frame handle for the owning document.
     * @param document_uuid Root schematic/board UUID returned by ui_document_get_identity().
     * @param sheet_path Full KIID path for the active Eeschema sheet instance; pass an empty string in PCB Editor.
     * @param item_uuid KIID of an item in the supplied document and sheet. In PCB Editor, the root BOARD UUID is
     * also accepted as a selection target when the board has no child items.
     * @param selected Set to 1 to select the item or 0 to remove it from the selection.
     * @return Returns 1 when the item has the requested selection state, 0 when a well-formed UUID is not found,
     * and -1 for a mismatched document, invalid/foreign sheet path, invalid UUID/selected value/handle, unavailable
     * editor view, or a calling-thread violation.
     * @example examples/cpp/selection-window-api/selection_window_api.cpp
     */
    int32_t (*ui_selection_set_item_selected)(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                              const char* item_uuid, int32_t selected);
    /**
     * @brief Clear the active native selection for one document and sheet context.
     * @details The document UUID must match the root schematic/board identity. Eeschema requires the full active
     * sheet-instance path; PCB Editor requires an empty sheet_path. The host clears selected flags, selection-group
     * membership, and GAL highlight visibility, then resets hover state. It does not invoke the native selection
     * tool, dispatch the TOOL_MANAGER cleared-selection event, reset tool-specific reference/anchor or
     * group-editing state, or hide the PCB local ratsnest; use ui_selection_observe() to receive the resulting
     * coalesced snapshot.
     * @param editor_frame Live primary editor-frame handle for the owning document.
     * @param document_uuid Root schematic/board UUID returned by ui_document_get_identity().
     * @param sheet_path Full KIID path for the active Eeschema sheet instance; pass an empty string in PCB Editor.
     * @return Returns 1 after clearing the active selection (including when already empty), and -1 for a mismatched
     * document, invalid/foreign sheet path/handle, unavailable editor view, or a calling-thread violation.
     * @see examples/cpp/selection-window-api/selection_window_api.cpp
     */
    int32_t (*ui_selection_clear)(uint64_t editor_frame, const char* document_uuid, const char* sheet_path);
    /**
     * @brief Open or activate the native Symbol Editor owned by a primary Eeschema frame.
     * @details Resolves the owning frame's KIWAY internally and uses KiCad's native player
     * creation/reuse path. The returned opaque root handle is stable for that live Symbol
     * Editor window; repeated calls from the same project return the same handle. The host
     * shows, raises and focuses the player. This does not load or select a library symbol.
     * This operation is GUI-thread-only and is unavailable from PCB Editor.
     * @param eeschema_frame Live primary Eeschema root handle, not a child-window handle.
     * @return Returns a nonzero stable root handle for the native Symbol Editor owned by
     * the supplied live primary Eeschema frame; repeated calls in that project return the
     * same handle. Returns 0 for PCB Editor, invalid/stale/non-root Eeschema handles,
     * unavailable KIWAY/player or a call off the GUI thread.
     * @example examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     */
    uint64_t (*ui_symbol_editor_open)(uint64_t eeschema_frame);
    /**
     * @brief Focus a native item by UUID within its owning document and active sheet context.
     * @details Resolves the item from the live board or active schematic screen, obtains its native bounding box,
     * and fits that world-space rectangle into the primary editor's GAL viewport. Eeschema requires the exact full
     * KIID path of the currently displayed sheet instance; PCB Editor requires an empty sheet_path. The operation
     * changes only the view: it does not select the item, modify the document, or switch to another sheet.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param document_uuid Root schematic/board UUID returned by ui_document_get_identity().
     * @param sheet_path Full KIID path for the active Eeschema sheet instance; pass an empty string in PCB Editor.
     * @param item_uuid KIID of an item in the supplied document and active sheet.
     * @param margin_fraction Fraction of canvas width and height retained as padding on each side; finite and in
     * [0, 0.5).
     * @return Returns 1 after fitting and refreshing the view; returns 0 when a well-formed item UUID is not found
     * or the item has no usable non-degenerate bounds; returns -1 for invalid arguments/UUID/margin, a mismatched
     * document or sheet, an unavailable frame/view/canvas, or a calling-thread violation.

     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_document_focus_item)(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                      const char* item_uuid, double margin_fraction);
    /**
     * @brief Focus multiple native items by UUID within one document and active sheet context.
     * @details Resolves every UUID from the live board or active schematic screen, unions their native bounding boxes,
     * and fits the combined world-space rectangle into the primary editor's GAL viewport. Eeschema requires the exact
     * full KIID path of the currently displayed sheet instance; PCB Editor requires an empty sheet_path. The input
     * count must be between 1 and 256 inclusive. Duplicate UUIDs are harmless. Resolution is all-or-nothing: if any
     * well-formed UUID is not found or any item has no usable non-degenerate bounds, the function returns 0 without
     * changing the view. Invalid arguments, malformed UUIDs, a mismatched document/sheet, unavailable frame/view/canvas
     * or a calling-thread violation return -1. This operation changes only the view; it does not select items, modify
     * the document, or switch to another sheet.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param document_uuid Root schematic/board UUID returned by ui_document_get_identity().
     * @param sheet_path Full KIID path for the active Eeschema sheet instance; pass an empty string in PCB Editor.
     * @param item_uuids Array of item UUID strings; each entry must be non-null and syntactically valid.
     * @param item_count Number of UUID entries; must be in [1, 256].
     * @param margin_fraction Fraction of canvas width and height retained as padding on each side; finite and in
     * [0, 0.5).
     * @return Returns 1 after fitting the union of all requested item bounds and refreshing the view; returns 0
     * when any well-formed item UUID is not found or any item has no usable non-degenerate bounds; returns -1 for
     * invalid arguments/UUID/margin, a mismatched document or sheet, an unavailable frame/view/canvas, or a
     * calling-thread violation.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_document_focus_items)(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                       const char* const* item_uuids, uint32_t item_count, double margin_fraction);
    /**
     * @brief Copy the native runtime class name for a UUID-resolved document item.
     * @details Resolves the item in the live board or in the native SCH_SCREEN reached by the supplied full
     * Eeschema sheet-instance path beneath the active root schematic. The requested sheet need not be the currently
     * displayed sheet; distinct paths remain independently addressable when they share one screen
     * (SCH_SCREEN). PCB Editor requires an empty sheet_path. The function does not switch sheets or change selection,
     * view or document-modified state. A null buffer with zero capacity is a valid length query; a supplied buffer is
     * NUL-terminated and truncated to capacity minus one. No native item pointer or class object crosses the C ABI.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param document_uuid Root schematic/board UUID returned by ui_document_get_identity().
     * @param sheet_path Full KIID path of any loaded sheet instance beneath the active Eeschema root; pass an empty
     * string in PCB Editor.
     * @param item_uuid KIID of an item on the sheet instance identified by sheet_path, or on the PCB board.
     * @param buffer Optional UTF-8 output buffer; pass null only when capacity is zero.
     * @param capacity Output buffer capacity in bytes, including the terminating NUL.
     * @return Returns the required UTF-8 byte length excluding NUL; a null buffer with zero capacity is a valid length
     * query, and a supplied buffer is NUL-terminated and truncated to capacity minus one. Returns 0 when a well-formed
     * UUID is not found on the supplied sheet path, without modifying the buffer. Returns -1 for invalid
     * arguments/UUID/buffer, a mismatched document, a malformed or non-existent sheet path beneath that root,
     * an unavailable frame, or a calling-thread violation.
     * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    int32_t (*ui_document_get_item_class)(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                          const char* item_uuid, char* buffer, uint32_t capacity);
    /**
     * @brief Count actions registered by the native editor KIFACE.
     * @details Uses the proxy's existing virtual KIFACE::GetActions() forwarding path. It reads only the action list
     * for the KIFACE that owns editor_frame; it does not call ACTION_MANAGER registry methods or retain action
     * pointers. Null entries are ignored and repeated pointers are included once, preserving first-occurrence order.
     * Indexes address this filtered snapshot and are for immediate enumeration only, not persistent action identifiers.
     * @param editor_frame Live primary Eeschema/PCB editor-frame handle belonging to this KIFACE.
     * @return Returns the count of actions supplied by the owning KIFACE's virtual GetActions() method (zero is
     * valid), or -1 for an invalid/stale/non-primary editor frame, an unavailable native KIFACE, or a call off the
     * GUI thread.
     * @see examples/c/action-inventory/action_inventory.c
     */
    int32_t (*ui_action_get_count)(uint64_t editor_frame);
    /**
     * @brief Copy one registered native action's inline metadata by index.
     * @details The action name and optional action-group name are copied as complete UTF-8 strings; an action without
     * a group returns an empty group string. All other metadata is copied into KUA_UiActionDescriptor. The caller
     * must provide a writable KUA_UiActionDescriptor. A too-small buffer or invalid
     * descriptor does not modify any output. This function intentionally omits non-inline translated menu labels,
     * tooltips/descriptions, ki::any parameters, native pointers, execution and toolbar mutation.
     * @param editor_frame Live primary Eeschema/PCB editor-frame handle belonging to this KIFACE.
     * @param index Zero-based index in the current filtered KIFACE::GetActions() snapshot (null entries and duplicate
     * pointers are ignored).
     * @param descriptor Caller-owned output descriptor with storage for the complete fixed v1 descriptor.
     * @param action_name Buffer receiving the UTF-8 action name; must fit the complete string and NUL terminator.
     * @param action_name_capacity Capacity of action_name in bytes, including NUL.
     * @param action_group Buffer receiving the UTF-8 action-group name or an empty string when no group is set.
     * @param action_group_capacity Capacity of action_group in bytes, including NUL.
     * @return Returns 1 after copying one descriptor and both UTF-8 strings, 0 when the index is outside the
     * current action list, or -1 for a null descriptor, null/zero-capacity/overlapping string outputs,
     * insufficient string capacity, an invalid frame/KIFACE or a call off the GUI thread. No output is modified on
     * failure.
     * @see examples/c/action-inventory/action_inventory.c
     */
    int32_t (*ui_action_get_descriptor)(uint64_t editor_frame, uint32_t index, KUA_UiActionDescriptor* descriptor,
                                        char* action_name, uint32_t action_name_capacity, char* action_group,
                                        uint32_t action_group_capacity);
    /**
     * @brief Copy one native document item's bounding box by UUID, independent of selection.
     * @details Resolves item_uuid within the active document and the native SCH_SCREEN reached by the supplied
     * full Eeschema sheet-instance path beneath the active root schematic. The requested sheet need not be the
     * currently displayed sheet; distinct paths remain independently addressable when they share one screen
     * (SCH_SCREEN). PCB Editor requires an empty sheet_path. The function returns only scalar world-space IU values; it
     * never exposes or retains a KiCad item pointer and does not switch sheets or change selection, viewport, document
     * content or undo state. A found item returns 1 even when its
     * native BOX2I is not initialized: has_bounds is then 0 and all four coordinates are written as zero. When
     * geometry is available, has_bounds is 1 and the four coordinates are copied from GetBoundingBox(). A
     * well-formed UUID not found in the active scope returns 0 without modifying any output. The output ranges must
     * not overlap. All errors return -1 without modifying outputs. Calls are synchronous on the owning editor GUI
     * thread.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param document_uuid Root schematic or board UUID for the document being queried.
     * @param sheet_path Full KIID path of any loaded sheet instance beneath the active Eeschema root, or an empty
     * string for PCB Editor.
     * @param item_uuid Native item's KIID string to resolve on the supplied sheet instance or PCB board.
     * @param has_bounds Receives 1 when the item has an initialized native bounding box, otherwise 0.
     * @param left Receives the native bounding-box left edge in world-space IU, or zero when has_bounds is 0.
     * @param top Receives the native bounding-box top edge in world-space IU, or zero when has_bounds is 0.
     * @param right Receives the native bounding-box right edge in world-space IU, or zero when has_bounds is 0.
     * @param bottom Receives the native bounding-box bottom edge in world-space IU, or zero when has_bounds is 0.
     * @return Returns 1 when a well-formed UUID resolves in the matching document and supplied sheet path, writing
     * has_bounds and all four world-space IU coordinates; a missing/uninitialized BOX2I is represented by
     * has_bounds=0 and zero coordinates. Returns 0 when a well-formed UUID is not found, without modifying outputs.
     * Returns -1 for null/invalid arguments, malformed UUID, foreign document or sheet path, invalid frame, overlapping
     * output storage, or a calling-thread violation; no output is modified on error.
     * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    int32_t (*ui_document_get_item_bounds)(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                           const char* item_uuid, int32_t* has_bounds, double* left, double* top,
                                           double* right, double* bottom);
    /**
     * @brief Count the full Eeschema sheet-instance paths beneath the active root schematic.
     * @details Reconstructs the flattened path snapshot from native SCH_SCREEN/SCH_SHEET instance records. It visits
     * child sheet symbols in KiCad's SCH_SCREEN::GetSheets() X/Y/UUID order and sorts by native page-number ordering,
     * preserving distinct paths when several sheet instances share one screen (SCH_SCREEN). Internal
     * SCHEMATIC::Hierarchy() and SCH_SHEET_LIST methods are not exported across the KIFACE boundary and are not called.
     * This is a read-only snapshot: it does not switch the active sheet or modify document, view or selection state.
     * The root document UUID must match the active schematic. Eeschema only; PCB Editor returns -1.
     * @param editor_frame Live primary Eeschema frame handle.
     * @param document_uuid Root schematic UUID returned by ui_document_get_identity.
     * @param count Required output pointer receiving the number of full sheet-instance paths; untouched on error.
     * @return Returns 1 and writes count on success, or -1 for null/invalid arguments, a mismatched document,
     * unavailable frame, PCB Editor, or a calling-thread violation; on -1, count is untouched.
     * @see examples/c/schematic-sheet-paths/sheet_paths.c
     */
    int32_t (*ui_schematic_get_sheet_path_count)(uint64_t editor_frame, const char* document_uuid, uint32_t* count);
    /**
     * @brief Copy one Eeschema sheet-instance path by its zero-based snapshot index.
     * @details Uses the same source-backed reconstruction and ordering as ui_schematic_get_sheet_path_count. A NULL
     * buffer with zero capacity is a valid required-length query. A supplied buffer is UTF-8, NUL-terminated and
     * truncated to capacity minus one. The index is scoped to the current hierarchy snapshot and is not durable across
     * hierarchy edits. This is read-only and does not switch the active sheet or modify document, view or selection.
     * Internal SCHEMATIC::Hierarchy() and SCH_SHEET_LIST methods are not exported across the KIFACE boundary.
     * @param editor_frame Live primary Eeschema frame handle.
     * @param document_uuid Root schematic UUID returned by ui_document_get_identity.
     * @param index Zero-based index in the current reconstructed path snapshot.
     * @param buffer Receives the full KIID path as UTF-8; may be NULL only when capacity is zero.
     * @param capacity Size of buffer in bytes, including the terminating NUL.
     * @return Returns the required UTF-8 byte length excluding NUL, 0 for an out-of-range index without modifying
     * the buffer, or -1 for null/invalid arguments, a mismatched document, unavailable frame, PCB Editor, or a
     * calling-thread violation.
     * @see examples/c/schematic-sheet-paths/sheet_paths.c
     */
    int32_t (*ui_schematic_get_sheet_path_at)(uint64_t editor_frame, const char* document_uuid, uint32_t index,
                                              char* buffer, uint32_t capacity);
    /**
     * @brief Return the number of project net classes, including the default class.
     * @details The snapshot is read from the project owned by this editor frame's KIWAY.
     * Index zero is the default net class; remaining classes follow the native map's
     * lexical name order. A null project or project without net settings returns zero.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @return Number of available project net classes, zero when no project net settings
     * are loaded, or -1 for an invalid frame, unavailable KIWAY, or calling-thread violation.
     * @example examples/c/project-netclass-inspector/project_netclass_inspector.c
     */
    int32_t (*ui_project_get_net_class_count)(uint64_t editor_frame);
    /**
     * @brief Copy one project net-class name to UTF-8.
     * @details Index zero is the default net class; remaining classes follow the
     * native map's lexical name order. A NULL buffer with zero capacity is a valid
     * length query. A supplied buffer is NUL-terminated and receives a truncated
     * prefix when capacity is nonzero.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param index Zero-based index returned by ui_project_get_net_class_count().
     * @param buffer Optional UTF-8 output buffer; NULL is allowed only with capacity zero.
     * @param capacity Buffer size in bytes including NUL.
     * @return Required UTF-8 byte length excluding NUL, zero for an out-of-range
     * index or unavailable project settings (leaving a supplied buffer unchanged), or -1
     * for invalid arguments/frame/thread.
     * @see examples/c/project-netclass-inspector/project_netclass_inspector.c
     */
    int32_t (*ui_project_get_net_class_name)(uint64_t editor_frame, uint32_t index, char* buffer, uint32_t capacity);
    /**
     * @brief Copy explicit electrical values from one project net class.
     * @details Values are raw internal units (IU). Each -1 dimension means that the
     * class does not explicitly set that value; no inheritance, net assignment,
     * composite class or board-resolved value is calculated. Index zero is the
     * default class; remaining classes follow native lexical name order. The output
     * struct is copied atomically and is not modified on failure.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param index Zero-based index returned by ui_project_get_net_class_count().
     * @param properties Required output structure receiving copied scalar values.
     * @return 1 on success, 0 for an out-of-range index or unavailable project settings,
     * or -1 for a null output, invalid frame/KIWAY, or calling-thread violation.
     * @see examples/c/project-netclass-inspector/project_netclass_inspector.c
     */
    int32_t (*ui_project_get_net_class_properties)(uint64_t editor_frame, uint32_t index,
                                                   KUA_NetClassProperties* properties);
    /**
     * @brief Read one common built-in field from a placed schematic symbol or PCB footprint.
     * @details Resolves item_uuid in the active document and sheet identified by document_uuid and sheet_path.
     * In Eeschema, sheet_path must equal the current active sheet-instance path; non-active paths are rejected. This
     * initial operation does not traverse the schematic hierarchy or resolve another instance sharing the same screen.
     * PCB requires an empty sheet_path. field_kind must be one of KUA_UiDocumentFieldKind. Values are copied from the
     * raw stored EDA_TEXT value; Eeschema sheet-instance/reference/variant substitutions are not resolved. Reference,
     * Value, Datasheet and Description are supported on both item types. Footprint is supported only on SCH_SYMBOL:
     * KiCad stores a PCB footprint's library identifier as separate footprint metadata, not as a PCB_FIELD, so that
     * kind returns 0 with field_found=0 for PCB items. Custom user fields and non-symbol/non-footprint items are not
     * exposed by this initial API. A supported field returns its required UTF-8 byte length excluding NUL and sets
     * field_found=1; a missing item, unsupported item type, or absent built-in field returns 0 with field_found=0 and
     * leaves buffer untouched. An empty field returns 0 with field_found=1. A supplied buffer is NUL-terminated and
     * truncated to capacity-1; a NULL buffer with zero capacity is a valid length query. All errors return -1 without
     * modifying outputs. field_found and the buffer range must not overlap. Calls are synchronous on the owning
     * editor GUI thread; the function does not change document, selection, view or undo state.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param document_uuid Root schematic or board UUID for the document being queried.
     * @param sheet_path Full active Eeschema sheet-instance path, or an empty string for PCB Editor.
     * @param item_uuid Native SCH_SYMBOL or FOOTPRINT UUID to resolve in the active document/sheet.
     * @param field_kind One of KUA_UiDocumentFieldKind.
     * @param field_found Receives 1 when the requested built-in field exists, otherwise 0.
     * @param buffer Caller-owned UTF-8 output buffer, or NULL for a length query.
     * @param capacity Buffer capacity in bytes, including the terminating NUL.
     * @return Returns the required raw UTF-8 byte length when field_found=1, including zero for an empty stored
     * field; a NULL buffer with zero capacity is a valid length query and a supplied buffer is NUL-terminated/truncated
     * to capacity minus one. Returns 0 with field_found=0 when the item or requested built-in field is missing or the
     * item is not a supported symbol/footprint. Returns -1 for invalid arguments/kind/UUID, foreign document/sheet,
     * invalid frame, overlapping outputs, or wrong thread; errors leave outputs unchanged.
     * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    int32_t (*ui_document_get_builtin_field_value)(uint64_t editor_frame, const char* document_uuid,
                                                   const char* sheet_path, const char* item_uuid, uint32_t field_kind,
                                                   int32_t* field_found, char* buffer, uint32_t capacity);
    /**
     * @brief Copy one live schematic occurrence, including all named custom fields.
     * @details Synchronous on the editor GUI thread. Reads unsaved native values. Does not
     * evaluate variables, require a visible Properties panel or modify the selection or undo stack.
     * Added in 0.1.2. Require a matching host before accessing this appended table entry.
     * @param editor_frame Primary schematic frame handle.
     * @param document_uuid Expected root sheet UUID.
     * @param sheet_path Exact current sheet instance path.
     * @param item_uuid Placed symbol UUID in that instance.
     * @param visitor Called once on success with a borrowed view, never retained.
     * @param user_data Opaque caller context forwarded unchanged.
     * @return 1 on accepted snapshot, 0 for an absent symbol or unsupported editor,
     * -1 for invalid arguments, wrong scope, unavailable field data or rejected copy.
     * @see examples/c/selection-identity-inspector/selection_identity_inspector.c
     */
    int32_t (*ui_schematic_read_symbol)(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                        const char* item_uuid, KUA_SchematicSymbolVisitor visitor, void* user_data);
    /**
     * @brief Open a file-backed library symbol in the owning project's native Symbol Editor.
     * @details GUI thread only. Requires the matching KUA Eeschema proxy. The editor may be
     * shown even on failure. The host checks the loaded library URI and active LIB_ID and refuses
     * to switch away from modified content. This does not save, reload or publish a library.
     * @param eeschema_frame Live primary Eeschema root handle.
     * @param library_nickname Nonempty UTF-8 library nickname, at most 255 bytes.
     * @param symbol_name Nonempty UTF-8 library item name, at most 255 bytes.
     * @param library_file Absolute UTF-8 path of the expected library file, at most 4095 bytes.
     * @return Borrowed Symbol Editor root handle on verified activation, or zero on rejection or failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    uint64_t (*ui_symbol_editor_open_symbol)(uint64_t eeschema_frame, const char* library_nickname,
                                             const char* symbol_name, const char* library_file);
    /**
     * @brief Copy the root schematic file path, independent of the currently displayed sheet.
     * @details Eeschema resolves the root SCH_SHEET from the active SCHEMATIC::CurrentSheet() path and reads
     * that root sheet's SCH_SCREEN filename. This is distinct from ui_document_get_path(), which returns the
     * active screen filename and may name a referenced child-sheet file. An unsaved root returns an empty string.
     * The output follows the same UTF-8 byte-count, length-query and bounded NUL-terminated copy contract.
     * @param eeschema_frame Live primary Eeschema frame handle.
     * @param buffer Optional UTF-8 destination; NULL is allowed only with capacity zero.
     * @param capacity Destination capacity in bytes, including NUL when a copy is requested.
     * @return Required UTF-8 byte count excluding NUL, including zero for an unsaved root; -1 for invalid
     * frame/buffer, non-Eeschema editor, unavailable root/screen or wrong thread.
     * @see examples/c/schematic-sheet-paths/sheet_paths.c
     */
    int32_t (*ui_schematic_get_root_path)(uint64_t eeschema_frame, char* buffer, uint32_t capacity);
} KUA_EditorApi;

/**
 * @brief Typed native preview capability table for ABI v1.
 * @details One preview handle identifies a native renderer instance and its independent model/view state. Creation
 * also returns a tracked child-window handle so extensions can position the widget in KUA sizers, notebooks or AUI
 * panes. Native wheel, drag and touchpad input remains owned by the KiCad widget. Native model, renderer, GAL and
 * wxWindow pointers stay private to the host. The default KUA proxies supply the symbol, schematic,
 * footprint and independent PCB-layout factories for a matching stock KiCad installation.
 * If a required factory is unavailable, create returns 0. No raster substitute is used.
 */
typedef struct KUA_PreviewApi
{
    /**
     * @brief Create one native preview widget of the requested renderer kind.
     * @details The parent must be a live KUA window belonging to editor_frame. Both output ranges must be valid,
     * pairwise non-overlapping storage. options may be NULL for defaults; otherwise struct_size must match the v1
     * structure and flags must be zero. The native widget owns its own model/view/GAL state and is a child of parent.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param parent_window Live KUA child or root window handle under editor_frame.
     * @param preview_kind One of KUA_PREVIEW_SYMBOL, KUA_PREVIEW_SCHEMATIC, KUA_PREVIEW_FOOTPRINT or
     * KUA_PREVIEW_PCB_LAYOUT.
     * @param options Optional renderer-neutral creation options; NULL selects defaults.
     * @param preview_handle Required output receiving a new opaque preview token.
     * @param child_window_handle Required output receiving the tracked wxWindow token for native layout/visibility.
     * @return 1 and both nonzero handles when created; 0 when the kind is valid but its native KiCad factory is not
     * available in this host build; -1 for invalid/overlapping outputs, options, kind, parent/editor, thread or
     * failure. Outputs are unchanged unless the operation returns 1.
     * @example examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_create)(uint64_t editor_frame, uint64_t parent_window, uint32_t preview_kind,
                                 const KUA_PreviewOptions* options, uint64_t* preview_handle,
                                 uint64_t* child_window_handle);

    /**
     * @brief Load a library symbol into an Eeschema-native symbol preview.
     * @details The preview must have kind KUA_PREVIEW_SYMBOL. unit is one-based; body_style is one of
     * KUA_PREVIEW_SYMBOL_BODY_NORMAL or KUA_PREVIEW_SYMBOL_BODY_DEMORGAN. The owning project/library identity is
     * resolved by KiCad. The preview loads copied library content into its own schematic view, not the active screen.
     * @param preview_handle Live handle returned by ui_preview_create with KUA_PREVIEW_SYMBOL.
     * @param library_nickname Configured symbol library nickname or absolute .kicad_sym path (up to 4095 UTF-8 bytes).
     * @param symbol_name Exact symbol item name in that library, for example "R".
     * @param unit One-based symbol unit to display; use 1 for the common single-unit case.
     * @param body_style KUA_PreviewSymbolBodyStyle selector for the normal or De Morgan body.
     * @return 1 when loaded; 0 when a well-formed library item is unavailable; -1 for invalid source, wrong preview
     * kind, stale handle, wrong thread or native failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_load_symbol)(uint64_t preview_handle, const char* library_nickname, const char* symbol_name,
                                      int32_t unit, uint32_t body_style);

    /**
     * @brief Load a root schematic and its hierarchy into an independent Eeschema preview.
     * @details project_path may name an unloaded or absent project for standalone snapshots. schematic_path identifies
     * the root .kicad_sch file. KiCad resolves hierarchical child sheets relative to that root and project; the active
     * editor document, sheet selection, modified state and undo history are not reused or modified.
     * @param preview_handle Live handle returned by ui_preview_create with KUA_PREVIEW_SCHEMATIC.
     * @param project_path UTF-8 path to the matching KiCad project file.
     * @param schematic_path UTF-8 path to the root schematic file.
     * @return 1 when loaded; 0 when a well-formed source cannot be opened; -1 for invalid paths, wrong preview kind,
     * stale handle, wrong thread or native failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_load_schematic)(uint64_t preview_handle, const char* project_path, const char* schematic_path);

    /**
     * @brief Load one configured library footprint into a native PCB footprint preview.
     * @details The preview owns a private dummy board and GAL view. The configured project footprint-library table
     * resolves the library nickname and item. Loading the footprint does not change the active board, selection,
     * viewport, modified flag or undo history.
     * @param preview_handle Live handle returned by ui_preview_create with KUA_PREVIEW_FOOTPRINT.
     * @param library_nickname Configured KiCad footprint library nickname, for example "Resistor_SMD".
     * @param footprint_name Exact footprint item name in that library, for example "R_0603_1608Metric".
     * @return 1 when loaded; 0 when the configured library item is unavailable; -1 for invalid source, wrong preview
     * kind, stale handle, wrong thread or native failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_load_footprint)(uint64_t preview_handle, const char* library_nickname,
                                         const char* footprint_name);

    /**
     * @brief Load a PCB layout file into an independent native PCB layout preview.
     * @details project_path is a context hint and may refer to an absent project. board_path identifies the .kicad_pcb
     * snapshot to display. The loader must create a private BOARD and GAL view; it must not borrow the active board or
     * camera, or mark the active document modified.
     * @param preview_handle Live handle returned by ui_preview_create with KUA_PREVIEW_PCB_LAYOUT.
     * @param project_path UTF-8 path to the matching KiCad project file.
     * @param board_path UTF-8 path to the .kicad_pcb board snapshot.
     * @return 1 when loaded; 0 when a well-formed source cannot be opened; -1 for invalid paths, wrong preview kind,
     * stale handle, wrong thread or native failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_load_pcb_layout)(uint64_t preview_handle, const char* project_path, const char* board_path);

    /**
     * @brief Fit the current preview content to its own viewport.
     * @details Uses the native widget's content bounds and fit behavior. It never fits or changes the active editor
     * camera. Loading a new source may already perform an initial fit; extensions can call this after resizing.
     * @param preview_handle Live preview token.
     * @return 1 when fitted; 0 when the preview has no loaded content; -1 for stale/wrong-kind handle, unavailable fit
     * operation, wrong thread or native failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_fit)(uint64_t preview_handle);

    /**
     * @brief Request a native repaint of the preview without resetting its camera.
     * @param preview_handle Live preview token.
     * @return 1 when refresh is requested; -1 for a stale/foreign handle, wrong thread or native failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_refresh)(uint64_t preview_handle);

    /**
     * @brief Copy the preview's current camera center and scale into caller-owned storage.
     * @details struct_size must equal sizeof(KUA_PreviewViewport). The values are copied from the independent native
     * view and do not expose the GAL or view pointer.
     * @param preview_handle Live handle returned by ui_preview_create.
     * @param viewport Required output initialized with struct_size.
     * @return 1 when copied; -1 for null/incorrect output structure, stale handle, unsupported viewport query,
     * wrong thread or native failure. The output is unchanged on failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_get_viewport)(uint64_t preview_handle, KUA_PreviewViewport* viewport);

    /**
     * @brief Set the preview's independent camera center and native GAL scale.
     * @details struct_size must equal sizeof(KUA_PreviewViewport); coordinates are world IU and scale must be finite
     * and positive. The host applies the values only to this preview widget and requests a native repaint.
     * @param preview_handle Live preview token.
     * @param viewport Caller-owned center/scale snapshot.
     * @return 1 when applied; -1 for invalid structure/coordinates/scale, stale handle, unsupported setter, wrong
     * thread or native failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_set_viewport)(uint64_t preview_handle, const KUA_PreviewViewport* viewport);

    /**
     * @brief Destroy a preview widget and invalidate its preview and child-window handles.
     * @details The native child window is destroyed through wxWidgets on the GUI thread. Parent destruction also
     * invalidates the preview token. Calling window destruction through KUA_WindowsApi has the same invalidation
     * effect; do not delete a borrowed wxWindow pointer.
     * @param preview_handle Live preview token returned by ui_preview_create.
     * @return 1 when the widget is destroyed; -1 for stale/foreign handles, wrong thread or native failure.
     * @see examples/cpp/native-previews/native_previews.cpp
     */
    int32_t (*ui_preview_destroy)(uint64_t preview_handle);
} KUA_PreviewApi;

/**
 * @brief Windows capability table for ABI v1.
 * @details This table is host-owned, immutable and valid for the loaded
 * process lifetime. Its corresponding pointer in KUA_HostApi is NULL only
 * when the capability is unavailable.
 */
typedef struct KUA_WindowsApi
{
    /**
     * @brief Obtain a borrowed native wxWindow for C++ UI integration.
     * @details This is the only native-object accessor in the C++ interop
     * surface. C++ extensions may obtain the wxWidgets object represented by
     * a live KUA window handle. The returned pointer is borrowed, must not be
     * deleted, and is valid only while the native window is alive. C
     * extensions must not dereference this pointer. The C++ SDK exposes it as
     * wxWindow*; the extension must use the wxWidgets runtime loaded by KiCad.
     * @param window_handle Live KUA window handle belonging to this editor.
     * @return Borrowed wxWindow pointer, or NULL for an invalid/stale handle
     * or a call from the wrong thread.
     * @example examples/cpp/wx_panel_extension.cpp
     */
    void* (*ui_window_get_native_window)(uint64_t window_handle);
    /**
     * @brief Convert a borrowed wxWindow pointer to an editor-scoped KUA handle.
     * @details This pointer-taking helper is intended for C++ extensions that
     * create or discover native wxWidgets windows directly. The pointer must
     * refer to a live window belonging to a registered editor root. The host
     * checks membership and retains no ownership. C extensions should use
     * KUA handles returned by window creation, child enumeration or callbacks.
     * @param borrowed_native_window Borrowed wxWindow pointer from the
     * wxWidgets runtime loaded by KiCad. It must not be null or be retained by
     * KUA.
     * @return Nonzero opaque handle on success; zero for an unknown/foreign
     * window, a stale pointer, or a call from the wrong thread.
     * @see examples/cpp/selection-window-api/selection_window_api.cpp
     */
    uint64_t (*ui_window_get_handle)(void* borrowed_native_window);
    /**
     * @brief Create a supported native child window/control under an existing KUA window.
     * @param parent Live KUA window handle for the native parent; the new handle inherits its editor scope.
     * @param kind One of the supported values from the `KUA_UiWindowKind` enum: `KUA_UI_WINDOW_PANEL`,
     * `KUA_UI_WINDOW_DIALOG`, `KUA_UI_WINDOW_FRAME`, `KUA_UI_WINDOW_NOTEBOOK`, `KUA_UI_WINDOW_STATIC_TEXT`,
     * `KUA_UI_WINDOW_BUTTON`, `KUA_UI_WINDOW_TEXT_CTRL`, `KUA_UI_WINDOW_CHECK_BOX`, `KUA_UI_WINDOW_CHOICE` or
     * `KUA_UI_WINDOW_LIST_CTRL`. Other values are rejected.
     * @param id Native wxWindow identifier; `-1` selects `wxID_ANY`.
     * @param text Optional UTF-8 label/title/value consumed during construction; the host does not retain the caller's
     * string buffer. It is used by DIALOG, FRAME, STATIC_TEXT, BUTTON, TEXT_CTRL and CHECK_BOX; other kinds ignore it.
     * @param style Native wxWindow style flags used by DIALOG, FRAME and NOTEBOOK. For LIST_CTRL, pass report-mode
     * wxListCtrl flags including `wxLC_REPORT`; zero selects `wxLC_REPORT | wxLC_SINGLE_SEL`. Other kinds use native
     * defaults.
     * @return Returns a nonzero editor-scoped handle when the native child is created and registered; returns `0`
     * for a call off the GUI thread, an invalid parent handle, an unsupported kind, or native creation/registration
     * failure.
     * @see examples/c/window-controls/window_controls.c
     */
    uint64_t (*ui_window_create)(uint64_t parent, uint32_t kind, int32_t id, const char* text, int32_t style);
    /**
     * @brief Request native destruction and invalidate KUA handles for the destroyed window tree.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the native operation succeeds, `0` when wxWindow::Destroy() returns false, and `-1` for
     * invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @example examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_window_destroy)(uint64_t window);
    /**
     * @brief Show or hide the referenced window.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param show Zero hides the window; any nonzero value shows it. The native call receives `show != 0`.
     * @return Returns `1` when `wxWindow::Show(show != 0)` returns true, `0` when it returns false (for example, no
     * visibility-state change), and `-1` when the window handle is invalid/stale.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_window_show)(uint64_t window, int32_t show);
    /**
     * @brief Enumerate current child windows; returns the total count and writes up to capacity handles.
     * @param parent Opaque parent handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param handles Optional output array receiving up to capacity opaque handles; pass NULL to query only the total
     * count where supported.
     * @param capacity Maximum number of `uint64_t` handle elements that may be written to `handles`; this is an element
     * count, not a byte count.
     * @return Total number of direct child windows, while up to capacity handles are written; returns -1 for invalid
     * arguments or frame.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     */
    int32_t (*ui_window_get_children)(uint64_t parent, uint64_t* handles, uint32_t capacity);
    /**
     * @brief Copy the native wxWidgets runtime class name into a bounded UTF-8 buffer.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1`
     * for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not
     * use `0`.
     * @see examples/c/capability_extension.c
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     */
    int32_t (*ui_window_get_class_name)(uint64_t window, char* buffer, uint32_t capacity);
    /**
     * @brief Set a top-level window title or a child window label.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param text UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_window_set_text)(uint64_t window, const char* text);
    /**
     * @brief Create a box or flex-grid sizer.
     * @param kind Sizer kind: `KUA_UI_SIZER_BOX` or `KUA_UI_SIZER_FLEX_GRID`; other values return handle `0`.
     * @param orientation For a box sizer, must be `wxHORIZONTAL` or `wxVERTICAL`; other values return handle `0`.
     * Ignored for a flex-grid sizer.
     * @param rows For a flex-grid sizer, the fixed row count; zero asks wxFlexGridSizer to derive the row count from a
     * positive `cols` value. At least one of `rows` or `cols` must be positive. Ignored for a box sizer.
     * @param cols For a flex-grid sizer, the fixed column count; zero asks wxFlexGridSizer to derive the column count
     * from a positive `rows` value. At least one of `rows` or `cols` must be positive. Ignored for a box sizer.
     * @param vgap Non-negative vertical gap in pixels between flex-grid items. Negative values return handle `0`;
     * ignored for a box sizer.
     * @param hgap Non-negative horizontal gap in pixels between flex-grid items. Negative values return handle `0`;
     * ignored for a box sizer.
     * @return Returns a nonzero opaque handle when a valid sizer is created and registered; returns `0` off the GUI
     * thread, for an unknown kind, an invalid box orientation, negative flex-grid dimensions/gaps, both flex-grid
     * dimensions being zero, or registration failure.
     * @example examples/c/sizer-layout/sizer_layout.c
     */
    uint64_t (*ui_sizer_create)(uint32_t kind, int32_t orientation,
                                int32_t rows, int32_t cols, int32_t vgap, int32_t hgap);
    /**
     * @brief Add a child window or sizer to a parent sizer with proportion, flags and border.
     * @param sizer Opaque sizer handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param child Opaque child handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param proportion Non-negative native wxSizer growth proportion: zero keeps the item's best size; positive values
     * share extra space proportionally. Negative values are rejected.
     * @param flags Native wxSizer item flags controlling expansion, borders and alignment (for example `wxEXPAND`,
     * `wxALIGN_*`, `wxALL` and `wxLEFT`); passed unchanged to wxSizer. Use values matching the wxWidgets build bundled
     * with KiCad.
     * @param border Non-negative border width in pixels, applied to the sides selected by `flags`; negative values are
     * rejected.
     * @return Returns `1` after attaching the child to the sizer; returns `-1` for invalid sizer/child handles,
     * unsupported child kinds, a window already in a sizer, cross-editor ownership, an already-parented/owned sizer, a
     * cycle, negative `proportion` or `border`, or a call off the GUI thread. It never returns `0`.
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    int32_t (*ui_sizer_add)(uint64_t sizer, uint64_t child, int32_t proportion,
                            int32_t flags, int32_t border);
    /**
     * @brief Attach a sizer as the window's root sizer.
     * @details Replacing an existing root sizer destroys the previous native tree and invalidates any KUA handles
     * registered for that tree.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param sizer Opaque sizer handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Returns `1` after installing the sizer (also when it is already the window's root sizer); returns `-1`
     * for invalid handles, a sizer already parented or owned by another window, a sizer-tree cycle, or a sizer
     * containing a window outside the target window's descendant tree. It never returns `0`.
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    int32_t (*ui_window_set_sizer)(uint64_t window, uint64_t sizer);
    /**
     * @brief Run native wxWindow layout.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the native operation succeeds, `0` when wxWindow::Layout() returns false for the valid
     * window, and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    int32_t (*ui_window_layout)(uint64_t window);
    /**
     * @brief Append a page window to a native wxNotebook.
     * @param notebook Live notebook handle.
     * @param page Live page-window handle belonging to the same editor frame; the page must be a direct child of the
     * notebook.
     * @param label UTF-8 page label consumed during this call; the host does not retain the caller's string buffer.
     * @param select Boolean represented as int32_t; zero leaves the current selection unchanged, nonzero selects the
     * appended page.
     * @return Returns `1` when wxNotebook::AddPage() succeeds and `0` when it returns false; returns `-1` for
     * invalid notebook/page handles or types, different editor frames, a page that is not a direct notebook child,
     * a null label, or a call off the GUI thread.
     * @example examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_add_page)(uint64_t notebook, uint64_t page,
                                    const char* label, int32_t select);
    /**
     * @brief Insert a page window at a specific index in a native wxNotebook.
     * @param notebook Live notebook handle.
     * @param index Zero-based insertion index in the inclusive range `0..page_count`.
     * @param page Live page-window handle belonging to the same editor frame; the page must be a direct child of the
     * notebook.
     * @param label UTF-8 page label consumed during this call; the host does not retain the caller's string buffer.
     * @param select Boolean represented as int32_t; zero leaves the current selection unchanged, nonzero selects the
     * inserted page.
     * @return Returns `1` when wxNotebook::InsertPage() succeeds and `0` when it returns false; returns `-1` for
     * invalid notebook/page handles or types, different editor frames, an index greater than page_count, a page that
     * is not a direct notebook child, a null label, or a call off the GUI thread.
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_insert_page)(uint64_t notebook, uint32_t index, uint64_t page,
                                       const char* label, int32_t select);
    /**
     * @brief Detach a page from a notebook without destroying its window or KUA handle.
     * @param notebook Live notebook handle.
     * @param index Zero-based index in the current range `0..page_count-1`.
     * @return Returns `1` when wxNotebook::RemovePage() succeeds and the page remains alive, and `0` when the native
     * call returns false; returns `-1` for an invalid notebook handle/type, an index outside the current page range,
     * or a call off the GUI thread.
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_remove_page)(uint64_t notebook, uint32_t index);
    /**
     * @brief Get the number of pages in a wxNotebook.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns the number of pages in the notebook (zero when empty); returns `-1` when the handle is invalid or
     * does not resolve to a wxNotebook.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_get_page_count)(uint64_t notebook);
    /**
     * @brief Select a page by index.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_set_selection)(uint64_t notebook, int32_t index);
    /**
     * @brief Copy a page label into a bounded UTF-8 buffer.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1`
     * for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not
     * use `0`.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_get_page_text)(uint64_t notebook, uint32_t index,
                                         char* buffer, uint32_t capacity);
    /**
     * @brief Enumerate top-level windows associated with an editor frame; returns the total count and writes up to
     * capacity handles.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param handles Optional output array receiving up to capacity opaque handles; pass NULL to query only the total
     * count where supported.
     * @param capacity Maximum number of `uint64_t` handle elements that may be written to `handles`; this is an element
     * count, not a byte count.
     * @return Total number of matching top-level windows, while up to capacity handles are written; returns -1 for
     * an invalid frame or a call off the GUI thread.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     */
    int32_t (*ui_window_get_top_level_windows)(uint64_t editor_frame, uint64_t* handles, uint32_t capacity);
    /**
     * @brief Subscribe to shown/hidden/destroying notifications for windows belonging to one editor frame.
     * @details Dispatch snapshots observer tokens, then rechecks each token immediately before its callback. An
     * earlier callback can therefore remove a later observer and suppress its invocation in the same dispatch pass.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to window lifecycle notifications. Keep it
     * alive until the observer is removed or its editor frame is destroyed; notifications may occur repeatedly.
     * @return Nonzero observer token on success; zero when the frame or callback is invalid.
     * @see examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c
     */
    uint64_t (*ui_window_observe)(uint64_t editor_frame, KUA_UiWindowEventCallback callback, void* user_data);
    /**
     * @brief Remove a window lifecycle observer token.
     * @details Successful removal suppresses further calls even in the current dispatch pass. Keep user data alive
     * until any callback already in progress has returned.
     * @param observer Opaque observer handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c
     */
    int32_t (*ui_window_unobserve)(uint64_t observer);
    /**
     * @brief Set the wxTextCtrl text value.
     * @param text_ctrl Opaque text ctrl handle acquired from the corresponding KUA getter/creator; it must be live
     * and belong to the same editor context as the other handles in this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_text_ctrl_set_value)(uint64_t text_ctrl, const char* value);
    /**
     * @brief Copy the current wxTextCtrl text into a bounded UTF-8 buffer.
     * @param text_ctrl Opaque text ctrl handle acquired from the corresponding KUA getter/creator; it must be live
     * and belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the text (truncated to fit when necessary); returns `-1` for an invalid
     * buffer/capacity, handle, native type, or calling-thread violation.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_text_ctrl_get_value)(uint64_t text_ctrl, char* buffer, uint32_t capacity);
    /**
     * @brief Set the checkbox state; any nonzero value means checked.
     * @param check_box Opaque check box handle acquired from the corresponding KUA getter/creator; it must be live
     * and belong to the same editor context as the other handles in this call.
     * @param checked Zero clears the checked state; any nonzero value sets it checked. The native control receives
     * `checked != 0`.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_check_box_set_value)(uint64_t check_box, int32_t checked);
    /**
     * @brief Read the checked state of a wxCheckBox.
     * @param check_box Opaque check box handle acquired from the corresponding KUA getter/creator; it must be live
     * and belong to the same editor context as the other handles in this call.
     * @return Returns `1` when checked, `0` when unchecked, and `-1` when the handle is invalid, does not resolve to a
     * wxCheckBox, or is called from the wrong thread.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_check_box_get_value)(uint64_t check_box);
    /**
     * @brief Append a UTF-8 item to a wxChoice.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param item UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when wxChoice::Append accepts the item; returns `-1` for an invalid item string, handle,
     * native type, or calling-thread violation.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_choice_append)(uint64_t choice, const char* item);
    /**
     * @brief Remove all items from a wxChoice.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_choice_clear)(uint64_t choice);
    /**
     * @brief Return the number of items in a wxChoice.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns the number of available choices, including zero when empty; returns `-1` for an invalid handle,
     * a non-wxChoice window, a count overflow, or a call off the GUI thread.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_choice_get_count)(uint64_t choice);
    /**
     * @brief Select an item by index; -1 (wxNOT_FOUND) clears the selection.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param selection Zero-based selected item index; -1 clears the selection where supported.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_choice_set_selection)(uint64_t choice, int32_t selection);
    /**
     * @brief Get the zero-based selected item index in a wxChoice.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns the selected zero-based index; returns `-1` when no item is selected or the handle is invalid, is
     * not a wxChoice, or is accessed from the wrong thread.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_choice_get_selection)(uint64_t choice);
    /**
     * @brief Copy the selected item text to a bounded UTF-8 buffer; an empty selection copies an empty string.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1`
     * for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not
     * use `0`.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_choice_get_string_selection)(uint64_t choice,
                                              char* buffer, uint32_t capacity);
    /**
     * @brief Enable or disable the native wxWindow.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param enabled Zero disables the window; any nonzero value enables it. The native call receives
     * `enabled != 0`.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_window_enable)(uint64_t window, int32_t enabled);
    /**
     * @brief Raise the native wxWindow above sibling windows.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_window_raise)(uint64_t window);
    /**
     * @brief Set native keyboard focus to the wxWindow.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_window_set_focus)(uint64_t window);
    /**
     * @brief Set the native wxWindow size in pixels; negative dimensions are rejected.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param width Non-negative window width in screen pixels.
     * @param height Non-negative window height in screen pixels.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    int32_t (*ui_window_set_size)(uint64_t window, int32_t width, int32_t height);
    /**
     * @brief Read the native wxWindow size in pixels into two required output pointers.
     * @details The width and height output ranges must be distinct and non-overlapping. Aliased or partially
     * overlapping output pointers are rejected before the native window is resolved or either output is written.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param width Required output pointer receiving the resulting width in screen pixels.
     * @param height Required output pointer receiving the resulting height in screen pixels.
     * @return 1 when both output values are written; -1 for overlapping output ranges, null output pointers,
     * invalid or stale handles, or calls outside the permitted GUI-thread/lifecycle window. Neither output is modified
     * on -1.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_window_get_size)(uint64_t window, int32_t* width, int32_t* height);
    /**
     * @brief Move the native wxWindow to the supplied position in its parent's coordinate system.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param x Window X position in the parent window's coordinate system, in pixels.
     * @param y Window Y position in the parent window's coordinate system, in pixels.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/window-controls/window_controls.c
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    int32_t (*ui_window_set_position)(uint64_t window, int32_t x, int32_t y);
    /**
     * @brief Read the native wxWindow position in its parent's coordinate system into two required output pointers.
     * @details The X and Y output ranges must be distinct and non-overlapping. Aliased or partially overlapping
     * output pointers are rejected before the native window is resolved or either output is written.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param x Required output pointer receiving the window's X position in its parent's coordinate system, in pixels.
     * @param y Required output pointer receiving the window's Y position in its parent's coordinate system, in pixels.
     * @return 1 when both output values are written; -1 for overlapping output ranges, null output pointers,
     * invalid or stale handles, or calls outside the permitted GUI-thread/lifecycle window. Neither output is modified
     * on -1.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_window_get_position)(uint64_t window, int32_t* x, int32_t* y);
    /**
     * @brief Return a borrowed opaque handle for a page window by index.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    uint64_t (*ui_notebook_get_page)(uint64_t notebook, uint32_t index);
    /**
     * @brief Get the currently selected zero-based notebook page.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns the selected zero-based page index; returns `wxNOT_FOUND` (`-1`) when no page is selected or the
     * handle is invalid/not a wxNotebook.
     * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_get_selection)(uint64_t notebook);
    /**
     * @brief Change a page label.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param text UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the native operation succeeds, `0` when wxNotebook::SetPageText() returns false, and
     * `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_set_page_text)(uint64_t notebook, uint32_t index, const char* text);
    /**
     * @brief Delete a page from a notebook and destroy its native window.
     * @param notebook Live notebook handle.
     * @param index Zero-based index in the current range `0..page_count-1`.
     * @return Returns `1` when wxNotebook::DeletePage() succeeds and the page's window-destroy hook invalidates its
     * KUA handles, and `0` when the native call returns false; returns `-1` for an invalid notebook handle/type, an
     * index outside the current page range, or a call off the GUI thread.
     * @see examples/c/notebook-pages/notebook_pages.c
     */
    int32_t (*ui_notebook_delete_page)(uint64_t notebook, uint32_t index);

    /**
     * @brief Append a column to a native report-mode wxListCtrl.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @param heading Non-null UTF-8 column heading consumed synchronously.
     * @param width Positive pixel width, wxLIST_AUTOSIZE (-1), or wxLIST_AUTOSIZE_USEHEADER (-2).
     * @return The new zero-based column index (including zero); -1 for invalid input/handle/type/thread or native
     * failure.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_list_ctrl_append_column)(uint64_t list, const char* heading, int32_t width);
    /**
     * @brief Insert an item at a zero-based row index in a native report-mode wxListCtrl.
     * @details At least one column must exist. index may equal the current item count to append.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @param index Insertion position in the inclusive range 0..item_count.
     * @param text UTF-8 text for the first column, consumed synchronously.
     * @return The inserted row index (including zero); -1 for invalid input, handle/type/thread or native failure.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_list_ctrl_insert_item)(uint64_t list, uint32_t index, const char* text);
    /**
     * @brief Set one cell's UTF-8 text in a report-mode wxListCtrl.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @param row Existing zero-based row index.
     * @param column Existing zero-based column index.
     * @param text Non-null UTF-8 cell text consumed synchronously.
     * @return 1 when the native cell is updated, 0 when wxWidgets reports no change/failure, or -1 for invalid input,
     * handle/type/index or calling-thread violations. No caller buffer is retained.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_list_ctrl_set_item_text)(uint64_t list, uint32_t row, uint32_t column, const char* text);
    /**
     * @brief Copy one cell's text into a bounded caller-owned UTF-8 buffer.
     * @details This operation always NUL-terminates when capacity is nonzero and may truncate at a UTF-8 boundary. It
     * does not provide a length-query form.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @param row Existing zero-based row index.
     * @param column Existing zero-based column index.
     * @param buffer Required output buffer.
     * @param capacity Buffer size in bytes including the terminating NUL; must be nonzero.
     * @return 1 after copying (possibly truncated); -1 for invalid buffer, handle/type/index or calling-thread
     violation.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_list_ctrl_get_item_text)(uint64_t list, uint32_t row, uint32_t column, char* buffer,
                                          uint32_t capacity);
    /**
     * @brief Delete one row from a native report-mode wxListCtrl.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @param row Existing zero-based row index.
     * @return 1 when deleted, 0 when wxWidgets reports failure, or -1 for an invalid handle/type/index/thread.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_list_ctrl_delete_item)(uint64_t list, uint32_t row);
    /**
     * @brief Delete all rows from a native report-mode wxListCtrl without removing its columns.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @return 1 when cleared, 0 when wxWidgets reports failure, or -1 for an invalid handle/type/thread.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_list_ctrl_delete_all_items)(uint64_t list);
    /**
     * @brief Return the current row count in a native report-mode wxListCtrl.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @return A non-negative row count (zero is valid); -1 for an invalid handle/type/thread or unrepresentable count.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_list_ctrl_get_item_count)(uint64_t list);
    /**
     * @brief Set or clear the selected state of one row.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @param row Existing zero-based row index.
     * @param selected Exactly zero to clear selection or one to select the row.
     * @return 1 when applied, 0 when wxWidgets reports failure, or -1 for invalid input, handle/type/index/thread.
     * @see examples/c/window-controls/window_controls.c
     */
    int32_t (*ui_list_ctrl_set_item_selected)(uint64_t list, uint32_t row, int32_t selected);
    /**
     * @brief Return the first selected row index in a native list control.
     * @param list Live KUA window handle for a report-mode wxListCtrl.
     * @details With multi-selection styles, this returns the first selected row in native order. -1 means no selection;
     * invalid handles/types also return -1, matching wxListCtrl's native sentinel.
     * @see examples/c/window-controls/window_controls.c
     * @return The first selected row index, or -1 when no row is selected or the handle/type/thread is invalid.
     */
    int32_t (*ui_list_ctrl_get_selected_item)(uint64_t list);
} KUA_WindowsApi;

/**
 * @brief Menus capability table for ABI v1.
 * @details This table is host-owned, immutable and valid for the loaded
 * process lifetime. Its corresponding pointer in KUA_HostApi is NULL only
 * when the capability is unavailable.
 */
typedef struct KUA_MenusApi
{
    /**
     * @brief Return the editor's native menu-bar handle.
     * @param frame Opaque frame handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/selection-framing/selection_framing.c
     */
    uint64_t (*ui_menu_bar_get)(uint64_t frame);
    /**
     * @brief Create a detached KUA-owned wxMenu.
     * @param frame Opaque frame handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/selection-framing/selection_framing.c
     */
    uint64_t (*ui_menu_create)(uint64_t frame);
    /**
     * @brief Append a normal, check or radio menu item.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Command ID assigned to the newly appended item; this call does not look up an existing item.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param kind Value from the relevant KUA enum (for example KUA_UiWindowKind, KUA_UiMenuItemKind or
     * KUA_UiSizerKind).
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_append)(uint64_t menu, int32_t id, const char* label, const char* help, uint32_t kind);
    /**
     * @brief Delete a menu item by command ID; submenu handles are detached back to the caller when supported.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Command ID of an existing item in this menu or its submenu hierarchy; the operation fails if no item
     * matches.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_delete)(uint64_t menu, int32_t id);
    /**
     * @brief Append a detached menu to a menu bar and transfer ownership to the bar.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param title UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the native operation succeeds, `0` when wxMenuBar::Append() returns false, and `-1` for
     * invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_bar_append)(uint64_t menu_bar, uint64_t menu, const char* title);
    /**
     * @brief Detach a menu from a menu bar and return its handle to caller ownership.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Returns `1` when the native operation succeeds, `0` when wxMenuBar::Remove(index) returns no detached
     * wxMenu (for example, the index is not populated), and `-1` for invalid arguments, handles, indices, native object
     * types, or calling-thread violations.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_bar_remove)(uint64_t menu_bar, uint32_t index);
    /**
     * @brief Bind a command ID to a callback and return an unbind token.
     * @param frame Opaque frame handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param id Command ID used to match `wxEVT_MENU` events routed through this frame.
     * No existing menu item is required; a second KUA binding for the same frame and ID is rejected.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to each menu-command callback. Keep it alive
     * until the binding is unbound or its owning editor frame is destroyed; the callback may run more than once.
     * @return Nonzero binding token on success; zero when the frame, command binding or callback is invalid.
     * @see examples/c/selection-framing/selection_framing.c
     */
    uint64_t (*ui_menu_bind)(uint64_t frame, int32_t id, KUA_GuiCallback callback, void* user_data);
    /**
     * @brief Remove a menu command callback binding.
     * @param binding Opaque binding handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_unbind)(uint64_t binding);
    /**
     * @brief Return the number of menus in a menu bar.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_bar_get_menu_count)(uint64_t menu_bar);
    /**
     * @brief Return the menu handle at a menu-bar index.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/selection-framing/selection_framing.c
     */
    uint64_t (*ui_menu_bar_get_menu)(uint64_t menu_bar, uint32_t index);
    /**
     * @brief Insert a detached menu into a menu bar and transfer ownership to the bar.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param title UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the native operation succeeds, `0` when wxMenuBar::Insert() returns false, and `-1` for
     * invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_bar_insert)(uint64_t menu_bar, uint32_t index, uint64_t menu, const char* title);
    /**
     * @brief Change a menu title by index.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param title UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_bar_set_label)(uint64_t menu_bar, uint32_t index,
                                     const char* title);
    /**
     * @brief Copy a menu title into a bounded UTF-8 buffer.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1`
     * for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not
     * use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_bar_get_label)(uint64_t menu_bar, uint32_t index,
                                     char* buffer, uint32_t capacity);
    /**
     * @brief Return the number of items in a menu.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @return The number of menu items, including separators; returns -1 for an invalid, stale or unowned menu handle,
     * a count overflow, or a call off the GUI thread.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_get_item_count)(uint64_t menu);
    /**
     * @brief Insert a normal, check or radio item at an index.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param id Command ID assigned to the newly inserted item; this call does not look up an existing item.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param kind Value from the relevant KUA enum (for example KUA_UiWindowKind, KUA_UiMenuItemKind or
     * KUA_UiSizerKind).
     * @return Returns `1` when the native operation succeeds, `0` when wxMenu::Insert() returns false, and `-1` for
     * invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_insert)(uint64_t menu, uint32_t index, int32_t id,
                              const char* label, const char* help, uint32_t kind);
    /**
     * @brief Append a separator.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @return Returns `1` when the native operation succeeds, `0` when wxMenu::AppendSeparator() returns false, and
     * `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_append_separator)(uint64_t menu);
    /**
     * @brief Insert a separator at an index.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Returns `1` when the native operation succeeds, `0` when wxMenu::InsertSeparator() returns false, and
     * `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_insert_separator)(uint64_t menu, uint32_t index);
    /**
     * @brief Enable or disable an item by command ID.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Command ID of an existing item resolved by this menu's native lookup; the operation fails if no
     * item matches.
     * @param enabled Zero disables the menu item; any nonzero value enables it. The native call receives
     * `enabled != 0`.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_enable)(uint64_t menu, int32_t id, int32_t enabled);
    /**
     * @brief Set the checked state of a checkable item.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Command ID of an existing checkable item resolved by this menu's native lookup; the operation fails
     * if the item is absent or not checkable.
     * @param checked Zero clears the menu item's checked state; any nonzero value sets it checked. The item must exist
     * and be checkable; the native call receives `checked != 0`.
     * @return Returns `1` when the item's checked state matches the requested value after the call, `0` when it does
     * not, and `-1` for an invalid menu, missing/non-checkable item, or calling-thread violation.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_check)(uint64_t menu, int32_t id, int32_t checked);
    /**
     * @brief Query whether a menu item is enabled.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Command ID of an existing item resolved by this menu's native lookup; returns `-1` if no item matches.
     * @return Returns `1` when the item is enabled, `0` when it is disabled, and `-1` when the menu handle is invalid,
     * the item ID is absent, or the call is made from the wrong thread.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_is_enabled)(uint64_t menu, int32_t id);
    /**
     * @brief Query whether a checkable menu item is checked.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Command ID of an existing checkable item resolved by this menu's native lookup; returns `-1`
     * if absent or not checkable.
     * @return Returns `1` when checked, `0` when unchecked, and `-1` when the menu/item is invalid or the item is not
     * checkable.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_is_checked)(uint64_t menu, int32_t id);
    /**
     * @brief Change an item's label by command ID.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Command ID of an existing item resolved by this menu's native lookup; the operation fails if no
     * item matches.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_set_label)(uint64_t menu, int32_t id, const char* label);
    /**
     * @brief Copy an item's label into a bounded UTF-8 buffer.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Command ID of an existing item resolved by this menu's native lookup; the operation fails if no
     * item matches.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1`
     * for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not
     * use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_get_label)(uint64_t menu, int32_t id,
                                 char* buffer, uint32_t capacity);
    /**
     * @brief Destroy a KUA-owned detached menu; attached or borrowed menus are rejected.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_destroy)(uint64_t menu);
    /**
     * @brief Attach a detached submenu to a parent menu and transfer ownership.
     * @param parent_menu Opaque handle to the parent menu in the same editor; submenu ownership transfers to this menu
     * on success.
     * @param submenu Opaque handle to a KUA-owned detached submenu; ownership transfers to parent_menu on success.
     * @param id Command ID assigned to the new submenu item; it must not already exist
     * in the parent menu's child-item hierarchy.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the native operation succeeds, `0` when wxMenu::Append(submenu) returns false, and `-1`
     * for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_append_submenu)(uint64_t parent_menu, uint64_t submenu, int32_t id, const char* label,
                                      const char* help);
    /**
     * @brief Insert a detached submenu at an index and transfer ownership.
     * @param parent_menu Opaque handle to the parent menu in the same editor; submenu ownership transfers to this menu
     * on success.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param submenu Opaque handle to a KUA-owned detached submenu; ownership transfers to parent_menu on success.
     * @param id Command ID assigned to the new submenu item; it must not already exist
     * in the parent menu's child-item hierarchy.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the native operation succeeds, `0` when wxMenu::Insert(submenu) returns false, and `-1`
     * for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_insert_submenu)(uint64_t parent_menu, uint32_t index, uint64_t submenu, int32_t id,
                                      const char* label, const char* help);
    /**
     * @brief Replace a menu at an index and return the displaced menu as a detached KUA-owned handle.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param title UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param replaced_menu Required output pointer receiving the detached handle of the displaced menu on successful
     * replacement.
     * @return 1 on success; 0 when wxMenuBar::Replace cannot return the displaced menu; -1 for invalid handles, index,
     * output pointer or calling thread.
     * @example examples/c/menu-popup-replace/menu_popup_replace.c
     */
    int32_t (*ui_menu_bar_replace)(uint64_t menu_bar, uint32_t index, uint64_t menu, const char* title,
                                   uint64_t* replaced_menu);
    /**
     * @brief Copy metadata for a menu item selected by zero-based position.
     * @details The label is returned without mnemonic markers; help is the native wxMenuItem help text.
     * The kind output is KUA_UI_MENU_NORMAL, KUA_UI_MENU_CHECK, KUA_UI_MENU_RADIO or
     * KUA_UI_MENU_SEPARATOR. The separator value is output-only; create separators with the dedicated
     * append/insert separator functions. checked is zero for non-checkable items. No wxMenuItem or
     * submenu pointer crosses the C ABI.
     * @param menu Live opaque menu handle owned by or borrowed from the same editor context.
     * @param index Zero-based item position in the menu's current item list.
     * @param item_id Required output receiving the native wxWidgets command ID.
     * @param kind Required output receiving a KUA_UiMenuItemKind value, including the output-only separator kind.
     * @param enabled Required output receiving 1 when the item is enabled, otherwise 0.
     * @param checked Required output receiving 1 when a checkable item is checked, otherwise 0.
     * @param has_submenu Required output receiving 1 when the item currently owns a submenu, otherwise 0.
     * @param label Required UTF-8 output buffer for the item label; capacity includes the terminating NUL.
     * @param label_capacity Label buffer capacity in bytes, including space for the terminating NUL.
     * @param help Required UTF-8 output buffer for the item's help text; capacity includes the terminating NUL.
     * @param help_capacity Help buffer capacity in bytes, including space for the terminating NUL.
     * @return Returns 1 after copying item ID, kind, enabled/checked state, submenu presence, label and help text;
     * returns -1 for a stale/foreign menu, invalid item index, null or overlapping output storage, undersized string
     * buffers, or a call off the GUI thread. No output is modified on failure.
     * @see examples/c/selection-framing/selection_framing.c
     */
    int32_t (*ui_menu_get_item_details)(uint64_t menu, uint32_t index, int32_t* item_id, uint32_t* kind,
                                        int32_t* enabled, int32_t* checked, int32_t* has_submenu, char* label,
                                        uint32_t label_capacity, char* help, uint32_t help_capacity);
    /**
     * @brief Display a KUA-owned detached menu as a native popup on an editor window.
     * @details The menu remains KUA-owned and detached after the popup closes. Menu command events continue through
     * the normal wxWidgets command-event path and can be handled with ui_menu_bind on the owning editor frame.
     * The call runs wxWindow::PopupMenu synchronously, including its nested GUI event loop; do not destroy, attach or
     * reuse the menu until this function returns. x and y are client coordinates relative to the parent window;
     * pass (-1, -1) to let wxWidgets choose the default position.
     * @param window Live window handle belonging to the same editor frame as menu; for a canvas context menu, pass
     * the borrowed canvas window handle.
     * @param menu Live KUA-owned detached root menu created with ui_menu_create or returned by a menu detach/replace
     * operation. Borrowed menus, attached menus and submenus are rejected.
     * @param x Popup X position in the parent window's client coordinate system, or -1 with y=-1 for the native
     * default position.
     * @param y Popup Y position in the parent window's client coordinate system, or -1 with x=-1 for the native
     * default position.
     * @return Returns 1 when wxWindow::PopupMenu displays the menu, 0 when the native call declines to display it,
     * and -1 for invalid/cross-editor handles, a borrowed/attached/submenu menu, a reentrant popup, or a call off the
     * GUI thread.
     * @see examples/c/menu-popup-replace/menu_popup_replace.c
     */
    int32_t (*ui_menu_popup)(uint64_t window, uint64_t menu, int32_t x, int32_t y);
} KUA_MenusApi;

/**
 * @brief Docking capability table for ABI v1.
 * @details This table is host-owned, immutable and valid for the loaded
 * process lifetime. Its corresponding pointer in KUA_HostApi is NULL only
 * when the capability is unavailable.
 */
typedef struct KUA_DockingApi
{
    /**
     * @brief Return a borrowed AUI manager handle for the managed window.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @example examples/c/aui-pane-profile/aui_pane_profile.c
     */
    uint64_t (*ui_aui_get_manager)(uint64_t window);
    /**
     * @brief Add an existing window as a pane using a size-versioned options struct.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param options Required input KUA_AuiPaneOptions structure; pass a fully initialized KUA_AuiPaneOptions value.
     * @return Returns `1` when the native operation succeeds, `0` when wxAuiManager::AddPane() returns false, and `-1`
     * for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_add_pane)(uint64_t manager, uint64_t window, const KUA_AuiPaneOptions* options);
    /**
     * @brief Detach a pane from the AUI manager.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Returns `1` when the native operation succeeds, `0` when wxAuiManager::DetachPane() returns false, and
     * `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_detach_pane)(uint64_t manager, uint64_t window);
    /**
     * @brief Apply pending AUI layout changes.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_update)(uint64_t manager);
    /**
     * @brief Copy the basic pane state into a size-versioned value struct.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param state Required output KUA_AuiPaneState value snapshot; provide a writable KUA_AuiPaneState value.
     * @return Returns `1` after copying the pane snapshot into the caller's struct, `0` when the valid AUI manager has
     * no managed pane with that name, and `-1` for an invalid struct size, manager/window handle, or calling-thread
     * violation.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_get_pane_state)(uint64_t manager, uint64_t window, KUA_AuiPaneState* state);
    /**
     * @brief Insert a window relative to another pane at pane/row/dock level.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param insert_location_window Opaque handle to an existing pane window used as the relative docking location; it
     * must belong to the same manager/editor.
     * @param insert_level Insertion mode from KUA_AuiInsertLevel (pane, row or dock).
     * @return Returns `1` when the native operation succeeds, `0` when wxAuiManager::InsertPane() returns false, and
     * `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_insert_pane)(uint64_t manager, uint64_t window,
                                  uint64_t insert_location_window, uint32_t insert_level);
    /**
     * @brief Show or hide a pane.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param shown Zero hides the pane; any nonzero value shows it. This changes the pane-info state; call
     * `ui_aui_update` to apply pending AUI layout changes. The native call receives `shown != 0`.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_show)(uint64_t manager, uint64_t window, int32_t shown);
    /**
     * @brief Return required UTF-8 byte length and copy the serialized manager perspective when a buffer is supplied.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Required UTF-8 byte count excluding the terminating NUL; a supplied buffer receives a NUL-terminated
     * prefix when capacity is nonzero. Returns -1 for invalid arguments or handles.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_save_perspective)(uint64_t manager, char* buffer, uint32_t capacity);
    /**
     * @brief Load a serialized manager perspective and optionally call Update.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param perspective UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param update Zero passes `false`; any nonzero value passes `true` as the native update argument to
     * `wxAuiManager::LoadPerspective`.
     * @return Returns `1` when the native operation succeeds, `0` when wxAuiManager::LoadPerspective() returns false,
     * and `-1` for invalid arguments, handles, indices, native object types, or calling-thread violations.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_load_perspective)(uint64_t manager,
                                       const char* perspective, int32_t update);
    /**
     * @brief Return the number of panes currently managed by this AUI manager.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_get_pane_count)(uint64_t manager);
    /**
     * @brief Return a borrowed window handle for a pane by current manager index.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    uint64_t (*ui_aui_get_pane_window)(uint64_t manager, uint32_t index);
    /**
     * @brief Copy extended pane sizing, floating geometry and button/flag state.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param details Required output KUA_AuiPaneDetails value snapshot; provide a writable KUA_AuiPaneState value.
     * @return Returns `1` after copying the pane snapshot into the caller's struct, `0` when the valid AUI manager has
     * no managed pane with that name, and `-1` for an invalid struct size, manager/window handle, or calling-thread
     * violation.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_get_details)(uint64_t manager, uint64_t window, KUA_AuiPaneDetails* details);
    /**
     * @brief Return required UTF-8 byte length and copy a truncated caption when a buffer is supplied.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Required UTF-8 byte count excluding the terminating NUL; a supplied buffer receives a NUL-terminated
     * prefix when capacity is nonzero. Returns -1 for invalid arguments or handles.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_get_caption)(uint64_t manager, uint64_t window, char* buffer, uint32_t capacity);
    /**
     * @brief Set a pane caption.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param caption UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` after changing the caption, `0` when the manager has no pane for the supplied window handle,
     * and `-1` for a null caption, caption longer than 4096 bytes, invalid manager/window handle, or GUI-thread
     * violation.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_set_caption)(uint64_t manager, uint64_t window, const char* caption);
    /**
     * @brief Set best/minimum/maximum size pairs; (-1,-1) means native default size.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param best_width Pane width in pixels; pair with the corresponding height. The pair (-1,-1) selects
     * wxDefaultSize.
     * @param best_height Pane height in pixels; pair with the corresponding width. The pair (-1,-1) selects
     * wxDefaultSize.
     * @param min_width Pane width in pixels; pair with the corresponding height. The pair (-1,-1) selects
     * wxDefaultSize.
     * @param min_height Pane height in pixels; pair with the corresponding width. The pair (-1,-1) selects
     * wxDefaultSize.
     * @param max_width Pane width in pixels; pair with the corresponding height. The pair (-1,-1) selects
     * wxDefaultSize.
     * @param max_height Pane height in pixels; pair with the corresponding width. The pair (-1,-1) selects
     * wxDefaultSize.
     * @return Returns `1` after applying best/minimum/maximum sizes, `0` when the manager has no pane for the supplied
     * window handle, and `-1` unless each size pair is `(-1,-1)` or non-negative and the minimum does not exceed the
     * maximum.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_set_sizes)(uint64_t manager, uint64_t window, int32_t best_width, int32_t best_height,
                                     int32_t min_width, int32_t min_height, int32_t max_width, int32_t max_height);
    /**
     * @brief Set floating screen position and size.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param x Floating frame X position in screen pixels.
     * @param y Floating frame Y position in screen pixels.
     * @param width Floating frame width in screen pixels; pass (-1,-1) as the size pair to use wxDefaultSize.
     * @param height Floating frame height in screen pixels; pass (-1,-1) as the size pair to use wxDefaultSize.
     * @return Returns `1` after applying floating geometry, `0` when the manager has no pane for the supplied window
     * handle, and `-1` unless width/height are both `(-1,-1)` or both non-negative, or when the manager/window handle
     * is invalid.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_set_floating_geometry)(uint64_t manager, uint64_t window, int32_t x, int32_t y, int32_t width,
                                                 int32_t height);
    /**
     * @brief Apply selected pane flags from a mask/value pair.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param flag_mask Bit mask selecting which pane flags are to be changed.
     * @param flag_values New values for the selected flags; every set bit must also be present in flag_mask.
     * @return Returns `1` after applying the selected pane flags, `0` when the manager has no pane for the supplied
     * window handle, and `-1` when the flag mask contains unknown bits, values contain bits outside the mask, or the
     * manager/window handle is invalid.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_set_flags)(uint64_t manager, uint64_t window, uint32_t flag_mask, uint32_t flag_values);
    /**
     * @brief Return required UTF-8 byte length and copy one pane's serialized state.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Required UTF-8 byte count excluding the terminating NUL; a supplied buffer receives a NUL-terminated
     * prefix when capacity is nonzero. Returns -1 for invalid arguments or handles.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_save_pane_info)(uint64_t manager, uint64_t window, char* buffer, uint32_t capacity);
    /**
     * @brief Load serialized state for one pane while preserving its live window pointer.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param serialized_info UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` after validating and applying the pane snapshot, `0` when the valid manager has no pane for
     * the supplied window handle, and `-1` for null/empty/over-16-KiB or structurally incomplete serialized data,
     * invalid manager/window handles, a mismatched native pane/window, an invalid candidate, or a pane-name collision.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_load_pane_info)(uint64_t manager, uint64_t window, const char* serialized_info);
    /**
     * @brief Maximize a pane and apply the manager update.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Returns `1` after maximizing the managed pane and updating the manager, `0` when the valid manager has no
     * pane for the window handle, and `-1` for an invalid manager/window handle or unavailable manager.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_maximize_pane)(uint64_t manager, uint64_t window);
    /**
     * @brief Restore one pane from its maximized state.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Returns `1` after restoring the managed pane and updating the manager, `0` when the valid manager has no
     * pane for the window handle, and `-1` for an invalid manager/window handle or unavailable manager.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_restore_pane)(uint64_t manager, uint64_t window);
    /**
     * @brief Restore the currently maximized pane.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_restore_maximized_pane)(uint64_t manager);
    /**
     * @brief Apply a named KUA pane preset.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param preset Preset value from KUA_AuiPanePreset.
     * @return Returns `1` after applying the requested preset, `0` when the manager has no pane for the supplied window
     * handle, and `-1` for a preset outside the declared preset range or invalid manager/window handle.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_apply_preset)(uint64_t manager, uint64_t window, uint32_t preset);
    /**
     * @brief Copy an RGBA8 icon into native pane state; caller memory is not retained.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param rgba_pixels Input RGBA8 pixel array containing width * height * 4 bytes; the host copies the pixels and
     * retains no pointer to this memory.
     * @param width Icon width in pixels; the valid range is 1 through 256.
     * @param height Icon height in pixels; the valid range is 1 through 256.
     * @param byte_count Number of readable RGBA8 bytes in rgba_pixels; it must equal width * height * 4.
     * @return Returns `1` after copying the RGBA icon into pane state, `0` when the valid manager has no pane for the
     * supplied window handle, and `-1` for null pixels, zero or greater-than-256 dimensions, a byte count other than
     * `width * height * 4`, or invalid manager/window handles.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_set_icon)(uint64_t manager, uint64_t window, const uint8_t* rgba_pixels, uint32_t width,
                                    uint32_t height, uint32_t byte_count);
    /**
     * @brief Remove a pane icon.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Returns `1` after clearing the pane icon, `0` when the valid manager has no pane for the supplied window
     * handle, and `-1` when the manager/window pair cannot be resolved.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_clear_icon)(uint64_t manager, uint64_t window);
    /**
     * @brief Set an existing pane's native dock direction, layer, row and position.
     * @details This changes the pane's wxAuiPaneInfo docking settings without exposing a native reference. Non-floating
     * directions clear the native floating state while preserving the pane's other flags. KUA_AUI_CENTER requires
     * layer, row and position to be zero. Call ui_aui_update(manager) to apply the updated layout; several pane changes
     * may be batched before that call. wxAuiManager may assign final positions according to existing dock topology
     * during Update(), including assigning a later position when other center panes already exist. Query
     * ui_aui_get_pane_state() for the final native location.
     * @param manager Live AUI manager handle for the editor that owns the pane.
     * @param window Live editor-owned window handle for a pane managed by manager.
     * @param direction One of the KUA_AuiDirection values: left, right, top, bottom, center or floating.
     * @param layer Non-negative AUI dock layer.
     * @param row Non-negative row within the selected dock layer.
     * @param position Non-negative requested position within the selected dock row; the manager may normalize it during
     * Update().
     * @return Returns 1 after setting the pane's direction/layer/row/position (call ui_aui_update to apply it), 0
     * when the valid manager has no pane for the supplied window handle, and -1 for a direction outside
     * KUA_AuiDirection, negative layer/row/position values, nonzero layer/row/position for KUA_AUI_CENTER, an invalid
     * manager/window handle, or a GUI-thread violation.
     * @see examples/c/aui-pane-profile/aui_pane_profile.c
     */
    int32_t (*ui_aui_pane_set_dock_location)(uint64_t manager, uint64_t window, uint32_t direction, int32_t layer,
                                             int32_t row, int32_t position);
} KUA_DockingApi;

/**
 * @brief Properties capability table for ABI v1.
 * @details This table is host-owned, immutable and valid for the loaded
 * process lifetime. Its corresponding pointer in KUA_HostApi is NULL only
 * when the capability is unavailable.
 */
typedef struct KUA_PropertiesApi
{
    /**
     * @brief Return the editor's borrowed native Properties panel handle.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    uint64_t (*ui_properties_get_panel)(uint64_t editor_frame);
    /**
     * @brief Return the borrowed wxPropertyGrid handle contained by a Properties panel.
     * @param properties_panel Opaque properties panel handle acquired from the corresponding KUA getter/creator; it
     * must be live and belong to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    uint64_t (*ui_properties_get_grid)(uint64_t properties_panel);
    /**
     * @brief Append a string property.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_string)(uint64_t grid, const char* label, const char* name, const char* value);
    /**
     * @brief Append a Boolean property.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Boolean property value; zero means false and any nonzero value means true.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_bool)(uint64_t grid, const char* label, const char* name, int32_t value);
    /**
     * @brief Append an integer property after checking the native long range.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Signed 64-bit integer property value; it must fit the platform's native `long` range.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_int)(uint64_t grid, const char* label, const char* name, int64_t value);
    /**
     * @brief Append a finite floating-point property.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Floating-point property value; it must be finite.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_float)(uint64_t grid, const char* label, const char* name, double value);
    /**
     * @brief Set a property's string value.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_string)(uint64_t grid, const char* name, const char* value);
    /**
     * @brief Copy the property's displayed value to a bounded UTF-8 buffer.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1`
     * for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not
     * use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_string)(uint64_t grid, const char* name, char* buffer, uint32_t capacity);
    /**
     * @brief Delete a property row; returns 0 when the named property is absent.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @return Returns `1` when the named property is deleted, `0` when the property name is valid but no such property
     * exists, and `-1` for invalid arguments, grid handles, or calling-thread violations.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_delete)(uint64_t grid, const char* name);
    /**
     * @brief Set a Boolean property; returns 0 if the native property type is not Boolean.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Boolean value to assign; zero means false and any nonzero value means true.
     * @return Returns `1` when the typed value is assigned, `0` when the existing property has a different native
     * property type, and `-1` for an invalid name/handle/value, a value outside the supported native range, or a
     * calling-thread violation.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_bool)(uint64_t grid, const char* name, int32_t value);
    /**
     * @brief Read a Boolean property; returns 0 if the native property type is not Boolean.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Required output pointer receiving the Boolean property as `0` or `1`.
     * @return Returns `1` when the output value is written, `0` when the existing property has a different native
     * property type, and `-1` for an invalid name/handle/output pointer or a calling-thread violation.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_bool)(uint64_t grid, const char* name, int32_t* value);
    /**
     * @brief Set an integer property within the native long range; returns 0 on type mismatch.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Signed 64-bit integer to assign; it must fit the platform's native `long` range.
     * @return Returns `1` when the typed value is assigned, `0` when the existing property has a different native
     * property type, and `-1` for an invalid name/handle/value, a value outside the supported native range, or a
     * calling-thread violation.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_int)(uint64_t grid, const char* name, int64_t value);
    /**
     * @brief Read an integer property; returns 0 on type mismatch.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Required output pointer receiving the integer property as `int64_t`.
     * @return Returns `1` when the output value is written, `0` when the existing property has a different native
     * property type, and `-1` for an invalid name/handle/output pointer or a calling-thread violation.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_int)(uint64_t grid, const char* name, int64_t* value);
    /**
     * @brief Set a finite floating-point property; returns 0 on type mismatch.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Finite floating-point value to assign to the property.
     * @return Returns `1` when the typed value is assigned, `0` when the existing property has a different native
     * property type, and `-1` for an invalid name/handle/value, a value outside the supported native range, or a
     * calling-thread violation.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_float)(uint64_t grid, const char* name, double value);
    /**
     * @brief Read a floating-point property; returns 0 on type mismatch.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Required output pointer receiving the floating-point property as `double`.
     * @return Returns `1` when the output value is written, `0` when the existing property has a different native
     * property type, and `-1` for an invalid name/handle/output pointer or a calling-thread violation.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_float)(uint64_t grid, const char* name, double* value);
    /**
     * @brief Set a property's display label.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_label)(uint64_t grid, const char* name, const char* label);
    /**
     * @brief Copy a property's display label to a bounded UTF-8 buffer.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1`
     * for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not
     * use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_label)(uint64_t grid, const char* name, char* buffer, uint32_t capacity);
    /**
     * @brief Set a property's help string.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_help)(uint64_t grid, const char* name, const char* help);
    /**
     * @brief Copy a property's help string to a bounded UTF-8 buffer.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` after writing the NUL-terminated UTF-8 result (truncated to fit when necessary); returns `-1`
     * for an invalid buffer/capacity, handle, index/name, native object type, or calling thread. This member does not
     * use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_help)(uint64_t grid, const char* name, char* buffer, uint32_t capacity);
    /**
     * @brief Set a string-valued wxVariant attribute.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_attribute_string)(uint64_t grid, const char* name, const char* attribute,
                                                     const char* value);
    /**
     * @brief Read a string-valued attribute; returns 0 when absent or stored as another type.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Returns `1` when the attribute value is written to the output, `0` when the attribute is absent or stored
     * as a different wxVariant type, and `-1` for invalid arguments, property/grid handles, output pointers, or
     * calling-thread violations.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_attribute_string)(uint64_t grid, const char* name, const char* attribute,
                                                     char* buffer, uint32_t capacity);
    /**
     * @brief Set a Boolean wxVariant attribute.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value Boolean attribute value; zero means false and any nonzero value means true.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_attribute_bool)(uint64_t grid, const char* name, const char* attribute,
                                                   int32_t value);
    /**
     * @brief Read a Boolean attribute; returns 0 when absent or stored as another type.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value Required output pointer receiving the Boolean attribute as `0` or `1`.
     * @return Returns `1` when the attribute value is written to the output, `0` when the attribute is absent or stored
     * as a different wxVariant type, and `-1` for invalid arguments, property/grid handles, output pointers, or
     * calling-thread violations.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_attribute_bool)(uint64_t grid, const char* name, const char* attribute,
                                                   int32_t* value);
    /**
     * @brief Set an integer wxVariant attribute within the native long range.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value Signed 64-bit integer attribute value; it must fit the platform's native `long` range.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_attribute_int)(uint64_t grid, const char* name, const char* attribute,
                                                  int64_t value);
    /**
     * @brief Read an integer attribute; returns 0 when absent or stored as another type.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value Required output pointer receiving the integer attribute as `int64_t`.
     * @return Returns `1` when the attribute value is written to the output, `0` when the attribute is absent or stored
     * as a different wxVariant type, and `-1` for invalid arguments, property/grid handles, output pointers, or
     * calling-thread violations.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_attribute_int)(uint64_t grid, const char* name, const char* attribute,
                                                  int64_t* value);
    /**
     * @brief Set a floating-point wxVariant attribute.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value Finite floating-point value for the named attribute.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_attribute_float)(uint64_t grid, const char* name, const char* attribute,
                                                    double value);
    /**
     * @brief Read a floating-point attribute; returns 0 when absent or stored as another type.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value Required output pointer receiving the floating-point attribute as `double`.
     * @return Returns `1` when the attribute value is written to the output, `0` when the attribute is absent or stored
     * as a different wxVariant type, and `-1` for invalid arguments, property/grid handles, output pointers, or
     * calling-thread violations.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_attribute_float)(uint64_t grid, const char* name, const char* attribute,
                                                    double* value);
    /**
     * @brief Remove a property attribute.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_clear_attribute)(uint64_t grid, const char* name, const char* attribute);
    /**
     * @brief Append a category row.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @return Returns `1` when the category row is appended and resolves as a category; returns `-1` for a null label,
     * null/empty name, invalid grid handle, duplicate property name, or a result that is not a category. It never
     * returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_category)(uint64_t grid, const char* label, const char* name);
    /**
     * @brief Append a string property under an existing category.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param category UTF-8 name of an existing PropertyGrid category that will own the new property.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` after appending under the named category; returns `-1` for null/empty category or property
     * name, null label/value, invalid grid, missing/non-category parent, duplicate property name, or a failed native
     * append. It never returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_string_in_category)(uint64_t grid, const char* category, const char* label,
                                                          const char* name, const char* value);
    /**
     * @brief Append a Boolean property under an existing category.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param category UTF-8 name of an existing PropertyGrid category that will own the new property.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Boolean property value; zero means false and any nonzero value means true.
     * @return Returns `1` after appending under the named category; returns `-1` for null/empty category or property
     * name, null label, invalid grid, missing/non-category parent, duplicate property name, or a failed native append.
     * It never returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_bool_in_category)(uint64_t grid, const char* category, const char* label,
                                                        const char* name, int32_t value);
    /**
     * @brief Append an integer property under an existing category.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param category UTF-8 name of an existing PropertyGrid category that will own the new property.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Signed 64-bit integer property value; it must fit the platform's native `long` range.
     * @return Returns `1` after appending under the named category; returns `-1` when the value is outside the
     * platform's native `long` range, category/name/label is invalid, the parent is missing/not a category, the
     * property name already exists, or the native append fails. It never returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_int_in_category)(uint64_t grid, const char* category, const char* label,
                                                       const char* name, int64_t value);
    /**
     * @brief Append a floating-point property under an existing category.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param category UTF-8 name of an existing PropertyGrid category that will own the new property.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Floating-point property value; it must be finite.
     * @return Returns `1` after appending under the named category; returns `-1` for a non-finite value, invalid
     * category/name/label/grid, missing/non-category parent, duplicate property name, or failed native append. It never
     * returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_append_float_in_category)(uint64_t grid, const char* category, const char* label,
                                                         const char* name, double value);
    /**
     * @brief Insert a string property before an existing row, preserving its category/parent.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param before_name UTF-8 name of the existing sibling property before which the new property is inserted.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Returns `1` after inserting before the named sibling; returns `-1` for invalid strings/grid, missing
     * anchor, an anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_insert_string_before)(uint64_t grid, const char* before_name, const char* label,
                                                     const char* name, const char* value);
    /**
     * @brief Insert a Boolean property before an existing row, preserving its category/parent.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param before_name UTF-8 name of the existing sibling property before which the new property is inserted.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Boolean property value; zero means false and any nonzero value means true.
     * @return Returns `1` after inserting before the named sibling; returns `-1` for invalid names/label/grid, missing
     * anchor, an anchor without a parent, duplicate property name, or failed native insertion. It never returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_insert_bool_before)(uint64_t grid, const char* before_name, const char* label,
                                                   const char* name, int32_t value);
    /**
     * @brief Insert an integer property before an existing row, preserving its category/parent.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param before_name UTF-8 name of the existing sibling property before which the new property is inserted.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Signed 64-bit integer property value; it must fit the platform's native `long` range.
     * @return Returns `1` after inserting before the named sibling; returns `-1` for an integer outside the platform's
     * native `long` range, invalid names/label/grid, missing anchor, anchor without a parent, duplicate property name,
     * or failed native insertion. It never returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_insert_int_before)(uint64_t grid, const char* before_name, const char* label,
                                                  const char* name, int64_t value);
    /**
     * @brief Insert a floating-point property before an existing row, preserving its category/parent.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param before_name UTF-8 name of the existing sibling property before which the new property is inserted.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value Floating-point property value; it must be finite.
     * @return Returns `1` after inserting before the named sibling; returns `-1` for a non-finite value, invalid
     * names/label/grid, missing anchor, an anchor without a parent, duplicate property name, or failed native
     * insertion. It never returns `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_insert_float_before)(uint64_t grid, const char* before_name, const char* label,
                                                    const char* name, double value);
    /**
     * @brief Return a property's current sibling index.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_get_property_index)(uint64_t grid, const char* name);
    /**
     * @brief Subscribe to a supported notification-only wxPropertyGrid event.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param event_kind Event identifier from the relevant KUA event-kind enum; unsupported values are rejected.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to each PropertyGrid notification. Keep it
     * alive until the event token is unbound or the owning grid/frame is destroyed; the callback may run more than
     * once.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    uint64_t (*ui_property_grid_bind_event)(uint64_t grid, uint32_t event_kind,
                                            KUA_UiPropertyGridEventCallback callback, void* user_data);
    /**
     * @brief Remove a PropertyGrid event token; this unbind is allowed on the GUI thread during KIFACE teardown.
     * @param binding Opaque binding handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_unbind_event)(uint64_t binding);
    /**
     * @brief Subscribe to vetoable pre-change events; callback must return exactly 1 to accept.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to each vetoable pre-change callback. Keep it
     * alive until the event token is unbound or the owning grid/frame is destroyed; the callback may run more than
     * once.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    uint64_t (*ui_property_grid_bind_changing_event)(uint64_t grid, KUA_UiPropertyGridChangingCallback callback,
                                                     void* user_data);
    /**
     * @brief Set or clear the read-only state of one PropertyGrid row.
     * @param grid Live opaque handle to a PropertyGrid acquired through KUA.
     * @param name Nonempty UTF-8 name of an existing property row.
     * @param read_only Nonzero prevents user edits; zero restores editing.
     * @return Returns 1 when the state is applied and -1 for invalid arguments, a stale/unowned handle,
     * a missing property, an unsupported native object, or a call outside the GUI-thread/lifecycle window.
     * This member does not use 0.
     * @details Applies only to the named property; child rows are not changed recursively.
     * @see examples/c/property-grid-profile/property_grid_profile.c
     */
    int32_t (*ui_property_grid_set_read_only)(uint64_t grid, const char* name, int32_t read_only);
} KUA_PropertiesApi;

/**
 * @brief Graphics capability table for ABI v1.
 * @details This table is host-owned, immutable and valid for the loaded
 * process lifetime. Its corresponding pointer in KUA_HostApi is NULL only
 * when the capability is unavailable.
 */
typedef struct KUA_GraphicsApi
{
    /**
     * @brief Create a GAL overlay for an editor window.
     * @details The host resolves the registered canvas and view from the live
     * editor root handle. The extension never supplies KiCad canvas or view
     * pointers. The returned overlay handle is editor-scoped and must be
     * destroyed before the editor closes.
     * @param editor_window_handle Borrowed KUA root-window handle from the
     * current KUA_EditorContext.
     * @return Nonzero overlay handle on success, or zero when the handle is
     * invalid or the overlay cannot be created.
     * @example examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    uint64_t (*overlay_create)(uint64_t editor_window_handle);
    /**
     * @brief Remove and release an overlay handle.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_destroy)(uint64_t overlay);
    /**
     * @brief Remove all geometry from an overlay without destroying it.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_clear)(uint64_t overlay);
    /**
     * @brief Set stroke/fill RGBA values, line width and enable flags.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param stroke_r Finite RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param stroke_g Finite RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param stroke_b Finite RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param stroke_a Finite RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param fill_r Finite RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param fill_g Finite RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param fill_b Finite RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param fill_a Finite RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param line_width Finite, non-negative stroke width in KiCad world coordinates (internal units, IU).
     * @param stroke_enabled Boolean value represented as int32_t; zero means false and any nonzero value means true
     * unless this operation documents a stricter convention.
     * @param fill_enabled Boolean value represented as int32_t; zero means false and any nonzero value means true
     * unless this operation documents a stricter convention.
     * @return Returns `1` after applying the style and refreshing the canvas; returns `-1` for a non-finite colour
     * channel/line width, a negative line width, a channel outside `[0,1]`, or an unresolved overlay/canvas. It
     * never returns `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_set_style)(uint64_t overlay, double stroke_r, double stroke_g, double stroke_b, double stroke_a,
                                 double fill_r, double fill_g, double fill_b, double fill_a, double line_width,
                                 int32_t stroke_enabled, int32_t fill_enabled);
    /**
     * @brief Draw a line between two world-coordinate points.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param x1 Finite X coordinate in KiCad world space (IU).
     * @param y1 Finite Y coordinate in KiCad world space (IU).
     * @param x2 Finite X coordinate in KiCad world space (IU).
     * @param y2 Finite Y coordinate in KiCad world space (IU).
     * @return Returns `1` when the operation completes; returns `-1` for non-finite coordinates, a stale/unowned
     * handle, an unavailable canvas, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_line)(uint64_t overlay, double x1, double y1, double x2, double y2);
    /**
     * @brief Draw a circle in world coordinates.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param cx Finite X coordinate in KiCad world space (IU).
     * @param cy Finite Y coordinate in KiCad world space (IU).
     * @param radius Finite, non-negative radius in KiCad world coordinates (IU).
     * @return Returns `1` after adding the circle and refreshing the canvas; returns `-1` for non-finite center/radius,
     * a negative radius, or an unresolved overlay/canvas. It never returns `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_circle)(uint64_t overlay, double cx, double cy, double radius);
    /**
     * @brief Draw a rectangle from two world-coordinate corners.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param x1 Finite X coordinate in KiCad world space (IU).
     * @param y1 Finite Y coordinate in KiCad world space (IU).
     * @param x2 Finite X coordinate in KiCad world space (IU).
     * @param y2 Finite Y coordinate in KiCad world space (IU).
     * @return Returns `1` when the operation completes; returns `-1` for non-finite corner coordinates, a stale/unowned
     * handle, an unavailable canvas, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_rectangle)(uint64_t overlay, double x1, double y1, double x2, double y2);
    /**
     * @brief Convert screen pixels to world IU; absolute selects point vs vector transform.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param absolute Exactly `1` transforms a point, including view translation; exactly `0` transforms a direction
     * vector without translation. Other values are rejected.
     * @param screen_x Input X coordinate in canvas screen pixels; it must be finite.
     * @param screen_y Input Y coordinate in canvas screen pixels; it must be finite.
     * @param world_x Non-NULL output pointer receiving the transformed X coordinate in KiCad world-space internal units
     * (IU). It is written only after the transform succeeds.
     * @param world_y Non-NULL output pointer receiving the transformed Y coordinate in KiCad world-space internal units
     * (IU). It is written only after the transform succeeds.
     * @return Returns `1` after writing both world-coordinate outputs. Returns `-1` for NULL or aliased output
     * pointers, `absolute` outside `0`/`1`, non-finite input or transformed coordinates, an unavailable/stale view, or
     * a GUI-thread violation. Output pointers are not written on `-1`; this member does not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_to_world)(uint64_t editor_frame, int32_t absolute, double screen_x, double screen_y,
                                double* world_x, double* world_y);
    /**
     * @brief Convert world IU to screen pixels; absolute selects point vs vector transform.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param absolute Exactly `1` transforms a point, including view translation; exactly `0` transforms a direction
     * vector without translation. Other values are rejected.
     * @param world_x Input X coordinate in KiCad world-space internal units (IU); it must be finite.
     * @param world_y Input Y coordinate in KiCad world-space internal units (IU); it must be finite.
     * @param screen_x Non-NULL output pointer receiving the transformed X coordinate in canvas screen pixels. It is
     * written only after the transform succeeds.
     * @param screen_y Non-NULL output pointer receiving the transformed Y coordinate in canvas screen pixels. It is
     * written only after the transform succeeds.
     * @return Returns `1` after writing both screen-coordinate outputs. Returns `-1` for NULL or aliased output
     * pointers, `absolute` outside `0`/`1`, non-finite input or transformed coordinates, an unavailable/stale view, or
     * a GUI-thread violation. Output pointers are not written on `-1`; this member does not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_to_screen)(uint64_t editor_frame, int32_t absolute, double world_x, double world_y,
                                 double* screen_x, double* screen_y);
    /**
     * @brief Read the current primary editor's GAL view scale factor.
     * @details Returns the read-only value from KIGFX::VIEW::GetScale(); this is the native GAL zoom scale factor,
     * not a length in pixels or internal units. The getter does not change the view or request a repaint. It is
     * available only while a primary Eeschema or PCB editor frame has a matching live GAL view and canvas; Symbol
     * Editor contexts do not provide this view. Call on the GUI thread while host callbacks are enabled.
     * @param editor_frame Live KUA handle for the primary Eeschema/PCB editor frame that owns the GAL view and canvas.
     * Stale, foreign, closing or non-primary editor handles are rejected.
     * @param scale Required, non-null writable output pointer. Receives the native scale factor only on success; no
     * output is written when validation fails.
     * @return Returns 1 after writing a finite positive scale factor. Returns -1 for a null output pointer, invalid or
     * unavailable editor/view/canvas, a call off the GUI thread or while host callbacks are disabled, or a native
     * scale that is non-finite or non-positive. It never returns 0.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_get_scale)(uint64_t editor_frame, double* scale);
    /**
     * @brief Read the GAL viewport center in world-space internal units (IU).
     * @details Copies the X and Y coordinates returned by KIGFX::VIEW::GetCenter(). This is a read-only snapshot of
     * the center of the current view, not a screen-pixel position; it does not pan, zoom or refresh the canvas. It is
     * available only for a live primary Eeschema/PCB GAL view on the GUI thread while host callbacks are enabled.
     * @param editor_frame Live KUA handle for the primary Eeschema/PCB editor frame that owns the GAL view and canvas.
     * Stale, foreign, closing or non-primary editor handles are rejected.
     * @param center_x Required, non-null writable output pointer for the world-space X coordinate in IU. It must not
     * equal any other output pointer in this call.
     * @param center_y Required, non-null writable output pointer for the world-space Y coordinate in IU. It must be
     * distinct from center_x.
     * @return Returns 1 after writing both finite coordinates. Returns -1 for null or aliased output pointers, an
     * invalid or unavailable editor/view/canvas, a call off the GUI thread or while host callbacks are disabled, or
     * a non-finite native center. Neither output is written on failure; this member never returns 0.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_get_center)(uint64_t editor_frame, double* center_x, double* center_y);
    /**
     * @brief Read the current GAL canvas width and height in screen pixels.
     * @details Copies the integer dimensions returned by KIGFX::VIEW::GetScreenPixelSize(). The values describe the
     * owning canvas viewport in pixels, not world-space IU. Zero is a valid dimension; negative native dimensions are
     * rejected. This is a read-only snapshot and does not resize or refresh the canvas.
     * @param editor_frame Live KUA handle for the primary Eeschema/PCB editor frame whose GAL canvas is queried.
     * Stale, foreign, closing or non-primary editor handles are rejected.
     * @param width Required, non-null writable output pointer for the canvas width in pixels. It must not equal
     * height.
     * @param height Required, non-null writable output pointer for the canvas height in pixels. It must be distinct
     * from width.
     * @return Returns 1 after writing both non-negative dimensions (including zero). Returns -1 for null or aliased
     * output pointers, an invalid or unavailable editor/view/canvas, a call off the GUI thread or while host callbacks
     * are disabled, or a negative native dimension. Neither output is written on failure; this member never returns 0.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_get_screen_pixel_size)(uint64_t editor_frame, int32_t* width, int32_t* height);
    /**
     * @brief Read the current GAL viewport rectangle in world-space internal units (IU).
     * @details Copies the left, top, right and bottom extents returned by KIGFX::VIEW::GetViewport(). The rectangle
     * is a view snapshot, not an item/model bounding box; reading it does not change the camera or request a repaint.
     * It is available only for a live primary Eeschema/PCB GAL view on the GUI thread while host callbacks are enabled.
     * @param editor_frame Live KUA handle for the primary Eeschema/PCB editor frame that owns the GAL view and canvas.
     * Stale, foreign, closing or non-primary editor handles are rejected.
     * @param left Required, non-null writable output pointer for the left world-space X extent in IU. It must be
     * distinct from top, right and bottom.
     * @param top Required, non-null writable output pointer for the top world-space Y extent in IU. It must be
     * distinct from all other output pointers.
     * @param right Required, non-null writable output pointer for the right world-space X extent in IU. It must be
     * distinct from all other output pointers.
     * @param bottom Required, non-null writable output pointer for the bottom world-space Y extent in IU. It must be
     * distinct from all other output pointers.
     * @return Returns 1 after writing all four finite extents when right >= left and bottom >= top. Returns -1 for
     * null or aliased output pointers, an invalid or unavailable editor/view/canvas, a call off the GUI thread or
     * while host callbacks are disabled, non-finite native extents, or reversed bounds. No output is written on
     * failure; this member never returns 0.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_get_viewport)(uint64_t editor_frame, double* left, double* top, double* right, double* bottom);
    /**
     * @brief Request a repaint of the owning primary editor's GAL canvas.
     * @details Resolves the view/canvas pair for the supplied editor frame and calls
     * EDA_DRAW_PANEL_GAL::Refresh(false). The call requests a canvas repaint without asking wxWidgets to erase the
     * background; it does not change view scale/center, layer settings, document contents, selection or undo history.
     * It must run on the GUI thread while host callbacks are enabled and is not available in Symbol Editor contexts.
     * @param editor_frame Live KUA handle for the primary Eeschema/PCB editor frame whose GAL canvas is refreshed.
     * Stale, foreign, closing or non-primary editor handles are rejected.
     * @return Returns 1 after the native refresh request is issued. Returns -1 when the frame/view/canvas is invalid or
     * unavailable, the view/canvas pair no longer matches, the call is off the GUI thread, or host callbacks are
     * disabled. It never returns 0.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_refresh)(uint64_t editor_frame);
    /**
     * @brief Draw a stroked segment with explicit width in IU.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param x1 X coordinate in KiCad world space (IU).
     * @param y1 Y coordinate in KiCad world space (IU).
     * @param x2 X coordinate in KiCad world space (IU).
     * @param y2 Y coordinate in KiCad world space (IU).
     * @param width Stroke width in IU; it must be finite and non-negative.
     * @return Returns `1` after drawing and refreshing; returns `-1` for non-finite coordinates/width, negative width,
     * or an unresolved overlay/canvas. It never returns `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_segment)(uint64_t overlay, double x1, double y1, double x2, double y2, double width);
    /**
     * @brief Draw an arc using degree angles.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param center_x Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param center_y Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param radius Non-negative radius in KiCad world coordinates (IU).
     * @param start_degrees Angle in degrees.
     * @param end_degrees Angle in degrees.
     * @return Returns `1` after drawing and refreshing; returns `-1` for non-finite center/radius/angles, negative
     * radius, or an unresolved overlay/canvas. It never returns `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_arc)(uint64_t overlay, double center_x, double center_y, double radius, double start_degrees,
                           double end_degrees);
    /**
     * @brief Draw a closed polygon from interleaved x,y IU pairs.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param xy_pairs Input array of interleaved world-coordinate x,y pairs; the host consumes the coordinates during
     * this call.
     * @param point_count Number of coordinate pairs in xy_pairs; the operation enforces its documented minimum and
     * maximum.
     * @return Returns `1` after drawing and refreshing; returns `-1` for a null point array, fewer than 3 or more than
     * 4096 points, non-finite coordinates, or an unresolved overlay/canvas. It never returns `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_polygon)(uint64_t overlay, const double* xy_pairs, uint32_t point_count);
    /**
     * @brief Draw an open polyline from interleaved x,y IU pairs.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param xy_pairs Input array of interleaved world-coordinate x,y pairs; the host consumes the coordinates during
     * this call.
     * @param point_count Number of coordinate pairs in xy_pairs; the operation enforces its documented minimum and
     * maximum.
     * @return Returns `1` after drawing and refreshing; returns `-1` for a null point array, fewer than 2 or more than
     * 4096 points, non-finite coordinates, or an unresolved overlay/canvas. It never returns `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_polyline)(uint64_t overlay, const double* xy_pairs, uint32_t point_count);
    /**
     * @brief Draw GAL bitmap text at an IU position.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param utf8_text UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param x Integer X position in KiCad world coordinates (IU).
     * @param y Integer Y position in KiCad world coordinates (IU).
     * @param angle_degrees Angle in degrees.
     * @param glyph_width Positive glyph width in native GAL glyph-size units.
     * @param glyph_height Positive glyph height in native GAL glyph-size units.
     * @return Returns `1` after drawing and refreshing; returns `-1` for null text, text longer than 4096 bytes, a
     * non-finite angle, non-positive glyph dimensions, or an unresolved overlay/canvas. It never returns `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*overlay_bitmap_text)(uint64_t overlay, const char* utf8_text, int32_t x, int32_t y, double angle_degrees,
                                   int32_t glyph_width, int32_t glyph_height);
    /**
     * @brief Set native GAL layer visibility.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param layer Native GAL layer ID consumed by the active editor's `KIGFX::VIEW`; it is passed through unchanged
     * and is not an AUI docking layer index. KiCad ignores IDs unknown to that view.
     * @param visible Boolean flag encoded as exactly `0` (hide this layer) or `1` (show this layer). Other values
     * are rejected.
     * @return Returns `1` after calling the native setter and requesting a canvas refresh, including when KiCad ignores
     * an unknown GAL layer ID. Returns `-1` when `visible` is not `0` or `1`, the frame/view/canvas is unavailable,
     * or the call is outside the permitted GUI-thread/lifecycle window. This member does not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_set_layer_visible)(uint64_t editor_frame, int32_t layer, int32_t visible);
    /**
     * @brief Set a native GAL layer to display-only or normal display.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param layer Native GAL layer ID consumed by the active editor's `KIGFX::VIEW`; it is passed through unchanged
     * and is not an AUI docking layer index. KiCad ignores IDs unknown to that view.
     * @param display_only Boolean flag encoded as exactly `0` (normal layer rendering) or `1` (display this layer
     * only). Other values are rejected.
     * @return Returns `1` after calling the native setter and requesting a canvas refresh, including when KiCad ignores
     * an unknown GAL layer ID. Returns `-1` when `display_only` is not `0` or `1`, the
     * frame/view/canvas is unavailable, or the call is outside the permitted GUI-thread/lifecycle window. This member
     * does not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_set_layer_display_only)(uint64_t editor_frame, int32_t layer, int32_t display_only);
    /**
     * @brief Set a positive finite GAL view scale and refresh.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param scale Positive finite GAL view scale factor; KiCad applies its native supported scale limits.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_set_scale)(uint64_t editor_frame, double scale);
    /**
     * @brief Set the GAL view's world-space center in IU and refresh.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param center_x Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param center_y Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @return Returns `1` when the operation completes; returns `-1` for invalid arguments, stale or unowned handles,
     * an unsupported native object/type, or a call outside the permitted GUI-thread/lifecycle window. This member does
     * not use `0`.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_set_center)(uint64_t editor_frame, double center_x, double center_y);
    /**
     * @brief Fit a world-space bounding rectangle into the active GAL viewport.
     * @details left/top/right/bottom are KiCad world coordinates in internal units (IU). margin_fraction is the
     * fraction of each canvas dimension reserved as empty padding on each side, in the range [0, 0.5). The host
     * computes a uniform native VIEW scale from the canvas pixel size, centers the view on the rectangle and refreshes
     * the canvas. Native VIEW scale limits and drawing-boundary clamping remain in effect; read ui_view_get_viewport()
     * afterwards when the exact visible bounds matter. No native VIEW or canvas pointer crosses the C ABI.
     * @param editor_frame Live primary editor-frame handle for the view to update.
     * @param left Left world-space coordinate in internal units (IU); must be finite and less than right.
     * @param top Top world-space coordinate in internal units (IU); must be finite and less than bottom.
     * @param right Right world-space coordinate in internal units (IU); must be finite and greater than left.
     * @param bottom Bottom world-space coordinate in internal units (IU); must be finite and greater than top.
     * @param margin_fraction Fraction of canvas width and height kept as padding on each side; must be finite and in
     * [0, 0.5).
     * @return Returns 1 after fitting and refreshing the view; returns -1 for non-finite or degenerate bounds,
     * a margin outside [0, 0.5), an unavailable frame/view/canvas, a non-positive canvas size, or a GUI-thread
     * violation. This member does not use 0.
     * @see examples/c/graphics-overlay-view/graphics_overlay_view.c
     */
    int32_t (*ui_view_fit_bounds)(uint64_t editor_frame, double left, double top, double right, double bottom,
                                  double margin_fraction);
    /**
     * @brief Subscribe to native pointer and keyboard events on an editor's GAL canvas.
     * @details The host observes events targeted at the canvas or its native child windows, not the editor's other UI.
     * Callbacks run synchronously before normal event handling. The event contains desktop screen pixels, canvas-client
     * pixels and world-space IU coordinates; its pointer is valid only for the callback. Return exactly 1 to consume
     * an event, or any other value to let KiCad process it normally. Multiple matching subscriptions are notified in
     * token order; any callback returning 1 consumes the event. The subscription ends when explicitly removed or
     * when its editor frame/canvas is destroyed, the editor begins closing, or host shutdown starts.
     * @param editor_frame Live primary Eeschema/PCB editor-frame handle with an available GAL canvas and VIEW.
     * @param callback Callback receiving the copied native event snapshot; must not block the GUI thread.
     * @param user_data Extension-owned context pointer forwarded unchanged to the callback.
     * @return Nonzero subscription token on success; returns 0 for a null callback, invalid/stale/non-primary frame,
     * unavailable canvas/view or a call off the GUI thread.
     * @see examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c
     */
    uint64_t (*ui_canvas_input_subscribe)(uint64_t editor_frame, KUA_UiCanvasInputCallback callback, void* user_data);
    /**
     * @brief Remove a native canvas input subscription.
     * @details Stops future callbacks for this token. Native event handlers are removed from canvas windows that are
     * no longer covered by an active subscription; handlers for windows currently processing destruction are retained
     * until wxWidgets finishes dispatching their destroy event.
     * @param subscription Nonzero token returned by ui_canvas_input_subscribe.
     * @return Returns 1 when the subscription is removed; returns -1 for an unknown/stale token or a call off the
     * GUI thread. This member does not use 0.
     * @see examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c
     */
    int32_t (*ui_canvas_input_unsubscribe)(uint64_t subscription);
    /**
     * @brief Query whether one unique native model item geometrically matches a GAL-world point.
     * @details Uses the current primary editor's native VIEW::Query() broad phase and EDA_ITEM::HitTest() geometry
     * test, deduplicating items rendered on multiple layers. This is deliberately a candidate query, not a guaranteed
     * pixel-visible/topmost hit test: the pinned public VIEW API does not expose per-item HIDDEN state, and
     * same-layer R-tree candidate order is not guaranteed to match draw priority. A returned unique candidate may
     * therefore be hidden by KiCad's private per-item view state. Do not treat this function as authoritative hover,
     * selection or action dispatch. It never returns native pointers and does not change the view, selection,
     * document, active tool or undo history. PCB sheet_path output is empty; Eeschema returns the active sheet path.
     * The function runs synchronously on the owning editor GUI thread.
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param world_x Finite KiCad world-space X coordinate in internal units (IU), rounded to the nearest native IU.
     * @param world_y Finite KiCad world-space Y coordinate in internal units (IU), rounded to the nearest native IU.
     * @param accuracy_iu Non-negative native IU tolerance passed to EDA_ITEM::HitTest(); query bounds are expanded
     * by this amount with overflow checks.
     * @param item_uuid Caller-owned buffer for the unique candidate's KIID string; required only when exactly one
     * candidate is found.
     * @param item_uuid_capacity Capacity of item_uuid in bytes, including the terminating NUL.
     * @param item_class Caller-owned buffer for the unique candidate's native runtime class name.
     * @param item_class_capacity Capacity of item_class in bytes, including the terminating NUL.
     * @param document_uuid Caller-owned buffer for the active root schematic/board UUID.
     * @param document_uuid_capacity Capacity of document_uuid in bytes, including the terminating NUL.
     * @param sheet_path Caller-owned buffer for the active Eeschema sheet-instance path; empty for PCB Editor.
     * @param sheet_path_capacity Capacity of sheet_path in bytes, including the terminating NUL.
     * @param view_layer Receives the first native VIEW layer associated with the unique candidate.
     * @param has_bounds Receives 1 when the item has a valid native bounding box, otherwise 0.
     * @param left Receives the native bounding-box left edge in world-space IU, or zero when has_bounds is 0.
     * @param top Receives the native bounding-box top edge in world-space IU, or zero when has_bounds is 0.
     * @param right Receives the native bounding-box right edge in world-space IU, or zero when has_bounds is 0.
     * @param bottom Receives the native bounding-box bottom edge in world-space IU, or zero when has_bounds is 0.
     * @param candidate_count Receives the number of unique native EDA_ITEM geometries that matched the point.
     * @return Returns 1 and copies identity/layer/bounds when exactly one geometric candidate matches; returns 0 when
     * no candidate matches; returns 2 and writes only candidate_count when multiple candidates match; returns -1 for
     * invalid/non-finite/out-of-range inputs, negative accuracy, invalid handle/thread, output overlap, or insufficient
     * output buffers. On -1, no output is modified.
     * @see examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c
     */
    int32_t (*ui_canvas_query_unique_item_candidate)(
        uint64_t editor_frame, double world_x, double world_y, int32_t accuracy_iu, char* item_uuid,
        uint32_t item_uuid_capacity, char* item_class, uint32_t item_class_capacity, char* document_uuid,
        uint32_t document_uuid_capacity, char* sheet_path, uint32_t sheet_path_capacity, int32_t* view_layer,
        int32_t* has_bounds, double* left, double* top, double* right, double* bottom, uint32_t* candidate_count);
} KUA_GraphicsApi;

/**
 * @brief Root descriptor for the KUA native extension host.
 * @details abi_version selects the complete fixed ABI v1 layout. Capability
 * tables are host-owned, immutable and valid for the loaded process lifetime.
 * A NULL table pointer means that capability is unavailable.
 */
typedef struct KUA_HostApi
{
    /** @brief ABI version supported by this host descriptor. */
    uint32_t abi_version;
    /** @brief UTF-8 identifier for the host proxy build; read-only and host-owned. */
    const char* host_build_tag;
    /** @brief Editor identifier from KUA_EditorKind for the current host/editor context. */
    uint32_t editor_kind;
    /** @brief Core diagnostics capability; required by ABI v1. */
    const KUA_CoreApi* core;
    /** @brief Worker-to-GUI dispatch capability; NULL if unavailable. */
    const KUA_DispatchApi* dispatch;
    /** @brief Editor/document/selection capability; NULL if unavailable. */
    const KUA_EditorApi* editor;
    /** @brief KUA window, control, sizer and notebook capability. */
    const KUA_WindowsApi* windows;
    /** @brief KUA menu and menu-bar capability. */
    const KUA_MenusApi* menus;
    /** @brief wxAUI docking and pane capability. */
    const KUA_DockingApi* docking;
    /** @brief Native PropertyGrid capability. */
    const KUA_PropertiesApi* properties;
    /** @brief GAL graphics, view and canvas-input capability. */
    const KUA_GraphicsApi* graphics;
    /** @brief Typed native preview widget creation and independent viewport control. */
    const KUA_PreviewApi* previews;
} KUA_HostApi;

/**
 * @brief Static descriptor exported by a native KUA extension module.
 * @details Return this descriptor from KUA_GetExtension for a supported ABI. The host validates abi_version and
 * initialize before retaining the module; optional lifecycle callbacks may be NULL.
 */
typedef struct KUA_ExtensionApi
{
    /** @brief ABI version implemented by this extension descriptor; currently set to KUA_EXTENSION_ABI_V1. */
    uint32_t abi_version;
    /** @brief Stable UTF-8 identifier for this extension, used in diagnostics and extension discovery; must remain
     * valid while the module is loaded. */
    const char* extension_id;
    /**
     * @brief Initialize the extension after the host has validated its descriptor.
     * @details Use to verify required host capabilities and create extension-owned state. Called once during module
     * loading; return zero to reject the module. C++ exceptions are caught and treated as rejection.
     * @param host Process-lifetime host function table. The host supplies the complete fixed layout selected by
     * abi_version.
     * @return Nonzero to accept initialization; zero to reject and unload the candidate module.
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    int32_t (*initialize)(const KUA_HostApi* host);
    /**
     * @brief Notify the extension that a primary editor or the native Symbol Editor frame is ready.
     * @details Use to add editor-specific UI, bind native events or initialize per-frame state after the frame's
     * initial UI setup. The Symbol Editor is reported with KUA_EDITOR_SYMBOL_EDITOR and has null canvas/view fields.
     * Called synchronously on the GUI thread; the context pointer is callback-scoped.
     * @param context Borrowed KUA_EditorContext snapshot for the newly created editor frame; do not retain the pointer
     * or native pointers inside it.
     * @return No value. Exceptions are contained and logged by the host.
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    void (*on_editor_window_created)(const KUA_EditorContext* context);
    /**
     * @brief Notify the extension that the active native editor has reset.
     * @details Use to invalidate extension-side caches or rebuild state that depends on the editor document/tools after
     * a reset. Called synchronously on the GUI thread.
     * @param editor_kind Editor identifier from KUA_EditorKind for the editor being reset.
     * @return No value. Exceptions are contained and logged by the host.
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    void (*on_editor_reset)(uint32_t editor_kind);
    /**
     * @brief Release extension-owned state during host shutdown.
     * @details Use to unbind callbacks, release extension resources and stop extension-owned work. Called in reverse
     * initialization order after normal host callbacks have been disabled and overlays destroyed. PropertyGrid unbind
     * remains available on the GUI thread during teardown; other UI operations should not be attempted.
     * @return No value. Exceptions are contained and logged so remaining extensions can shut down.
     * @see examples/c/sizer-layout/sizer_layout.c
     */
    void (*shutdown)(void);
} KUA_ExtensionApi;

/**
 * @brief Function-pointer type for the required KUA_GetExtension module entry point.
 * @details Export a function with this signature from each native extension module; return a static KUA_ExtensionApi
 * descriptor only when requested_abi is supported, otherwise return NULL. The host catches exceptions from this
 * entry point, logs the failure and rejects/unloads the candidate module.
 * @param requested_abi ABI version requested by the host loader.
 * @return Pointer to a static extension descriptor, or NULL for an unsupported ABI.
 * @see examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c
 */
typedef const KUA_ExtensionApi* (*KUA_GetExtensionApi)(uint32_t requested_abi);

/** @brief Export-visibility annotation required on the KUA_GetExtension module entry point. */
#if defined(_WIN32)
#  define KUA_EXTENSION_EXPORT __declspec(dllexport)
#else
#  define KUA_EXTENSION_EXPORT __attribute__((visibility("default")))
#endif

    /**
     * @brief Required native module entry point contract.
     * @details Each extension module exports KUA_GetExtension(requested_abi) with C linkage and KUA_EXTENSION_EXPORT.
     * Return a pointer to a static KUA_ExtensionApi for a supported version, otherwise NULL. Keep all boundary types
     * C-compatible; never pass KiCad/wxWidgets C++ objects by value.
     */
    /*
     * Every extension module exports:
     *
     *   extern "C" KUA_EXTENSION_EXPORT
     *   const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi);
     *
     * ABI structs contain only fixed-width integers, C strings, opaque pointers and
     * C function pointers. Never pass wxWidgets or KiCad C++ objects by value
     * across this boundary.
     */

#ifdef __cplusplus
}
#endif

#endif

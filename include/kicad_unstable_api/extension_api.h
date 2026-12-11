#ifndef KICAD_UNSTABLE_API_EXTENSION_API_H
#define KICAD_UNSTABLE_API_EXTENSION_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Current append-only native extension ABI version supported by this header. */
#define KUA_EXTENSION_ABI_V1 1u

    /** @brief Identifies the editor context that owns an extension callback or native handle. */
    typedef enum KUA_EditorKind
    {
        /** @brief Editor kind is unavailable or not one of the supported primary editors. */
        KUA_EDITOR_UNKNOWN = 0,
        /** @brief Primary Eeschema editor. */
        KUA_EDITOR_SCHEMATIC = 1,
        /** @brief Primary PCB Editor. */
        KUA_EDITOR_PCB = 2
    } KUA_EditorKind;

/* on_editor_window_created is emitted only for the primary schematic or PCB editor frame. */
/**
 * @brief Snapshot of the primary KiCad editor context supplied to extension lifecycle callbacks.
 * @details Use in on_editor_window_created to identify the editor and obtain the borrowed native frame/canvas/view
 * tuple needed by host services. The structure and all native pointers are callback-scoped; copy scalar data and never
 * retain the pointers.
 */
typedef struct KUA_EditorContext
{
    /** @brief Size of this structure in bytes. Set to sizeof(the structure) for input; the host reports the version of
     * the structure it populated for output. */
    uint32_t struct_size;
    /** @brief Editor identifier from KUA_EditorKind for the current callback or host instance. */
    uint32_t editor_kind;
    /** @brief Native KiCad frame class identifier for the primary editor window; treat as an opaque KiCad ID unless
     * using a matching KiCad build. */
    int32_t class_id;
    /** @brief Borrowed native editor-frame pointer; valid only during this callback. Do not retain or dereference it
     * through an unstable KiCad C++ ABI. */
    void* frame;
    /** @brief Borrowed KiCad program object pointer for this callback; treat as opaque and do not retain. */
    void* program;
    /** @brief Borrowed KiCad KIWAY pointer for this callback; treat as opaque and do not retain. */
    void* kiway;
    /* Borrowed, host-owned handles; valid only while the editor frame remains alive. */
    /** @brief Borrowed native GAL canvas pointer for this callback; do not retain it after the editor context callback
     * returns. */
    void* canvas;
    /** @brief Borrowed native GAL view pointer for this callback; do not retain it after the editor context callback
     * returns. */
    void* view;
} KUA_EditorContext;

/**
 * @brief Void callback used for menu commands and work queued with post_to_gui.
 * @details Use when the host must notify extension code without a return decision. The host catches C++ exceptions;
 * callbacks execute on the editor GUI thread.
 * @param user_data Extension-owned context pointer forwarded unchanged to the callback.
 * @return No value.
 */
typedef void (*KUA_GuiCallback)(void* user_data);
/**
 * @brief Receives shown, hidden and destroying notifications for native editor windows.
 * @details Use after ui_window_observe when an extension needs to track editor-created dialogs or child windows.
 * Invoked synchronously on the GUI thread; keep it short and do not retain the callback-scoped handle for DESTROYING.
 * @param window Opaque handle for the window generating the notification.
 * @param event_kind KUA_UiWindowEventKind value describing the lifecycle event.
 * @param user_data Extension-owned context pointer supplied to ui_window_observe.
 * @return No value.
 */
typedef void (*KUA_UiWindowEventCallback)(uint64_t window, uint32_t event_kind,
                                          void* user_data);
/* property_name is UTF-8 data valid only for the duration of this GUI-thread callback. */
/**
 * @brief Receives non-vetoable notification events from a native PropertyGrid.
 * @details Use with ui_property_grid_bind_event to react to selection, value, page, label or column events. Runs
 * synchronously on the GUI thread; property_name is callback-scoped UTF-8.
 * @param grid Opaque handle to the emitting PropertyGrid.
 * @param event_kind KUA_UiPropertyGridEventKind value identifying the event.
 * @param property_name UTF-8 property name valid only for this callback; may be empty when the event has no property.
 * @param user_data Extension-owned context pointer supplied when subscribing.
 * @return No value.
 */
typedef void (*KUA_UiPropertyGridEventCallback)(uint64_t grid, uint32_t event_kind,
                                                const char* property_name, void* user_data);
/*
 * Called synchronously before a user edit is committed. Both strings are
 * callback-scoped UTF-8. Return 1 to accept the pending value; any other
 * return value vetoes the change.
 */
/**
 * @brief Decides whether a pending PropertyGrid edit is accepted.
 * @details Use with ui_property_grid_bind_changing_event to validate user edits before KiCad commits them. Runs
 * synchronously on the GUI thread; both strings are callback-scoped UTF-8. Return exactly 1 to accept; any other value
 * or a thrown exception vetoes the edit.
 * @param grid Opaque handle to the emitting PropertyGrid.
 * @param property_name UTF-8 name of the property being edited.
 * @param proposed_value UTF-8 text representation of the pending value.
 * @param user_data Extension-owned context pointer supplied when subscribing.
 * @return Exactly 1 to accept the edit; all other values veto it.
 */
typedef int32_t (*KUA_UiPropertyGridChangingCallback)(
    uint64_t grid, const char* property_name, const char* proposed_value,
    void* user_data);

/** @brief Notification kinds emitted by the native Properties wxPropertyGrid. */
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
    KUA_UI_WINDOW_CHOICE = 9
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
    KUA_UI_MENU_RADIO = 2
} KUA_UiMenuItemKind;

/** @brief Initial or reported wxAuiManager pane docking directions. */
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

/** @brief Convenience layouts accepted by ui_aui_pane_apply_preset. */
typedef enum KUA_AuiPanePreset
{
    /** @brief Reset the pane to the native default-pane layout. */
    KUA_AUI_PANE_PRESET_DEFAULT = 0,
    /** @brief Configure the pane as a toolbar. */
    KUA_AUI_PANE_PRESET_TOOLBAR = 1,
    /** @brief Configure the pane as the central pane. */
    KUA_AUI_PANE_PRESET_CENTER = 2
} KUA_AuiPanePreset;

/** @brief Bit mask values controlling native wxAuiPaneInfo buttons, borders, movement and docking behavior. */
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
 * @details Use when an extension contributes a dockable panel or toolbar. Set struct_size to
 * sizeof(KUA_AuiPaneOptions); strings are UTF-8 and are consumed during the call.
 */
typedef struct KUA_AuiPaneOptions
{
    /** @brief Size of this structure in bytes. Set to sizeof(the structure) for input; the host reports the version of
     * the structure it populated for output. */
    uint32_t struct_size;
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

/** @brief Relative insertion levels accepted by ui_aui_insert_pane. */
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
 * exposing wxAuiPaneInfo storage. Set struct_size before calling the getter.
 */
typedef struct KUA_AuiPaneState
{
    /** @brief Size of this structure in bytes. Set to sizeof(the structure) for input; the host reports the version of
     * the structure it populated for output. */
    uint32_t struct_size;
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
 * @details Use when restoring or displaying detailed pane configuration. The struct is append-only; initialize
 * struct_size and read appended fields only when the returned size reaches those fields.
 */
typedef struct KUA_AuiPaneDetails
{
    /** @brief Size of this structure in bytes. Set to sizeof(the structure) for input; the host reports the version of
     * the structure it populated for output. */
    uint32_t struct_size;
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
    /* Appended fields; older callers may pass the original prefix struct_size. */
    /** @brief Appended field: 1 when this pane is a toolbar; read only when struct_size includes this field. */
    int32_t is_toolbar;
    /** @brief Appended field: 1 when the pane currently has an icon; read only when struct_size includes this field. */
    int32_t has_icon;
} KUA_AuiPaneDetails;

/*
 * Overlay coordinates are KiCad world coordinates (internal units), not pixels.
 * Handles are host-owned and must only be used on the editor GUI thread.
 */
/**
 * @brief Versioned function table exposing the native capabilities supplied by the KUA host.
 * @details The host passes a process-lifetime pointer to this table during extension initialization. Use it instead of
 * linking against KiCad/KUA C++ symbols. The table is append-only: check abi_version and struct_size before accessing
 * fields added after the version your extension targets.
 */
typedef struct KUA_HostApi
{
    /** @brief KUA extension ABI version supported by this descriptor/table. Compare with KUA_EXTENSION_ABI_V1 before
     * using the table. */
    uint32_t abi_version;
    /** @brief Size of this structure in bytes. Set to sizeof(the structure) for input; the host reports the version of
     * the structure it populated for output. */
    uint32_t struct_size;
    /** @brief UTF-8 identifier for the host proxy build; read-only and host-owned. */
    const char* host_build_tag;
    /** @brief Editor identifier from KUA_EditorKind for the current callback or host instance. */
    uint32_t editor_kind;
    /** @brief Reserved host context pointer. Treat as opaque; do not modify or retain. */
    void* user_data;
    /**
     * @brief Write a diagnostic message to the host log.
     * @details Use when the extension needs to report diagnostic, warning or error information to the host. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param level Host diagnostic severity level.
     * @param message Diagnostic message written to the host log.
     * @return No value.
     */
    void (*log)(int32_t level, const char* message);
    /**
     * @brief Queue a callback for the editor GUI thread; returns 1 when queued and 0 when rejected.
     * @details Use when worker-thread work needs to schedule a short UI operation safely on KiCad's GUI thread. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to the callback; keep the pointed-to state
     * alive until the callback has run and the subscription/binding has been removed.
     * @return Queue a callback for the editor GUI thread; returns 1 when queued and 0 when rejected.
     */
    int32_t (*post_to_gui)(KUA_GuiCallback callback, void* user_data);
    /* Appended ABI v1 capabilities; check struct_size before reading these fields. */
    /**
     * @brief Create an overlay on the supplied frame/canvas/view tuple. The host validates that all three pointers
     * still belong to the same registered editor frame.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param frame Borrowed native editor-frame pointer from the current KUA_EditorContext; it must match canvas and
     * view.
     * @param canvas Borrowed native canvas/view pointer from the current KUA_EditorContext; valid only while its editor
     * frame remains alive.
     * @param view Borrowed native canvas/view pointer from the current KUA_EditorContext; valid only while its editor
     * frame remains alive.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*overlay_create)(void* frame, void* canvas, void* view);
    /**
     * @brief Remove and release an overlay handle.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_destroy)(uint64_t overlay);
    /**
     * @brief Remove all geometry from an overlay without destroying it.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_clear)(uint64_t overlay);
    /**
     * @brief Set stroke/fill RGBA values, line width and enable flags.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param stroke_r RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param stroke_g RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param stroke_b RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param stroke_a RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param fill_r RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param fill_g RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param fill_b RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param fill_a RGBA colour channel in the inclusive range 0.0 to 1.0.
     * @param line_width Non-negative stroke width in KiCad world coordinates (internal units, IU).
     * @param stroke_enabled Boolean value represented as int32_t; zero means false and any nonzero value means true
     * unless this operation documents a stricter convention.
     * @param fill_enabled Boolean value represented as int32_t; zero means false and any nonzero value means true
     * unless this operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_set_style)(uint64_t overlay,
                                 double stroke_r, double stroke_g, double stroke_b, double stroke_a,
                                 double fill_r, double fill_g, double fill_b, double fill_a,
                                 double line_width, int32_t stroke_enabled, int32_t fill_enabled);
    /**
     * @brief Draw a line between two world-coordinate points.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param x1 X coordinate in KiCad world space (IU).
     * @param y1 Y coordinate in KiCad world space (IU).
     * @param x2 X coordinate in KiCad world space (IU).
     * @param y2 Y coordinate in KiCad world space (IU).
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_line)(uint64_t overlay, double x1, double y1, double x2, double y2);
    /**
     * @brief Draw a circle in world coordinates.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param cx X coordinate in KiCad world space (IU).
     * @param cy Y coordinate in KiCad world space (IU).
     * @param radius Non-negative radius in KiCad world coordinates (IU).
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_circle)(uint64_t overlay, double cx, double cy, double radius);
    /**
     * @brief Draw a rectangle from two world-coordinate corners.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param x1 X coordinate in KiCad world space (IU).
     * @param y1 Y coordinate in KiCad world space (IU).
     * @param x2 X coordinate in KiCad world space (IU).
     * @param y2 Y coordinate in KiCad world space (IU).
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_rectangle)(uint64_t overlay, double x1, double y1, double x2, double y2);

    /* Native wxWidgets/KiCad UI bindings. Opaque handles are GUI-thread-only. */
    /* Wraps a borrowed wxWindow owned by one of the registered KiCad editor frames. */
    /**
     * @brief Wrap a borrowed native wxWindow in a frame-scoped opaque handle.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param borrowed_native_window Borrowed native wxWindow pointer owned by a registered editor frame. The host
     * checks frame membership and retains no ownership of the window.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_window_get_handle)(void* borrowed_native_window);
    /**
     * @brief Create a supported child window/control under an existing KUA window handle.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param parent Opaque parent handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param kind Value from the relevant KUA enum (for example KUA_UiWindowKind, KUA_UiMenuItemKind or
     * KUA_UiSizerKind).
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param text UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param style Native wxWidgets style bitmask for the requested control.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_window_create)(uint64_t parent, uint32_t kind, int32_t id,
                                 const char* text, int32_t style);
    /**
     * @brief Request native destruction and invalidate KUA handles for the destroyed window tree.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_destroy)(uint64_t window);
    /**
     * @brief Show or hide the referenced window.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param show Boolean value represented as int32_t; zero means false and any nonzero value means true unless this
     * operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_show)(uint64_t window, int32_t show);
    /**
     * @brief Enumerate current child windows; returns the total count and writes up to capacity handles.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param parent Opaque parent handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param handles Optional output array receiving up to capacity opaque handles; pass NULL to query only the total
     * count where supported.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Total number of matching windows, while up to capacity handles are written; returns -1 for invalid
     * arguments or frame.
     */
    int32_t (*ui_window_get_children)(uint64_t parent, uint64_t* handles, uint32_t capacity);
    /**
     * @brief Copy the native wxWidgets runtime class name into a bounded UTF-8 buffer.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_get_class_name)(uint64_t window, char* buffer, uint32_t capacity);
    /**
     * @brief Set a top-level window title or a child window label.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param text UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_set_text)(uint64_t window, const char* text);
    /**
     * @brief Create a box or flex-grid sizer.
     * @details Use when the extension needs native wxWidgets layout for extension-created controls. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param kind Value from the relevant KUA enum (for example KUA_UiWindowKind, KUA_UiMenuItemKind or
     * KUA_UiSizerKind).
     * @param orientation Orientation value used when creating the sizer (for example horizontal or vertical).
     * @param rows Number of rows/columns used to configure the flex-grid sizer.
     * @param cols Number of rows/columns used to configure the flex-grid sizer.
     * @param vgap Vertical/horizontal gap in pixels between sizer items.
     * @param hgap Vertical/horizontal gap in pixels between sizer items.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_sizer_create)(uint32_t kind, int32_t orientation,
                                int32_t rows, int32_t cols, int32_t vgap, int32_t hgap);
    /**
     * @brief Add a child window or sizer to a parent sizer with proportion, flags and border.
     * @details Use when the extension needs native wxWidgets layout for extension-created controls. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param sizer Opaque sizer handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param child Opaque child handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param proportion Sizer growth proportion used when distributing extra space among child items.
     * @param flags Bitwise combination of KUA flags controlling the requested native resource.
     * @param border Border width in pixels used with the sizer flags.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_sizer_add)(uint64_t sizer, uint64_t child, int32_t proportion,
                            int32_t flags, int32_t border);
    /**
     * @brief Attach a sizer as the window's root sizer.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param sizer Opaque sizer handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_set_sizer)(uint64_t window, uint64_t sizer);
    /**
     * @brief Run native wxWindow layout.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_layout)(uint64_t window);

    /**
     * @brief Append a page window to a native wxNotebook.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param page Opaque page handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param select Boolean value represented as int32_t; zero means false and any nonzero value means true unless this
     * operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_notebook_add_page)(uint64_t notebook, uint64_t page,
                                    const char* label, int32_t select);
    /**
     * @brief Insert a page window at a specific index.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param page Opaque page handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param select Boolean value represented as int32_t; zero means false and any nonzero value means true unless this
     * operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_notebook_insert_page)(uint64_t notebook, uint32_t index, uint64_t page,
                                       const char* label, int32_t select);
    /**
     * @brief Detach a page without destroying its window.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_notebook_remove_page)(uint64_t notebook, uint32_t index);
    /**
     * @brief Return the current page count.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Return the current page count.
     */
    int32_t (*ui_notebook_get_page_count)(uint64_t notebook);
    /**
     * @brief Select a page by index.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_notebook_set_selection)(uint64_t notebook, int32_t index);
    /**
     * @brief Copy a page label into a bounded UTF-8 buffer.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_notebook_get_page_text)(uint64_t notebook, uint32_t index,
                                         char* buffer, uint32_t capacity);

    /**
     * @brief Return the editor's native menu-bar handle.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param frame Opaque frame handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_menu_bar_get)(uint64_t frame);
    /**
     * @brief Create a detached KUA-owned wxMenu.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param frame Opaque frame handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_menu_create)(uint64_t frame);
    /**
     * @brief Append a normal, check or radio menu item.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param kind Value from the relevant KUA enum (for example KUA_UiWindowKind, KUA_UiMenuItemKind or
     * KUA_UiSizerKind).
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_append)(uint64_t menu, int32_t id, const char* label,
                              const char* help, uint32_t kind);
    /**
     * @brief Delete a menu item by command ID; submenu handles are detached back to the caller when supported.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_delete)(uint64_t menu, int32_t id);
    /**
     * @brief Append a detached menu to a menu bar and transfer ownership to the bar.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param title UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_bar_append)(uint64_t menu_bar, uint64_t menu, const char* title);
    /**
     * @brief Detach a menu from a menu bar and return its handle to caller ownership.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_bar_remove)(uint64_t menu_bar, uint32_t index);
    /**
     * @brief Bind a command ID to a callback and return an unbind token.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param frame Opaque frame handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to the callback; keep the pointed-to state
     * alive until the callback has run and the subscription/binding has been removed.
     * @return Nonzero binding token on success; zero when the frame, command binding or callback is invalid.
     */
    uint64_t (*ui_menu_bind)(uint64_t frame, int32_t id,
                             KUA_GuiCallback callback, void* user_data);
    /**
     * @brief Remove a menu command callback binding.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param binding Opaque binding handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_unbind)(uint64_t binding);

    /**
     * @brief Return a borrowed AUI manager handle for the managed window.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_aui_get_manager)(uint64_t window);
    /**
     * @brief Add an existing window as a pane using a size-versioned options struct.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param options Required input KUA_AuiPaneOptions structure; set struct_size to sizeof(KUA_AuiPaneOptions).
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_add_pane)(uint64_t manager, uint64_t window,
                               const KUA_AuiPaneOptions* options);
    /**
     * @brief Detach a pane from the AUI manager.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_detach_pane)(uint64_t manager, uint64_t window);
    /**
     * @brief Apply pending AUI layout changes.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_update)(uint64_t manager);

    /**
     * @brief Return the editor's borrowed native Properties panel handle.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_properties_get_panel)(uint64_t editor_frame);
    /**
     * @brief Return the borrowed wxPropertyGrid handle contained by a Properties panel.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param properties_panel Opaque properties panel handle acquired from the corresponding KUA getter/creator; it
     * must be live and belong to the same editor context as the other handles in this call.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_properties_get_grid)(uint64_t properties_panel);
    /**
     * @brief Append a string property.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_string)(uint64_t grid, const char* label,
                                              const char* name, const char* value);
    /**
     * @brief Append a Boolean property.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_bool)(uint64_t grid, const char* label,
                                            const char* name, int32_t value);
    /**
     * @brief Append an integer property after checking the native long range.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_int)(uint64_t grid, const char* label,
                                           const char* name, int64_t value);
    /**
     * @brief Append a finite floating-point property.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_float)(uint64_t grid, const char* label,
                                             const char* name, double value);
    /**
     * @brief Set a property's string value.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_string)(uint64_t grid, const char* name, const char* value);
    /**
     * @brief Copy the property's displayed value to a bounded UTF-8 buffer.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_string)(uint64_t grid, const char* name,
                                           char* buffer, uint32_t capacity);
    /**
     * @brief Delete a property row; returns 0 when the named property is absent.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_delete)(uint64_t grid, const char* name);

    /* Appended v1 extensions: keep all earlier KUA_HostApi offsets stable. */
    /* Top-level windows owned by this editor and lifecycle notifications for native dialogs. */
    /* Returns the total count; fills up to capacity handles when handles is non-null. */
    /**
     * @brief Enumerate top-level windows associated with an editor frame; returns the total count and writes up to
     * capacity handles.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param handles Optional output array receiving up to capacity opaque handles; pass NULL to query only the total
     * count where supported.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Total number of matching windows, while up to capacity handles are written; returns -1 for invalid
     * arguments or frame.
     */
    int32_t (*ui_window_get_top_level_windows)(uint64_t editor_frame,
                                               uint64_t* handles, uint32_t capacity);
    /* Observe top-level/child windows whose parent chain reaches editor_frame. */
    /**
     * @brief Subscribe to shown/hidden/destroying notifications for windows belonging to one editor frame.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to the callback; keep the pointed-to state
     * alive until the callback has run and the subscription/binding has been removed.
     * @return Nonzero observer token on success; zero when the frame or callback is invalid.
     */
    uint64_t (*ui_window_observe)(uint64_t editor_frame,
                                  KUA_UiWindowEventCallback callback, void* user_data);
    /**
     * @brief Remove a window lifecycle observer token.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param observer Opaque observer handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_unobserve)(uint64_t observer);

    /* Appended native-control and common wxWindow operations; earlier offsets stay fixed. */
    /* Each control operation rejects a stale handle or a handle of the wrong wx class. */
    /* Text getters write UTF-8, NUL-terminated when capacity > 0; success is 1, failure -1. */
    /**
     * @brief Set the wxTextCtrl text value.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param text_ctrl Opaque text ctrl handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_text_ctrl_set_value)(uint64_t text_ctrl, const char* value);
    /**
     * @brief Copy the wxTextCtrl text value to a bounded UTF-8 buffer; returns 1 on success and -1 for an invalid
     * buffer/handle/type.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param text_ctrl Opaque text ctrl handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Copy the wxTextCtrl text value to a bounded UTF-8 buffer; returns 1 on success and -1 for an invalid
     * buffer/handle/type.
     */
    int32_t (*ui_text_ctrl_get_value)(uint64_t text_ctrl, char* buffer, uint32_t capacity);
    /* Checkbox setter treats zero as unchecked and any nonzero value as checked. */
    /* Checkbox getter returns 0/1, or -1 for a stale/wrong-type handle. */
    /**
     * @brief Set the checkbox state; any nonzero value means checked.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param check_box Opaque check box handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param checked Boolean value represented as int32_t; zero means false and any nonzero value means true unless
     * this operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_check_box_set_value)(uint64_t check_box, int32_t checked);
    /**
     * @brief Return 1 when checked, 0 when unchecked, and -1 for an invalid handle/type.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param check_box Opaque check box handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Return 1 when checked, 0 when unchecked, and -1 for an invalid handle/type.
     */
    int32_t (*ui_check_box_get_value)(uint64_t check_box);
    /* Choice append/clear return 1 on success and -1 on failure. */
    /**
     * @brief Append an item to a wxChoice; returns 1 on success and -1 on failure.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param item UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return Append an item to a wxChoice; returns 1 on success and -1 on failure.
     */
    int32_t (*ui_choice_append)(uint64_t choice, const char* item);
    /**
     * @brief Remove all items from a wxChoice.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_choice_clear)(uint64_t choice);
    /**
     * @brief Return the item count, or -1 for an invalid handle/type or count overflow.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     */
    int32_t (*ui_choice_get_count)(uint64_t choice);
    /* Choice selection accepts -1 (wxNOT_FOUND) to clear the current selection. */
    /**
     * @brief Select an item by index; -1 (wxNOT_FOUND) clears the selection.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param selection Zero-based selected item index; -1 clears the selection where supported.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_choice_set_selection)(uint64_t choice, int32_t selection);
    /* Returns selected index; -1 means no selection or an invalid handle/type. */
    /**
     * @brief Return the selected item index; -1 means no selection or invalid handle/type.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return Return the selected item index; -1 means no selection or invalid handle/type.
     */
    int32_t (*ui_choice_get_selection)(uint64_t choice);
    /* Writes UTF-8 and NUL-terminates; no selection produces an empty string. */
    /**
     * @brief Copy the selected item text to a bounded UTF-8 buffer; an empty selection copies an empty string.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param choice Opaque choice handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_choice_get_string_selection)(uint64_t choice,
                                              char* buffer, uint32_t capacity);
    /* Common window operations return 1 for a valid handle, -1 on failure. */
    /**
     * @brief Enable or disable the native wxWindow.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param enabled Boolean value represented as int32_t; zero means false and any nonzero value means true unless
     * this operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_enable)(uint64_t window, int32_t enabled);
    /**
     * @brief Raise the native wxWindow above sibling windows.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_raise)(uint64_t window);
    /**
     * @brief Set native keyboard focus to the wxWindow.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_set_focus)(uint64_t window);
    /**
     * @brief Set the native wxWindow size in pixels; negative dimensions are rejected.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param width Non-negative window width in screen pixels.
     * @param height Non-negative window height in screen pixels.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_set_size)(uint64_t window, int32_t width, int32_t height);
    /**
     * @brief Read the native wxWindow size in pixels into two required output pointers.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param width Required output pointer receiving the resulting width in screen pixels.
     * @param height Required output pointer receiving the resulting height in screen pixels.
     * @return 1 when all required output values are written; -1 for invalid handles, output pointers, thread or
     * non-finite native results.
     */
    int32_t (*ui_window_get_size)(uint64_t window, int32_t* width, int32_t* height);
    /**
     * @brief Move the native wxWindow to the supplied position in its parent's coordinate system.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param x Window X position in the parent window's coordinate system, in pixels.
     * @param y Window Y position in the parent window's coordinate system, in pixels.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_window_set_position)(uint64_t window, int32_t x, int32_t y);
    /**
     * @brief Read the native wxWindow position in its parent's coordinate system into two required output pointers.
     * @details Use when the extension needs to discover, create, inspect or control native editor windows and basic
     * controls. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param x Required output pointer receiving the window's X position in its parent's coordinate system, in pixels.
     * @param y Required output pointer receiving the window's Y position in its parent's coordinate system, in pixels.
     * @return 1 when all required output values are written; -1 for invalid handles, output pointers, thread or
     * non-finite native results.
     */
    int32_t (*ui_window_get_position)(uint64_t window, int32_t* x, int32_t* y);

    /* ui_menu_create returns a KUA-owned detached menu. Append/Insert transfer
       ownership to wxMenuBar; Remove detaches it and transfers ownership back.
       GetMenu returns a borrowed handle unless the menu originated from KUA. */
    /* Call ui_menu_destroy only while the menu is detached. Attached menus are
       owned by wxMenuBar and are never deleted by the extension API. */
    /* Native wxMenuBar and wxMenu composition/state operations. */
    /**
     * @brief Return the number of menus in a menu bar.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     */
    int32_t (*ui_menu_bar_get_menu_count)(uint64_t menu_bar);
    /**
     * @brief Return the menu handle at a menu-bar index.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_menu_bar_get_menu)(uint64_t menu_bar, uint32_t index);
    /**
     * @brief Insert a detached menu into a menu bar and transfer ownership to the bar.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param title UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_bar_insert)(uint64_t menu_bar, uint32_t index,
                                  uint64_t menu, const char* title);
    /**
     * @brief Change a menu title by index.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param title UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_bar_set_label)(uint64_t menu_bar, uint32_t index,
                                     const char* title);
    /**
     * @brief Copy a menu title into a bounded UTF-8 buffer.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_bar_get_label)(uint64_t menu_bar, uint32_t index,
                                     char* buffer, uint32_t capacity);
    /**
     * @brief Return the number of items in a menu.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     */
    int32_t (*ui_menu_get_item_count)(uint64_t menu);
    /**
     * @brief Insert a normal, check or radio item at an index.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param kind Value from the relevant KUA enum (for example KUA_UiWindowKind, KUA_UiMenuItemKind or
     * KUA_UiSizerKind).
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_insert)(uint64_t menu, uint32_t index, int32_t id,
                              const char* label, const char* help, uint32_t kind);
    /**
     * @brief Append a separator.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_append_separator)(uint64_t menu);
    /**
     * @brief Insert a separator at an index.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_insert_separator)(uint64_t menu, uint32_t index);
    /**
     * @brief Enable or disable an item by command ID.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param enabled Boolean value represented as int32_t; zero means false and any nonzero value means true unless
     * this operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_enable)(uint64_t menu, int32_t id, int32_t enabled);
    /**
     * @brief Set the checked state of a checkable item.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param checked Boolean value represented as int32_t; zero means false and any nonzero value means true unless
     * this operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_check)(uint64_t menu, int32_t id, int32_t checked);
    /**
     * @brief Return 1 or 0 for an existing item; -1 for an invalid menu/item.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @return Return 1 or 0 for an existing item; -1 for an invalid menu/item.
     */
    int32_t (*ui_menu_is_enabled)(uint64_t menu, int32_t id);
    /**
     * @brief Return 1 or 0 for a checkable item; -1 otherwise.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @return Return 1 or 0 for a checkable item; -1 otherwise.
     */
    int32_t (*ui_menu_is_checked)(uint64_t menu, int32_t id);
    /**
     * @brief Change an item's label by command ID.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_set_label)(uint64_t menu, int32_t id, const char* label);
    /**
     * @brief Copy an item's label into a bounded UTF-8 buffer.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_get_label)(uint64_t menu, int32_t id,
                                 char* buffer, uint32_t capacity);

    /* Appended wxNotebook page operations. RemovePage preserves the page,
       DeletePage destroys it, and GetPage returns a borrowed window handle. */
    /**
     * @brief Return a borrowed opaque handle for a page window by index.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_notebook_get_page)(uint64_t notebook, uint32_t index);
    /**
     * @brief Return the current page index or wxNOT_FOUND.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return Return the current page index or wxNOT_FOUND.
     */
    int32_t (*ui_notebook_get_selection)(uint64_t notebook);
    /**
     * @brief Change a page label.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param text UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_notebook_set_page_text)(uint64_t notebook, uint32_t index,
                                         const char* text);
    /**
     * @brief Delete a page and destroy its window.
     * @details Use when the extension needs to add, inspect or manage pages in an editor notebook. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param notebook Opaque notebook handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_notebook_delete_page)(uint64_t notebook, uint32_t index);

    /* Native wxAuiManager pane lookup, insertion and perspective persistence. */
    /* GetPane returns a value snapshot; no pointer to wxAuiPaneInfo escapes the host. */
    /**
     * @brief Copy the basic pane state into a size-versioned value struct.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param state Required output KUA_AuiPaneState value snapshot; set struct_size before calling.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_get_pane_state)(uint64_t manager, uint64_t window,
                                     KUA_AuiPaneState* state);
    /**
     * @brief Insert a window relative to another pane at pane/row/dock level.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param insert_location_window Opaque handle to an existing pane window used as the relative docking location; it
     * must belong to the same manager/editor.
     * @param insert_level Insertion mode from KUA_AuiInsertLevel (pane, row or dock).
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_insert_pane)(uint64_t manager, uint64_t window,
                                  uint64_t insert_location_window, uint32_t insert_level);
    /**
     * @brief Show or hide a pane.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param shown Boolean value represented as int32_t; zero means false and any nonzero value means true unless this
     * operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_show)(uint64_t manager, uint64_t window, int32_t shown);
    /* Returns required UTF-8 byte length excluding NUL. Query with buffer=null/capacity=0.
       If buffer is provided, it is always NUL-terminated when capacity > 0; compare the
       returned length with capacity to detect truncation and retry with a larger buffer. */
    /**
     * @brief Return required UTF-8 byte length and copy the serialized manager perspective when a buffer is supplied.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Required UTF-8 byte count excluding the terminating NUL; a supplied buffer receives a NUL-terminated
     * prefix when capacity is nonzero. Returns -1 for invalid arguments or handles.
     */
    int32_t (*ui_aui_save_perspective)(uint64_t manager, char* buffer, uint32_t capacity);
    /**
     * @brief Load a serialized manager perspective and optionally call Update.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param perspective UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param update Boolean value represented as int32_t; zero means false and any nonzero value means true unless this
     * operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_load_perspective)(uint64_t manager,
                                       const char* perspective, int32_t update);

    /* Destroy a KUA-owned detached menu. Attached or borrowed menus are rejected. */
    /**
     * @brief Destroy a KUA-owned detached menu; attached or borrowed menus are rejected.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_destroy)(uint64_t menu);

    /* Enumerate current wxAuiManager panes without exposing its mutable pane array.
       Pane indices reflect the current order and may change after docking mutations.
       Returned pane windows are borrowed handles, invalidated on native window destruction. */
    /**
     * @brief Return the number of panes currently managed by this AUI manager.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     */
    int32_t (*ui_aui_get_pane_count)(uint64_t manager);
    /**
     * @brief Return a borrowed window handle for a pane by current manager index.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_aui_get_pane_window)(uint64_t manager, uint32_t index);
    /* Typed access requires the native wxVariant type created by the matching
       Append operation. Returns 1 on success, 0 on type mismatch, -1 on invalid
       handles, missing properties, or invalid arguments. */
    /**
     * @brief Set a Boolean property; returns 0 if the native property type is not Boolean.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_bool)(uint64_t grid, const char* name, int32_t value);
    /**
     * @brief Read a Boolean property; returns 0 if the native property type is not Boolean.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_bool)(uint64_t grid, const char* name, int32_t* value);
    /**
     * @brief Set an integer property within the native long range; returns 0 on type mismatch.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_int)(uint64_t grid, const char* name, int64_t value);
    /**
     * @brief Read an integer property; returns 0 on type mismatch.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_int)(uint64_t grid, const char* name, int64_t* value);
    /**
     * @brief Set a finite floating-point property; returns 0 on type mismatch.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_float)(uint64_t grid, const char* name, double value);
    /**
     * @brief Read a floating-point property; returns 0 on type mismatch.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_float)(uint64_t grid, const char* name, double* value);
    /**
     * @brief Set a property's display label.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_label)(uint64_t grid, const char* name, const char* label);
    /**
     * @brief Copy a property's display label to a bounded UTF-8 buffer.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_label)(uint64_t grid, const char* name,
                                          char* buffer, uint32_t capacity);
    /**
     * @brief Set a property's help string.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_help)(uint64_t grid, const char* name, const char* help);
    /**
     * @brief Copy a property's help string to a bounded UTF-8 buffer.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_help)(uint64_t grid, const char* name,
                                         char* buffer, uint32_t capacity);
    /* Per-property, typed wxVariant attributes. Getters return 0 when absent or of another type. */
    /**
     * @brief Set a string-valued wxVariant attribute.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_attribute_string)(uint64_t grid, const char* name,
                                                     const char* attribute, const char* value);
    /**
     * @brief Read a string-valued attribute; returns 0 when absent or stored as another type.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_attribute_string)(uint64_t grid, const char* name,
                                                     const char* attribute, char* buffer,
                                                     uint32_t capacity);
    /**
     * @brief Set a Boolean wxVariant attribute.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_attribute_bool)(uint64_t grid, const char* name,
                                                   const char* attribute, int32_t value);
    /**
     * @brief Read a Boolean attribute; returns 0 when absent or stored as another type.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_attribute_bool)(uint64_t grid, const char* name,
                                                   const char* attribute, int32_t* value);
    /**
     * @brief Set an integer wxVariant attribute within the native long range.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_attribute_int)(uint64_t grid, const char* name,
                                                  const char* attribute, int64_t value);
    /**
     * @brief Read an integer attribute; returns 0 when absent or stored as another type.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_attribute_int)(uint64_t grid, const char* name,
                                                  const char* attribute, int64_t* value);
    /**
     * @brief Set a floating-point wxVariant attribute.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_set_attribute_float)(uint64_t grid, const char* name,
                                                     const char* attribute, double value);
    /**
     * @brief Read a floating-point attribute; returns 0 when absent or stored as another type.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_get_attribute_float)(uint64_t grid, const char* name,
                                                     const char* attribute, double* value);
    /**
     * @brief Remove a property attribute.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param attribute Input UTF-8 string consumed during this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_clear_attribute)(uint64_t grid, const char* name,
                                                const char* attribute);

    /* Category creation and typed child append. wxPropertyGrid owns all created properties. */
    /**
     * @brief Append a category row.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_category)(uint64_t grid, const char* label, const char* name);
    /**
     * @brief Append a string property under an existing category.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param category UTF-8 name of an existing PropertyGrid category that will own the new property.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_string_in_category)(uint64_t grid, const char* category,
                                                           const char* label, const char* name,
                                                           const char* value);
    /**
     * @brief Append a Boolean property under an existing category.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param category UTF-8 name of an existing PropertyGrid category that will own the new property.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_bool_in_category)(uint64_t grid, const char* category,
                                                        const char* label, const char* name,
                                                        int32_t value);
    /**
     * @brief Append an integer property under an existing category.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param category UTF-8 name of an existing PropertyGrid category that will own the new property.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_int_in_category)(uint64_t grid, const char* category,
                                                       const char* label, const char* name,
                                                       int64_t value);
    /**
     * @brief Append a floating-point property under an existing category.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param category UTF-8 name of an existing PropertyGrid category that will own the new property.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_append_float_in_category)(uint64_t grid, const char* category,
                                                         const char* label, const char* name,
                                                         double value);
    /* Insert a new typed property immediately before an existing row. The target's
       native parent/category is preserved; wxPropertyGrid owns the inserted row. */
    /**
     * @brief Insert a string property before an existing row, preserving its category/parent.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param before_name UTF-8 name of the existing sibling property before which the new property is inserted.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_insert_string_before)(uint64_t grid, const char* before_name,
                                                     const char* label, const char* name,
                                                     const char* value);
    /**
     * @brief Insert a Boolean property before an existing row, preserving its category/parent.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param before_name UTF-8 name of the existing sibling property before which the new property is inserted.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_insert_bool_before)(uint64_t grid, const char* before_name,
                                                   const char* label, const char* name,
                                                   int32_t value);
    /**
     * @brief Insert an integer property before an existing row, preserving its category/parent.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param before_name UTF-8 name of the existing sibling property before which the new property is inserted.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_insert_int_before)(uint64_t grid, const char* before_name,
                                                  const char* label, const char* name,
                                                  int64_t value);
    /**
     * @brief Insert a floating-point property before an existing row, preserving its category/parent.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param before_name UTF-8 name of the existing sibling property before which the new property is inserted.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @param value UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_insert_float_before)(uint64_t grid, const char* before_name,
                                                    const char* label, const char* name,
                                                    double value);
    /**
     * @brief Return a property's current sibling index.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param name UTF-8 property or resource name used to identify the native item; names are scoped to the parent
     * resource.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     */
    int32_t (*ui_property_grid_get_property_index)(uint64_t grid, const char* name);

    /* Notification-only wxPropertyGrid events. Property names are callback-scoped UTF-8;
       vetoable wxEVT_PG_CHANGING is intentionally not exposed. Bind returns 0 for an
       invalid grid/callback/event. Unbind returns 1 when removed and -1 for a stale token
       or non-GUI thread; unbind remains available on the GUI thread during KIFACE teardown. */
    /**
     * @brief Subscribe to a supported notification-only wxPropertyGrid event.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param event_kind Event identifier from the relevant KUA event-kind enum; unsupported values are rejected.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to the callback; keep the pointed-to state
     * alive until the callback has run and the subscription/binding has been removed.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_property_grid_bind_event)(uint64_t grid, uint32_t event_kind,
                                            KUA_UiPropertyGridEventCallback callback,
                                            void* user_data);
    /**
     * @brief Remove a PropertyGrid event token; this unbind is allowed on the GUI thread during KIFACE teardown.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param binding Opaque binding handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_property_grid_unbind_event)(uint64_t binding);

    /* GAL VIEW coordinates: screen-space pixels <-> KiCad world coordinates (IU).
       editor_frame is the opaque handle returned by ui_window_get_handle for the
       active Eeschema/PCB Editor frame. absolute=1 transforms points; absolute=0
       transforms direction vectors without applying the view-center translation.
       GUI-thread only. Return 1 on success and -1 for invalid handles/arguments. */
    /**
     * @brief Convert screen pixels to world IU; absolute selects point vs vector transform.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param absolute Boolean value represented as int32_t; zero means false and any nonzero value means true unless
     * this operation documents a stricter convention.
     * @param screen_x Screen-space coordinate in canvas pixels, used as input or written as output according to the
     * function.
     * @param screen_y Screen-space coordinate in canvas pixels, used as input or written as output according to the
     * function.
     * @param world_x Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param world_y Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_view_to_world)(uint64_t editor_frame, int32_t absolute,
                                double screen_x, double screen_y,
                                double* world_x, double* world_y);
    /**
     * @brief Convert world IU to screen pixels; absolute selects point vs vector transform.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param absolute Boolean value represented as int32_t; zero means false and any nonzero value means true unless
     * this operation documents a stricter convention.
     * @param world_x Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param world_y Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param screen_x Screen-space coordinate in canvas pixels, used as input or written as output according to the
     * function.
     * @param screen_y Screen-space coordinate in canvas pixels, used as input or written as output according to the
     * function.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_view_to_screen)(uint64_t editor_frame, int32_t absolute,
                                 double world_x, double world_y,
                                 double* screen_x, double* screen_y);

    /* Read-only GAL VIEW state for the registered editor frame. Scale is the
       native VIEW scale factor; center and viewport are KiCad world-space IU;
       pixel dimensions are the rendering viewport size in screen pixels.
       All calls are GUI-thread-only and return 1 on success, -1 on invalid
       handles/arguments or non-finite native results. */
    /**
     * @brief Read native GAL VIEW scale.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param scale Required output pointer receiving the native GAL VIEW scale factor.
     * @return 1 when all required output values are written; -1 for invalid handles, output pointers, thread or
     * non-finite native results.
     */
    int32_t (*ui_view_get_scale)(uint64_t editor_frame, double* scale);
    /**
     * @brief Read native GAL VIEW center in IU.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param center_x Required output pointer receiving this native coordinate or dimension.
     * @param center_y Required output pointer receiving this native coordinate or dimension.
     * @return 1 when all required output values are written; -1 for invalid handles, output pointers, thread or
     * non-finite native results.
     */
    int32_t (*ui_view_get_center)(uint64_t editor_frame, double* center_x,
                                  double* center_y);
    /**
     * @brief Read GAL canvas pixel dimensions.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param width Required output pointer receiving the resulting width in screen pixels.
     * @param height Required output pointer receiving the resulting height in screen pixels.
     * @return 1 when all required output values are written; -1 for invalid handles, output pointers, thread or
     * non-finite native results.
     */
    int32_t (*ui_view_get_screen_pixel_size)(uint64_t editor_frame,
                                             int32_t* width, int32_t* height);
    /**
     * @brief Read current GAL VIEW world-space viewport bounds in IU.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param left Required output pointer receiving this native coordinate or dimension.
     * @param top Required output pointer receiving this native coordinate or dimension.
     * @param right Required output pointer receiving this native coordinate or dimension.
     * @param bottom Required output pointer receiving this native coordinate or dimension.
     * @return 1 when all required output values are written; -1 for invalid handles, output pointers, thread or
     * non-finite native results.
     */
    int32_t (*ui_view_get_viewport)(uint64_t editor_frame, double* left,
                                    double* top, double* right, double* bottom);
    /**
     * @brief Refresh the owning GAL canvas.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_view_refresh)(uint64_t editor_frame);

    /* Additional GAL overlay primitives. Geometry uses world-space IU.
       Polygon/polyline coordinates are interleaved x,y doubles, with 3..4096
       polygon points and 2..4096 polyline points. Arc angles are degrees.
       Bitmap-text positions are integer world coordinates; glyph dimensions use
       native GAL glyph-size units. */
    /**
     * @brief Draw a stroked segment with explicit width in IU.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param x1 X coordinate in KiCad world space (IU).
     * @param y1 Y coordinate in KiCad world space (IU).
     * @param x2 X coordinate in KiCad world space (IU).
     * @param y2 Y coordinate in KiCad world space (IU).
     * @param width Stroke width in IU; it must be finite and non-negative.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_segment)(uint64_t overlay, double x1, double y1,
                               double x2, double y2, double width);
    /**
     * @brief Draw an arc using degree angles.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param center_x Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param center_y Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param radius Non-negative radius in KiCad world coordinates (IU).
     * @param start_degrees Angle in degrees.
     * @param end_degrees Angle in degrees.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_arc)(uint64_t overlay, double center_x, double center_y,
                           double radius, double start_degrees, double end_degrees);
    /**
     * @brief Draw a closed polygon from interleaved x,y IU pairs.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param xy_pairs Input array of interleaved world-coordinate x,y pairs; the host consumes the coordinates during
     * this call.
     * @param point_count Number of coordinate pairs in xy_pairs; the operation enforces its documented minimum and
     * maximum.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_polygon)(uint64_t overlay, const double* xy_pairs,
                               uint32_t point_count);
    /**
     * @brief Draw an open polyline from interleaved x,y IU pairs.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param xy_pairs Input array of interleaved world-coordinate x,y pairs; the host consumes the coordinates during
     * this call.
     * @param point_count Number of coordinate pairs in xy_pairs; the operation enforces its documented minimum and
     * maximum.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_polyline)(uint64_t overlay, const double* xy_pairs,
                                uint32_t point_count);
    /**
     * @brief Draw GAL bitmap text at an IU position.
     * @details Use when the extension needs transient GAL graphics to annotate the active editor canvas. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param overlay Opaque overlay handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param utf8_text UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param x Integer X position in KiCad world coordinates (IU).
     * @param y Integer Y position in KiCad world coordinates (IU).
     * @param angle_degrees Angle in degrees.
     * @param glyph_width Positive glyph width in native GAL glyph-size units.
     * @param glyph_height Positive glyph height in native GAL glyph-size units.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*overlay_bitmap_text)(uint64_t overlay, const char* utf8_text,
                                   int32_t x, int32_t y, double angle_degrees,
                                   int32_t glyph_width, int32_t glyph_height);

    /* Native VIEW layer setters. Layer IDs are native KiCad GAL layer IDs.
       SetLayerVisible/SetLayerDisplayOnly are void native calls; success means
       the valid request was dispatched to the registered editor VIEW. */
    /**
     * @brief Set native GAL layer visibility.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param layer AUI dock layer index.
     * @param visible Boolean value represented as int32_t; zero means false and any nonzero value means true unless
     * this operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_view_set_layer_visible)(uint64_t editor_frame, int32_t layer,
                                         int32_t visible);
    /**
     * @brief Set a native GAL layer to display-only or normal display.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param layer AUI dock layer index.
     * @param display_only Boolean value represented as int32_t; zero means false and any nonzero value means true
     * unless this operation documents a stricter convention.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_view_set_layer_display_only)(uint64_t editor_frame, int32_t layer,
                                              int32_t display_only);

    /* AUI pane configuration. Mutators change wxAuiPaneInfo only; call
       ui_aui_update(manager) to apply the layout. No native pane reference escapes.
       Size pairs accept (-1,-1) for wxDefaultSize or non-negative dimensions.
       Caption getters return required UTF-8 bytes excluding NUL, with the same
       query/copy semantics as ui_aui_save_perspective. */
    /**
     * @brief Copy extended pane sizing, floating geometry and button/flag state.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param details Required output KUA_AuiPaneDetails value snapshot; set struct_size before calling.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_get_details)(uint64_t manager, uint64_t window,
                                       KUA_AuiPaneDetails* details);
    /**
     * @brief Return required UTF-8 byte length and copy a truncated caption when a buffer is supplied.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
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
     */
    int32_t (*ui_aui_pane_get_caption)(uint64_t manager, uint64_t window,
                                       char* buffer, uint32_t capacity);
    /**
     * @brief Set a pane caption.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param caption UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_set_caption)(uint64_t manager, uint64_t window,
                                       const char* caption);
    /**
     * @brief Set best/minimum/maximum size pairs; (-1,-1) means native default size.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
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
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_set_sizes)(uint64_t manager, uint64_t window,
                                     int32_t best_width, int32_t best_height,
                                     int32_t min_width, int32_t min_height,
                                     int32_t max_width, int32_t max_height);
    /**
     * @brief Set floating screen position and size.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param x Floating frame X position in screen pixels.
     * @param y Floating frame Y position in screen pixels.
     * @param width Floating frame width in screen pixels; pass (-1,-1) as the size pair to use wxDefaultSize.
     * @param height Floating frame height in screen pixels; pass (-1,-1) as the size pair to use wxDefaultSize.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_set_floating_geometry)(uint64_t manager, uint64_t window,
                                                 int32_t x, int32_t y,
                                                 int32_t width, int32_t height);
    /* flag_mask selects which flags to change; flag_values selects their new
       state and must be a subset of flag_mask. KUA_AUI_DOCKABLE sets all four
       directional dockability bits; explicit directional bits override it. */
    /**
     * @brief Apply selected pane flags from a mask/value pair.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param flag_mask Bit mask selecting which pane flags are to be changed.
     * @param flag_values New values for the selected flags; every set bit must also be present in flag_mask.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_set_flags)(uint64_t manager, uint64_t window,
                                     uint32_t flag_mask, uint32_t flag_values);

    /* KUA-owned detached menus can be attached as submenus to any menu in the
       same editor. Ownership transfers to the parent menu. ui_menu_delete()
       detaches a KUA submenu and returns ownership to its handle; destroying
       a parent menu invalidates all descendant submenu handles. Nesting is limited to 64 levels. */
    /**
     * @brief Attach a detached submenu to a parent menu and transfer ownership.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param parent_menu Opaque handle to the parent menu in the same editor; submenu ownership transfers to this menu
     * on success.
     * @param submenu Opaque handle to a KUA-owned detached submenu; ownership transfers to parent_menu on success.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_append_submenu)(uint64_t parent_menu, uint64_t submenu,
                                      int32_t id, const char* label, const char* help);
    /**
     * @brief Insert a detached submenu at an index and transfer ownership.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param parent_menu Opaque handle to the parent menu in the same editor; submenu ownership transfers to this menu
     * on success.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param submenu Opaque handle to a KUA-owned detached submenu; ownership transfers to parent_menu on success.
     * @param id Native wxWidgets command/window identifier used to find the menu item or create the control.
     * @param label UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param help UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_menu_insert_submenu)(uint64_t parent_menu, uint32_t index,
                                      uint64_t submenu, int32_t id,
                                      const char* label, const char* help);
    /* Read-only active-document snapshot. Path returns the required UTF-8 byte
       count (excluding NUL); NULL with capacity 0 queries length, and a supplied
       buffer is NUL-terminated when capacity is nonzero, including when truncated. Unsaved documents return an
       empty path. Modified returns 1/0, or -1 for an invalid frame/thread. */
    /**
     * @brief Return required UTF-8 path length and copy a truncated active-document path when a buffer is supplied.
     * @details Use when the extension needs a read-only snapshot of the active editor document or selection. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Required UTF-8 byte count excluding the terminating NUL; a supplied buffer receives a NUL-terminated
     * prefix when capacity is nonzero. Returns -1 for invalid arguments or handles.
     */
    int32_t (*ui_document_get_path)(uint64_t editor_frame, char* buffer, uint32_t capacity);
    /**
     * @brief Return 1 when the active document is modified and 0 when it is clean.
     * @details Use when the extension needs a read-only snapshot of the active editor document or selection. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @return Return 1 when the active document is modified and 0 when it is clean.
     */
    int32_t (*ui_document_is_modified)(uint64_t editor_frame);
    /* Eeschema only: return the unique hierarchy path for the active SCH_SCREEN.
       Shared screens with multiple sheet instances are ambiguous and return -1.
       UTF-8 length/copy semantics match ui_document_get_path(); PCB returns -1. */
    /**
     * @brief Return the unique active schematic sheet-instance path; returns -1 for PCB or ambiguous screen instances.
     * @details Use when the extension needs a read-only snapshot of the active editor document or selection. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param buffer Destination buffer for UTF-8 output. It may be NULL only for APIs whose documented length-query
     * form permits it.
     * @param capacity Destination buffer capacity in bytes, including space for the terminating NUL when the operation
     * writes a C string.
     * @return Return the unique active schematic sheet-instance path; returns -1 for PCB or ambiguous screen instances.
     */
    int32_t (*ui_schematic_get_current_sheet_path)(uint64_t editor_frame, char* buffer,
                                                    uint32_t capacity);
    /* PCB Editor only: counts native BOARD collections. All four output pointers
       must be non-NULL and distinct. Returns 1 on success, -1 otherwise. */
    /**
     * @brief Copy PCB footprint, track-item, drawing and zone counts; Eeschema returns -1.
     * @details Use when the extension needs a read-only snapshot of the active editor document or selection. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param footprint_count Required output pointer for a 64-bit count or handle result.
     * @param track_item_count Required output pointer for a 64-bit count or handle result.
     * @param drawing_count Required output pointer for a 64-bit count or handle result.
     * @param zone_count Required output pointer for a 64-bit count or handle result.
     * @return 1 when all four output counts are written; -1 for Eeschema, invalid pointers, frame or thread.
     */
    int32_t (*ui_board_get_item_counts)(uint64_t editor_frame,
                                        uint64_t* footprint_count,
                                        uint64_t* track_item_count,
                                        uint64_t* drawing_count,
                                        uint64_t* zone_count);
    /* Read the active editor selection as copied value snapshots. Only a primary
       editor-frame window handle is accepted. Buffer capacities include the NUL;
       all buffers must fit before any output is written. PCB sheet_path is empty;
       Eeschema sheet_path is empty when a shared screen has multiple instances. */
    /**
     * @brief Return the active native selection count.
     * @details Use when the extension needs a read-only snapshot of the active editor document or selection. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @return The requested count or zero-based index; -1 when the handle/item is invalid or the result cannot be
     * represented.
     */
    int32_t (*ui_selection_get_count)(uint64_t editor_frame);
    /**
     * @brief Copy the selected item's UUID/class, root document UUID and unambiguous Eeschema sheet path.
     * @details Use when the extension needs a read-only snapshot of the active editor document or selection. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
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
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_selection_get_item_identity)(
        uint64_t editor_frame, uint32_t index,
        char* item_uuid, uint32_t item_uuid_capacity,
        char* item_class, uint32_t item_class_capacity,
        char* document_uuid, uint32_t document_uuid_capacity,
        char* sheet_path, uint32_t sheet_path_capacity);

    /* Change GAL VIEW zoom and world-space center. Scale must be positive and
       finite; KiCad applies its native min/max scale clamp. Center is expressed
       in world-space IU and is clamped by the native VIEW drawing boundary.
       Calls are GUI-thread only, refresh the owning canvas, and return 1 on
       dispatch or -1 for invalid handles/arguments. */
    /**
     * @brief Set a positive finite GAL view scale and refresh.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param scale Positive finite GAL view scale factor; KiCad applies its native supported scale limits.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_view_set_scale)(uint64_t editor_frame, double scale);
    /**
     * @brief Set the GAL view's world-space center in IU and refresh.
     * @details Use when the extension needs to read, transform or adjust the native GAL viewport. The operation runs
     * through the host's native KiCad/wxWidgets binding.
     * @param editor_frame Opaque editor frame handle acquired from the corresponding KUA getter/creator; it must be
     * live and belong to the same editor context as the other handles in this call.
     * @param center_x Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @param center_y Coordinate in KiCad world space, measured in internal units (IU), as input or output according to
     * this function.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_view_set_center)(uint64_t editor_frame, double center_x,
                                  double center_y);

    /* AUI pane-info persistence and maximize/restore operations. Save returns
       required UTF-8 bytes (excluding NUL) and supports NULL/0 length queries.
       Load preserves the live pane window pointer, rejects duplicate names,
       and applies the layout. Maximize/restore calls apply Update(). */
    /**
     * @brief Return required UTF-8 byte length and copy one pane's serialized state.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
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
     */
    int32_t (*ui_aui_save_pane_info)(uint64_t manager, uint64_t window,
                                     char* buffer, uint32_t capacity);
    /**
     * @brief Load serialized state for one pane while preserving its live window pointer.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param serialized_info UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_load_pane_info)(uint64_t manager, uint64_t window,
                                     const char* serialized_info);
    /**
     * @brief Maximize a pane and apply the manager update.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_maximize_pane)(uint64_t manager, uint64_t window);
    /**
     * @brief Restore one pane from its maximized state.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_restore_pane)(uint64_t manager, uint64_t window);
    /**
     * @brief Restore the currently maximized pane.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_restore_maximized_pane)(uint64_t manager);

    /* Apply native wxAuiPaneInfo presets; call ui_aui_update() after mutation. */
    /**
     * @brief Apply a named KUA pane preset.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param preset Preset value from KUA_AuiPanePreset.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_apply_preset)(uint64_t manager, uint64_t window,
                                        uint32_t preset);
    /* Copy an RGBA8 icon (1..256 pixels in each dimension) into native pane
       state. byte_count must equal width*height*4; no caller buffer is retained. */
    /**
     * @brief Copy an RGBA8 icon into native pane state; caller memory is not retained.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @param rgba_pixels Input RGBA8 pixel array containing width * height * 4 bytes; the host copies the pixels and
     * retains no pointer to this memory.
     * @param width Icon width in pixels; the valid range is 1 through 256.
     * @param height Icon height in pixels; the valid range is 1 through 256.
     * @param byte_count Number of readable RGBA8 bytes in rgba_pixels; it must equal width * height * 4.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_set_icon)(uint64_t manager, uint64_t window,
                                    const uint8_t* rgba_pixels, uint32_t width,
                                    uint32_t height, uint32_t byte_count);
    /**
     * @brief Remove a pane icon.
     * @details Use when the extension needs to dock, configure, persist or inspect a native editor pane. The operation
     * runs through the host's native KiCad/wxWidgets binding.
     * @param manager Opaque manager handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param window Opaque window handle acquired from the corresponding KUA getter/creator; it must be live and belong
     * to the same editor context as the other handles in this call.
     * @return 1 on success; 0 when the underlying native operation declines or reports a type mismatch where
     * applicable; -1 for invalid arguments, stale/wrong-type handles or an invalid calling thread. See the function
     * reference for operation-specific cases.
     */
    int32_t (*ui_aui_pane_clear_icon)(uint64_t manager, uint64_t window);

    /* Replace a top-level menu. On success, returns 1 and writes a KUA-owned
       detached handle for the displaced menu; the incoming menu transfers to
       wxMenuBar ownership. The replacement title is applied explicitly. */
    /**
     * @brief Replace a menu at an index and return the displaced menu as a detached KUA-owned handle.
     * @details Use when the extension needs to contribute or update native editor menus and command callbacks. The
     * operation runs through the host's native KiCad/wxWidgets binding.
     * @param menu_bar Opaque menu bar handle acquired from the corresponding KUA getter/creator; it must be live and
     * belong to the same editor context as the other handles in this call.
     * @param index Zero-based index into the current native collection; validity depends on its current item count.
     * @param menu Opaque menu handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param title UTF-8 text consumed during this call; the host does not retain the caller's string buffer.
     * @param replaced_menu Required output pointer receiving the detached handle of the displaced menu on successful
     * replacement.
     * @return Replace a menu at an index and return the displaced menu as a detached KUA-owned handle.
     */
    int32_t (*ui_menu_bar_replace)(uint64_t menu_bar, uint32_t index,
                                  uint64_t menu, const char* title,
                                  uint64_t* replaced_menu);

    /* Append-only vetoable wxEVT_PG_CHANGING subscription. The callback receives
       callback-scoped UTF-8 property/proposed-value strings; return 1 to accept
       or any other value to veto. Use ui_property_grid_unbind_event() for teardown. */
    /**
     * @brief Subscribe to vetoable pre-change events; callback must return exactly 1 to accept.
     * @details Use when the extension needs to inspect or augment KiCad's native Properties panel and typed property
     * grid. The operation runs through the host's native KiCad/wxWidgets binding.
     * @param grid Opaque grid handle acquired from the corresponding KUA getter/creator; it must be live and belong to
     * the same editor context as the other handles in this call.
     * @param callback Extension function pointer invoked by the host for the described event or scheduled operation; it
     * must obey the callback threading and lifetime contract.
     * @param user_data Extension-owned context pointer passed unchanged to the callback; keep the pointed-to state
     * alive until the callback has run and the subscription/binding has been removed.
     * @return Nonzero opaque handle on success; zero when the requested native resource cannot be found, created or
     * wrapped. The handle is editor/owner scoped.
     */
    uint64_t (*ui_property_grid_bind_changing_event)(
        uint64_t grid, KUA_UiPropertyGridChangingCallback callback, void* user_data);
} KUA_HostApi;

/**
 * @brief Static descriptor exported by a native KUA extension module.
 * @details Return this descriptor from KUA_GetExtension for a supported ABI. The host validates abi_version,
 * struct_size and initialize before retaining the module; optional lifecycle callbacks may be NULL.
 */
typedef struct KUA_ExtensionApi
{
    /** @brief ABI version implemented by this extension descriptor; currently set to KUA_EXTENSION_ABI_V1. */
    uint32_t abi_version;
    /** @brief Size of this KUA_ExtensionApi descriptor in bytes; set to sizeof(KUA_ExtensionApi) so the loader can
     * validate the complete descriptor. */
    uint32_t struct_size;
    /** @brief Stable UTF-8 identifier for this extension, used in diagnostics and extension discovery; must remain
     * valid while the module is loaded. */
    const char* extension_id;
    /**
     * @brief Initialize the extension after the host has validated its descriptor.
     * @details Use to verify required host capabilities and create extension-owned state. Called once during module
     * loading; return zero to reject the module. C++ exceptions are caught and treated as rejection.
     * @param host Process-lifetime host function table. Check abi_version and struct_size before accessing
     * optional/appended members.
     * @return Nonzero to accept initialization; zero to reject and unload the candidate module.
     */
    int32_t (*initialize)(const KUA_HostApi* host);
    /**
     * @brief Notify the extension that a primary Eeschema or PCB Editor frame is ready.
     * @details Use to add editor-specific UI, bind native events or initialize per-frame state after the frame's
     * initial menu setup. Called synchronously on the GUI thread; context and its native pointers are callback-scoped.
     * @param context Borrowed KUA_EditorContext snapshot for the newly created editor frame; do not retain the pointer
     * or native pointers inside it.
     * @return No value. Exceptions are contained and logged by the host.
     */
    void (*on_editor_window_created)(const KUA_EditorContext* context);
    /**
     * @brief Notify the extension that the active native editor has reset.
     * @details Use to invalidate extension-side caches or rebuild state that depends on the editor document/tools after
     * a reset. Called synchronously on the GUI thread.
     * @param editor_kind Editor identifier from KUA_EditorKind for the editor being reset.
     * @return No value. Exceptions are contained and logged by the host.
     */
    void (*on_editor_reset)(uint32_t editor_kind);
    /**
     * @brief Release extension-owned state during host shutdown.
     * @details Use to unbind callbacks, release extension resources and stop extension-owned work. Called in reverse
     * initialization order after normal host callbacks have been disabled and overlays destroyed. PropertyGrid unbind
     * remains available on the GUI thread during teardown; other UI operations should not be attempted.
     * @return No value. Exceptions are contained and logged so remaining extensions can shut down.
     */
    void (*shutdown)(void);
} KUA_ExtensionApi;

/**
 * @brief Function-pointer type for the required KUA_GetExtension module entry point.
 * @details Export a function with this signature from each native extension module; return a static KUA_ExtensionApi
 * descriptor only when requested_abi is supported, otherwise return NULL.
 * @param requested_abi ABI version requested by the host loader.
 * @return Pointer to a static extension descriptor, or NULL for an unsupported ABI.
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

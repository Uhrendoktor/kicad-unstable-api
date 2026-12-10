#ifndef KICAD_UNSTABLE_API_EXTENSION_API_H
#define KICAD_UNSTABLE_API_EXTENSION_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KUA_EXTENSION_ABI_V1 1u

typedef enum KUA_EditorKind
{
    KUA_EDITOR_UNKNOWN = 0,
    KUA_EDITOR_SCHEMATIC = 1,
    KUA_EDITOR_PCB = 2
} KUA_EditorKind;

/* on_editor_window_created is emitted only for the primary schematic or PCB editor frame. */
typedef struct KUA_EditorContext
{
    uint32_t struct_size;
    uint32_t editor_kind;
    int32_t class_id;
    void* frame;
    void* program;
    void* kiway;
    /* Borrowed, host-owned handles; valid only while the editor frame remains alive. */
    void* canvas;
    void* view;
} KUA_EditorContext;

typedef void (*KUA_GuiCallback)(void* user_data);
typedef void (*KUA_UiWindowEventCallback)(uint64_t window, uint32_t event_kind,
                                          void* user_data);
/* property_name is UTF-8 data valid only for the duration of this GUI-thread callback. */
typedef void (*KUA_UiPropertyGridEventCallback)(uint64_t grid, uint32_t event_kind,
                                                const char* property_name, void* user_data);
/*
 * Called synchronously before a user edit is committed. Both strings are
 * callback-scoped UTF-8. Return 1 to accept the pending value; any other
 * return value vetoes the change.
 */
typedef int32_t (*KUA_UiPropertyGridChangingCallback)(
    uint64_t grid, const char* property_name, const char* proposed_value,
    void* user_data);

typedef enum KUA_UiPropertyGridEventKind
{
    KUA_UI_PROPERTY_GRID_SELECTED = 1,
    KUA_UI_PROPERTY_GRID_CHANGED = 2,
    KUA_UI_PROPERTY_GRID_HIGHLIGHTED = 3,
    KUA_UI_PROPERTY_GRID_RIGHT_CLICK = 4,
    KUA_UI_PROPERTY_GRID_PAGE_CHANGED = 5,
    KUA_UI_PROPERTY_GRID_ITEM_COLLAPSED = 6,
    KUA_UI_PROPERTY_GRID_ITEM_EXPANDED = 7,
    KUA_UI_PROPERTY_GRID_DOUBLE_CLICK = 8,
    KUA_UI_PROPERTY_GRID_LABEL_EDIT_BEGIN = 9,
    KUA_UI_PROPERTY_GRID_LABEL_EDIT_ENDING = 10,
    KUA_UI_PROPERTY_GRID_COLUMN_BEGIN_DRAG = 11,
    KUA_UI_PROPERTY_GRID_COLUMN_DRAGGING = 12,
    KUA_UI_PROPERTY_GRID_COLUMN_END_DRAG = 13
} KUA_UiPropertyGridEventKind;

typedef enum KUA_UiWindowKind
{
    KUA_UI_WINDOW_PANEL = 1,
    KUA_UI_WINDOW_DIALOG = 2,
    KUA_UI_WINDOW_FRAME = 3,
    KUA_UI_WINDOW_NOTEBOOK = 4,
    KUA_UI_WINDOW_STATIC_TEXT = 5,
    KUA_UI_WINDOW_BUTTON = 6,
    KUA_UI_WINDOW_TEXT_CTRL = 7,
    KUA_UI_WINDOW_CHECK_BOX = 8,
    KUA_UI_WINDOW_CHOICE = 9
} KUA_UiWindowKind;

/*
 * Window notifications are delivered synchronously on the KiCad GUI thread.
 * The handle passed for DESTROYING is valid only during the callback.
 * Observers must return promptly and must not consume or replace wx events.
 */
typedef enum KUA_UiWindowEventKind
{
    KUA_UI_WINDOW_SHOWN = 1,
    KUA_UI_WINDOW_HIDDEN = 2,
    KUA_UI_WINDOW_DESTROYING = 3
} KUA_UiWindowEventKind;

typedef enum KUA_UiSizerKind
{
    KUA_UI_SIZER_BOX = 1,
    KUA_UI_SIZER_FLEX_GRID = 2
} KUA_UiSizerKind;

typedef enum KUA_UiMenuItemKind
{
    KUA_UI_MENU_NORMAL = 0,
    KUA_UI_MENU_CHECK = 1,
    KUA_UI_MENU_RADIO = 2
} KUA_UiMenuItemKind;

typedef enum KUA_AuiDirection
{
    KUA_AUI_LEFT = 0,
    KUA_AUI_RIGHT = 1,
    KUA_AUI_TOP = 2,
    KUA_AUI_BOTTOM = 3,
    KUA_AUI_CENTER = 4,
    KUA_AUI_FLOATING = 5
} KUA_AuiDirection;

typedef enum KUA_AuiPanePreset
{
    KUA_AUI_PANE_PRESET_DEFAULT = 0,
    KUA_AUI_PANE_PRESET_TOOLBAR = 1,
    KUA_AUI_PANE_PRESET_CENTER = 2
} KUA_AuiPanePreset;

enum
{
    KUA_AUI_CLOSE_BUTTON = 1u << 0,
    KUA_AUI_PIN_BUTTON = 1u << 1,
    KUA_AUI_CAPTION_VISIBLE = 1u << 2,
    KUA_AUI_PANE_BORDER = 1u << 3,
    KUA_AUI_MOVABLE = 1u << 4,
    KUA_AUI_RESIZABLE = 1u << 5,
    KUA_AUI_FLOATABLE = 1u << 6,
    KUA_AUI_DOCKABLE = 1u << 7,
    KUA_AUI_MAXIMIZE_BUTTON = 1u << 8,
    KUA_AUI_MINIMIZE_BUTTON = 1u << 9,
    KUA_AUI_GRIPPER = 1u << 10,
    KUA_AUI_GRIPPER_TOP = 1u << 11,
    KUA_AUI_DESTROY_ON_CLOSE = 1u << 12,
    KUA_AUI_DOCK_FIXED = 1u << 13,
    KUA_AUI_TOP_DOCKABLE = 1u << 14,
    KUA_AUI_BOTTOM_DOCKABLE = 1u << 15,
    KUA_AUI_LEFT_DOCKABLE = 1u << 16,
    KUA_AUI_RIGHT_DOCKABLE = 1u << 17
};

typedef struct KUA_AuiPaneOptions
{
    uint32_t struct_size;
    const char* name;
    const char* caption;
    uint32_t direction;
    int32_t layer;
    int32_t row;
    int32_t position;
    int32_t best_width;
    int32_t best_height;
    int32_t min_width;
    int32_t min_height;
    uint32_t flags;
} KUA_AuiPaneOptions;

typedef enum KUA_AuiInsertLevel
{
    KUA_AUI_INSERT_PANE = 0,
    KUA_AUI_INSERT_ROW = 1,
    KUA_AUI_INSERT_DOCK = 2
} KUA_AuiInsertLevel;

/* Value snapshot of a wxAuiPaneInfo. Does not expose a pointer into the manager's
   internal pane array, whose references can be invalidated by docking operations. */
typedef struct KUA_AuiPaneState
{
    uint32_t struct_size;
    int32_t is_ok;
    int32_t is_shown;
    int32_t is_docked;
    int32_t is_floating;
    int32_t is_fixed;
    int32_t is_movable;
    int32_t is_resizable;
    int32_t is_floatable;
    int32_t is_dockable;
    int32_t direction;
    int32_t layer;
    int32_t row;
    int32_t position;
} KUA_AuiPaneState;

/* Extended value snapshot of wxAuiPaneInfo. Size pairs may be (-1,-1), which
   denotes wxDefaultSize. Floating position is in screen pixels. */
typedef struct KUA_AuiPaneDetails
{
    uint32_t struct_size;
    int32_t best_width;
    int32_t best_height;
    int32_t min_width;
    int32_t min_height;
    int32_t max_width;
    int32_t max_height;
    int32_t floating_x;
    int32_t floating_y;
    int32_t floating_width;
    int32_t floating_height;
    int32_t is_maximized;
    int32_t caption_visible;
    int32_t has_gripper;
    int32_t gripper_top;
    int32_t pane_border;
    int32_t close_button;
    int32_t maximize_button;
    int32_t minimize_button;
    int32_t pin_button;
    int32_t destroy_on_close;
    int32_t dock_fixed;
    int32_t top_dockable;
    int32_t bottom_dockable;
    int32_t left_dockable;
    int32_t right_dockable;
    /* Appended fields; older callers may pass the original prefix struct_size. */
    int32_t is_toolbar;
    int32_t has_icon;
} KUA_AuiPaneDetails;

/*
 * Overlay coordinates are KiCad world coordinates (internal units), not pixels.
 * Handles are host-owned and must only be used on the editor GUI thread.
 */
typedef void (*KUA_UiSelectionEventCallback)(uint64_t editor_frame, uint32_t event_kind,
                                             void* user_data);

typedef enum KUA_UiSelectionEventKind
{
    KUA_UI_SELECTION_CHANGED = 1,
    KUA_UI_SELECTION_MODIFIED = 2
} KUA_UiSelectionEventKind;

typedef struct KUA_HostApi
{
    uint32_t abi_version;
    uint32_t struct_size;
    const char* host_build_tag;
    uint32_t editor_kind;
    void* user_data;
    void (*log)(int32_t level, const char* message);
    int32_t (*post_to_gui)(KUA_GuiCallback callback, void* user_data);
    /* Appended ABI v1 capabilities; check struct_size before reading these fields. */
    uint64_t (*overlay_create)(void* frame, void* canvas, void* view);
    int32_t (*overlay_destroy)(uint64_t overlay);
    int32_t (*overlay_clear)(uint64_t overlay);
    int32_t (*overlay_set_style)(uint64_t overlay,
                                 double stroke_r, double stroke_g, double stroke_b, double stroke_a,
                                 double fill_r, double fill_g, double fill_b, double fill_a,
                                 double line_width, int32_t stroke_enabled, int32_t fill_enabled);
    int32_t (*overlay_line)(uint64_t overlay, double x1, double y1, double x2, double y2);
    int32_t (*overlay_circle)(uint64_t overlay, double cx, double cy, double radius);
    int32_t (*overlay_rectangle)(uint64_t overlay, double x1, double y1, double x2, double y2);

    /* Native wxWidgets/KiCad UI bindings. Opaque handles are GUI-thread-only. */
    /* Wraps a borrowed wxWindow owned by one of the registered KiCad editor frames. */
    uint64_t (*ui_window_get_handle)(void* borrowed_native_window);
    uint64_t (*ui_window_create)(uint64_t parent, uint32_t kind, int32_t id,
                                 const char* text, int32_t style);
    int32_t (*ui_window_destroy)(uint64_t window);
    int32_t (*ui_window_show)(uint64_t window, int32_t show);
    int32_t (*ui_window_get_children)(uint64_t parent, uint64_t* handles, uint32_t capacity);
    int32_t (*ui_window_get_class_name)(uint64_t window, char* buffer, uint32_t capacity);
    int32_t (*ui_window_set_text)(uint64_t window, const char* text);
    uint64_t (*ui_sizer_create)(uint32_t kind, int32_t orientation,
                                int32_t rows, int32_t cols, int32_t vgap, int32_t hgap);
    int32_t (*ui_sizer_add)(uint64_t sizer, uint64_t child, int32_t proportion,
                            int32_t flags, int32_t border);
    int32_t (*ui_window_set_sizer)(uint64_t window, uint64_t sizer);
    int32_t (*ui_window_layout)(uint64_t window);

    int32_t (*ui_notebook_add_page)(uint64_t notebook, uint64_t page,
                                    const char* label, int32_t select);
    int32_t (*ui_notebook_insert_page)(uint64_t notebook, uint32_t index, uint64_t page,
                                       const char* label, int32_t select);
    int32_t (*ui_notebook_remove_page)(uint64_t notebook, uint32_t index);
    int32_t (*ui_notebook_get_page_count)(uint64_t notebook);
    int32_t (*ui_notebook_set_selection)(uint64_t notebook, int32_t index);
    int32_t (*ui_notebook_get_page_text)(uint64_t notebook, uint32_t index,
                                         char* buffer, uint32_t capacity);

    uint64_t (*ui_menu_bar_get)(uint64_t frame);
    uint64_t (*ui_menu_create)(uint64_t frame);
    int32_t (*ui_menu_append)(uint64_t menu, int32_t id, const char* label,
                              const char* help, uint32_t kind);
    int32_t (*ui_menu_delete)(uint64_t menu, int32_t id);
    int32_t (*ui_menu_bar_append)(uint64_t menu_bar, uint64_t menu, const char* title);
    int32_t (*ui_menu_bar_remove)(uint64_t menu_bar, uint32_t index);
    uint64_t (*ui_menu_bind)(uint64_t frame, int32_t id,
                             KUA_GuiCallback callback, void* user_data);
    int32_t (*ui_menu_unbind)(uint64_t binding);

    uint64_t (*ui_aui_get_manager)(uint64_t window);
    int32_t (*ui_aui_add_pane)(uint64_t manager, uint64_t window,
                               const KUA_AuiPaneOptions* options);
    int32_t (*ui_aui_detach_pane)(uint64_t manager, uint64_t window);
    int32_t (*ui_aui_update)(uint64_t manager);

    uint64_t (*ui_properties_get_panel)(uint64_t editor_frame);
    uint64_t (*ui_properties_get_grid)(uint64_t properties_panel);
    int32_t (*ui_property_grid_append_string)(uint64_t grid, const char* label,
                                              const char* name, const char* value);
    int32_t (*ui_property_grid_append_bool)(uint64_t grid, const char* label,
                                            const char* name, int32_t value);
    int32_t (*ui_property_grid_append_int)(uint64_t grid, const char* label,
                                           const char* name, int64_t value);
    int32_t (*ui_property_grid_append_float)(uint64_t grid, const char* label,
                                             const char* name, double value);
    int32_t (*ui_property_grid_set_string)(uint64_t grid, const char* name, const char* value);
    int32_t (*ui_property_grid_get_string)(uint64_t grid, const char* name,
                                           char* buffer, uint32_t capacity);
    int32_t (*ui_property_grid_delete)(uint64_t grid, const char* name);

    /* Appended v1 extensions: keep all earlier KUA_HostApi offsets stable. */
    /* Top-level windows owned by this editor and lifecycle notifications for native dialogs. */
    /* Returns the total count; fills up to capacity handles when handles is non-null. */
    int32_t (*ui_window_get_top_level_windows)(uint64_t editor_frame,
                                               uint64_t* handles, uint32_t capacity);
    /* Observe top-level/child windows whose parent chain reaches editor_frame. */
    uint64_t (*ui_window_observe)(uint64_t editor_frame,
                                  KUA_UiWindowEventCallback callback, void* user_data);
    int32_t (*ui_window_unobserve)(uint64_t observer);

    /* Appended native-control and common wxWindow operations; earlier offsets stay fixed. */
    /* Each control operation rejects a stale handle or a handle of the wrong wx class. */
    /* Text getters write UTF-8, NUL-terminated when capacity > 0; success is 1, failure -1. */
    int32_t (*ui_text_ctrl_set_value)(uint64_t text_ctrl, const char* value);
    int32_t (*ui_text_ctrl_get_value)(uint64_t text_ctrl, char* buffer, uint32_t capacity);
    /* Checkbox setter treats zero as unchecked and any nonzero value as checked. */
    /* Checkbox getter returns 0/1, or -1 for a stale/wrong-type handle. */
    int32_t (*ui_check_box_set_value)(uint64_t check_box, int32_t checked);
    int32_t (*ui_check_box_get_value)(uint64_t check_box);
    /* Choice append/clear return 1 on success and -1 on failure. */
    int32_t (*ui_choice_append)(uint64_t choice, const char* item);
    int32_t (*ui_choice_clear)(uint64_t choice);
    int32_t (*ui_choice_get_count)(uint64_t choice);
    /* Choice selection accepts -1 (wxNOT_FOUND) to clear the current selection. */
    int32_t (*ui_choice_set_selection)(uint64_t choice, int32_t selection);
    /* Returns selected index; -1 means no selection or an invalid handle/type. */
    int32_t (*ui_choice_get_selection)(uint64_t choice);
    /* Writes UTF-8 and NUL-terminates; no selection produces an empty string. */
    int32_t (*ui_choice_get_string_selection)(uint64_t choice,
                                              char* buffer, uint32_t capacity);
    /* Common window operations return 1 for a valid handle, -1 on failure. */
    int32_t (*ui_window_enable)(uint64_t window, int32_t enabled);
    int32_t (*ui_window_raise)(uint64_t window);
    int32_t (*ui_window_set_focus)(uint64_t window);
    int32_t (*ui_window_set_size)(uint64_t window, int32_t width, int32_t height);
    int32_t (*ui_window_get_size)(uint64_t window, int32_t* width, int32_t* height);
    int32_t (*ui_window_set_position)(uint64_t window, int32_t x, int32_t y);
    int32_t (*ui_window_get_position)(uint64_t window, int32_t* x, int32_t* y);

    /* ui_menu_create returns a KUA-owned detached menu. Append/Insert transfer
       ownership to wxMenuBar; Remove detaches it and transfers ownership back.
       GetMenu returns a borrowed handle unless the menu originated from KUA. */
    /* Call ui_menu_destroy only while the menu is detached. Attached menus are
       owned by wxMenuBar and are never deleted by the extension API. */
    /* Native wxMenuBar and wxMenu composition/state operations. */
    int32_t (*ui_menu_bar_get_menu_count)(uint64_t menu_bar);
    uint64_t (*ui_menu_bar_get_menu)(uint64_t menu_bar, uint32_t index);
    int32_t (*ui_menu_bar_insert)(uint64_t menu_bar, uint32_t index,
                                  uint64_t menu, const char* title);
    int32_t (*ui_menu_bar_set_label)(uint64_t menu_bar, uint32_t index,
                                     const char* title);
    int32_t (*ui_menu_bar_get_label)(uint64_t menu_bar, uint32_t index,
                                     char* buffer, uint32_t capacity);
    int32_t (*ui_menu_get_item_count)(uint64_t menu);
    int32_t (*ui_menu_insert)(uint64_t menu, uint32_t index, int32_t id,
                              const char* label, const char* help, uint32_t kind);
    int32_t (*ui_menu_append_separator)(uint64_t menu);
    int32_t (*ui_menu_insert_separator)(uint64_t menu, uint32_t index);
    int32_t (*ui_menu_enable)(uint64_t menu, int32_t id, int32_t enabled);
    int32_t (*ui_menu_check)(uint64_t menu, int32_t id, int32_t checked);
    int32_t (*ui_menu_is_enabled)(uint64_t menu, int32_t id);
    int32_t (*ui_menu_is_checked)(uint64_t menu, int32_t id);
    int32_t (*ui_menu_set_label)(uint64_t menu, int32_t id, const char* label);
    int32_t (*ui_menu_get_label)(uint64_t menu, int32_t id,
                                 char* buffer, uint32_t capacity);

    /* Appended wxNotebook page operations. RemovePage preserves the page,
       DeletePage destroys it, and GetPage returns a borrowed window handle. */
    uint64_t (*ui_notebook_get_page)(uint64_t notebook, uint32_t index);
    int32_t (*ui_notebook_get_selection)(uint64_t notebook);
    int32_t (*ui_notebook_set_page_text)(uint64_t notebook, uint32_t index,
                                         const char* text);
    int32_t (*ui_notebook_delete_page)(uint64_t notebook, uint32_t index);

    /* Native wxAuiManager pane lookup, insertion and perspective persistence. */
    /* GetPane returns a value snapshot; no pointer to wxAuiPaneInfo escapes the host. */
    int32_t (*ui_aui_get_pane_state)(uint64_t manager, uint64_t window,
                                     KUA_AuiPaneState* state);
    int32_t (*ui_aui_insert_pane)(uint64_t manager, uint64_t window,
                                  uint64_t insert_location_window, uint32_t insert_level);
    int32_t (*ui_aui_pane_show)(uint64_t manager, uint64_t window, int32_t shown);
    /* Returns required UTF-8 byte length excluding NUL. Query with buffer=null/capacity=0.
       If buffer is provided, it is always NUL-terminated when capacity > 0; compare the
       returned length with capacity to detect truncation and retry with a larger buffer. */
    int32_t (*ui_aui_save_perspective)(uint64_t manager, char* buffer, uint32_t capacity);
    int32_t (*ui_aui_load_perspective)(uint64_t manager,
                                       const char* perspective, int32_t update);

    /* Destroy a KUA-owned detached menu. Attached or borrowed menus are rejected. */
    int32_t (*ui_menu_destroy)(uint64_t menu);

    /* Enumerate current wxAuiManager panes without exposing its mutable pane array.
       Pane indices reflect the current order and may change after docking mutations.
       Returned pane windows are borrowed handles, invalidated on native window destruction. */
    int32_t (*ui_aui_get_pane_count)(uint64_t manager);
    uint64_t (*ui_aui_get_pane_window)(uint64_t manager, uint32_t index);
    /* Typed access requires the native wxVariant type created by the matching
       Append operation. Returns 1 on success, 0 on type mismatch, -1 on invalid
       handles, missing properties, or invalid arguments. */
    int32_t (*ui_property_grid_set_bool)(uint64_t grid, const char* name, int32_t value);
    int32_t (*ui_property_grid_get_bool)(uint64_t grid, const char* name, int32_t* value);
    int32_t (*ui_property_grid_set_int)(uint64_t grid, const char* name, int64_t value);
    int32_t (*ui_property_grid_get_int)(uint64_t grid, const char* name, int64_t* value);
    int32_t (*ui_property_grid_set_float)(uint64_t grid, const char* name, double value);
    int32_t (*ui_property_grid_get_float)(uint64_t grid, const char* name, double* value);
    int32_t (*ui_property_grid_set_label)(uint64_t grid, const char* name, const char* label);
    int32_t (*ui_property_grid_get_label)(uint64_t grid, const char* name,
                                          char* buffer, uint32_t capacity);
    int32_t (*ui_property_grid_set_help)(uint64_t grid, const char* name, const char* help);
    int32_t (*ui_property_grid_get_help)(uint64_t grid, const char* name,
                                         char* buffer, uint32_t capacity);
    /* Per-property, typed wxVariant attributes. Getters return 0 when absent or of another type. */
    int32_t (*ui_property_grid_set_attribute_string)(uint64_t grid, const char* name,
                                                     const char* attribute, const char* value);
    int32_t (*ui_property_grid_get_attribute_string)(uint64_t grid, const char* name,
                                                     const char* attribute, char* buffer,
                                                     uint32_t capacity);
    int32_t (*ui_property_grid_set_attribute_bool)(uint64_t grid, const char* name,
                                                   const char* attribute, int32_t value);
    int32_t (*ui_property_grid_get_attribute_bool)(uint64_t grid, const char* name,
                                                   const char* attribute, int32_t* value);
    int32_t (*ui_property_grid_set_attribute_int)(uint64_t grid, const char* name,
                                                  const char* attribute, int64_t value);
    int32_t (*ui_property_grid_get_attribute_int)(uint64_t grid, const char* name,
                                                  const char* attribute, int64_t* value);
    int32_t (*ui_property_grid_set_attribute_float)(uint64_t grid, const char* name,
                                                     const char* attribute, double value);
    int32_t (*ui_property_grid_get_attribute_float)(uint64_t grid, const char* name,
                                                     const char* attribute, double* value);
    int32_t (*ui_property_grid_clear_attribute)(uint64_t grid, const char* name,
                                                const char* attribute);

    /* Category creation and typed child append. wxPropertyGrid owns all created properties. */
    int32_t (*ui_property_grid_append_category)(uint64_t grid, const char* label, const char* name);
    int32_t (*ui_property_grid_append_string_in_category)(uint64_t grid, const char* category,
                                                           const char* label, const char* name,
                                                           const char* value);
    int32_t (*ui_property_grid_append_bool_in_category)(uint64_t grid, const char* category,
                                                        const char* label, const char* name,
                                                        int32_t value);
    int32_t (*ui_property_grid_append_int_in_category)(uint64_t grid, const char* category,
                                                       const char* label, const char* name,
                                                       int64_t value);
    int32_t (*ui_property_grid_append_float_in_category)(uint64_t grid, const char* category,
                                                         const char* label, const char* name,
                                                         double value);
    /* Insert a new typed property immediately before an existing row. The target's
       native parent/category is preserved; wxPropertyGrid owns the inserted row. */
    int32_t (*ui_property_grid_insert_string_before)(uint64_t grid, const char* before_name,
                                                     const char* label, const char* name,
                                                     const char* value);
    int32_t (*ui_property_grid_insert_bool_before)(uint64_t grid, const char* before_name,
                                                   const char* label, const char* name,
                                                   int32_t value);
    int32_t (*ui_property_grid_insert_int_before)(uint64_t grid, const char* before_name,
                                                  const char* label, const char* name,
                                                  int64_t value);
    int32_t (*ui_property_grid_insert_float_before)(uint64_t grid, const char* before_name,
                                                    const char* label, const char* name,
                                                    double value);
    int32_t (*ui_property_grid_get_property_index)(uint64_t grid, const char* name);

    /* Notification-only wxPropertyGrid events. Property names are callback-scoped UTF-8;
       vetoable wxEVT_PG_CHANGING is intentionally not exposed. Bind returns 0 for an
       invalid grid/callback/event. Unbind returns 1 when removed and -1 for a stale token
       or non-GUI thread; unbind remains available on the GUI thread during KIFACE teardown. */
    uint64_t (*ui_property_grid_bind_event)(uint64_t grid, uint32_t event_kind,
                                            KUA_UiPropertyGridEventCallback callback,
                                            void* user_data);
    int32_t (*ui_property_grid_unbind_event)(uint64_t binding);

    /* GAL VIEW coordinates: screen-space pixels <-> KiCad world coordinates (IU).
       editor_frame is the opaque handle returned by ui_window_get_handle for the
       active Eeschema/PCB Editor frame. absolute=1 transforms points; absolute=0
       transforms direction vectors without applying the view-center translation.
       GUI-thread only. Return 1 on success and -1 for invalid handles/arguments. */
    int32_t (*ui_view_to_world)(uint64_t editor_frame, int32_t absolute,
                                double screen_x, double screen_y,
                                double* world_x, double* world_y);
    int32_t (*ui_view_to_screen)(uint64_t editor_frame, int32_t absolute,
                                 double world_x, double world_y,
                                 double* screen_x, double* screen_y);

    /* Read-only GAL VIEW state for the registered editor frame. Scale is the
       native VIEW scale factor; center and viewport are KiCad world-space IU;
       pixel dimensions are the rendering viewport size in screen pixels.
       All calls are GUI-thread-only and return 1 on success, -1 on invalid
       handles/arguments or non-finite native results. */
    int32_t (*ui_view_get_scale)(uint64_t editor_frame, double* scale);
    int32_t (*ui_view_get_center)(uint64_t editor_frame, double* center_x,
                                  double* center_y);
    int32_t (*ui_view_get_screen_pixel_size)(uint64_t editor_frame,
                                             int32_t* width, int32_t* height);
    int32_t (*ui_view_get_viewport)(uint64_t editor_frame, double* left,
                                    double* top, double* right, double* bottom);
    int32_t (*ui_view_refresh)(uint64_t editor_frame);

    /* Additional GAL overlay primitives. Geometry uses world-space IU.
       Polygon/polyline coordinates are interleaved x,y doubles, with 3..4096
       polygon points and 2..4096 polyline points. Arc angles are degrees.
       Bitmap-text positions are integer world coordinates; glyph dimensions use
       native GAL glyph-size units. */
    int32_t (*overlay_segment)(uint64_t overlay, double x1, double y1,
                               double x2, double y2, double width);
    int32_t (*overlay_arc)(uint64_t overlay, double center_x, double center_y,
                           double radius, double start_degrees, double end_degrees);
    int32_t (*overlay_polygon)(uint64_t overlay, const double* xy_pairs,
                               uint32_t point_count);
    int32_t (*overlay_polyline)(uint64_t overlay, const double* xy_pairs,
                                uint32_t point_count);
    int32_t (*overlay_bitmap_text)(uint64_t overlay, const char* utf8_text,
                                   int32_t x, int32_t y, double angle_degrees,
                                   int32_t glyph_width, int32_t glyph_height);

    /* Native VIEW layer setters. Layer IDs are native KiCad GAL layer IDs.
       SetLayerVisible/SetLayerDisplayOnly are void native calls; success means
       the valid request was dispatched to the registered editor VIEW. */
    int32_t (*ui_view_set_layer_visible)(uint64_t editor_frame, int32_t layer,
                                         int32_t visible);
    int32_t (*ui_view_set_layer_display_only)(uint64_t editor_frame, int32_t layer,
                                              int32_t display_only);

    /* AUI pane configuration. Mutators change wxAuiPaneInfo only; call
       ui_aui_update(manager) to apply the layout. No native pane reference escapes.
       Size pairs accept (-1,-1) for wxDefaultSize or non-negative dimensions.
       Caption getters return required UTF-8 bytes excluding NUL, with the same
       query/copy semantics as ui_aui_save_perspective. */
    int32_t (*ui_aui_pane_get_details)(uint64_t manager, uint64_t window,
                                       KUA_AuiPaneDetails* details);
    int32_t (*ui_aui_pane_get_caption)(uint64_t manager, uint64_t window,
                                       char* buffer, uint32_t capacity);
    int32_t (*ui_aui_pane_set_caption)(uint64_t manager, uint64_t window,
                                       const char* caption);
    int32_t (*ui_aui_pane_set_sizes)(uint64_t manager, uint64_t window,
                                     int32_t best_width, int32_t best_height,
                                     int32_t min_width, int32_t min_height,
                                     int32_t max_width, int32_t max_height);
    int32_t (*ui_aui_pane_set_floating_geometry)(uint64_t manager, uint64_t window,
                                                 int32_t x, int32_t y,
                                                 int32_t width, int32_t height);
    /* flag_mask selects which flags to change; flag_values selects their new
       state and must be a subset of flag_mask. KUA_AUI_DOCKABLE sets all four
       directional dockability bits; explicit directional bits override it. */
    int32_t (*ui_aui_pane_set_flags)(uint64_t manager, uint64_t window,
                                     uint32_t flag_mask, uint32_t flag_values);

    /* KUA-owned detached menus can be attached as submenus to any menu in the
       same editor. Ownership transfers to the parent menu. ui_menu_delete()
       detaches a KUA submenu and returns ownership to its handle; destroying
       a parent menu invalidates all descendant submenu handles. Nesting is limited to 64 levels. */
    int32_t (*ui_menu_append_submenu)(uint64_t parent_menu, uint64_t submenu,
                                      int32_t id, const char* label, const char* help);
    int32_t (*ui_menu_insert_submenu)(uint64_t parent_menu, uint32_t index,
                                      uint64_t submenu, int32_t id,
                                      const char* label, const char* help);
    /* Read-only active-document snapshot. Path returns the required UTF-8 byte
       count (excluding NUL); NULL with capacity 0 queries length, and a supplied
       buffer is NUL-terminated when capacity is nonzero, including when truncated. Unsaved documents return an
       empty path. Modified returns 1/0, or -1 for an invalid frame/thread. */
    int32_t (*ui_document_get_path)(uint64_t editor_frame, char* buffer, uint32_t capacity);
    int32_t (*ui_document_is_modified)(uint64_t editor_frame);
    /* Eeschema only: return the unique hierarchy path for the active SCH_SCREEN.
       Shared screens with multiple sheet instances are ambiguous and return -1.
       UTF-8 length/copy semantics match ui_document_get_path(); PCB returns -1. */
    int32_t (*ui_schematic_get_current_sheet_path)(uint64_t editor_frame, char* buffer,
                                                    uint32_t capacity);
    /* PCB Editor only: counts native BOARD collections. All four output pointers
       must be non-NULL and distinct. Returns 1 on success, -1 otherwise. */
    int32_t (*ui_board_get_item_counts)(uint64_t editor_frame,
                                        uint64_t* footprint_count,
                                        uint64_t* track_item_count,
                                        uint64_t* drawing_count,
                                        uint64_t* zone_count);
    /* Read the active editor selection as copied value snapshots. Only a primary
       editor-frame window handle is accepted. Buffer capacities include the NUL;
       all buffers must fit before any output is written. PCB sheet_path is empty;
       Eeschema sheet_path is empty when a shared screen has multiple instances. */
    int32_t (*ui_selection_get_count)(uint64_t editor_frame);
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
    int32_t (*ui_view_set_scale)(uint64_t editor_frame, double scale);
    int32_t (*ui_view_set_center)(uint64_t editor_frame, double center_x,
                                  double center_y);

    /* AUI pane-info persistence and maximize/restore operations. Save returns
       required UTF-8 bytes (excluding NUL) and supports NULL/0 length queries.
       Load preserves the live pane window pointer, rejects duplicate names,
       and applies the layout. Maximize/restore calls apply Update(). */
    int32_t (*ui_aui_save_pane_info)(uint64_t manager, uint64_t window,
                                     char* buffer, uint32_t capacity);
    int32_t (*ui_aui_load_pane_info)(uint64_t manager, uint64_t window,
                                     const char* serialized_info);
    int32_t (*ui_aui_maximize_pane)(uint64_t manager, uint64_t window);
    int32_t (*ui_aui_restore_pane)(uint64_t manager, uint64_t window);
    int32_t (*ui_aui_restore_maximized_pane)(uint64_t manager);

    /* Apply native wxAuiPaneInfo presets; call ui_aui_update() after mutation. */
    int32_t (*ui_aui_pane_apply_preset)(uint64_t manager, uint64_t window,
                                        uint32_t preset);
    /* Copy an RGBA8 icon (1..256 pixels in each dimension) into native pane
       state. byte_count must equal width*height*4; no caller buffer is retained. */
    int32_t (*ui_aui_pane_set_icon)(uint64_t manager, uint64_t window,
                                    const uint8_t* rgba_pixels, uint32_t width,
                                    uint32_t height, uint32_t byte_count);
    int32_t (*ui_aui_pane_clear_icon)(uint64_t manager, uint64_t window);

    /* Replace a top-level menu. On success, returns 1 and writes a KUA-owned
       detached handle for the displaced menu; the incoming menu transfers to
       wxMenuBar ownership. The replacement title is applied explicitly. */
    int32_t (*ui_menu_bar_replace)(uint64_t menu_bar, uint32_t index,
                                  uint64_t menu, const char* title,
                                  uint64_t* replaced_menu);

    /* Append-only vetoable wxEVT_PG_CHANGING subscription. The callback receives
       callback-scoped UTF-8 property/proposed-value strings; return 1 to accept
       or any other value to veto. Use ui_property_grid_unbind_event() for teardown. */
    uint64_t (*ui_property_grid_bind_changing_event)(
        uint64_t grid, KUA_UiPropertyGridChangingCallback callback, void* user_data);

    /* Append-only, passive observer of native TOOL_MANAGER selection messages.
       Callback is synchronous on the GUI thread and may query selection snapshots. */
    uint64_t (*ui_selection_observe)(uint64_t editor_frame,
                                    KUA_UiSelectionEventCallback callback,
                                    void* user_data);
    int32_t (*ui_selection_unobserve)(uint64_t observer);
} KUA_HostApi;

typedef struct KUA_ExtensionApi
{
    uint32_t abi_version;
    uint32_t struct_size;
    const char* extension_id;
    int32_t (*initialize)(const KUA_HostApi* host);
    void (*on_editor_window_created)(const KUA_EditorContext* context);
    void (*on_editor_reset)(uint32_t editor_kind);
    void (*shutdown)(void);
} KUA_ExtensionApi;

typedef const KUA_ExtensionApi* (*KUA_GetExtensionApi)(uint32_t requested_abi);

#if defined(_WIN32)
#  define KUA_EXTENSION_EXPORT __declspec(dllexport)
#else
#  define KUA_EXTENSION_EXPORT __attribute__((visibility("default")))
#endif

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

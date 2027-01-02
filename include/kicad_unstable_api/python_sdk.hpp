#ifndef KUA_EMBEDDED_PYTHON_SDK_HPP
#define KUA_EMBEDDED_PYTHON_SDK_HPP

/**
 * @file python_sdk.hpp
 * @brief C++14-compatible, documented façade used to generate the KUA Python SDK.
 *
 * The public declarations in this header are the single source of truth for
 * Python-visible types, methods, argument names, and docstrings. Litgen
 * generates the pybind11 registrations and Python stubs from this header.
 *
 * The wrappers retain only the process-lifetime KUA host function table and
 * copied opaque handles. They never expose native KiCad or wxWidgets pointers.
 * The underlying C ABI remains authoritative for GUI-thread checks, handle
 * validity and each operation's exact integer return semantics.
 */

#include <kicad_unstable_api/extension_api.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include <stdexcept>
#include <thread>
#include <string>
#include <utility>

namespace kua
{
namespace embedded_python
{
class plugin_runtime;
struct editor_session;
struct native_editor;
} // namespace embedded_python
namespace python_sdk
{

/** @brief The recognized editor kinds exposed by the Python SDK. */
enum class EditorKind : std::uint32_t
{
    Unknown = KUA_EDITOR_UNKNOWN,           /**< No recognized editor context. */
    Schematic = KUA_EDITOR_SCHEMATIC,       /**< Eeschema editor. */
    PCB = KUA_EDITOR_PCB,                   /**< Pcbnew editor. */
    SymbolEditor = KUA_EDITOR_SYMBOL_EDITOR /**< Symbol editor. */
};

/**
 * @brief A typed view of an opaque editor-scoped KUA window token.
 *
 * Python cannot construct a WindowHandle from an arbitrary integer. The token
 * is not a native pointer and each host operation validates its owner/liveness.
 */
class WindowHandle final
{
  public:
    WindowHandle(const WindowHandle&) = default;

    /** @brief Return the opaque numeric token; this is never a native pointer. */
    std::uint64_t value() const noexcept;

    /** @brief True when the token is nonzero; this does not prove that it is live. */
    bool is_nonzero() const noexcept;

  private:
    explicit WindowHandle(std::uint64_t value = 0) noexcept;
    friend class EditorContext;
    friend struct WindowCreateResult;
    friend class WindowClient;

    std::uint64_t m_value;
};

/**
 * @brief A copied identity snapshot for one selected native editor item.
 *
 * The value contains no native item pointer or live document reference. UUIDs
 * and sheet path are copied UTF-8 strings and become stale when the underlying
 * document/editor context changes.
 */
struct SelectionItem final
{
    /** @brief Stable item UUID copied from the native selection. */
    std::string uuid;

    /** @brief Native runtime item class name, such as SCH_SYMBOL or PCB_TRACK. */
    std::string item_class;

    /** @brief UUID of the root document containing the item. */
    std::string document_uuid;

    /** @brief Eeschema hierarchy sheet path; empty for PCB items. */
    std::string sheet_path;
};

/**
 * @brief Result of reading one item from the current native selection snapshot.
 *
 * When status is 1, has_item is true and item contains the copied identity.
 * Otherwise status preserves the native C ABI result and has_item is false.
 */
struct SelectionItemResult final
{
    /** @brief Exact C ABI result: 1 on success, -1 when unavailable. */
    std::int32_t status;

    /** @brief True only when item contains a valid copied selection identity. */
    bool has_item;

    /** @brief Copied item value; meaningful only when has_item is true. */
    SelectionItem item;
};

/**
 * @brief Move-only handle for one Python selection-change callback.
 *
 * Listener identity is scoped to one editor session and one plugin interpreter.
 * The native observer is owned by the editor's KUA runtime session. This
 * Python-visible handle identifies only this listener; it exposes no native
 * observer token, pointer or user data. The callback receives a fresh list of
 * copied SelectionItem values on the owning editor's GUI thread and inside
 * this plugin's own CPython subinterpreter.
 *
 * Reset is idempotent and can be called from any thread while the owning
 * plugin interpreter is active. It removes this listener without calling
 * KiCad from the caller's thread. A callback already in progress may finish;
 * Editor reset or plugin unload revokes all listeners before the interpreter
 * is destroyed.
 */
class SelectionSubscription final
{
  public:
    ~SelectionSubscription() noexcept;

    /** @brief Remove this callback; return true when it is inactive afterward. */
    bool reset() noexcept;

    /** @brief Return whether this callback is still registered with its editor session. */
    bool active() const noexcept;

  private:
    SelectionSubscription(const std::weak_ptr<embedded_python::editor_session>& lifetime,
                          std::uint64_t subscription) noexcept;
    SelectionSubscription(const SelectionSubscription&) = delete;
    SelectionSubscription& operator=(const SelectionSubscription&) = delete;
    friend class EditorContext;

    std::weak_ptr<embedded_python::editor_session> m_lifetime;
    std::uint64_t m_subscription{};
};

/** @brief An owned schematic symbol snapshot. No IPC client or visible Properties grid is needed. */
struct SchematicSymbol
{
    /** @brief Root schematic filename, including when a child sheet is active. */
    std::string root_file;
    /** @brief Library nickname. */
    std::string library;
    /** @brief Library item name independent of the displayed Value. */
    std::string name;
    /** @brief Reference designator for the active sheet instance. */
    std::string reference;
    /** @brief Ordered pairs of custom field names and raw, unexpanded text values. */
    std::vector<std::pair<std::string, std::string>> fields;
};

/** @brief A rectangle in native world internal units (IU). */
struct Bounds final
{
    /** @brief Left x coordinate. */
    double left;
    /** @brief Top y coordinate. */
    double top;
    /** @brief Right x coordinate. */
    double right;
    /** @brief Bottom y coordinate. */
    double bottom;
};

/**
 * @brief An opaque editor-scoped token for one native GAL overlay.
 *
 * The handle is not a GAL, VIEW or canvas pointer and does not own the native
 * overlay. Explicitly destroy it on the owning editor's GUI thread before
 * editor reset or plugin unload.
 */
class OverlayHandle final
{
  public:
    OverlayHandle(const OverlayHandle&) = default;
    std::uint64_t value() const noexcept;
    bool is_nonzero() const noexcept;

  private:
    explicit OverlayHandle(std::uint64_t value = 0) noexcept;
    friend class EditorContext;
    std::uint64_t m_value;
};

/** @brief A copied point in KiCad world-space internal units (IU). */
struct GraphicsPoint final
{
    GraphicsPoint(double x_value = 0.0, double y_value = 0.0) : x(x_value), y(y_value) {}
    double x{};
    double y{};
};

/** @brief A copied normalized RGBA color used for GAL overlay styling. */
struct GraphicsColor final
{
    GraphicsColor(double red_value = 0.0, double green_value = 0.0, double blue_value = 0.0, double alpha_value = 1.0)
        : red(red_value), green(green_value), blue(blue_value), alpha(alpha_value)
    {}
    double red{};
    double green{};
    double blue{};
    double alpha{1.0};
};

/** @brief Native PCB collection sizes. */
struct BoardCounts final
{
    /** @brief Footprint count. */
    std::uint64_t footprints;
    /** @brief Track items including vias. */
    std::uint64_t track_items;
    /** @brief Board drawing count. */
    std::uint64_t drawings;
    /** @brief Board zone count. */
    std::uint64_t zones;
};

/** @brief Native canvas event kinds delivered to an optional on_canvas_input(event) hook. */
enum class CanvasEventKind : std::uint32_t
{
    PointerEnter = KUA_UI_CANVAS_POINTER_ENTER,
    PointerLeave = KUA_UI_CANVAS_POINTER_LEAVE,
    PointerMove = KUA_UI_CANVAS_POINTER_MOVE,
    LeftDown = KUA_UI_CANVAS_LEFT_DOWN,
    LeftUp = KUA_UI_CANVAS_LEFT_UP,
    LeftDoubleClick = KUA_UI_CANVAS_LEFT_DOUBLE_CLICK,
    MiddleDown = KUA_UI_CANVAS_MIDDLE_DOWN,
    MiddleUp = KUA_UI_CANVAS_MIDDLE_UP,
    MiddleDoubleClick = KUA_UI_CANVAS_MIDDLE_DOUBLE_CLICK,
    RightDown = KUA_UI_CANVAS_RIGHT_DOWN,
    RightUp = KUA_UI_CANVAS_RIGHT_UP,
    RightDoubleClick = KUA_UI_CANVAS_RIGHT_DOUBLE_CLICK,
    Wheel = KUA_UI_CANVAS_WHEEL,
    KeyDown = KUA_UI_CANVAS_KEY_DOWN,
    KeyUp = KUA_UI_CANVAS_KEY_UP,
    KeyChar = KUA_UI_CANVAS_KEY_CHAR,
    KeyCharHook = KUA_UI_CANVAS_KEY_CHAR_HOOK,
};

/** @brief Owned input snapshot. Return True from on_canvas_input only to consume that event. */
struct CanvasEvent final
{
    /** @brief KUA_UiCanvasInputEventKind value identifying the native event. */
    CanvasEventKind event_kind;
    /** @brief Bitwise OR of KUA_UiCanvasInputModifier values active for the event. */
    std::uint32_t modifiers;
    /** @brief Bitwise OR of KUA_UiCanvasInputButton values currently down for a mouse event. */
    std::uint32_t buttons;
    /** @brief Desktop screen X coordinate in pixels. */
    std::int32_t screen_x;
    /** @brief Desktop screen Y coordinate in pixels. */
    std::int32_t screen_y;
    /** @brief X coordinate in pixels relative to the owning GAL canvas client area. */
    std::int32_t canvas_x;
    /** @brief Y coordinate in pixels relative to the owning GAL canvas client area. */
    std::int32_t canvas_y;
    /** @brief KiCad world-space X coordinate in internal units (IU). */
    double world_x;
    /** @brief KiCad world-space Y coordinate in internal units (IU). */
    double world_y;
    /** @brief Native wheel rotation for KUA_UI_CANVAS_WHEEL; otherwise zero. */
    std::int32_t wheel_rotation;
    /** @brief Native wheel delta for KUA_UI_CANVAS_WHEEL; otherwise zero. */
    std::int32_t wheel_delta;
    /** @brief wxWidgets key code for a keyboard event; otherwise zero. */
    std::int32_t key_code;
};

/** @brief A geometric query. Only a count of one provides an item, layer and optional bounds. */
struct Candidate final
{
    /** @brief Number of distinct geometric hits. Multiple hits never select a winner. */
    std::uint32_t count;
    /** @brief Copied item for a unique hit only. */
    SelectionItem item;
    /** @brief Native GAL view layer for a unique hit. */
    std::int32_t view_layer;
    /** @brief True only if a unique hit reported usable world bounds. */
    bool has_bounds;
    /** @brief World rectangle in IU when has_bounds is true. */
    Bounds bounds;
};

/**
 * @brief A copied editor lifecycle snapshot whose window token remains owner-scoped.
 *
 * Instances are created by the native runtime and published into one plugin's
 * subinterpreter. The snapshot contains no live KiCad or wxWidgets object.
 * Use kua.current_editor on the GUI thread. Operations raise RuntimeError
 * when the host rejects a request, a capability is missing or the context
 * has been replaced. Copied items and geometry remain ordinary values.
 */
class EditorContext final
{
  public:
    EditorContext(const EditorContext&) = default;

    /** @brief Return the recognized editor kind, mapping future values to Unknown. */
    EditorKind kind() const noexcept;

    /** @brief Preserve the raw enum value for forward-compatible diagnostics. */
    std::uint32_t raw_kind() const noexcept;

    /** @brief Return the copied opaque editor-window token. */
    WindowHandle window() const noexcept;

    /**
     * @brief Subscribe to copied selection snapshots in this editor.
     *
     * @param callback Callable receiving a fresh vector of SelectionItem values.
     * @return A move-only handle that removes only this listener when reset or
     * destroyed. Multiple listeners share one native observer per plugin/editor.
     * @details Registration is restricted to the owning editor GUI thread.
     * Delivery runs on that same GUI thread after the runtime activates this
     * plugin's own CPython subinterpreter. Each callback receives copied UUID,
     * item-class, root-document and sheet-path strings; no KiCad object or
     * selection index is retained. Any callback exceptions are logged and do not
     * prevent other listeners from running. Call SelectionSubscription.reset()
     * from any thread to stop future delivery; a callback already in progress
     * may complete. Editor reset and plugin unload revoke every listener before
     * the subinterpreter is destroyed.
     * @throws RuntimeError If the editor context is stale, registration is
     * attempted off the GUI thread, or native selection observation is unavailable.
     */
    std::unique_ptr<SelectionSubscription>
    subscribe_selection(std::function<void(std::vector<SelectionItem>)> callback) const;

    /**
     * @brief Defer a no-argument Python callable to this editor's GUI thread.
     *
     * @return True only when the host returns KUA_STATUS_OK and accepts the
     * GUI dispatch request. All operation-specific error statuses return false;
     * acceptance does not guarantee execution before editor reset or shutdown.
     * @details May be called concurrently from worker threads. Posts are
     * serialized per editor and delivered in FIFO order. Reset/shutdown revoke
     * the session and discard callbacks that have not started. Callback
     * exceptions are contained and reported to the host log.
     */
    bool post_to_gui(std::function<void()> callback) const;

    /** @brief Copy the active file path. Empty for an unsaved document. */
    std::string path() const;

    /** @brief Return the current unsaved flag. Host errors raise RuntimeError. */
    bool modified() const;

    /** @brief Read the root UUID, including when nothing is selected. */
    std::string document_uuid() const;

    /** @brief Return the displayed sheet instance path, or an empty string on PCB. */
    std::string sheet_path() const;

    /** @brief List all loaded schematic instance paths without switching sheets. */
    std::vector<std::string> sheet_paths() const;

    /** @brief Copy all selected identities. A failed read raises instead of returning a partial list. */
    std::vector<SelectionItem> selection() const;

    /**
     * @brief Read the current unsaved values of a placed symbol on the GUI thread.
     * @param item An occurrence from this editor's active sheet.
     * @return Copied symbol metadata and custom fields.
     * @throws RuntimeError For stale, missing, unsupported or foreign items.
     */
    SchematicSymbol symbol(const SelectionItem& item) const;

    /**
     * @brief Resolve a native document item by its KiCad UUID.
     *
     * @param uuid Item KIID in the canonical UUID string form.
     * @param sheet_path Full schematic sheet-instance path, as returned by
     * sheet_paths(). Leave empty to resolve in the currently displayed sheet.
     * PCB items use an empty sheet path.
     * @return A copied identity containing the UUID, runtime class, root
     * document UUID and resolved sheet path. It contains no native pointer.
     * @details A nonempty path can address any resolvable instance in the
     * currently open schematic. This is a document query only: it does not
     * navigate Eeschema or change the current selection. Re-resolve the UUID
     * after document edits rather than treating the snapshot as a live handle.
     * @throws KeyError If the UUID is not present in the requested scope.
     * @throws RuntimeError If the document scope, editor context or host query
     * is invalid or unavailable.
     */
    SelectionItem item(const std::string& uuid, const std::string& sheet_path = "") const;

    /**
     * @brief Copy an item's axis-aligned world-space bounding rectangle.
     *
     * @param item Copied item identity returned by selection() or item().
     * @return Bounds in KiCad internal units (IU), with left, top, right and
     * bottom edges. The values describe the current native item geometry.
     * @details The returned rectangle is an ordinary value, not a live native
     * object or a persistent geometry handle.
     * @throws KeyError If the UUID no longer resolves in the item's document
     * and sheet scope.
     * @throws ValueError If the item exists but KiCad has no initialized bounds.
     * @throws RuntimeError If the editor context or document scope is invalid.
     */
    Bounds bounds(const SelectionItem& item) const;

    /**
     * @brief Select or deselect one item in the active editor scope.
     *
     * @param item Copied item identity. For Eeschema, its sheet path must be
     * the currently displayed sheet instance; for PCB, it must identify the
     * active board and have an empty sheet path.
     * @param selected True to select the item; false to deselect it.
     * @return True only when the native selection membership and item's
     * selected flag both match the requested state. False when the UUID is
     * absent or KiCad cannot confirm that state.
     * @details Uses the editor's native selection and GAL presentation flags,
     * then refreshes the canvas. It never switches to another schematic sheet.
     * @throws RuntimeError If the document/sheet scope, editor context or
     * native selection operation is invalid.
     */
    bool set_selected(const SelectionItem& item, bool selected = true) const;

    /**
     * @brief Clear the current native selection.
     *
     * @details Removes all selected items from the currently displayed
     * schematic sheet or active PCB board using KiCad's native selection
     * presentation rules, then refreshes the canvas. This does not navigate
     * to another sheet or modify the document items.
     * @throws RuntimeError If the editor context or native selection is unavailable.
     */
    void clear_selection() const;

    /**
     * @brief Frame one or more items by fitting their combined bounds in the GAL view.
     *
     * @param items Between 1 and 256 copied item identities. All items must
     * belong to the same current document and, in Eeschema, the currently
     * displayed sheet instance. PCB items must belong to the active board.
     * @param margin Per-side fraction of each canvas dimension reserved as
     * empty padding, in [0, 0.5). The default 0.1 reserves 10% on every side.
     * @return True when KiCad applies the view fit; false when an item is
     * missing or has no usable bounding rectangle.
     * @details Fits the union of the unique items' axis-aligned bounds and
     * refreshes the canvas. This is a view operation only: it does not select
     * items, change the document, or switch the active schematic sheet. The
     * view is not changed until every requested item has valid geometry.
     * @throws ValueError If items is empty, contains more than 256 entries,
     * or margin is not finite and in [0, 0.5).
     * @throws RuntimeError If an item belongs to another active scope or the
     * editor/view operation is unavailable.
     */
    bool focus(const std::vector<SelectionItem>& items, double margin = 0.1) const;

    /** @brief Open or activate the Symbol Editor without loading a symbol. */
    WindowHandle open_symbol_editor() const;

    /** @brief Count board footprints, track items, drawings and zones independently of selection. */
    BoardCounts board_counts() const;

    /** @brief Return the GAL viewport in world IU. */
    Bounds viewport() const;

    /** @brief Return the GAL center in world IU, suitable for initial placement. */
    std::pair<double, double> view_center() const;

    /** @brief Move the view center to a point in world IU. */
    void set_view_center(double x, double y) const;

    /** @brief Read the positive native scale factor. */
    double view_scale() const;

    /** @brief Request a positive native scale factor. Native limits still apply. */
    void set_view_scale(double scale) const;

    /**
     * @brief Convert GAL canvas pixel coordinates to KiCad world coordinates.
     *
     * @param x X coordinate in GAL canvas screen pixels.
     * @param y Y coordinate in GAL canvas screen pixels.
     * @param absolute True to transform a point with the view origin;
     * false to transform a displacement without applying the origin offset.
     * @return Pair of world X/Y coordinates in KiCad internal units (IU);
     * when absolute is false, the result is a world-space delta.
     * @details Coordinates are relative to the editor's GAL view, not desktop
     * screen coordinates.
     * @throws RuntimeError If the current editor view is unavailable or rejects
     * the conversion.
     */
    std::pair<double, double> to_world(double x, double y, bool absolute = true) const;

    /**
     * @brief Convert KiCad world coordinates to GAL canvas pixel coordinates.
     *
     * @param x World X coordinate in KiCad internal units (IU).
     * @param y World Y coordinate in KiCad internal units (IU).
     * @param absolute True to transform a point with the view origin;
     * false to transform a displacement without applying the origin offset.
     * @return Pair of X/Y coordinates in GAL canvas screen pixels; when
     * absolute is false, the result is a screen-space delta.
     * @details The returned coordinates are relative to the editor's GAL view,
     * not desktop screen coordinates.
     * @throws RuntimeError If the current editor view is unavailable or rejects
     * the conversion.
     */
    std::pair<double, double> to_screen(double x, double y, bool absolute = true) const;

    /**
     * @brief Fit a world-space rectangle in the GAL viewport.
     *
     * @param bounds World-space rectangle expressed in KiCad internal units (IU).
     * It must have finite coordinates and positive width and height.
     * @param margin Per-side fraction of each canvas dimension reserved as
     * empty padding, in [0, 0.5). The default 0.1 reserves 10% on every side.
     * @details Sets the view center and scale, then refreshes the canvas.
     * KiCad's native minimum/maximum zoom and drawing-boundary clamping still
     * apply. The operation changes view state only; it does not change selection
     * or document content.
     * @throws RuntimeError If the bounds or margin are invalid or the current
     * editor view is unavailable.
     */
    void fit_bounds(const Bounds& bounds, double margin = 0.1) const;

    /**
     * @brief Create an explicitly managed GAL overlay for this editor.
     * @return An opaque token bound to this live editor's primary GAL view.
     * @details All overlay operations are GUI-thread-only. Destroy the token
     * before editor reset; the token does not retain the canvas or extend its lifetime.
     */
    OverlayHandle create_overlay() const;

    /** @brief Remove all geometry from a live overlay without destroying its token. */
    void clear_overlay(OverlayHandle overlay) const;

    /** @brief Destroy a live overlay token and release its native resources. */
    void destroy_overlay(OverlayHandle overlay) const;

    /**
     * @brief Set normalized stroke/fill colors and drawing flags for an overlay.
     * @param overlay Live overlay token created by create_overlay().
     * @param stroke Normalized RGBA stroke color; each channel must be in [0,1].
     * @param fill Normalized RGBA fill color; each channel must be in [0,1].
     * @param line_width Non-negative stroke width in world IU.
     * @param stroke_enabled Enable outline drawing.
     * @param fill_enabled Enable filled geometry.
     * @throws RuntimeError If input values or the native operation are rejected.
     */
    void set_overlay_style(OverlayHandle overlay, GraphicsColor stroke, GraphicsColor fill, double line_width,
                           bool stroke_enabled = true, bool fill_enabled = false) const;

    /** @brief Draw a line between two world-space points in IU. */
    void draw_line(OverlayHandle overlay, GraphicsPoint start, GraphicsPoint end) const;
    /** @brief Draw a circle with a non-negative radius in world IU. */
    void draw_circle(OverlayHandle overlay, GraphicsPoint center, double radius) const;
    /** @brief Draw a rectangle from two world-space corner points in IU. */
    void draw_rectangle(OverlayHandle overlay, GraphicsPoint first, GraphicsPoint second) const;
    /** @brief Draw a segment with an explicit non-negative width in world IU. */
    void draw_segment(OverlayHandle overlay, GraphicsPoint start, GraphicsPoint end, double width) const;
    /** @brief Draw an arc; angles are in degrees and radius is in world IU. */
    void draw_arc(OverlayHandle overlay, GraphicsPoint center, double radius, double start_degrees,
                  double end_degrees) const;
    /** @brief Draw a closed polygon from 3–4096 world-space points. */
    void draw_polygon(OverlayHandle overlay, const std::vector<GraphicsPoint>& points) const;
    /** @brief Draw an open polyline from 2–4096 world-space points. */
    void draw_polyline(OverlayHandle overlay, const std::vector<GraphicsPoint>& points) const;
    /**
     * @brief Draw UTF-8 GAL bitmap text at an integer world-space IU position.
     * @param overlay Live overlay token created by create_overlay().
     * @param text UTF-8 text of at most 4096 bytes; embedded NUL is rejected.
     * @param x Integer X coordinate in world IU.
     * @param y Integer Y coordinate in world IU.
     * @param angle_degrees Finite rotation angle in degrees.
     * @param glyph_width Positive native GAL glyph width.
     * @param glyph_height Positive native GAL glyph height.
     */
    void draw_bitmap_text(OverlayHandle overlay, const std::string& text, std::int32_t x, std::int32_t y,
                          double angle_degrees, std::int32_t glyph_width, std::int32_t glyph_height) const;

    /**
     * @brief Query geometric item candidates at a GAL world-space point.
     *
     * @param x World-space X coordinate in KiCad internal units (IU).
     * @param y World-space Y coordinate in KiCad internal units (IU).
     * @param accuracy Non-negative hit-test tolerance in IU around the query
     * point. The default 0 requests an exact-point geometric hit test.
     * @return Candidate with count 0 for no hit, count 1 for one distinct
     * item, or count greater than 1 for an ambiguous overlap. The copied item identity,
     * view layer and optional bounds are populated only when count is 1.
     * @details The query uses native geometric hit testing and deduplicates an
     * item returned on multiple GAL layers. It does not mutate selection or
     * view state. A unique geometric candidate is not proof that the item is
     * visible, and the result does not identify the painter-order/topmost item;
     * callers must not use it as authoritative visible-item picking. Re-query
     * before acting because the returned identity and bounds are snapshots.
     * @throws RuntimeError If coordinates/tolerance are invalid or the native
     * editor/view query is unavailable.
     */
    Candidate candidate(double x, double y, std::int32_t accuracy = 0) const;

    /** @brief List the editor's managed AUI pane windows in native order. */
    std::vector<WindowHandle> panes() const;

    /** @brief Return a managed pane's full UTF-8 caption. */
    std::string pane_caption(WindowHandle pane) const;

    /** @brief Show or hide a managed pane and update the docking layout. */
    void show_pane(WindowHandle pane, bool visible = true) const;

    /**
     * @brief Save the current native AUI layout as an owned UTF-8 perspective string.
     * @return Serialized manager perspective; the returned string owns its data.
     * @details The serialized perspective is limited to 1 MiB to bound native allocation.
     * @throws RuntimeError If the native AUI manager is unavailable or serialization fails.
     */
    std::string save_perspective() const;

    /**
     * @brief Restore a previously saved native AUI layout.
     * @param perspective Serialized UTF-8 manager perspective; consumed synchronously and not retained.
     * @param update True to apply the layout immediately; false to defer the native layout update.
     * @return True when the native manager accepts the perspective, false when it declines a valid perspective.
     * @throws ValueError If the input contains an embedded NUL.
     * @throws RuntimeError If the native AUI manager is unavailable or the operation fails.
     */
    bool load_perspective(const std::string& perspective, bool update = true) const;

    /** @brief Request native keyboard focus for a live editor-owned window. */
    void set_focus(WindowHandle window) const;

    /** @brief Read native window dimensions in pixels. */
    std::pair<std::int32_t, std::int32_t> window_size(WindowHandle window) const;

    /** @brief Copy top-level menu labels and their item counts, including separators. */
    std::vector<std::pair<std::string, std::uint32_t>> menus() const;

    /** @brief Copy the displayed text for a named row of the native Properties grid. */
    std::string property_text(const std::string& name) const;

    /** @brief Return the current value of a Boolean Properties row. A type mismatch raises RuntimeError. */
    bool property_bool(const std::string& name) const;

    /** @brief Return the current value of an integer Properties row. A type mismatch raises RuntimeError. */
    std::int64_t property_int(const std::string& name) const;

    /** @brief Return the current value of a floating-point Properties row. A type mismatch raises RuntimeError. */
    double property_float(const std::string& name) const;

    /**
     * @brief Append a new category and typed child rows to the native Properties grid.
     * @param label UTF-8 category label.
     * @param name Unique category name.
     * @details These operations mutate the editor's native Properties grid and
     * must be called on the owning editor's GUI thread. Remove plugin rows with
     * property_remove() when they are no longer needed.
     */
    void property_append_category(const std::string& label, const std::string& name) const;
    void property_append_string_in_category(const std::string& category, const std::string& label,
                                            const std::string& name, const std::string& value) const;
    void property_append_bool_in_category(const std::string& category, const std::string& label,
                                          const std::string& name, bool value) const;
    void property_append_int_in_category(const std::string& category, const std::string& label, const std::string& name,
                                         std::int64_t value) const;
    void property_append_float_in_category(const std::string& category, const std::string& label,
                                           const std::string& name, double value) const;
    /** @brief Delete a native Properties row or an empty category by its name. */
    void property_remove(const std::string& name) const;

    /** @brief Set or read typed wxVariant attributes on an existing row. */
    void property_set_attribute_string(const std::string& name, const std::string& attribute,
                                       const std::string& value) const;
    std::string property_attribute_string(const std::string& name, const std::string& attribute) const;
    void property_set_attribute_bool(const std::string& name, const std::string& attribute, bool value) const;
    bool property_attribute_bool(const std::string& name, const std::string& attribute) const;
    void property_set_attribute_int(const std::string& name, const std::string& attribute, std::int64_t value) const;
    std::int64_t property_attribute_int(const std::string& name, const std::string& attribute) const;
    void property_set_attribute_float(const std::string& name, const std::string& attribute, double value) const;
    double property_attribute_float(const std::string& name, const std::string& attribute) const;
    void property_clear_attribute(const std::string& name, const std::string& attribute) const;

    /** @brief Request a canvas refresh. */
    void refresh() const;

  private:
    explicit EditorContext(const KUA_EditorContext& context, const KUA_HostApi* host,
                           const std::shared_ptr<embedded_python::editor_session>& lifetime) noexcept;
    friend class kua::embedded_python::plugin_runtime;

    friend struct kua::embedded_python::native_editor;
    const KUA_HostApi* host() const
    {
        if (!m_host || m_lifetime.expired())
            throw std::runtime_error("KUA editor context is no longer active");
        if (std::this_thread::get_id() != m_owner)
            throw std::runtime_error("KUA editor access requires the GUI thread");
        return m_host;
    }
    std::thread::id m_owner{std::this_thread::get_id()};
    const KUA_HostApi* m_host;
    std::weak_ptr<embedded_python::editor_session> m_lifetime;
    std::uint32_t m_editor_kind;
    std::uint64_t m_window;
};

class Host;

/** @brief Narrow Python client for the host's core diagnostics capability. */
class CoreClient final
{
  public:
    CoreClient(const CoreClient&) = default;

    /**
     * @brief Write a UTF-8 message to the KUA host diagnostic log.
     * @param level Host-defined diagnostic severity.
     * @param message UTF-8 message text.
     * @throws std::runtime_error When the core logging capability is unavailable.
     */
    void log(std::int32_t level, const std::string& message) const;

  private:
    explicit CoreClient(const KUA_CoreApi* api = nullptr) noexcept;
    friend class Host;

    const KUA_CoreApi* m_api;
};

/** @brief Narrow Python client for copied editor/document and selection queries. */
class EditorClient final
{
  public:
    EditorClient(const EditorClient&) = default;

    /**
     * @brief Query modified state through the typed C ABI and preserve the Python SDK's 1/0/-1 result.
     * @param editor_frame Opaque editor-scoped KUA window token.
     * @return 1 if modified, 0 if clean, or -1 when the host returns a non-success status or invalid flag.
     * @details GUI-thread-only. The underlying C ABI returns KUA_Status and writes the flag separately; this
     * convenience facade maps failures to -1 rather than converting them to False.
     * @throws std::runtime_error When the editor capability is unavailable.
     */
    std::int32_t document_is_modified(WindowHandle editor_frame) const;

    /**
     * @brief Copy the active document path as UTF-8.
     * @param editor_frame Opaque editor-scoped KUA window token.
     * @return A pair of (required UTF-8 byte length, copied path); the result is -1 on error.
     * @details GUI-thread-only; the returned std::string owns its data.
     * @throws std::runtime_error When the editor capability is unavailable.
     */
    std::pair<std::int32_t, std::string> document_path(WindowHandle editor_frame) const;

    /**
     * @brief Return the current native selection count, preserving -1 errors.
     * @param editor_frame Opaque editor-scoped KUA window token.
     * @return The current count, or -1 on invalid/stale context or wrong calling thread.
     * @details GUI-thread-only. This is a snapshot count and may change immediately.
     */
    std::int32_t selection_count(WindowHandle editor_frame) const;

    /**
     * @brief Copy one selected item's UUID, runtime class, document UUID and sheet path.
     * @param editor_frame Opaque editor-scoped KUA window token.
     * @param index Zero-based index in the current selection snapshot.
     * @return SelectionItemResult with status 1 and has_item true on success, otherwise status -1.
     * @details GUI-thread-only. The result owns all strings and contains no native item pointer.
     */
    SelectionItemResult selection_item_at(WindowHandle editor_frame, std::uint32_t index) const;

  private:
    explicit EditorClient(const KUA_HostApi* api = nullptr) noexcept;
    friend class Host;

    const KUA_HostApi* m_api;
};

/** @brief Supported native window/control kinds accepted by KUA. */
enum class WindowKind : std::uint32_t
{
    Panel = KUA_UI_WINDOW_PANEL,
    Dialog = KUA_UI_WINDOW_DIALOG,
    Frame = KUA_UI_WINDOW_FRAME,
    Notebook = KUA_UI_WINDOW_NOTEBOOK,
    StaticText = KUA_UI_WINDOW_STATIC_TEXT,
    Button = KUA_UI_WINDOW_BUTTON,
    TextCtrl = KUA_UI_WINDOW_TEXT_CTRL,
    CheckBox = KUA_UI_WINDOW_CHECK_BOX,
    Choice = KUA_UI_WINDOW_CHOICE
};

/**
 * @brief Result values for native window operations.
 *
 * The mapping preserves KUA's C ABI: 1 is applied, 0 is not_applied, and
 * -1 or an unexpected return is error.
 */
enum class WindowOperationResult : std::int32_t
{
    Error = -1,
    NotApplied = 0,
    Applied = 1
};

/**
 * @brief Copied result from creating a KUA-owned child control.
 *
 * When has_window is true, window contains the opaque editor-scoped token.
 * When false, window is an empty zero token. Neither field owns the native
 * window or guarantees that it remains alive after the call.
 */
struct WindowCreateResult final
{
    WindowCreateResult(bool created, WindowHandle handle) : has_window(created), window(handle) {}

    /** @brief True only when the host created and registered a native child. */
    bool has_window;

    /** @brief Opaque editor-scoped token for the created child; empty on failure. */
    WindowHandle window;
};

/**
 * @brief Narrow client for creating and controlling KUA-tracked native windows.
 *
 * The client retains only the host-owned capability table. It never exposes
 * wxWindow pointers or owns native controls. All methods retain the C ABI's
 * GUI-thread and editor/liveness rules; calls are synchronous and are not
 * automatically dispatched to the GUI thread.
 */
class WindowClient final
{
  public:
    WindowClient(const WindowClient&) = default;

    /** @brief Test whether the host supplied the Windows capability table. */
    bool available() const noexcept;

    /**
     * @brief Create a supported native child window/control.
     * @param parent Live editor-scoped parent window handle.
     * @param kind Supported KUA native window/control kind.
     * @param id Native wxWindow identifier; -1 selects wxID_ANY.
     * @param text UTF-8 construction label/title/value; consumed during the call.
     * @param style Native wxWindow style flags for kinds that support them.
     * @return WindowCreateResult with has_window true and an opaque token on success.
     * @details GUI-thread-only. The host retains no reference to the input string.
     */
    WindowCreateResult create(WindowHandle parent, WindowKind kind, std::int32_t id = -1, const std::string& text = "",
                              std::int32_t style = 0) const;

    /**
     * @brief Show or hide a live native window.
     * @param window Live editor-scoped KUA window handle.
     * @param visible True to show the window; false to hide it.
     * @return Applied, NotApplied (for example no visibility change), or Error.
     * @details GUI-thread-only. The handle is validated by the native host.
     */
    WindowOperationResult show(WindowHandle window, bool visible) const noexcept;

    /**
     * @brief Request native destruction of a KUA-tracked window.
     * @param window Live editor-scoped KUA window handle.
     * @return Applied, NotApplied, or Error; descendants are invalidated by the host.
     * @details GUI-thread-only. This does not synchronously delete a wxWindow.
     */
    WindowOperationResult destroy(WindowHandle window) const noexcept;

    /**
     * @brief Set a native window title or child label.
     * @param window Live editor-scoped KUA window handle.
     * @param text UTF-8 text consumed during this call.
     * @return Applied on success, otherwise Error.
     * @details GUI-thread-only. The host retains no reference to the input string.
     */
    WindowOperationResult set_text(WindowHandle window, const std::string& text) const noexcept;

  private:
    explicit WindowClient(const KUA_HostApi* api) noexcept;
    friend class Host;

    const KUA_HostApi* m_api;
};

/**
 * @brief Per-plugin Python facade over a process-lifetime KUA_HostApi table.
 *
 * Instances are created by the native runtime, not by Python. The object
 * exposes copied metadata and small capability clients, never function-table
 * pointers or native GUI object ownership.
 */
class Host final
{
  public:
    Host(const Host&) = default;

    /** @brief Return the KUA C host ABI version. */
    std::uint32_t abi_version() const noexcept;

    /** @brief Return the host build tag as an owned UTF-8 string. */
    std::string host_build_tag() const;

    /** @brief Return the recognized editor kind, mapping future values to Unknown. */
    EditorKind editor_kind() const noexcept;

    /** @brief Preserve the raw host editor-kind value for diagnostics. */
    std::uint32_t raw_editor_kind() const noexcept;

    /** @brief Return a value client for host diagnostic logging. */
    CoreClient core() const noexcept;

    /** @brief Return a value client for document and selection queries. */
    EditorClient editor() const noexcept;
    /** @brief Return a value client for KUA-owned native windows and controls. */
    WindowClient window() const noexcept;

  private:
    explicit Host(const KUA_HostApi* api) noexcept;
    friend class kua::embedded_python::plugin_runtime;

    const KUA_HostApi* m_api;
};

} // namespace python_sdk
} // namespace kua

#endif // KUA_EMBEDDED_PYTHON_SDK_HPP

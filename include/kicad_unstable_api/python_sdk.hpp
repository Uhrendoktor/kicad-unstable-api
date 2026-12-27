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
     * @brief Post a callable for deferred execution on this editor's GUI thread.
     *
     * @param callback No-argument callable; runs on the editor GUI thread.
     * @return True when the host accepted the deferred call; false when the
     * callback is empty, the editor has been reset, or GUI dispatch rejects it.
     * @details Thread-safe and may be called concurrently from worker threads.
     * Accepted calls are queued in FIFO order. Editor reset and plugin shutdown
     * revoke the session and discard callbacks that have not started; an
     * accepted post is not a guarantee that it will execute before shutdown.
     * Callback exceptions are contained and reported to the host log.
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

    /** @brief Resolve a UUID on a loaded sheet. Omit sheet_path for the displayed instance. Raises KeyError if absent.
     */
    SelectionItem item(const std::string& uuid, const std::string& sheet_path = "") const;

    /** @brief Read world bounds in IU. Raises KeyError for a missing item and ValueError for missing geometry. */
    Bounds bounds(const SelectionItem& item) const;

    /** @brief Select or deselect an item in the active scope. False means the UUID was absent. */
    bool set_selected(const SelectionItem& item, bool selected = true) const;

    /** @brief Clear the current selection on the displayed sheet or board. */
    void clear_selection() const;

    /** @brief Fit 1 to 256 items from one active instance. False means missing or unusable geometry. */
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

    /** @brief Convert canvas pixels to world IU. Use absolute=False for deltas. */
    std::pair<double, double> to_world(double x, double y, bool absolute = true) const;

    /** @brief Convert world IU to canvas pixels. Use absolute=False for deltas. */
    std::pair<double, double> to_screen(double x, double y, bool absolute = true) const;

    /** @brief Fit a world rectangle with a fractional margin in [0, 0.5). */
    void fit_bounds(const Bounds& bounds, double margin = 0.1) const;

    /** @brief Query native geometry in IU. A unique hit does not establish visibility or draw order. */
    Candidate candidate(double x, double y, std::int32_t accuracy = 0) const;

    /** @brief List the editor's managed AUI pane windows in native order. */
    std::vector<WindowHandle> panes() const;

    /** @brief Return a managed pane's full UTF-8 caption. */
    std::string pane_caption(WindowHandle pane) const;

    /** @brief Show or hide a managed pane and update the docking layout. */
    void show_pane(WindowHandle pane, bool visible = true) const;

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
     * @brief Query modified state, preserving the C ABI's exact 1/0/-1 result.
     * @param editor_frame Opaque editor-scoped KUA window token.
     * @return 1 if modified, 0 if clean, or -1 on invalid handle/thread/lifecycle failure.
     * @details GUI-thread-only. A return of -1 is not converted to False.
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

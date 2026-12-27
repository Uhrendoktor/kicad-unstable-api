#ifndef KUA_EMBEDDED_PYTHON_SDK_HPP
#define KUA_EMBEDDED_PYTHON_SDK_HPP

/**
 * @file kua_python_sdk.hpp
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
#include <kicad_unstable_api/aui_client.hpp>
#include <kicad_unstable_api/menu_client.hpp>
#include <kicad_unstable_api/window_client.hpp>
#include <kicad_unstable_api/sizer_client.hpp>
#include <kicad_unstable_api/notebook_client.hpp>
#include <kicad_unstable_api/properties_client.hpp>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace kua
{
namespace embedded_python
{
class plugin_runtime;
}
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
 * Python can construct only an empty zero-valued handle; construction from an
 * arbitrary numeric token remains private. The token is not a native pointer
 * and each host operation validates its owner/liveness.
 */
class WindowHandle final
{
  public:
    /** @brief Construct an empty zero-valued handle; it cannot refer to a native window. */
    WindowHandle() noexcept;

    WindowHandle(const WindowHandle&) = default;
    WindowHandle& operator=(const WindowHandle&) = default;

    /** @brief Return the opaque numeric token; this is never a native pointer. */
    std::uint64_t value() const noexcept;

    /** @brief True when the token is nonzero; this does not prove that it is live. */
    bool is_nonzero() const noexcept;

  private:
    explicit WindowHandle(std::uint64_t value) noexcept;
    friend class EditorContext;
    friend struct WindowCreateResult;
    friend class WindowClient;
    friend class AuiClient;
    friend class MenuClient;
    friend struct NotebookPageResult;
    friend class NotebookClient;
    friend class PropertiesClient;

    std::uint64_t m_value;
};

/**
 * @brief A copied editor lifecycle snapshot whose window token remains owner-scoped.
 *
 * Instances are created by the native runtime and published into one plugin's
 * subinterpreter. The snapshot contains no live KiCad or wxWidgets object.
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

  private:
    explicit EditorContext(const KUA_EditorContext& context) noexcept;
    friend class kua::embedded_python::plugin_runtime;

    std::uint32_t m_editor_kind;
    std::uint64_t m_window;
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
    explicit EditorClient(const KUA_EditorApi* api = nullptr) noexcept;
    friend class Host;

    const KUA_EditorApi* m_api;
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
    /** @brief True only when the host created and registered a native child. */
    bool has_window;

    /** @brief Opaque editor-scoped token for the created child; empty on failure. */
    WindowHandle window;
};

/**
 * @brief Result of a copied direct-child window snapshot.
 *
 * A valid parent with no direct children has has_snapshot true and an empty
 * vector. An unavailable capability, invalid parent, wrong thread, malformed
 * zero token or repeatedly changing snapshot has has_snapshot false.
 */
struct WindowChildrenResult final
{
    WindowChildrenResult(const WindowChildrenResult&) = default;

    /** @brief True when the host returned a complete child snapshot. */
    bool has_snapshot;

    /** @brief Copied opaque child handles; valid only when has_snapshot is true. */
    std::vector<WindowHandle> children;

  private:
    WindowChildrenResult(bool snapshot, std::vector<WindowHandle> child_handles)
        : has_snapshot(snapshot), children(std::move(child_handles))
    {}

    friend class WindowClient;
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
    WindowCreateResult create(WindowHandle parent, WindowKind kind, std::int32_t id, const std::string& text,
                              std::int32_t style) const;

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

    /**
     * @brief Return a copied direct-child snapshot of a live parent window.
     * @param parent Live editor-scoped parent handle.
     * @return WindowChildrenResult with has_snapshot true, including a valid empty list.
     * @details GUI-thread-only. The native client retries once if the count grows
     * during copy and fails rather than returning a truncated second snapshot.
     * Child values are copied opaque handles, not native pointers or ownership.
     */
    WindowChildrenResult children(WindowHandle parent) const;

    /**
     * @brief Run native wxWindow layout for a live editor-scoped window.
     * @param window Live KUA window handle.
     * @return Applied when layout changes, NotApplied when a valid layout has no
     * change, or Error for an invalid/stale handle, wrong thread or unavailable function.
     * @details GUI-thread-only. This is a synchronous native call.
     */
    WindowOperationResult layout(WindowHandle window) const noexcept;

  private:
    explicit WindowClient(const KUA_HostApi* host) noexcept;
    friend class Host;

    const KUA_HostApi* m_host;
    const KUA_WindowsApi* m_api;
};

/**
 * @brief Supported native KUA sizer layout orientation.
 *
 * Values match wxHORIZONTAL and wxVERTICAL from the wxWidgets runtime bundled
 * with KiCad. Sizers are editor-owned native resources represented only by
 * opaque handles.
 */
enum class SizerOrientation : std::int32_t
{
    Horizontal = 0x0004,
    Vertical = 0x0008
};

/** @brief Result of a native sizer mutation; the C ABI uses 1 for success and -1 for error. */
enum class SizerOperationResult : std::int32_t
{
    Error = -1,
    Applied = 1
};

/**
 * @brief Opaque non-owning token for a native wxSizer.
 *
 * Python can copy a SizerHandle returned by SizerClient, but cannot create
 * one from an arbitrary number. A zero value is empty/invalid.
 */
class SizerHandle final
{
  public:
    SizerHandle(const SizerHandle&) = default;

    /** @brief Return the opaque numeric token; this is never a native pointer. */
    std::uint64_t value() const noexcept;

    /** @brief True when the stored token is nonzero; this does not prove liveness. */
    bool is_nonzero() const noexcept;

  private:
    explicit SizerHandle(std::uint64_t value) noexcept;
    friend class SizerClient;

    std::uint64_t m_value;
};

/**
 * @brief Typed client for creating and composing native KUA sizer trees.
 *
 * The native host remains responsible for ownership, parentage, cycle,
 * editor-descendant and GUI-thread validation. Installing a root sizer
 * transfers native ownership to the target window; replacing an existing
 * root destroys its prior tree and invalidates that tree's handles.
 */
class SizerClient final
{
  public:
    SizerClient(const SizerClient&) = default;

    /** @brief Test whether the host supplied the ABI-v1 Windows capability. */
    bool available() const noexcept;

    /**
     * @brief Create a native horizontal or vertical box sizer.
     * @param orientation wxHORIZONTAL (0x0004) or wxVERTICAL (0x0008).
     * @return Nonzero opaque sizer handle on success, empty handle on failure.
     */
    SizerHandle create_box(SizerOrientation orientation) const noexcept;

    /**
     * @brief Create a native flexible-grid sizer.
     * @param rows Non-negative row count; zero derives rows from columns.
     * @param cols Non-negative column count; zero derives columns from rows.
     * @param vgap Non-negative vertical gap in pixels.
     * @param hgap Non-negative horizontal gap in pixels.
     * @return Nonzero opaque sizer handle on success, empty handle on failure.
     */
    SizerHandle create_flex_grid(std::int32_t rows, std::int32_t cols, std::int32_t vgap,
                                 std::int32_t hgap) const noexcept;

    /**
     * @brief Add a live KUA window to a sizer.
     * @param sizer Parent sizer token.
     * @param child Live KUA child-window token.
     * @param proportion Non-negative wxSizer growth proportion.
     * @param flags Native wxSizer flags from KiCad's wxWidgets build (0 for none, 0x2000 for wxEXPAND).
     * @param border Non-negative border width in pixels.
     * @return Applied on success; Error on invalid handles, duplicate ownership or rejected inputs.
     */
    SizerOperationResult add_window(SizerHandle sizer, WindowHandle child, std::int32_t proportion, std::int32_t flags,
                                    std::int32_t border) const noexcept;

    /**
     * @brief Add a child sizer to another sizer.
     * @param sizer Parent sizer token.
     * @param child Child sizer token.
     * @param proportion Non-negative wxSizer growth proportion.
     * @param flags Native wxSizer flags from KiCad's wxWidgets build.
     * @param border Non-negative border width in pixels.
     * @return Applied on success; Error for cycles, duplicate parentage or invalid ownership.
     */
    SizerOperationResult add_sizer(SizerHandle sizer, SizerHandle child, std::int32_t proportion, std::int32_t flags,
                                   std::int32_t border) const noexcept;

    /**
     * @brief Install a sizer as the root layout for a native window.
     * @details Replacing an existing root destroys the old native tree and
     * invalidates its sizer handles; the host checks descendants and cycles.
     */
    SizerOperationResult set_root_sizer(WindowHandle window, SizerHandle sizer) const noexcept;

  private:
    explicit SizerClient(const KUA_HostApi* host) noexcept;
    friend class Host;

    ::kua::sizer_client m_client;
};

class AuiClient;
class MenuClient;
class NotebookClient;
class PropertiesClient;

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
    /** @brief Return a typed client for native sizer creation and layout composition. */
    SizerClient sizers() const noexcept;
    /** @brief Return a read-only value client for native AUI manager and pane snapshots. */
    AuiClient aui() const noexcept;
    /** @brief Return a read-only value client for native editor menu snapshots. */
    MenuClient menus() const noexcept;
    /** @brief Return a client for native wxNotebook page lifecycle and selection. */
    NotebookClient notebooks() const noexcept;
    /** @brief Return a typed client for native PropertyGrid values. */
    PropertiesClient properties() const noexcept;

  private:
    explicit Host(const KUA_HostApi* api) noexcept;
    friend class kua::embedded_python::plugin_runtime;

    const KUA_HostApi* m_api;
};

/**
 * @brief A typed value wrapper for an opaque, editor-scoped native AUI manager token.
 *
 * Python can construct only the empty zero-valued sentinel. Nonzero manager
 * tokens are returned by KUA after resolving a live managed window; the value
 * is not a wxAuiManager pointer and does not own the manager.
 */
class AuiManagerHandle final
{
  public:
    /** @brief Construct an empty zero-valued manager handle. */
    AuiManagerHandle() noexcept;

    AuiManagerHandle(const AuiManagerHandle&) = default;
    /** @brief Return the stored opaque manager token, including zero when empty. */
    std::uint64_t value() const noexcept;

    /** @brief True when the stored token is nonzero; this does not prove liveness. */
    bool is_nonzero() const noexcept;

  private:
    explicit AuiManagerHandle(std::uint64_t value) noexcept;
    friend class AuiClient;

    std::uint64_t m_value;
};

/** @brief Result of resolving a native AUI manager for one editor-owned window. */
struct AuiManagerResult final
{
    /** @brief True only when the host returned a nonzero manager token. */
    bool has_manager;

    /** @brief Opaque borrowed manager token; empty when has_manager is false. */
    AuiManagerHandle manager;
};

/**
 * @brief Result of counting panes in a native AUI manager.
 *
 * has_value distinguishes an unavailable/error result from a valid manager
 * with zero panes. A valid zero pane count has_value true and count equal to 0.
 */
struct AuiCountResult final
{
    /** @brief True when the native host returned a nonnegative pane count. */
    bool has_value;

    /** @brief Copied pane count; meaningful only when has_value is true. */
    std::uint32_t count;
};

/** @brief Result of resolving the KUA window handle at one current pane index. */
struct AuiWindowResult final
{
    /** @brief True only when the host returned a nonzero window token. */
    bool has_window;

    /** @brief Opaque borrowed KUA window token; empty when has_window is false. */
    WindowHandle window;
};

/**
 * @brief Read-only Python client for the native KUA AUI docking capability.
 *
 * The client retains only the process-lifetime host descriptor. Manager and
 * window values are opaque, editor-scoped tokens; no wxAuiManager or wxWindow
 * pointer crosses the binding. All calls are synchronous and GUI-thread-only.
 * The native host remains authoritative for liveness, editor identity and
 * thread validation.
 */
class AuiClient final
{
  public:
    AuiClient(const AuiClient&) = default;

    /** @brief Test whether the host supplied the ABI-v1 Docking table. */
    bool available() const noexcept;

    /**
     * @brief Resolve the borrowed AUI manager associated with an editor-owned window.
     * @param window Live editor-scoped KUA window handle managed by native AUI.
     * @return AuiManagerResult with has_manager true and an opaque token on success.
     * @details GUI-thread-only. An empty input or unresolved manager returns has_manager false.
     */
    AuiManagerResult manager_for(WindowHandle window) const noexcept;

    /**
     * @brief Return the current pane count for an AUI manager.
     * @param manager Live editor-scoped AUI manager token returned by manager_for().
     * @return AuiCountResult; has_value is true for every nonnegative count, including zero.
     * @details GUI-thread-only. The pane count is a snapshot and may change after docking operations.
     */
    AuiCountResult pane_count(AuiManagerHandle manager) const noexcept;

    /**
     * @brief Resolve the KUA window handle for one pane at its current zero-based pane index.
     * @param manager Live editor-scoped AUI manager token.
     * @param index Current zero-based pane index.
     * @return AuiWindowResult with has_window true and an opaque WindowHandle on success.
     * @details GUI-thread-only. Indices are not stable across docking changes; query again after layout mutations.
     */
    AuiWindowResult pane_window(AuiManagerHandle manager, std::uint32_t index) const noexcept;

  private:
    explicit AuiClient(const KUA_HostApi* api) noexcept;
    friend class Host;

    const KUA_HostApi* m_api;
};

/**
 * @brief Borrowed opaque handle to an editor-owned native menu bar.
 *
 * The handle is not a wxMenuBar pointer and does not own the native menu bar.
 * Python can construct only the empty zero-valued sentinel or copy an existing
 * handle returned by MenuClient.
 */
class MenuBarHandle final
{
  public:
    /** @brief Construct an empty zero-valued menu-bar handle. */
    MenuBarHandle() noexcept;

    MenuBarHandle(const MenuBarHandle&) = default;

    /** @brief Return the opaque numeric token; this is never a native pointer. */
    std::uint64_t value() const noexcept;

    /** @brief True when the token is nonzero; this does not prove that it is live. */
    bool is_nonzero() const noexcept;

  private:
    explicit MenuBarHandle(std::uint64_t value) noexcept;
    friend class MenuClient;

    std::uint64_t m_value;
};

/**
 * @brief Borrowed opaque handle to a menu attached to an editor-owned menu bar.
 *
 * The menu remains owned by the native menu bar; this value does not own it.
 * Python can construct only the empty zero-valued sentinel or copy a handle
 * returned by MenuClient.
 */
class MenuHandle final
{
  public:
    /** @brief Construct an empty zero-valued menu handle. */
    MenuHandle() noexcept;

    MenuHandle(const MenuHandle&) = default;

    /** @brief Return the opaque numeric token; this is never a native pointer. */
    std::uint64_t value() const noexcept;

    /** @brief True when the token is nonzero; this does not prove that it is live. */
    bool is_nonzero() const noexcept;

  private:
    explicit MenuHandle(std::uint64_t value) noexcept;
    friend class MenuClient;

    std::uint64_t m_value;
};

/** @brief Result of resolving an editor's borrowed native menu bar. */
struct MenuBarResult final
{
    /** @brief True only when the host returned a nonzero menu-bar token. */
    bool has_menu_bar;

    /** @brief Borrowed editor-scoped menu-bar handle; empty when has_menu_bar is false. */
    MenuBarHandle menu_bar;
};

/** @brief Result of resolving a menu attached at a current menu-bar index. */
struct MenuResult final
{
    /** @brief True only when the host returned a nonzero attached-menu token. */
    bool has_menu;

    /** @brief Borrowed menu handle; empty when has_menu is false. */
    MenuHandle menu;
};

/**
 * @brief Result of a menu-bar or menu item count query.
 *
 * has_value distinguishes an unavailable/error result from a valid count of
 * zero, including an empty menu bar or an empty menu.
 */
struct MenuCountResult final
{
    /** @brief True when the native host returned a nonnegative count. */
    bool has_value;

    /** @brief Copied current count; meaningful only when has_value is true. */
    std::uint32_t count;
};

/**
 * @brief Result of copying a native menu title or item label.
 *
 * Text is copied into Python-owned storage. The native menu client uses a
 * bounded 512-byte output buffer, so longer UTF-8 labels may be truncated.
 */
struct MenuTextResult final
{
    /** @brief True when the host successfully copied the text. */
    bool has_text;

    /** @brief Owned UTF-8 string; empty when has_text is false. */
    std::string text;
};

/**
 * @brief Result of querying a menu item's enabled or checked state.
 *
 * has_value distinguishes false from an unavailable, missing or invalid item.
 */
struct MenuBoolResult final
{
    /** @brief True when the host returned an exact enabled/checked state. */
    bool has_value;

    /** @brief Copied state; meaningful only when has_value is true. */
    bool value;
};

/**
 * @brief Read-only client for native menu snapshots from the KUA Menus capability.
 *
 * This first facade exposes menu-bar lookup, attached-menu lookup, counts,
 * copied UTF-8 titles/labels, and enabled/checked state. Handles are borrowed
 * editor-scoped tokens, not wxMenuBar/wxMenu pointers or ownership. All
 * operations are synchronous and GUI-thread-only; the native host enforces
 * liveness, editor identity and thread validation.
 *
 * Menu mutations, popup loops and command callback binding are intentionally
 * not exposed by this read-only client.
 */
class MenuClient final
{
  public:
    MenuClient(const MenuClient&) = default;

    /** @brief Test whether the host supplied the ABI-v1 Menus table. */
    bool available() const noexcept;

    /**
     * @brief Resolve the borrowed menu bar for an editor frame.
     * @param frame Live editor-root window handle.
     * @return MenuBarResult; has_menu_bar is true only for a valid nonzero handle.
     * @details GUI-thread-only. Handles remain owned and tracked by the native host.
     */
    MenuBarResult menu_bar_for(WindowHandle frame) const noexcept;

    /**
     * @brief Return the current number of menus attached to a menu bar.
     * @param menu_bar Borrowed editor-scoped menu-bar handle.
     * @return MenuCountResult; has_value is true for every nonnegative count, including zero.
     * @details GUI-thread-only; a count of zero is a valid empty menu bar.
     */
    MenuCountResult menu_bar_count(MenuBarHandle menu_bar) const noexcept;

    /**
     * @brief Resolve the attached menu at one current zero-based menu-bar index.
     * @param menu_bar Borrowed editor-scoped menu-bar handle.
     * @param index Current zero-based menu-bar index.
     * @return MenuResult with an attached borrowed menu handle, or an empty result.
     * @details GUI-thread-only. Menu indices may change after native menu operations.
     */
    MenuResult menu_at(MenuBarHandle menu_bar, std::uint32_t index) const noexcept;

    /**
     * @brief Copy the UTF-8 title at one current menu-bar index.
     * @param menu_bar Borrowed editor-scoped menu-bar handle.
     * @param index Current zero-based menu-bar index.
     * @return MenuTextResult with an owned UTF-8 title, or has_text false on error.
     * @details Uses a bounded output buffer; titles exceeding its capacity may be truncated.
     */
    MenuTextResult menu_bar_title(MenuBarHandle menu_bar, std::uint32_t index) const;

    /**
     * @brief Return the current number of items in a menu.
     * @param menu Borrowed editor-scoped menu handle.
     * @return MenuCountResult; has_value is true for every nonnegative count, including zero.
     * @details GUI-thread-only; zero is a valid count for an empty menu.
     */
    MenuCountResult item_count(MenuHandle menu) const noexcept;

    /**
     * @brief Copy the UTF-8 label for one command ID in a menu.
     * @param menu Borrowed editor-scoped menu handle.
     * @param command_id Existing native menu command identifier.
     * @return MenuTextResult with an owned UTF-8 label, or has_text false on error.
     * @details Uses a bounded output buffer; labels exceeding its capacity may be truncated.
     */
    MenuTextResult item_label(MenuHandle menu, std::int32_t command_id) const;

    /**
     * @brief Query whether one existing menu item is enabled.
     * @param menu Borrowed editor-scoped menu handle.
     * @param command_id Existing native menu command identifier.
     * @return MenuBoolResult; has_value distinguishes false from a missing/error result.
     */
    MenuBoolResult item_enabled(MenuHandle menu, std::int32_t command_id) const noexcept;

    /**
     * @brief Query whether one existing checkable menu item is checked.
     * @param menu Borrowed editor-scoped menu handle.
     * @param command_id Existing native menu command identifier.
     * @return MenuBoolResult; has_value distinguishes false from a missing/error result.
     */
    MenuBoolResult item_checked(MenuHandle menu, std::int32_t command_id) const noexcept;

  private:
    explicit MenuClient(const KUA_HostApi* api) noexcept;
    friend class Host;

    const KUA_HostApi* m_api;
};

/** @brief Result of a notebook page-count query; a zero count is valid. */
struct NotebookCountResult final
{
    /** @brief True when the native host returned a nonnegative page count. */
    bool has_value;

    /** @brief Current page count; meaningful only when has_value is true. */
    std::uint32_t count;
};

/** @brief Result of resolving a borrowed notebook page window. */
struct NotebookPageResult final
{
    /** @brief True when the requested page exists and its opaque handle was copied. */
    bool has_page;

    /** @brief Borrowed editor-scoped page handle; empty when has_page is false. */
    WindowHandle page;
};

/** @brief Result of copying a notebook's UTF-8 page label. */
struct NotebookTextResult final
{
    /** @brief True when the native host copied the label successfully. */
    bool has_text;

    /** @brief Owned UTF-8 label; empty when has_text is false or the label itself is empty. */
    std::string text;
};

/**
 * @brief Typed client for native wxNotebook page lifecycle and selection.
 *
 * The client works with editor-scoped WindowHandle values. Pages must be
 * direct children of their notebook and belong to the same editor. remove_page
 * detaches without destroying the page window; delete_page destroys the page
 * window and invalidates its KUA handles. All methods are synchronous and
 * GUI-thread-only; no wxWidgets pointer or ownership is exposed.
 */
class NotebookClient final
{
  public:
    NotebookClient(const NotebookClient&) = default;

    /** @brief Test whether the host supplied the complete ABI-v1 notebook API. */
    bool available() const noexcept;

    /**
     * @brief Append a direct-child window as a notebook page.
     * @param notebook Live KUA notebook window handle.
     * @param page Live direct-child window handle.
     * @param label UTF-8 label consumed during this call.
     * @param select True to select the page after appending.
     * @return Applied, NotApplied if wxNotebook rejects the addition, or Error.
     */
    WindowOperationResult add_page(WindowHandle notebook, WindowHandle page, const std::string& label,
                                   bool select) const noexcept;

    /**
     * @brief Insert a direct-child window at a zero-based notebook index.
     * @return Applied, NotApplied if wxNotebook rejects the insertion, or Error.
     */
    WindowOperationResult insert_page(WindowHandle notebook, std::uint32_t index, WindowHandle page,
                                      const std::string& label, bool select) const noexcept;

    /**
     * @brief Detach a page without destroying its native window or KUA handle.
     * @return Applied, NotApplied for a native false result, or Error.
     */
    WindowOperationResult remove_page(WindowHandle notebook, std::uint32_t index) const noexcept;

    /**
     * @brief Delete a page and destroy its native window; the host invalidates its KUA handle.
     * @return Applied, NotApplied for a native false result, or Error.
     */
    WindowOperationResult delete_page(WindowHandle notebook, std::uint32_t index) const noexcept;

    /**
     * @brief Return the current page count, distinguishing an empty notebook from an error.
     * @return NotebookCountResult; has_value is true for all nonnegative counts, including zero.
     */
    NotebookCountResult page_count(WindowHandle notebook) const noexcept;

    /**
     * @brief Select a page by its zero-based index.
     * @return Applied on success or Error. The C ABI does not return NotApplied for this operation.
     */
    WindowOperationResult set_selection(WindowHandle notebook, std::int32_t index) const noexcept;

    /**
     * @brief Get the selected zero-based page index.
     * @return The selected index, or the native -1 sentinel for no selection or an invalid notebook.
     */
    std::int32_t selection(WindowHandle notebook) const noexcept;

    /**
     * @brief Resolve a borrowed opaque page-window handle for a current page index.
     * @return NotebookPageResult with has_page true when the page exists.
     */
    NotebookPageResult page(WindowHandle notebook, std::uint32_t index) const noexcept;

    /**
     * @brief Copy a page label into owned UTF-8 storage.
     * @return NotebookTextResult; uses a bounded 512-byte native buffer and may truncate long labels.
     */
    NotebookTextResult page_text(WindowHandle notebook, std::uint32_t index) const;

    /**
     * @brief Set a notebook page's UTF-8 label.
     * @return Applied, NotApplied for a native false result, or Error.
     */
    WindowOperationResult set_page_text(WindowHandle notebook, std::uint32_t index,
                                        const std::string& text) const noexcept;

  private:
    explicit NotebookClient(const KUA_HostApi* api) noexcept;
    friend class Host;

    ::kua::notebook_client m_client;
};

/**
 * @brief Result interpretation for native PropertyGrid operations.
 *
 * A typed write/read may return NotApplied when the property exists but has
 * another native value type; Error means invalid/stale input or host failure.
 */
enum class PropertyOperationResult : std::int32_t
{
    Error = -1,
    NotApplied = 0,
    Applied = 1
};

/**
 * @brief Opaque borrowed handle for a native wxPropertyGrid.
 *
 * Python can copy a handle returned by PropertiesClient, but cannot create
 * one from an arbitrary integer. The token is not a native pointer.
 */
class PropertyGridHandle final
{
  public:
    PropertyGridHandle(const PropertyGridHandle&) = default;

    /** @brief Return the opaque numeric token; this is never a native pointer. */
    std::uint64_t value() const noexcept;

    /** @brief True when the stored token is nonzero; this does not prove liveness. */
    bool is_nonzero() const noexcept;

  private:
    explicit PropertyGridHandle(std::uint64_t value) noexcept;
    friend class PropertiesClient;

    std::uint64_t m_value;
};

/** @brief Result of resolving a PropertyGrid in a borrowed Properties panel. */
struct PropertyGridResult final
{
    PropertyGridResult(const PropertyGridResult&) = default;

    /** @brief True when the grid exists and the host returned its handle. */
    bool has_grid;

    /** @brief Opaque copied native PropertyGrid token; meaningful when has_grid is true. */
    PropertyGridHandle grid;

  private:
    PropertyGridResult(bool exists, PropertyGridHandle handle) : has_grid(exists), grid(handle) {}
    friend class PropertiesClient;
};

/** @brief Result of reading a Boolean PropertyGrid value. */
struct PropertyBoolResult final
{
    /** @brief Applied, NotApplied for a type mismatch, or Error. */
    PropertyOperationResult status;

    /** @brief Copied Boolean value; meaningful only when status is Applied. */
    bool value;
};

/** @brief Result of reading a signed 64-bit PropertyGrid integer. */
struct PropertyIntResult final
{
    /** @brief Applied, NotApplied for a type mismatch, or Error. */
    PropertyOperationResult status;

    /** @brief Copied integer value; meaningful only when status is Applied. */
    std::int64_t value;
};

/** @brief Result of reading a floating-point PropertyGrid value. */
struct PropertyFloatResult final
{
    PropertyFloatResult(const PropertyFloatResult&) = default;

    /** @brief Applied, NotApplied for a type mismatch, or Error. */
    PropertyOperationResult status;

    /** @brief Copied floating-point value; meaningful only when status is Applied. */
    double value;

  private:
    PropertyFloatResult(PropertyOperationResult operation_status, double copied_value) noexcept
        : status(operation_status), value(copied_value)
    {}

    friend class PropertiesClient;
};

/** @brief Result of copying a PropertyGrid's displayed UTF-8 string value. */
struct PropertyTextResult final
{
    /** @brief Applied when the bounded UTF-8 text was copied; Error otherwise. */
    PropertyOperationResult status;

    /** @brief Owned UTF-8 value; long values may be truncated to 511 bytes. */
    std::string text;
};

/** @brief Result of resolving a property's zero-based sibling index. */
struct PropertyIndexResult final
{
    /** @brief True when the property exists and its index was copied. */
    bool has_value;

    /** @brief Zero-based sibling index; meaningful only when has_value is true. */
    std::uint32_t index;
};

/**
 * @brief Generated Python facade over KUA's native PropertyGrid client.
 *
 * It exposes synchronous value operations, property label and help, and
 * typed wxVariant attributes only. PropertyGrid event subscriptions and Python
 * callbacks are intentionally not exposed until subinterpreter callback
 * ownership/revocation is implemented.
 */
class PropertiesClient final
{
  public:
    PropertiesClient(const PropertiesClient&) = default;

    /** @brief True when the host supplied the ABI-v1 Properties capability. */
    bool available() const noexcept;

    /** @brief Resolve the borrowed Properties panel under a live editor frame. */
    WindowHandle panel_for(WindowHandle editor_frame) const noexcept;

    /** @brief Resolve the borrowed PropertyGrid within a Properties panel. */
    PropertyGridResult grid_for(WindowHandle panel) const noexcept;

    /** @brief Append a string-valued property row. */
    PropertyOperationResult append_string(PropertyGridHandle grid, const std::string& label,
                                          const std::string& name, const std::string& value) const noexcept;

    /** @brief Append a Boolean-valued property row. */
    PropertyOperationResult append_bool(PropertyGridHandle grid, const std::string& label,
                                        const std::string& name, bool value) const noexcept;

    /** @brief Append a signed 64-bit integer property row. */
    PropertyOperationResult append_int(PropertyGridHandle grid, const std::string& label,
                                       const std::string& name, std::int64_t value) const noexcept;

    /** @brief Append a finite floating-point property row. */
    PropertyOperationResult append_float(PropertyGridHandle grid, const std::string& label,
                                         const std::string& name, double value) const noexcept;

    /** @brief Set a string-valued property. */
    PropertyOperationResult set_string(PropertyGridHandle grid, const std::string& name,
                                        const std::string& value) const noexcept;

    /** @brief Read copied UTF-8 text into owned storage using the native 512-byte buffer limit. */
    PropertyTextResult get_string(PropertyGridHandle grid, const std::string& name) const;

    /** @brief Set a Boolean-valued property; type mismatch returns NotApplied. */
    PropertyOperationResult set_bool(PropertyGridHandle grid, const std::string& name, bool value) const noexcept;

    /** @brief Read a Boolean value; type mismatch returns NotApplied with no meaningful value. */
    PropertyBoolResult get_bool(PropertyGridHandle grid, const std::string& name) const noexcept;

    /** @brief Set a signed 64-bit integer property; the host checks platform native-long range. */
    PropertyOperationResult set_int(PropertyGridHandle grid, const std::string& name,
                                    std::int64_t value) const noexcept;

    /** @brief Read a signed 64-bit integer value; type mismatch returns NotApplied. */
    PropertyIntResult get_int(PropertyGridHandle grid, const std::string& name) const noexcept;

    /** @brief Set a finite floating-point property; type mismatch returns NotApplied. */
    PropertyOperationResult set_float(PropertyGridHandle grid, const std::string& name, double value) const noexcept;

    /** @brief Read a floating-point value; type mismatch returns NotApplied. */
    PropertyFloatResult get_float(PropertyGridHandle grid, const std::string& name) const noexcept;

    /** @brief Delete a property row; NotApplied means the valid name was absent. */
    PropertyOperationResult remove(PropertyGridHandle grid, const std::string& name) const noexcept;

    /** @brief Return a property's zero-based sibling index, including zero. */
    PropertyIndexResult property_index(PropertyGridHandle grid, const std::string& name) const noexcept;

    /** @brief Set a property's display label; the host consumes the UTF-8 input synchronously. */
    PropertyOperationResult set_label(PropertyGridHandle grid, const std::string& name,
                                      const std::string& label) const noexcept;
    /** @brief Copy a property's display label into an owned UTF-8 result. */
    PropertyTextResult get_label(PropertyGridHandle grid, const std::string& name) const;

    /** @brief Set a property's help text; the host consumes the UTF-8 input synchronously. */
    PropertyOperationResult set_help(PropertyGridHandle grid, const std::string& name,
                                      const std::string& help) const noexcept;
    /** @brief Copy a property's help text into an owned UTF-8 result. */
    PropertyTextResult get_help(PropertyGridHandle grid, const std::string& name) const;

    /** @brief Set a string-valued wxVariant attribute on a property. */
    PropertyOperationResult set_attribute_string(PropertyGridHandle grid, const std::string& name,
                                                  const std::string& attribute,
                                                  const std::string& value) const noexcept;
    /** @brief Read a copied string-valued wxVariant attribute. */
    PropertyTextResult get_attribute_string(PropertyGridHandle grid, const std::string& name,
                                            const std::string& attribute) const;

    /** @brief Set a Boolean wxVariant attribute. */
    PropertyOperationResult set_attribute_bool(PropertyGridHandle grid, const std::string& name,
                                               const std::string& attribute, bool value) const noexcept;
    /** @brief Read a Boolean wxVariant attribute; NotApplied preserves absence/type mismatch. */
    PropertyBoolResult get_attribute_bool(PropertyGridHandle grid, const std::string& name,
                                          const std::string& attribute) const noexcept;

    /** @brief Set a signed 64-bit integer wxVariant attribute. */
    PropertyOperationResult set_attribute_int(PropertyGridHandle grid, const std::string& name,
                                              const std::string& attribute, std::int64_t value) const noexcept;
    /** @brief Read a signed 64-bit integer wxVariant attribute. */
    PropertyIntResult get_attribute_int(PropertyGridHandle grid, const std::string& name,
                                        const std::string& attribute) const noexcept;

    /** @brief Set a finite floating-point wxVariant attribute. */
    PropertyOperationResult set_attribute_float(PropertyGridHandle grid, const std::string& name,
                                                const std::string& attribute, double value) const noexcept;
    /** @brief Read a floating-point wxVariant attribute. */
    PropertyFloatResult get_attribute_float(PropertyGridHandle grid, const std::string& name,
                                            const std::string& attribute) const noexcept;

    /** @brief Remove one wxVariant attribute from a property. */
    PropertyOperationResult clear_attribute(PropertyGridHandle grid, const std::string& name,
                                            const std::string& attribute) const noexcept;

  private:
    explicit PropertiesClient(const KUA_HostApi* api) noexcept;
    friend class Host;

    ::kua::properties_client m_client;
};

} // namespace python_sdk
} // namespace kua

#endif // KUA_EMBEDDED_PYTHON_SDK_HPP

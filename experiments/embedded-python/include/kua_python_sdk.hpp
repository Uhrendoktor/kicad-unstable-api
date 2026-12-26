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

#include <cstdint>
#include <string>
#include <utility>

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

  private:
    explicit Host(const KUA_HostApi* api) noexcept;
    friend class kua::embedded_python::plugin_runtime;

    const KUA_HostApi* m_api;
};

} // namespace python_sdk
} // namespace kua

#endif // KUA_EMBEDDED_PYTHON_SDK_HPP

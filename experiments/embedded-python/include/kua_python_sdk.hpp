#ifndef KUA_EMBEDDED_PYTHON_SDK_HPP
#define KUA_EMBEDDED_PYTHON_SDK_HPP

/**
 * @file kua_python_sdk.hpp
 * @brief Safe, wxWidgets-free C ABI clients exposed to each embedded Python plugin.
 *
 * The wrappers retain only the process-lifetime KUA host function table and
 * copied opaque handles. They never expose native KiCad or wxWidgets pointers.
 * The underlying C ABI remains authoritative for GUI-thread checks, handle
 * validity and each operation's exact integer return semantics.
 */

#include <kicad_unstable_api/extension_api.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kua::python_sdk
{

/** @brief A typed view of an opaque editor-scoped KUA window token. */
class window_handle final
{
  public:
    explicit constexpr window_handle(std::uint64_t value = 0) noexcept : m_value(value) {}

    /** @brief Return the opaque numeric token; this is not a native pointer. */
    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return m_value; }

    /** @brief True only when the token is nonzero; liveness is checked by each host operation. */
    [[nodiscard]] constexpr bool is_nonzero() const noexcept { return m_value != 0; }

  private:
    std::uint64_t m_value{};
};

/** @brief A copied editor lifecycle snapshot whose window token remains owner-scoped. */
class editor_context final
{
  public:
    explicit editor_context(const KUA_EditorContext& context) noexcept
        : m_editor_kind(context.editor_kind), m_window(context.editor_window)
    {}

    /** @brief Return the recognized editor kind, mapping unknown future values to UNKNOWN. */
    [[nodiscard]] KUA_EditorKind kind() const noexcept;

    /** @brief Preserve the raw enum value for forward-compatible diagnostics. */
    [[nodiscard]] std::uint32_t raw_kind() const noexcept { return m_editor_kind; }

    /** @brief Return the copied opaque editor-window token. */
    [[nodiscard]] window_handle window() const noexcept { return window_handle(m_window); }

  private:
    std::uint32_t m_editor_kind{};
    std::uint64_t m_window{};
};

/**
 * @brief A copied identity snapshot for one selected native editor item.
 *
 * The value contains no native item pointer or live document reference. The
 * UUIDs and sheet path are copied UTF-8 strings and become stale when the
 * underlying document/editor context changes.
 */
struct selection_item final
{
    std::string uuid;
    std::string item_class;
    std::string document_uuid;
    std::string sheet_path;
};

/** @brief Narrow Python client for the host's core diagnostics capability. */
class core_client final
{
  public:
    explicit core_client(const KUA_CoreApi* api = nullptr) noexcept : m_api(api) {}

    /**
     * @brief Write a UTF-8 message to the KUA host log.
     * @throws std::runtime_error When the core logging capability is unavailable.
     */
    void log(std::int32_t level, const std::string& message) const;

  private:
    const KUA_CoreApi* m_api{};
};

/** @brief Narrow Python client for copied editor/document operations. */
class editor_client final
{
  public:
    explicit editor_client(const KUA_EditorApi* api = nullptr) noexcept : m_api(api) {}

    /**
     * @brief Query modified state, preserving the C ABI's exact 1/0/-1 result.
     * @details GUI-thread-only. A return of -1 is not converted to False.
     * @throws std::runtime_error When the editor capability is unavailable.
     */
    [[nodiscard]] std::int32_t document_is_modified(window_handle editor_frame) const;

    /**
     * @brief Copy the active document path as UTF-8.
     * @return A pair of (C ABI result, copied path). The result is the required
     * byte length, or -1 on an invalid handle/argument. Empty paths remain
     * distinguishable from errors through the result value.
     * @details GUI-thread-only; the returned std::string owns its data.
     * @throws std::runtime_error When the editor capability is unavailable.
     */
    [[nodiscard]] std::pair<std::int32_t, std::string> document_path(window_handle editor_frame) const;

    /**
     * @brief Return the current native selection count, preserving -1 errors.
     * @details GUI-thread-only. The result is a snapshot count and may change
     * immediately after this call.
     */
    [[nodiscard]] std::int32_t selection_count(window_handle editor_frame) const;

    /**
     * @brief Copy one selected item's UUID, runtime class, document UUID and sheet path.
     * @return (1, item) when the selected index is available; (-1, nullopt)
     * when the index/handle/thread/selection context is invalid.
     * @details GUI-thread-only. The returned value owns all of its strings and
     * contains no native item pointer.
     */
    [[nodiscard]] std::pair<std::int32_t, std::optional<selection_item>> selection_item_at(window_handle editor_frame,
                                                                                           std::uint32_t index) const;

  private:
    const KUA_EditorApi* m_api{};
};

/**
 * @brief Per-plugin Python facade over a process-lifetime KUA_HostApi table.
 *
 * @details Instances are created by the native runtime, not by Python. The
 * object exposes copied metadata and small capability clients, never the
 * function-table pointers themselves.
 */
class host final
{
  public:
    explicit host(const KUA_HostApi* api) noexcept : m_api(api) {}

    [[nodiscard]] std::uint32_t abi_version() const noexcept { return m_api ? m_api->abi_version : 0; }
    [[nodiscard]] std::string host_build_tag() const;
    [[nodiscard]] KUA_EditorKind editor_kind() const noexcept;
    [[nodiscard]] std::uint32_t raw_editor_kind() const noexcept { return m_api ? m_api->editor_kind : 0; }
    [[nodiscard]] core_client core() const noexcept { return core_client(m_api ? m_api->core : nullptr); }
    [[nodiscard]] editor_client editor() const noexcept { return editor_client(m_api ? m_api->editor : nullptr); }

  private:
    const KUA_HostApi* m_api{};
};

} // namespace kua::python_sdk

#endif // KUA_EMBEDDED_PYTHON_SDK_HPP

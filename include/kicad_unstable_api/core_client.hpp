#ifndef KICAD_UNSTABLE_API_CORE_CLIENT_HPP
#define KICAD_UNSTABLE_API_CORE_CLIENT_HPP

/**
 * @file core_client.hpp
 * @brief Small header-only C++ client for KUA host identity and diagnostics.
 *
 * @details This facade borrows the process-lifetime Core capability table.
 * It exposes copied enum values and a non-owning view of the host build tag;
 * the host owns the underlying data. Logging forwards the supplied UTF-8
 * message synchronously and is permitted from worker threads. This client
 * does not provide editor dispatch or own host state.
 *
 * @see KUA_CoreApi
 * @example tests/native/test_kua_core_client.cpp
 */

/**
 * @page kua_core_cpp_client C++ Core capability client
 * @brief Read KUA host identity and emit host diagnostics from a C++ extension.
 *
 * The facade adds no exported entry points and does not alter the fixed ABI v1
 * layout. The client is a non-owning convenience layer over the fixed-layout
 * @ref KUA_CoreApi table. The host owns the table and build-tag storage for
 * the loaded process lifetime. The editor kind is a copied value. The
 * diagnostic callback consumes the supplied UTF-8 message during the call.
 * Logging is one of the Core operations that may be called off the GUI thread.
 *
 * The client does not expose the reserved Core user-data pointer, invent
 * severity constants, dispatch GUI work, or change the C ABI.
 *
 * @see KUA_CoreApi
 * @see kua_behavior_contract
 */

#include <kicad_unstable_api/extension_api.h>

#include <cstdint>
#include <string_view>

namespace kua
{

/**
 * @brief C++ names for the editor identifiers defined by the C ABI.
 *
 * @details Values correspond exactly to KUA_EditorKind. Unknown or
 * unrecognized values are represented as unknown rather than being cast to
 * an unsupported enumerator.
 * @see KUA_EditorKind
 * @see kua_core_cpp_client
 */
enum class editor_kind : std::uint32_t
{
    unknown = KUA_EDITOR_UNKNOWN,
    schematic = KUA_EDITOR_SCHEMATIC,
    pcb = KUA_EDITOR_PCB,
    symbol_editor = KUA_EDITOR_SYMBOL_EDITOR
};

/**
 * @brief Non-owning convenience client for the KUA Core capability table.
 *
 * @details The client borrows the host-owned Core table and does not copy or
 * extend its lifetime. A null host, non-v1 host, missing Core table or
 * non-v1 Core table creates an unavailable client. The host descriptor, table
 * and build-tag storage must remain valid while this client is used.
 *
 * The Core table is immutable after initialization. The client adds no
 * synchronization and does not expose the reserved user_data field.
 * @see KUA_CoreApi
 * @see kua_core_cpp_client
 */
class core_client final
{
  public:
    /**
     * @brief Borrow the Core capability table from a v1 host descriptor.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * @details A compatible v1 Core table is borrowed when present. A null
     * descriptor, incompatible host/Core ABI version or missing Core table
     * creates an unavailable client.
     * @see KUA_HostApi
     */
    explicit core_client(const KUA_HostApi* host) noexcept
        : m_core(host && host->abi_version == KUA_EXTENSION_ABI_V1 && host->core &&
                         host->core->abi_version == KUA_EXTENSION_ABI_V1
                     ? host->core
                     : nullptr)
    {}

    /**
     * @brief Test whether a compatible Core capability table was supplied.
     *
     * @return True when the client borrowed a non-null ABI v1 Core table;
     * false otherwise. This does not test whether an individual optional
     * function pointer such as log is populated.
     * @see kua_core_cpp_client
     */
    [[nodiscard]] bool available() const noexcept { return m_core != nullptr; }

    /**
     * @brief Read the host build identifier as a non-owning UTF-8 view.
     *
     * @return The host-owned NUL-terminated build tag, or an empty view when
     * the table or tag is unavailable. The returned view remains valid only
     * while the host's process-lifetime Core table and tag storage remain valid.
     * The view does not copy or own the characters.
     * @see KUA_CoreApi::host_build_tag
     */
    [[nodiscard]] std::string_view host_build_tag() const noexcept
    {
        return m_core && m_core->host_build_tag ? std::string_view(m_core->host_build_tag) : std::string_view{};
    }

    /**
     * @brief Read the editor kind associated with this Core table.
     *
     * @return The matching C++ editor kind. An unavailable table or an
     * unrecognized raw value maps to editor_kind::unknown. This is a copied
     * identifier, not a handle or proof that an editor window is still alive.
     * @see KUA_CoreApi::editor_kind
     * @see KUA_EditorKind
     */
    [[nodiscard]] editor_kind editor() const noexcept
    {
        if (!m_core)
            return editor_kind::unknown;

        switch (m_core->editor_kind) {
        case KUA_EDITOR_SCHEMATIC:
            return editor_kind::schematic;
        case KUA_EDITOR_PCB:
            return editor_kind::pcb;
        case KUA_EDITOR_SYMBOL_EDITOR:
            return editor_kind::symbol_editor;
        case KUA_EDITOR_UNKNOWN:
        default:
            return editor_kind::unknown;
        }
    }

    /**
     * @brief Forward a UTF-8 diagnostic message to the host log.
     *
     * @param level Host-defined diagnostic severity value; this client does
     * not invent or reinterpret severity constants.
     * @param message NUL-terminated UTF-8 message consumed during this call.
     * A null pointer is ignored.
     * @details No result is returned because the C ABI callback is void;
     * the client cannot report whether the host persisted or displayed the
     * diagnostic. Core logging is not GUI-thread-only. The call is synchronous;
     * the host does not retain the message pointer after returning.
     * @see KUA_CoreApi::log
     * @see kua_behavior_contract
     */
    void log(std::int32_t level, const char* message) const noexcept
    {
        if (m_core && m_core->log && message)
            m_core->log(level, message);
    }

  private:
    const KUA_CoreApi* m_core{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_CORE_CLIENT_HPP

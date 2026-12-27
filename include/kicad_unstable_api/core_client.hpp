#ifndef KICAD_UNSTABLE_API_CORE_CLIENT_HPP
#define KICAD_UNSTABLE_API_CORE_CLIENT_HPP

/**
 * @file core_client.hpp
 * @brief Header-only C++ clients for KUA host identity and editor document context.
 *
 * @details The Core client borrows host identity and diagnostics data. The
 * editor document client borrows the optional ABI-v1 Editor table and accepts
 * typed editor-frame handles. Neither client owns host state or dispatches
 * editor work to the GUI thread.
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
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <optional>
#include <string_view>

/**
 * @page kua_editor_document_cpp_client C++ Editor document-context client
 * @brief Read copied document identity and state through the existing Editor capability.
 *
 * Construct `kua::editor_document_client` from the process-lifetime
 * `KUA_HostApi` descriptor. It borrows the optional ABI-v1
 * `KUA_EditorApi` table and accepts the typed
 * `kua::editor_frame_handle` alias for the primary editor root handle.
 *
 * @c document_path(), @c document_identity() and @c current_sheet_path()
 * preserve the C ABI's UTF-8 byte-count contract: the return value is the
 * required byte count excluding NUL, or -1 on error. Passing a null buffer
 * with zero capacity performs a length query. A supplied buffer is
 * NUL-terminated and may contain a truncated prefix; capacity includes the
 * NUL byte. The caller owns all buffers.
 *
 * @c sheet_path_count() returns the number of paths in a copied hierarchy
 * snapshot (including distinct instances that share one screen). A missing or
 * rejected operation is represented by @c std::nullopt. @c sheet_path_at()
 * preserves the C ABI result domain: required UTF-8 byte length, zero for an
 * out-of-range index without writes, or -1 on error. Indices are snapshot-local;
 * neither method changes the active sheet or retains native state.
 *
 * @c document_is_modified() reads the modified flag through a separate output parameter.
 * It maps KUA_STATUS_OK with output 1/0 to true/false and returns @c std::nullopt for
 * a missing operation, invalid frame, wrong thread, shutdown or unexpected host status.
 *
 * Calls remain synchronous and subject to the native Editor contract. The
 * wrapper rejects a zero frame token locally, but does not prove that a
 * nonzero token is live or belongs to the expected editor. The host performs
 * stale-handle, editor-context and GUI-thread validation. The wrapper does
 * not queue calls or mutate document state.
 *
 * @see KUA_EditorApi
 * @see kua::editor_document_client
 * @see kua_typed_handles
 */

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

/**
 * @brief Non-owning C++ client for read-only Editor document-context queries.
 *
 * @details The client borrows the optional Editor table from a fixed ABI-v1
 * host descriptor. It neither owns the table nor extends the editor-frame
 * lifetime. A missing host, incompatible ABI version or absent Editor table
 * creates an unavailable client. Each call also checks that its corresponding
 * function pointer is present and the typed frame token is nonzero.
 *
 * All native stale/foreign-handle and GUI-thread validation remains in the
 * host. These operations are synchronous; this client does not dispatch them
 * to the GUI thread. The document path, document identity and current sheet
 * path methods preserve the C ABI's required-byte-count / -1 result contract.
 * @see KUA_EditorApi
 * @see kua_editor_document_cpp_client
 */
class editor_document_client final
{
  public:
    /**
     * @brief Borrow the optional Editor table from a v1 host descriptor.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * A null descriptor, non-v1 ABI or missing Editor table creates an unavailable client.
     */
    explicit editor_document_client(const KUA_HostApi* host) noexcept
        : m_editor(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->editor : nullptr)
    {}

    /** @brief Test whether the host supplied the Editor capability table. */
    [[nodiscard]] bool available() const noexcept { return m_editor != nullptr; }

    /**
     * @brief Query or copy the active document path as UTF-8.
     *
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param buffer Caller-owned output buffer, or null for a length query when capacity is zero.
     * @param capacity Buffer size in bytes, including NUL when a buffer is supplied.
     * @return Required UTF-8 byte count excluding NUL; returns -1 when the operation/table/frame is unavailable or
     * rejected. A null buffer with zero capacity is a valid length query. A supplied buffer is NUL-terminated and
     * truncated to capacity minus one.
     * @details The wrapper forwards the caller's storage unchanged and does not allocate or retain output memory.
     * The host validates frame liveness, editor ownership and GUI-thread use.
     * @see KUA_EditorApi::ui_document_get_path
     */
    [[nodiscard]] std::int32_t document_path(editor_frame_handle editor_frame, char* buffer,
                                             std::uint32_t capacity) const noexcept
    {
        if (!m_editor || !m_editor->ui_document_get_path || !editor_frame)
            return -1;

        return m_editor->ui_document_get_path(editor_frame.value(), buffer, capacity);
    }

    /**
     * @brief Query whether the active document has unsaved changes.
     *
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @return True when modified, false when clean, or std::nullopt when the operation/table/frame is unavailable,
     * the host reports an error, or the output is outside the documented 0/1 domain.
     * @details The host returns KUA_Status separately from the int32_t modified-state output. Only
     * KUA_STATUS_OK with output 1 maps to true and output 0 maps to false; every error maps to std::nullopt.
     * The host retains responsibility for stale-handle, editor-context and GUI-thread validation.
     * @see KUA_EditorApi::ui_document_is_modified
     */
    [[nodiscard]] std::optional<bool> document_is_modified(editor_frame_handle editor_frame) const noexcept
    {
        if (!m_editor || !m_editor->ui_document_is_modified || !editor_frame)
            return std::nullopt;

        std::int32_t is_modified = -1;
        if (m_editor->ui_document_is_modified(editor_frame.value(), &is_modified) != KUA_STATUS_OK)
            return std::nullopt;
        if (is_modified == 1)
            return true;
        if (is_modified == 0)
            return false;
        return std::nullopt;
    }

    /**
     * @brief Query or copy the active root document UUID as UTF-8.
     *
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param document_uuid Caller-owned output buffer, or null for a length query when capacity is zero.
     * @param capacity Buffer size in bytes, including NUL when a buffer is supplied.
     * @return Required UTF-8 byte count excluding NUL; returns -1 when the operation/table/frame is unavailable or
     * rejected. A null buffer with zero capacity is a valid length query. A supplied buffer is NUL-terminated and
     * truncated to capacity minus one.
     * @details The returned UUID is a copied value, not a document handle. The wrapper does not allocate or retain
     * output memory.
     * @see KUA_EditorApi::ui_document_get_identity
     */
    [[nodiscard]] std::int32_t document_identity(editor_frame_handle editor_frame, char* document_uuid,
                                                 std::uint32_t capacity) const noexcept
    {
        if (!m_editor || !m_editor->ui_document_get_identity || !editor_frame)
            return -1;

        return m_editor->ui_document_get_identity(editor_frame.value(), document_uuid, capacity);
    }

    /**
     * @brief Query or copy the active Eeschema sheet-instance path as UTF-8.
     *
     * @param editor_frame Live primary Eeschema frame handle.
     * @param buffer Caller-owned output buffer, or null for a length query when capacity is zero.
     * @param capacity Buffer size in bytes, including NUL when a buffer is supplied.
     * @return Required UTF-8 byte count excluding NUL; returns -1 for an unavailable operation, non-schematic editor,
     * invalid/stale frame, an empty or unavailable active instance path, or a calling-thread violation. A null buffer
     * with zero capacity is a valid length query.
     * @details This query describes the active full sheet-instance path and does not change the active sheet.
     * @see KUA_EditorApi::ui_schematic_get_current_sheet_path
     */
    [[nodiscard]] std::int32_t current_sheet_path(editor_frame_handle editor_frame, char* buffer,
                                                  std::uint32_t capacity) const noexcept
    {
        if (!m_editor || !m_editor->ui_schematic_get_current_sheet_path || !editor_frame)
            return -1;

        return m_editor->ui_schematic_get_current_sheet_path(editor_frame.value(), buffer, capacity);
    }

    /**
     * @brief Count the full sheet-instance paths in the active root schematic.
     *
     * @param editor_frame Live primary Eeschema frame handle.
     * @param document_uuid Root schematic UUID returned by document_identity().
     * @return The snapshot path count, including the root, or std::nullopt when the table/operation/frame/document
     * is unavailable, the editor is not Eeschema, or the host rejects the call. A successful zero count remains a
     * present value and is distinct from std::nullopt.
     * @details The wrapper uses local output storage and returns a value only when the host returns status 1. The
     * host validates the document identity and GUI-thread context. The snapshot is read-only and preserves distinct
     * sheet-instance paths even when multiple instances share one SCH_SCREEN.
     * @see KUA_EditorApi::ui_schematic_get_sheet_path_count
     */
    [[nodiscard]] std::optional<std::uint32_t> sheet_path_count(editor_frame_handle editor_frame,
                                                                const char* document_uuid) const noexcept
    {
        if (!m_editor || !m_editor->ui_schematic_get_sheet_path_count || !editor_frame || !document_uuid)
            return std::nullopt;

        std::uint32_t count{};
        if (m_editor->ui_schematic_get_sheet_path_count(editor_frame.value(), document_uuid, &count) != 1)
            return std::nullopt;

        return count;
    }

    /**
     * @brief Query or copy one sheet-instance path from the current hierarchy snapshot.
     *
     * @param editor_frame Live primary Eeschema frame handle.
     * @param document_uuid Root schematic UUID returned by document_identity().
     * @param index Zero-based index in the current sheet-path snapshot.
     * @param buffer Caller-owned output buffer, or null for a length query when capacity is zero.
     * @param capacity Buffer size in bytes, including NUL when a buffer is supplied.
     * @return Required UTF-8 byte count excluding NUL, zero for an out-of-range index without modifying the buffer,
     * or -1 when the operation/table/frame/document is unavailable, the editor is not Eeschema, or the host rejects
     * the call.
     * @details A null buffer with zero capacity performs a length query. A supplied buffer is NUL-terminated and
     * may contain a truncated prefix. The index is scoped to the current hierarchy snapshot and is not durable
     * across hierarchy edits. This query does not switch the active sheet.
     * @see KUA_EditorApi::ui_schematic_get_sheet_path_at
     */
    [[nodiscard]] std::int32_t sheet_path_at(editor_frame_handle editor_frame, const char* document_uuid,
                                             std::uint32_t index, char* buffer, std::uint32_t capacity) const noexcept
    {
        if (!m_editor || !m_editor->ui_schematic_get_sheet_path_at || !editor_frame || !document_uuid)
            return -1;

        return m_editor->ui_schematic_get_sheet_path_at(editor_frame.value(), document_uuid, index, buffer, capacity);
    }

  private:
    const KUA_EditorApi* m_editor{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_CORE_CLIENT_HPP

#pragma once

/**
 * @file editor_client.hpp
 * @brief Frame-scoped C++17 access to Editor values, selection and navigation.
 */
#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kua
{
/**
 * @brief A copied document identity. Keep it together with its originating editor.
 * @details document_uuid identifies the root schematic or board. For Eeschema,
 * sheet_path is the full KIID path of one loaded sheet instance; an empty path
 * is used for PCB Editor. The same root document can be open in more than one
 * editor frame, so keep the editor_client/frame scope with this value.
 * @see item_ref
 */
struct document_scope
{
    std::string document_uuid; ///< Root schematic or board UUID.
    std::string sheet_path;    ///< Full schematic instance path, empty on a board.
};

/**
 * @brief Value address of an item. Two instances of one screen can share an item UUID.
 * @details The pair of root document UUID and full sheet-instance path is part
 * of the address. An item UUID alone is not unique across reused schematic
 * screens. This is a copied value, not a native pointer or persistent database
 * key; the host resolves it against the live document on each operation.
 * @see document_scope
 * @see item_identity
 */
struct item_ref
{
    document_scope scope; ///< Root and exact instance in which to resolve the item.
    std::string uuid;     ///< Item KIID, never a pointer or a selection index.
};

/**
 * @brief Copied native identity, valid independently of the source buffers.
 * @details class_name is the host's native item class name, not a KiCad
 * library identifier. The identity can be retained as a value, but the item
 * may be deleted or its document closed before a later query uses it.
 * @see item_ref
 * @see editor_client::selected
 */
struct item_identity
{
    item_ref item;          ///< Address for further queries or selection changes.
    std::string class_name; ///< Native class name, not a library ID.
};

/**
 * @brief Owned native schematic occurrence data including unsaved edits.
 * @details Custom fields retain order and raw expressions. The reference belongs
 * to the active sheet occurrence. No KiCad or wxWidgets pointers are retained.
 * @see editor_client::symbol
 */
struct schematic_symbol
{
    std::string root_file; ///< Root schematic file, including its directory when saved.
    std::string library;   ///< Nickname of the symbol library.
    std::string name;      ///< Library symbol name.
    std::string reference; ///< Occurrence reference designator.
    std::vector<std::pair<std::string, std::string>> fields; ///< Custom field names and raw values.
};

/**
 * @brief Axis-aligned extents in world internal units (IU). Zero area is valid.
 * @details Coordinates use KiCad world-space internal units, not screen pixels
 * or millimetres. left/top and right/bottom describe the native axis-aligned
 * bounds; an item can have a valid zero-area rectangle.
 * @see item_bounds
 */
struct world_rect
{
    double left{}, top{}, right{}, bottom{};
};

/**
 * @brief Result of resolving an item and optionally obtaining its geometry.
 * @details found is false when a well-formed item UUID is absent from the
 * requested document scope. found is true with an empty rect when the item
 * exists but has no initialized native bounding box. A nullopt returned by
 * editor_client::bounds is a query error, not either of those successful cases.
 * @see world_rect
 */
struct item_bounds
{
    bool found{};                   ///< False for an absent UUID.
    std::optional<world_rect> rect; ///< Empty if absent or the native box is uninitialized.
};

/**
 * @brief Native PCB collection sizes, independent of selection.
 * @details Counts are copied from the active PCB Editor board. They are not
 * selection counts and do not imply that individual collection members have
 * valid geometry or are visible in the current viewport.
 * @see editor_client::board_items
 */
struct board_counts
{
    std::uint64_t footprints{}, track_items{}, drawings{}, zones{};
};

/**
 * @brief Outcome of a typed editor mutation or focus request.
 * @details applied (1) means the host performed the request. not_applied (0)
 * means a valid request did not change/focus an item, commonly because it was
 * absent or had no usable geometry. error (-1) means invalid input/scope,
 * missing capability, wrong thread or host failure. Do not convert this enum
 * to a Boolean: not_applied and error are distinct outcomes.
 * @see editor_client::set_selected
 * @see editor_client::focus
 */
enum class editor_result
{
    error = -1,      ///< Invalid scope/input, unavailable capability or host failure.
    not_applied = 0, ///< Item missing, or no usable geometry for a focus request.
    applied = 1      ///< Host completed the requested operation.
};

/**
 * @brief Copied native action metadata; it does not dispatch the action.
 * @details descriptor is a value snapshot. name and group are copied UTF-8
 * strings, and group is empty when the action is ungrouped. An empty name and
 * absent descriptor denotes an out-of-range index, distinct from nullopt
 * returned when the host query fails.
 * @see editor_client::action
 */
struct action_snapshot
{
    std::optional<KUA_UiActionDescriptor> descriptor; ///< Read-only metadata, no dispatch rights.
    std::string name, group;                          ///< UTF-8 action name and optional group (empty if ungrouped).
};

namespace detail
{
/**
 * @brief Check whether a string can be passed faithfully through the null-terminated v1 ABI.
 * @details Empty strings are valid. An embedded NUL would truncate the host-visible value.
 * @param value Owning C++ string to validate.
 * @return True when the value contains no embedded NUL byte.
 */
inline bool valid_string(const std::string& value) noexcept { return value.find('\0') == std::string::npos; }

/**
 * @brief Validate the copied document address before a frame-scoped request.
 * @details The root UUID must be nonempty. The sheet path may be empty for a PCB;
 * editor-kind and native liveness are checked separately by the host.
 * @param scope Root document UUID and exact schematic instance path.
 * @return True when the UUID is usable and neither field contains an embedded NUL.
 */
inline bool valid(const document_scope& scope) noexcept
{
    return !scope.document_uuid.empty() && valid_string(scope.document_uuid) && valid_string(scope.sheet_path);
}

/**
 * @brief Validate a value address for one document item.
 * @details This checks address syntax only; it does not establish that the item
 * is still present or that the owning editor frame is live.
 * @param item Document scope and item KIID to validate.
 * @return True when the scope and nonempty UUID are safe to pass to the host.
 */
inline bool valid(const item_ref& item) noexcept
{
    return valid(item.scope) && !item.uuid.empty() && valid_string(item.uuid);
}

/**
 * @brief Translate the C ABI's applied/not-applied/error result into the C++ enum.
 * @details Only 1 and 0 have success-domain meanings; every other value is an error.
 * @param result Raw host result.
 * @return applied for 1, not_applied for 0, otherwise error.
 */
inline editor_result editor_outcome(std::int32_t result) noexcept
{
    return result == 1 ? editor_result::applied : result == 0 ? editor_result::not_applied : editor_result::error;
}

/**
 * @brief Copy a variable-length host string into an owning C++ value.
 * @details The host is queried for the required length, then read again. If the
 * length changes, the expected terminator is missing, or the host reports an
 * error, the helper rejects the snapshot instead of returning a truncated prefix.
 * @tparam Read Callable using the host's buffer-and-capacity convention.
 * @param read Host string reader.
 * @return A copied value (including a valid empty string), or nullopt on error.
 */
template <class Read> std::optional<std::string> read_text(Read read)
{
    const auto length = read(nullptr, 0);
    if (length < 0)
        return std::nullopt;
    if (length == 0)
        return std::string{};
    const auto capacity = static_cast<std::uint32_t>(length) + 1u;
    std::string value(capacity, '\x7f');
    if (read(value.data(), capacity) != length || value.find('\0') != capacity - 1u)
        return std::nullopt;
    value.pop_back();
    return value;
}

/**
 * @brief Copy one fixed-capacity C ABI output into an owning string.
 * @details v1 exact-copy operations provide no separate length query. The buffer
 * must contain a NUL terminator within its declared capacity; otherwise it is rejected.
 * @tparam N Fixed output-buffer capacity.
 * @param buffer Bounded host output buffer.
 * @return The bytes before the terminator, or nullopt for an unterminated buffer.
 */
template <std::size_t N> std::optional<std::string> copied_string(const char (&buffer)[N])
{
    const auto* end = std::char_traits<char>::find(buffer, N, '\0');
    if (!end)
        return std::nullopt;
    return std::string(buffer, end);
}

struct identity_buffers
{
    char uuid[64]{}, type[256]{}, document[64]{}, path[4096]{};

    /**
     * @brief Convert fixed-size host outputs into one owning item identity.
     * @details UUID, class name and document UUID must be present and nonempty.
     * The sheet path must be terminated but may be empty for a PCB identity.
     * @return A fully copied identity, or nullopt if any required field is invalid.
     */
    std::optional<item_identity> copy() const
    {
        auto id = copied_string(uuid);
        auto name = copied_string(type);
        auto root = copied_string(document);
        auto sheet = copied_string(path);
        if (!id || id->empty() || !name || name->empty() || !root || root->empty() || !sheet)
            return std::nullopt;
        return item_identity{{{std::move(*root), std::move(*sheet)}, std::move(*id)}, std::move(*name)};
    }
};

/**
 * @brief Normalize the host result for an item-bounds query.
 * @details With allow_missing, result 0 means the UUID is absent and returns
 * found=false. A successful result with has=0 means the item exists but has no
 * initialized geometry; that is found=true with an empty rectangle.
 * @tparam Read Callable that fills the found flag and rectangle coordinates.
 * @param read Host bounds reader.
 * @param allow_missing Whether a native not-found result is a valid query outcome.
 * @return A found/missing snapshot, or nullopt for malformed output or host failure.
 */
template <class Read> std::optional<item_bounds> read_bounds(Read read, bool allow_missing)
{
    world_rect box{};
    std::int32_t has = -1;
    const auto result = read(&has, &box.left, &box.top, &box.right, &box.bottom);
    if (allow_missing && result == 0)
        return item_bounds{};
    if (result != 1 || (has != 0 && has != 1))
        return std::nullopt;
    return item_bounds{true, has ? std::optional<world_rect>(box) : std::nullopt};
}
} // namespace detail

/**
 * @brief Borrow an Editor table and frame, without retaining a lifecycle context or model pointers.
 * @details Construct one client for the primary editor frame that owns the
 * operation. The host descriptor is borrowed for the loaded process lifetime;
 * this object stores the table pointer and opaque frame token, not a native
 * editor pointer or ownership reference. Call methods on the editor GUI
 * thread, while the frame is live and before host shutdown. The constructor
 * accepts the callback table only when the host ABI is v1 and the supplied
 * frame token is nonzero. available() reflects those construction-time
 * checks; it does not prove that the native frame remains alive later.
 *
 * Optional queries return nullopt on unavailable callbacks, invalid scope or
 * host errors. Copying strings and collections may allocate; do not let C++
 * exceptions cross a C callback boundary. Selection and hierarchy collection
 * methods make multiple host calls and are not transactional snapshots.
 * @ingroup kua_cpp_sdk
 * @see KUA_EditorApi
 * @see document_scope
 * @see item_identity
 * @example tests/native/test_kua_editor_client.cpp
 */
class editor_client final
{
  public:
    /**
     * @brief Bind to one editor frame for the lifetime of the borrowed host.
     * @param host Process-lifetime v1 descriptor, or null to make an unavailable client.
     * @param frame Primary editor token. A zero token disables all calls.
     */
    editor_client(const KUA_HostApi* host, editor_frame_handle frame) noexcept
        : m_api(host && host->abi_version == KUA_EXTENSION_ABI_V1 && frame ? host->editor : nullptr), m_frame(frame),
          m_kind(m_api ? host->editor_kind : 0u)
    {}

    /** @brief Check table and frame presence. @return True does not establish native liveness. */
    [[nodiscard]] bool available() const noexcept { return m_api != nullptr; }

    /** @brief Get the borrowed frame. @return The original opaque frame token. */
    [[nodiscard]] editor_frame_handle frame() const noexcept { return m_frame; }

    /** @brief Read the current screen or board filename. @return UTF-8, possibly empty for an unsaved file. */
    [[nodiscard]] std::optional<std::string> path() const
    {
        return text(m_api ? m_api->ui_document_get_path : nullptr);
    }

    /** @brief Read the root .kicad_sch filename, including when a child sheet is active. */
    [[nodiscard]] std::optional<std::string> root_schematic_path() const
    {
        return text(m_api ? m_api->ui_schematic_get_root_path : nullptr);
    }

    /** @brief Read the active screen's unsaved flag. @return False for clean, true for dirty, nullopt on error. */
    [[nodiscard]] std::optional<bool> modified() const noexcept
    {
        if (!m_api || !m_api->ui_document_is_modified)
            return std::nullopt;
        const auto value = m_api->ui_document_is_modified(m_frame.value());
        if (value != 0 && value != 1)
            return std::nullopt;
        return value == 1;
    }

    /** @brief Read the root identity without requiring a selection. @return Nonempty UUID or nullopt. */
    [[nodiscard]] std::optional<std::string> document_uuid() const
    {
        auto value = text(m_api ? m_api->ui_document_get_identity : nullptr);
        return value && !value->empty() ? std::move(value) : std::nullopt;
    }

    /** @brief Resolve the active document and instance. @return Scope with empty PCB path, or nullopt on failure. */
    [[nodiscard]] std::optional<document_scope> active_scope() const
    {
        auto root = document_uuid();
        if (!root)
            return std::nullopt;
        if (m_kind == KUA_EDITOR_PCB)
            return document_scope{std::move(*root), {}};
        if (m_kind != KUA_EDITOR_SCHEMATIC)
            return std::nullopt;
        auto sheet = text(m_api->ui_schematic_get_current_sheet_path);
        if (!sheet || sheet->empty())
            return std::nullopt;
        return document_scope{std::move(*root), std::move(*sheet)};
    }

    /**
     * @brief Copy every loaded schematic instance in native order, preserving shared screens.
     * @details Each string is a full KIID path beneath the supplied root. Distinct instances remain distinct even
     * when they share one SCH_SCREEN. The index order is the host's current reconstructed hierarchy order; it is
     * a copied value list, not a navigation command or durable index. The count and indexed reads are separate
     * host calls, so hierarchy edits during enumeration may make the operation fail or leave a stale snapshot.
     * @param root Root schematic UUID from document_uuid(); it must belong to this editor frame.
     * @return All copied paths, or nullopt if the capability, root, count or any indexed read fails. No sheet is
     * activated.
     */
    [[nodiscard]] std::optional<std::vector<std::string>> sheet_paths(const std::string& root) const
    {
        std::uint32_t count{};
        if (!m_api || !m_api->ui_schematic_get_sheet_path_count || !m_api->ui_schematic_get_sheet_path_at ||
            root.empty() || !detail::valid_string(root) ||
            m_api->ui_schematic_get_sheet_path_count(m_frame.value(), root.c_str(), &count) != 1)
            return std::nullopt;
        std::vector<std::string> paths;
        for (std::uint32_t i = 0; i < count; ++i) {
            auto path = detail::read_text([&](char* out, std::uint32_t capacity) {
                return m_api->ui_schematic_get_sheet_path_at(m_frame.value(), root.c_str(), i, out, capacity);
            });
            if (!path || path->empty())
                return std::nullopt;
            paths.push_back(std::move(*path));
        }
        return paths;
    }

    /** @brief Count board collections. @return All four native counts, or nullopt outside a live PCB frame. */
    [[nodiscard]] std::optional<board_counts> board_items() const noexcept
    {
        board_counts counts{};
        if (!m_api || !m_api->ui_board_get_item_counts ||
            m_api->ui_board_get_item_counts(m_frame.value(), &counts.footprints, &counts.track_items, &counts.drawings,
                                            &counts.zones) != 1)
            return std::nullopt;
        return counts;
    }

    /** @brief Count selected items. @return Zero for an empty selection, nullopt on failure. */
    [[nodiscard]] std::optional<std::uint32_t> selection_count() const noexcept
    {
        return count(m_api ? m_api->ui_selection_get_count : nullptr);
    }

    /**
     * @brief Copy one selected item's scoped identity in a single host call.
     * @details index is meaningful only for the current selection ordering. A later selection change can make the
     * same index refer to a different item; prefer the returned item_ref when querying an already-copied identity.
     * @param index Zero-based index in the editor's current native selection.
     * @return The copied identity, or nullopt on error including an invalid index, stale selection or insufficient
     * buffer.
     */
    [[nodiscard]] std::optional<item_identity> selected(std::uint32_t index) const
    {
        detail::identity_buffers out;
        if (!m_api || !m_api->ui_selection_get_item_identity ||
            m_api->ui_selection_get_item_identity(m_frame.value(), index, out.uuid, sizeof(out.uuid), out.type,
                                                  sizeof(out.type), out.document, sizeof(out.document), out.path,
                                                  sizeof(out.path)) != 1)
            return std::nullopt;
        return out.copy();
    }

    /**
     * @brief Copy the current selection in native index order.
     * @details Reads the count, then copies each indexed identity separately.
     * This is not an atomic snapshot: the user may change selection between
     * host calls. The result is all copied entries or nullopt if an indexed
     * read fails; no partial vector is returned. Use observe() to be notified
     * of coalesced changes, then query again when an up-to-date view is needed.
     * @return All identities copied during the read, or nullopt on an invalid
     * frame, unavailable callback, or failed indexed read.
     * @see observe
     * @see selected
     */
    [[nodiscard]] std::optional<std::vector<item_identity>> selection() const
    {
        const auto size = selection_count();
        if (!size)
            return std::nullopt;
        std::vector<item_identity> items;
        for (std::uint32_t i = 0; i < *size; ++i) {
            auto entry = selected(i);
            if (!entry)
                return std::nullopt;
            items.push_back(std::move(*entry));
        }
        return items;
    }

    /**
     * @brief Observe coalesced selection changes on this frame.
     * @param callback Non-null GUI callback. It must not throw across the C ABI.
     * @param data Borrowed context, nullable. Keep alive until removal or frame close and all active calls return.
     * @return A non-owning token for unobserve(), or nullopt if registration or
     * paired removal is unavailable.
     * @details Notifications are sampled/coalesced by the host rather than
     * delivered for every low-level input event. KUA revokes the token when
     * frame close begins, even if KiCad later vetoes that close. The current C
     * ABI has no close-cancelled notification; if the frame remains open after
     * a veto, the extension must explicitly subscribe again. Keep data alive
     * through any callback already in progress.
     * @see KUA_UiSelectionEventCallback
     * @see unobserve
     */
    [[nodiscard]] std::optional<selection_observer_token> observe(KUA_UiSelectionEventCallback callback,
                                                                  void* data = nullptr) const
    {
        if (!m_api || !m_api->ui_selection_observe || !m_api->ui_selection_unobserve || !callback)
            return std::nullopt;
        const selection_observer_token token(m_api->ui_selection_observe(m_frame.value(), callback, data));
        if (!token)
            return std::nullopt;
        return token;
    }

    /**
     * @brief Revoke a selection observer on the GUI thread.
     * @param token Token from this host. Frame close revokes tokens even if vetoed.
     * @return True only when the host confirms removal. False also covers an
     * already-revoked/stale token; it does not mean the observer is still active.
     * @details A frame-close revocation occurs at close-begin. If KiCad later
     * vetoes the close and the frame remains alive, observe() must be called
     * again to resume selection notifications.
     */
    [[nodiscard]] bool unobserve(selection_observer_token token) const noexcept
    {
        return m_api && m_api->ui_selection_unobserve && token && m_api->ui_selection_unobserve(token.value()) == 1;
    }

    /**
     * @brief Look up a native class on any loaded instance without switching sheets.
     * @param item Full document and instance address.
     * @return Empty string for an absent item, nullopt for a host or scope error.
     */
    [[nodiscard]] std::optional<std::string> item_class(const item_ref& item) const
    {
        if (!m_api || !m_api->ui_document_get_item_class || !detail::valid(item))
            return std::nullopt;
        return detail::read_text([&](char* buffer, std::uint32_t capacity) {
            return m_api->ui_document_get_item_class(m_frame.value(), item.scope.document_uuid.c_str(),
                                                     item.scope.sheet_path.c_str(), item.uuid.c_str(), buffer,
                                                     capacity);
        });
    }

    /**
     * @brief Read one symbol directly from the current schematic without IPC.
     * @param item Full document and active sheet address. A selected root-sheet
     * occurrence may carry an empty path; it is resolved only when the live
     * active path is exactly "/root".
     * @return Owned values or nullopt for a stale, missing or unsupported symbol.
     * @details Requires a matching 0.1.2 host. Read on the editor GUI thread.
     * Empty paths on nested sheets and PCB are rejected; an explicit nonempty
     * path is passed unchanged for the host to validate against the active sheet.
     * @see KUA_EditorApi::ui_schematic_read_symbol
     */
    [[nodiscard]] std::optional<schematic_symbol> symbol(const item_ref& item) const
    {
        if (!m_api || !m_api->ui_schematic_read_symbol || m_kind != KUA_EDITOR_SCHEMATIC || !detail::valid(item))
            return std::nullopt;

        std::string sheet_path = item.scope.sheet_path;
        if (sheet_path.empty()) {
            const auto active_sheet = text(m_api->ui_schematic_get_current_sheet_path);
            if (!active_sheet || *active_sheet != "/root")
                return std::nullopt;
            sheet_path = *active_sheet;
        }

        std::optional<schematic_symbol> result;
        const auto copy = [](const KUA_SchematicSymbolView* view, void* context) noexcept -> int32_t {
            if (!view || !view->root_file || !view->library || !view->name || !view->reference ||
                (view->field_count && !view->fields))
                return 0;
            try {
                schematic_symbol value{view->root_file, view->library, view->name, view->reference, {}};
                for (uint32_t i = 0; i < view->field_count; ++i) {
                    const auto& field = view->fields[i];
                    if (!field.name || !field.value)
                        return 0;
                    value.fields.emplace_back(field.name, field.value);
                }
                *static_cast<std::optional<schematic_symbol>*>(context) = std::move(value);
                return 1;
            } catch (...) {
                return 0;
            }
        };
        if (m_api->ui_schematic_read_symbol(m_frame.value(), item.scope.document_uuid.c_str(), sheet_path.c_str(),
                                            item.uuid.c_str(), copy, &result) != 1)
            return std::nullopt;
        return result;
    }

    /**
     * @brief Copy an item's bounds on any loaded instance without changing selection.
     * @param item Full document and instance address.
     * @return Found flag and optional geometry in IU, or nullopt on failure.
     */
    [[nodiscard]] std::optional<item_bounds> bounds(const item_ref& item) const noexcept
    {
        if (!m_api || !m_api->ui_document_get_item_bounds || !detail::valid(item))
            return std::nullopt;
        return detail::read_bounds(
            [&](auto... outputs) {
                return m_api->ui_document_get_item_bounds(m_frame.value(), item.scope.document_uuid.c_str(),
                                                          item.scope.sheet_path.c_str(), item.uuid.c_str(), outputs...);
            },
            true);
    }

    /**
     * @brief Read native bounds by selection index.
     * @param index Zero-based current selection index.
     * @return An optional box in IU inside a successful result, or nullopt on failure.
     */
    [[nodiscard]] std::optional<item_bounds> selection_bounds(std::uint32_t index) const noexcept
    {
        if (!m_api || !m_api->ui_selection_get_item_bounds)
            return std::nullopt;
        return detail::read_bounds(
            [&](auto... outputs) { return m_api->ui_selection_get_item_bounds(m_frame.value(), index, outputs...); },
            false);
    }

    /**
     * @brief Change one item's selection state without invoking an interactive tool.
     * @param item Item address on the displayed sheet or current board.
     * @param selected True to select, false to deselect.
     * @return Applied, not_applied for a missing item, or error.
     */
    [[nodiscard]] editor_result set_selected(const item_ref& item, bool selected) const noexcept
    {
        if (!m_api || !m_api->ui_selection_set_item_selected || !detail::valid(item))
            return editor_result::error;
        return detail::editor_outcome(
            m_api->ui_selection_set_item_selected(m_frame.value(), item.scope.document_uuid.c_str(),
                                                  item.scope.sheet_path.c_str(), item.uuid.c_str(), selected ? 1 : 0));
    }

    /**
     * @brief Clear the active selection.
     * @param scope Expected active root and exact sheet, or board and empty path.
     * @return Applied even if already empty, or error. Zero is not success.
     */
    [[nodiscard]] editor_result clear_selection(const document_scope& scope) const noexcept
    {
        if (!m_api || !m_api->ui_selection_clear || !detail::valid(scope))
            return editor_result::error;
        return m_api->ui_selection_clear(m_frame.value(), scope.document_uuid.c_str(), scope.sheet_path.c_str()) == 1
                   ? editor_result::applied
                   : editor_result::error;
    }

    /**
     * @brief Fit a single item in the active view, leaving selection unchanged.
     * @param item Address on the displayed sheet or current board.
     * @param margin Fraction of the view reserved on each side in [0, 0.5).
     * @return Applied, not_applied for missing or unusable geometry, or error.
     */
    [[nodiscard]] editor_result focus(const item_ref& item, double margin = 0.1) const noexcept
    {
        if (!m_api || !m_api->ui_document_focus_item || !detail::valid(item) || !(margin >= 0 && margin < 0.5))
            return editor_result::error;
        return detail::editor_outcome(m_api->ui_document_focus_item(m_frame.value(), item.scope.document_uuid.c_str(),
                                                                    item.scope.sheet_path.c_str(), item.uuid.c_str(),
                                                                    margin));
    }

    /**
     * @brief Fit several items together with one host request.
     * @param items One to 256 addresses sharing the active document and instance.
     * @param margin Fraction of the view reserved on each side in [0, 0.5).
     * @return Applied, not_applied for missing or unusable geometry, or error. Mixed scopes never reach the host.
     */
    [[nodiscard]] editor_result focus(const std::vector<item_ref>& items, double margin = 0.1) const noexcept
    {
        std::array<const char*, 256> ids{};
        if (!m_api || !m_api->ui_document_focus_items || items.empty() || items.size() > ids.size() ||
            !(margin >= 0 && margin < 0.5))
            return editor_result::error;
        const auto& scope = items.front().scope;
        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto& item = items[i];
            if (!detail::valid(item) || item.scope.document_uuid != scope.document_uuid ||
                item.scope.sheet_path != scope.sheet_path)
                return editor_result::error;
            ids[i] = item.uuid.c_str();
        }
        return detail::editor_outcome(m_api->ui_document_focus_items(m_frame.value(), scope.document_uuid.c_str(),
                                                                     scope.sheet_path.c_str(), ids.data(),
                                                                     static_cast<std::uint32_t>(items.size()), margin));
    }

    /** @brief Open or activate the native Symbol Editor. @return Borrowed root token or nullopt. No symbol is loaded.
     */
    [[nodiscard]] std::optional<window_handle> open_symbol_editor() const noexcept
    {
        if (!m_api || !m_api->ui_symbol_editor_open)
            return std::nullopt;
        const window_handle root(m_api->ui_symbol_editor_open(m_frame.value()));
        return root ? std::optional<window_handle>(root) : std::nullopt;
    }

    /**
     * @brief Activate a specific library item after verifying its backing file.
     * @param library Library nickname in the owning project's table.
     * @param name Exact symbol name.
     * @param file Absolute UTF-8 path to the catalog.
     * @return Borrowed Symbol Editor root on success, nullopt if unavailable, unsafe or rejected.
     * @see KUA_EditorApi::ui_symbol_editor_open_symbol
     */
    [[nodiscard]] std::optional<window_handle> open_library_symbol(const std::string& library, const std::string& name,
                                                                   const std::string& file) const noexcept
    {
        if (!m_api || !m_api->ui_symbol_editor_open_symbol || library.empty() || name.empty() || file.empty() ||
            library.size() > 255 || name.size() > 255 || file.size() > 4095 || !detail::valid_string(library) ||
            !detail::valid_string(name) || !detail::valid_string(file))
            return std::nullopt;
        const window_handle root(
            m_api->ui_symbol_editor_open_symbol(m_frame.value(), library.c_str(), name.c_str(), file.c_str()));
        return root ? std::optional<window_handle>(root) : std::nullopt;
    }

    /** @brief Count native action descriptors. @return Count including zero, or nullopt on failure. */
    [[nodiscard]] std::optional<std::uint32_t> action_count() const noexcept
    {
        return count(m_api ? m_api->ui_action_get_count : nullptr);
    }

    /**
     * @brief Copy action metadata without executing it.
     * @param index Zero-based action index.
     * @return Empty descriptor for a missing index, nullopt on failure including oversized strings.
     */
    [[nodiscard]] std::optional<action_snapshot> action(std::uint32_t index) const
    {
        if (!m_api || !m_api->ui_action_get_descriptor)
            return std::nullopt;
        KUA_UiActionDescriptor value{};
        char name[1024]{}, group[1024]{};
        const auto result =
            m_api->ui_action_get_descriptor(m_frame.value(), index, &value, name, sizeof(name), group, sizeof(group));
        if (result == 0)
            return action_snapshot{};
        auto n = detail::copied_string(name);
        auto g = detail::copied_string(group);
        if (result != 1 || !n || !g)
            return std::nullopt;
        return action_snapshot{value, std::move(*n), std::move(*g)};
    }

  private:
    std::optional<std::string> text(decltype(KUA_EditorApi::ui_document_get_path) read) const
    {
        if (!read)
            return std::nullopt;
        return detail::read_text(
            [&](char* out, std::uint32_t capacity) { return read(m_frame.value(), out, capacity); });
    }

    std::optional<std::uint32_t> count(decltype(KUA_EditorApi::ui_selection_get_count) read) const noexcept
    {
        if (!read)
            return std::nullopt;
        const auto value = read(m_frame.value());
        if (value < 0)
            return std::nullopt;
        return static_cast<std::uint32_t>(value);
    }

    const KUA_EditorApi* m_api{};
    editor_frame_handle m_frame{};
    std::uint32_t m_kind{};
};
} // namespace kua

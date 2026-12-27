#pragma once

/**
 * @file editor_client.hpp
 * @brief Frame-scoped C++17 access to Editor values, project net classes, selection and navigation.
 * @details Queries return owned strings, scalars and snapshots. No KiCad-owned model object or host buffer escapes.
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
/** @brief A copied document identity. Keep it together with its originating editor. */
struct document_scope
{
    std::string document_uuid; ///< Root schematic or board UUID.
    std::string sheet_path;    ///< Full schematic instance path, empty on a board.
};

/** @brief Value address of an item. Two instances of one screen can share an item UUID. */
struct item_ref
{
    document_scope scope; ///< Root and exact instance in which to resolve the item.
    std::string uuid;     ///< Item KIID, never a pointer or a selection index.
};

/** @brief Copied native identity, valid independently of the source buffers. */
struct item_identity
{
    item_ref item;          ///< Address for further queries or selection changes.
    std::string class_name; ///< Native class name, not a library ID.
};

/** @brief Axis-aligned extents in world internal units (IU). Zero area is valid. */
struct world_rect
{
    double left{}, top{}, right{}, bottom{};
};

/** @brief A successful bounds query can miss the item or find an item without geometry. */
struct item_bounds
{
    bool found{};                   ///< False for an absent UUID.
    std::optional<world_rect> rect; ///< Empty if absent or the native box is uninitialized.
};

/** @brief Native PCB collection sizes, independent of selection. */
struct board_counts
{
    std::uint64_t footprints{}, track_items{}, drawings{}, zones{};
};

/** @brief Copied explicit electrical values from one project net class, in raw internal units (IU). */
struct net_class_properties
{
    bool is_default{};                     ///< True only for the project default class.
    std::int32_t clearance_iu{-1};         ///< Explicit clearance, or -1 when unspecified.
    std::int32_t track_width_iu{-1};       ///< Explicit track width, or -1 when unspecified.
    std::int32_t via_diameter_iu{-1};      ///< Explicit via diameter, or -1 when unspecified.
    std::int32_t via_drill_iu{-1};         ///< Explicit via drill diameter, or -1 when unspecified.
    std::int32_t microvia_diameter_iu{-1}; ///< Explicit microvia diameter, or -1 when unspecified.
    std::int32_t microvia_drill_iu{-1};    ///< Explicit microvia drill diameter, or -1 when unspecified.
    std::int32_t diff_pair_width_iu{-1};   ///< Explicit differential-pair width, or -1 when unspecified.
    std::int32_t diff_pair_gap_iu{-1};     ///< Explicit differential-pair gap, or -1 when unspecified.
    std::int32_t diff_pair_via_gap_iu{-1}; ///< Explicit differential-pair via gap, or -1 when unspecified.
};

/** @brief A named, copied project net class; no KiCad-owned object is retained. */
struct net_class_snapshot
{
    std::string name;                ///< Native class name.
    net_class_properties properties; ///< Explicit values in IU; -1 means the class leaves that dimension unset.
};

/** @brief Stable KUA key for a built-in symbol or footprint field. */
enum class builtin_field_kind : std::uint32_t
{
    reference = KUA_UI_DOCUMENT_FIELD_REFERENCE,    ///< Reference field.
    value = KUA_UI_DOCUMENT_FIELD_VALUE,            ///< Value field.
    footprint = KUA_UI_DOCUMENT_FIELD_FOOTPRINT,    ///< Schematic symbol footprint field.
    datasheet = KUA_UI_DOCUMENT_FIELD_DATASHEET,    ///< Datasheet field.
    description = KUA_UI_DOCUMENT_FIELD_DESCRIPTION ///< Description field.
};

/**
 * @brief A copied raw value for one built-in schematic-symbol or PCB-footprint field.
 * @details The found flag distinguishes a missing/inapplicable field from a present field whose stored value is empty.
 * The value is the raw stored EDA_TEXT text; it is not inherited, variant-resolved or display-defaulted.
 */
struct builtin_field_snapshot
{
    bool found{};      ///< True when the requested stored field exists on the addressed item.
    std::string value; ///< Raw UTF-8 field text; empty when absent or stored as an empty string.
};

/** @brief Native mutation or focus outcome. No implicit success from a nonzero error code. */
enum class editor_result
{
    error = -1,      ///< Invalid scope/input, unavailable capability or host failure.
    not_applied = 0, ///< Item missing, or no usable geometry for a focus request.
    applied = 1      ///< Host completed the requested operation.
};

/** @brief Copied action metadata. An empty name with no descriptor denotes a missing index. */
struct action_snapshot
{
    std::optional<KUA_UiActionDescriptor> descriptor; ///< Read-only metadata, no dispatch rights.
    std::string name, group;                          ///< UTF-8 action name and optional group (empty if ungrouped).
};

namespace detail
{
inline bool valid_string(const std::string& value) noexcept { return value.find('\0') == std::string::npos; }

inline bool valid(const document_scope& scope) noexcept
{
    return !scope.document_uuid.empty() && valid_string(scope.document_uuid) && valid_string(scope.sheet_path);
}

inline bool valid(const item_ref& item) noexcept
{
    return valid(item.scope) && !item.uuid.empty() && valid_string(item.uuid);
}

inline editor_result editor_outcome(std::int32_t result) noexcept
{
    return result == 1 ? editor_result::applied : result == 0 ? editor_result::not_applied : editor_result::error;
}

// A changed length between calls is not a coherent snapshot. Never return a truncated prefix.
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

// v1 exact-copy operations provide no length query. Use bounded outputs and reject
// malformed success responses before converting anything to owning C++ strings.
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
 * @details Call on the GUI thread before shutdown. The host checks liveness and scope on each call.
 * Missing callbacks and invalid results fail closed. Optional queries return nullopt on errors.
 * Copying strings or collections may allocate. Do not let exceptions cross C callbacks.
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
     * @param root Root schematic UUID from document_uuid().
     * @return All full paths, or nullopt if any count or indexed read fails. No sheet is activated.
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

    /**
     * @brief Copy all project net classes and their explicit electrical properties.
     * @details Index zero is the default class; other classes follow the native lexical name order. Each property
     * is a raw internal-unit (IU) value, with -1 meaning that the class does not explicitly set that dimension.
     * No inheritance, net assignment, composite class or board-resolved value is calculated. The snapshot uses
     * a count followed by indexed name/property reads; any missing callback, invalid value or inconsistent read
     * fails the entire operation rather than returning a partial list. Returned strings and scalar values are
     * owned by the caller and remain independent of KiCad storage.
     * @return An empty vector when no project net settings are loaded, the complete copied list on success, or
     * nullopt when the frame/thread/capability is unavailable or the snapshot changes during copying.
     * @see examples/c/project-netclass-inspector/project_netclass_inspector.c
     */
    [[nodiscard]] std::optional<std::vector<net_class_snapshot>> project_net_classes() const
    {
        if (!m_api || !m_api->ui_project_get_net_class_count || !m_api->ui_project_get_net_class_name ||
            !m_api->ui_project_get_net_class_properties)
            return std::nullopt;

        const auto count = m_api->ui_project_get_net_class_count(m_frame.value());
        if (count < 0)
            return std::nullopt;

        std::vector<net_class_snapshot> classes;
        classes.reserve(static_cast<std::size_t>(count));
        for (std::int32_t index = 0; index < count; ++index) {
            auto name = detail::read_text([&](char* buffer, std::uint32_t capacity) {
                return m_api->ui_project_get_net_class_name(m_frame.value(), static_cast<std::uint32_t>(index), buffer,
                                                            capacity);
            });
            if (!name || name->empty())
                return std::nullopt;

            KUA_NetClassProperties raw{};
            if (m_api->ui_project_get_net_class_properties(m_frame.value(), static_cast<std::uint32_t>(index), &raw) !=
                    1 ||
                (raw.is_default != 0 && raw.is_default != 1) || raw.is_default != (index == 0 ? 1 : 0))
                return std::nullopt;

            net_class_properties properties{raw.is_default == 1,     raw.clearance_iu,       raw.track_width_iu,
                                            raw.via_diameter_iu,     raw.via_drill_iu,       raw.microvia_diameter_iu,
                                            raw.microvia_drill_iu,   raw.diff_pair_width_iu, raw.diff_pair_gap_iu,
                                            raw.diff_pair_via_gap_iu};
            classes.push_back({std::move(*name), properties});
        }
        return classes;
    }

    /** @brief Count selected items. @return Zero for an empty selection, nullopt on failure. */
    [[nodiscard]] std::optional<std::uint32_t> selection_count() const noexcept
    {
        return count(m_api ? m_api->ui_selection_get_count : nullptr);
    }

    /**
     * @brief Copy one selected item's scoped identity in a single host call.
     * @param index Zero-based current selection index.
     * @return The identity, or nullopt on error including an invalid index or insufficient buffer.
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

    /** @brief Copy the current selection. @return All identities or nullopt, never a partial list. */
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
     * @return A non-owning token for unobserve(), or nullopt if registration or its paired removal is unavailable.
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
     * @return True only when the host confirms removal.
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
     * @brief Read one built-in field from an item in the active document and sheet.
     * @details This copies the raw stored EDA_TEXT value. It does not resolve inherited/project values,
     * variant overrides, display defaults or custom user fields. Eeschema requires the supplied sheet path
     * to be the currently active full sheet-instance path; PCB uses an empty sheet path. The returned
     * std::string owns its copied bytes and remains independent of host buffers and subsequent editor calls.
     * The accessor makes a length query followed by a copy and rejects changed field availability/length or
     * malformed output.
     * @param item Full document and instance address.
     * @param kind One of the stable KUA built-in keys; footprint is stored only on schematic symbols.
     * @return A snapshot with found=false for a missing/inapplicable item or field; nullopt for invalid scope,
     * unavailable API, wrong thread, or inconsistent host output.
     * @see KUA_UiDocumentFieldKind
     */
    [[nodiscard]] std::optional<builtin_field_snapshot> builtin_field(const item_ref& item,
                                                                      builtin_field_kind kind) const
    {
        if (!m_api || !m_api->ui_document_get_builtin_field_value || !detail::valid(item))
            return std::nullopt;

        std::uint32_t native_kind = 0;
        switch (kind) {
        case builtin_field_kind::reference:
        case builtin_field_kind::value:
        case builtin_field_kind::footprint:
        case builtin_field_kind::datasheet:
        case builtin_field_kind::description:
            native_kind = static_cast<std::uint32_t>(kind);
            break;
        default:
            return std::nullopt;
        }

        const auto read = [&](std::int32_t* found, char* buffer, std::uint32_t capacity) {
            return m_api->ui_document_get_builtin_field_value(m_frame.value(), item.scope.document_uuid.c_str(),
                                                              item.scope.sheet_path.c_str(), item.uuid.c_str(),
                                                              native_kind, found, buffer, capacity);
        };

        std::int32_t found = -1;
        const auto length = read(&found, nullptr, 0);
        if (length < 0 || (found != 0 && found != 1) || (found == 0 && length != 0))
            return std::nullopt;
        if (found == 0)
            return builtin_field_snapshot{false, {}};

        const auto capacity = static_cast<std::uint32_t>(length) + 1u;
        std::string value(capacity, '\x7f');
        std::int32_t copied_found = -1;
        if (read(&copied_found, value.data(), capacity) != length || copied_found != 1 ||
            value.find('\0') != value.size() - 1u)
            return std::nullopt;

        value.pop_back();
        return builtin_field_snapshot{true, std::move(value)};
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

#pragma once

/**
 * @file preview_client.hpp
 * @brief Typed C++17 client for independent native KiCad preview widgets.
 *
 * @details One preview_client creates renderer-specific preview_widget values beneath a caller-owned KUA window.
 * Content is supplied through typed value descriptors. The host retains copied source/model state and native GAL
 * objects. preview_widget::window() returns the tracked child-window handle for sizer, notebook and AUI composition.
 * fit(), refresh() and viewport access are renderer-neutral operations. The preview widget owns no native pointer,
 * and its destructor performs no GUI call; explicitly call destroy() on the GUI thread for early teardown. Parent and
 * editor destruction invalidate both preview and child-window handles.
 *
 * ABI v1 defines four renderer kinds. An optional CMake source overlay compiles private, versioned bridge
 * translation units into the matching Eeschema and PCBNew KIFACE object libraries so the SDK can construct
 * KiCad's existing native preview controls without importing their private C++ symbols into the KUA proxy.
 * Stock prebuilt KIFACEs do not contain the bridge and return unsupported. Exact-source compilation and live
 * interaction validation are tracked separately. No raster, screenshot or alternate renderer is substituted.
 *
 * @see KUA_PreviewApi
 * @see examples/cpp/native-previews/native_previews.cpp
 * @ingroup kua_cpp_sdk
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace kua
{

/** @brief Renderer kind used to create one native preview widget. */
enum class preview_kind : std::uint32_t
{
    symbol = KUA_PREVIEW_SYMBOL,
    schematic = KUA_PREVIEW_SCHEMATIC,
    footprint = KUA_PREVIEW_FOOTPRINT,
    pcb_layout = KUA_PREVIEW_PCB_LAYOUT
};

/** @brief Strong C++ body-style selector for native symbol previews. */
enum class preview_symbol_body_style : std::uint32_t
{
    normal = KUA_PREVIEW_SYMBOL_BODY_NORMAL,
    demorgan = KUA_PREVIEW_SYMBOL_BODY_DEMORGAN
};

/** @brief Renderer-neutral creation options; ABI v1 currently accepts flags == 0. */
struct preview_options
{
    std::uint32_t flags{};
};

/** @brief Typed value identifying one symbol library item and the body/unit to display. */
struct symbol_preview_source
{
    std::string library_nickname; ///< Configured nickname or absolute .kicad_sym path.
    std::string symbol_name;      ///< Exact symbol item name.
    std::int32_t unit{1};         ///< One-based symbol unit.
    preview_symbol_body_style body_style{preview_symbol_body_style::normal};
};

/** @brief Typed value identifying a root schematic and the project context for its hierarchy. */
struct schematic_preview_source
{
    std::string project_path;        ///< Path to the owning .kicad_pro file.
    std::string root_schematic_path; ///< Path to the root .kicad_sch file.
};

/** @brief Typed value identifying one configured footprint-library item. */
struct footprint_preview_source
{
    std::string library_nickname; ///< Configured footprint library nickname.
    std::string footprint_name;   ///< Exact footprint item name.
};

/** @brief Typed value identifying an independent PCB layout snapshot. */
struct pcb_layout_preview_source
{
    std::string project_path; ///< Path to the owning .kicad_pro file.
    std::string board_path;   ///< Path to the .kicad_pcb board snapshot.
};

/** @brief Discriminated source value accepted by preview_widget::load(). */
using preview_source =
    std::variant<symbol_preview_source, schematic_preview_source, footprint_preview_source, pcb_layout_preview_source>;

/** @brief Copied GAL camera state; center is world IU and scale is the native GAL scale factor. */
struct preview_viewport
{
    double center_x_iu{};
    double center_y_iu{};
    double scale{1.0};
};

/**
 * @brief Result of loading, fitting, refreshing, changing the viewport or destroying a preview.
 * @details not_applied represents a well-formed source that the native renderer could not load (for example a missing
 * library item). error means invalid input, wrong preview kind, stale handle, unavailable operation or host failure.
 */
enum class preview_status : std::int32_t
{
    error = -1,
    not_applied = 0,
    applied = 1
};

/** @brief Outcome of attempting to create one native preview renderer. */
enum class preview_create_status : std::int32_t
{
    error = -1,      ///< Invalid context/options or native creation failure.
    unsupported = 0, ///< No KiCad-native factory for this renderer in the current host build.
    created = 1      ///< A native widget and tracked child-window handle were returned.
};

namespace detail
{
inline bool valid_preview_string(const std::string& value, std::size_t maximum = 4095) noexcept
{
    return !value.empty() && value.size() <= maximum && value.find('\0') == std::string::npos;
}

inline preview_status preview_outcome(std::int32_t value) noexcept
{
    return value == 1 ? preview_status::applied : value == 0 ? preview_status::not_applied : preview_status::error;
}

inline bool valid_viewport(const preview_viewport& viewport) noexcept
{
    return std::isfinite(viewport.center_x_iu) && std::isfinite(viewport.center_y_iu) &&
           std::isfinite(viewport.scale) && viewport.scale > 0.0;
}

template <typename Source> constexpr preview_kind source_kind() noexcept
{
    if constexpr (std::is_same_v<Source, symbol_preview_source>)
        return preview_kind::symbol;
    else if constexpr (std::is_same_v<Source, schematic_preview_source>)
        return preview_kind::schematic;
    else if constexpr (std::is_same_v<Source, footprint_preview_source>)
        return preview_kind::footprint;
    else
        return preview_kind::pcb_layout;
}
} // namespace detail

/**
 * @brief Non-owning typed client for one host-created native preview widget.
 *
 * @details The preview token remains owned by the host and the child window by its native parent. This object is
 * move-constructible and non-copyable, but it does not destroy the preview in its destructor. Call destroy() on the
 * GUI thread when closing the widget before its parent is destroyed. If the parent or window is destroyed by another
 * owner, subsequent calls fail through host stale-handle validation.
 *
 * @see preview_client
 * @see KUA_PreviewApi
 * @example tests/native/test_kua_preview_client.cpp
 */
class preview_widget final
{
  public:
    preview_widget() noexcept = default;
    preview_widget(const preview_widget&) = delete;
    preview_widget& operator=(const preview_widget&) = delete;
    preview_widget(preview_widget&& other) noexcept
        : m_api(std::exchange(other.m_api, nullptr)), m_handle(std::exchange(other.m_handle, preview_handle{})),
          m_window(std::exchange(other.m_window, window_handle{})), m_kind(other.m_kind)
    {}
    preview_widget& operator=(preview_widget&&) = delete;

    /** @brief Test whether this value carries a preview token; this is not a host liveness query. */
    [[nodiscard]] explicit operator bool() const noexcept { return m_api && static_cast<bool>(m_handle); }

    /** @brief Return the renderer kind selected at creation. */
    [[nodiscard]] preview_kind kind() const noexcept { return m_kind; }

    /** @brief Return the tracked native child window for KUA sizer/notebook/AUI composition. */
    [[nodiscard]] window_handle window() const noexcept { return m_window; }

    /** @brief Return the opaque preview token for diagnostics or direct C ABI calls. */
    [[nodiscard]] preview_handle handle() const noexcept { return m_handle; }

    /**
     * @brief Load a typed symbol source into the independent Eeschema symbol preview.
     * @param source Library nickname, item, one-based unit and native body style.
     * @return applied on success; error for unsupported renderer, wrong kind, stale handle or invalid source.
     * @see KUA_PreviewApi::ui_preview_load_symbol
     */
    [[nodiscard]] preview_status load(const symbol_preview_source& source) const noexcept
    {
        if (!m_api || m_kind != preview_kind::symbol || !m_api->ui_preview_load_symbol ||
            !detail::valid_preview_string(source.library_nickname) ||
            !detail::valid_preview_string(source.symbol_name, 255) || source.unit < 1)
            return preview_status::error;
        return detail::preview_outcome(m_api->ui_preview_load_symbol(m_handle.value(), source.library_nickname.c_str(),
                                                                     source.symbol_name.c_str(), source.unit,
                                                                     static_cast<std::uint32_t>(source.body_style)));
    }

    /**
     * @brief Load a root schematic with its hierarchy into the independent Eeschema preview.
     * @param source Project path and root schematic path.
     * @return applied on success; not_applied when a valid path cannot be opened; error for invalid kind/source.
     * @see KUA_PreviewApi::ui_preview_load_schematic
     */
    [[nodiscard]] preview_status load(const schematic_preview_source& source) const noexcept
    {
        if (!m_api || m_kind != preview_kind::schematic || !m_api->ui_preview_load_schematic ||
            !detail::valid_preview_string(source.project_path) ||
            !detail::valid_preview_string(source.root_schematic_path))
            return preview_status::error;
        return detail::preview_outcome(m_api->ui_preview_load_schematic(m_handle.value(), source.project_path.c_str(),
                                                                        source.root_schematic_path.c_str()));
    }

    /**
     * @brief Load one configured library footprint into the native PCB footprint preview.
     * @param source Configured footprint-library nickname and exact item name.
     * @return applied on success; not_applied when the configured library item is missing; error on invalid
     * kind/source.
     * @see KUA_PreviewApi::ui_preview_load_footprint
     */
    [[nodiscard]] preview_status load(const footprint_preview_source& source) const noexcept
    {
        if (!m_api || m_kind != preview_kind::footprint || !m_api->ui_preview_load_footprint ||
            !detail::valid_preview_string(source.library_nickname, 255) ||
            !detail::valid_preview_string(source.footprint_name, 255))
            return preview_status::error;
        return detail::preview_outcome(m_api->ui_preview_load_footprint(
            m_handle.value(), source.library_nickname.c_str(), source.footprint_name.c_str()));
    }

    /**
     * @brief Load an independent native PCB layout snapshot.
     * @param source Owning project path and board snapshot path.
     * @return applied on success; not_applied when a valid file cannot be opened; error on invalid kind/source.
     * @see KUA_PreviewApi::ui_preview_load_pcb_layout
     */
    [[nodiscard]] preview_status load(const pcb_layout_preview_source& source) const noexcept
    {
        if (!m_api || m_kind != preview_kind::pcb_layout || !m_api->ui_preview_load_pcb_layout ||
            !detail::valid_preview_string(source.project_path) || !detail::valid_preview_string(source.board_path))
            return preview_status::error;
        return detail::preview_outcome(m_api->ui_preview_load_pcb_layout(m_handle.value(), source.project_path.c_str(),
                                                                         source.board_path.c_str()));
    }

    /**
     * @brief Load one discriminated source value, rejecting a source/kind mismatch before entering the host.
     * @param source One of the four typed native preview source descriptors.
     * @return The result for the matching overload, or error when the source kind differs from kind().
     */
    [[nodiscard]] preview_status load(const preview_source& source) const noexcept
    {
        return std::visit([this](const auto& value) { return load(value); }, source);
    }

    /** @brief Fit the current content to this preview's own viewport. */
    [[nodiscard]] preview_status fit() const noexcept
    {
        if (!m_api || !m_api->ui_preview_fit || !m_handle)
            return preview_status::error;
        return detail::preview_outcome(m_api->ui_preview_fit(m_handle.value()));
    }

    /** @brief Request a native repaint without resetting the preview camera. */
    [[nodiscard]] preview_status refresh() const noexcept
    {
        if (!m_api || !m_api->ui_preview_refresh || !m_handle)
            return preview_status::error;
        return detail::preview_outcome(m_api->ui_preview_refresh(m_handle.value()));
    }

    /** @brief Copy the independent native preview camera into an owning C++ value. */
    [[nodiscard]] std::optional<preview_viewport> viewport() const noexcept
    {
        if (!m_api || !m_api->ui_preview_get_viewport || !m_handle)
            return std::nullopt;
        KUA_PreviewViewport raw{};
        raw.struct_size = sizeof(raw);
        if (m_api->ui_preview_get_viewport(m_handle.value(), &raw) != 1)
            return std::nullopt;
        preview_viewport value{raw.center_x_iu, raw.center_y_iu, raw.scale};
        return detail::valid_viewport(value) ? std::optional<preview_viewport>(value) : std::nullopt;
    }

    /** @brief Set this preview's camera only; the active editor view is not touched. */
    [[nodiscard]] preview_status set_viewport(const preview_viewport& value) const noexcept
    {
        if (!m_api || !m_api->ui_preview_set_viewport || !m_handle || !detail::valid_viewport(value))
            return preview_status::error;
        KUA_PreviewViewport raw{};
        raw.struct_size = sizeof(raw);
        raw.center_x_iu = value.center_x_iu;
        raw.center_y_iu = value.center_y_iu;
        raw.scale = value.scale;
        return detail::preview_outcome(m_api->ui_preview_set_viewport(m_handle.value(), &raw));
    }

    /**
     * @brief Destroy the native widget early and invalidate its preview/window handles.
     * @details GUI-thread-only. The destructor is deliberately inert because it may run off-thread.
     * @return applied on success; error for an invalid/stale handle or host rejection.
     */
    [[nodiscard]] preview_status destroy() noexcept
    {
        if (!m_api || !m_api->ui_preview_destroy || !m_handle)
            return preview_status::error;
        const auto result = m_api->ui_preview_destroy(m_handle.value());
        if (result == 1) {
            m_api = nullptr;
            m_handle = {};
            m_window = {};
            return preview_status::applied;
        }
        return preview_status::error;
    }

  private:
    friend class preview_client;
    preview_widget(const KUA_PreviewApi* api, preview_handle handle, window_handle window, preview_kind kind) noexcept
        : m_api(api), m_handle(handle), m_window(window), m_kind(kind)
    {}

    const KUA_PreviewApi* m_api{};
    preview_handle m_handle{};
    window_handle m_window{};
    preview_kind m_kind{preview_kind::symbol};
};

/** @brief Result of preview_client::create, preserving unsupported vs invalid/failure outcomes. */
struct preview_creation
{
    preview_create_status status{preview_create_status::error};
    std::optional<preview_widget> widget;
};

/**
 * @brief Result of creating and loading a typed source in one operation.
 * @details creation reports native renderer availability; load reports whether the source was accepted. widget is
 * present only when both creation and loading succeeded. A failed load automatically destroys the temporary widget.
 */
struct preview_load_creation
{
    preview_create_status creation{preview_create_status::error};
    preview_status load{preview_status::error};
    std::optional<preview_widget> widget;
};

/**
 * @brief Editor-scoped factory for typed native preview widgets.
 * @details The factory borrows KUA_PreviewApi from the process-lifetime host descriptor and binds every created widget
 * to one editor frame. It never returns native KiCad objects. The child window is a tracked KUA handle; use
 * window_client or KUA docking/sizer capabilities to compose it in an extension-owned UI.
 * @see KUA_PreviewApi
 */
class preview_client final
{
  public:
    /** @brief Borrow the preview factory table and bind it to a live editor frame token. */
    explicit preview_client(const KUA_HostApi* host, editor_frame_handle editor_frame) noexcept
        : m_api(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->previews : nullptr),
          m_editor_frame(editor_frame)
    {}

    /** @brief Test whether the host supplied the native preview capability table. */
    [[nodiscard]] bool available() const noexcept { return m_api && m_api->ui_preview_create && m_editor_frame; }

    /**
     * @brief Create a typed native widget beneath an existing KUA parent window.
     * @param parent Live window handle belonging to the bound editor frame.
     * @param kind One of symbol, schematic, footprint or pcb_layout.
     * @param options Renderer-neutral creation options; ABI v1 currently accepts flags == 0.
     * @return created with a usable widget, unsupported when the native kind factory is missing, or error.
     * @see KUA_PreviewApi::ui_preview_create
     */
    [[nodiscard]] preview_creation create(window_handle parent, preview_kind kind,
                                          preview_options options = {}) const noexcept
    {
        if (!available() || !m_editor_frame || !parent || options.flags != 0)
            return {};
        const auto numeric_kind = static_cast<std::uint32_t>(kind);
        if (numeric_kind < KUA_PREVIEW_SYMBOL || numeric_kind > KUA_PREVIEW_PCB_LAYOUT)
            return {};

        KUA_PreviewOptions raw_options{};
        raw_options.struct_size = sizeof(raw_options);
        raw_options.flags = options.flags;
        std::uint64_t preview_token{};
        std::uint64_t window_token{};
        const auto result = m_api->ui_preview_create(m_editor_frame.value(), parent.value(), numeric_kind, &raw_options,
                                                     &preview_token, &window_token);
        if (result == 0)
            return {preview_create_status::unsupported, std::nullopt};
        if (result != 1 || preview_token == 0 || window_token == 0) {
            if (preview_token != 0 && m_api->ui_preview_destroy)
                (void)m_api->ui_preview_destroy(preview_token);
            return {};
        }
        return {preview_create_status::created,
                std::optional<preview_widget>(
                    preview_widget(m_api, preview_handle(preview_token), window_handle(window_token), kind))};
    }

    /**
     * @brief Create a renderer from a typed source, load it and return a ready-to-compose widget.
     * @details This overload infers the renderer kind from the source type and loads the source. A failed load destroys
     * the temporary native widget. Use the lower-level create overload when the extension needs a blank widget or
     * wants to control the load and fit sequence itself.
     * @param parent Live native parent window in the bound editor.
     * @param source One of the four renderer-specific source descriptors.
     * @param options Renderer-neutral creation options; ABI v1 currently accepts flags == 0.
     * @return Creation and load outcomes separately, with widget present only when a ready native widget is available.
     */
    template <typename Source>
    [[nodiscard]] preview_load_creation create_and_load(window_handle parent, const Source& source,
                                                        preview_options options = {}) const noexcept
    {
        auto created = create(parent, detail::source_kind<Source>(), options);
        if (!created.widget)
            return {created.status, preview_status::error, std::nullopt};

        auto widget = std::move(*created.widget);
        const auto loaded = widget.load(source);
        if (loaded != preview_status::applied) {
            (void)widget.destroy();
            return {created.status, loaded, std::nullopt};
        }

        return {created.status, loaded, std::optional<preview_widget>(std::move(widget))};
    }

    /** @brief Variant convenience overload; the contained source type selects the native renderer. */
    [[nodiscard]] preview_load_creation create_and_load(window_handle parent, const preview_source& source,
                                                        preview_options options = {}) const noexcept
    {
        return std::visit([this, parent, options](
                              const auto& typed_source) { return create_and_load(parent, typed_source, options); },
                          source);
    }

  private:
    const KUA_PreviewApi* m_api{};
    editor_frame_handle m_editor_frame{};
};

} // namespace kua

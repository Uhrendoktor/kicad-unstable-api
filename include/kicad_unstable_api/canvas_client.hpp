#ifndef KICAD_UNSTABLE_API_CANVAS_CLIENT_HPP
#define KICAD_UNSTABLE_API_CANVAS_CLIENT_HPP

/**
 * @file canvas_client.hpp
 * @brief Header-only C++ client for KUA GAL candidate queries and input subscriptions.
 *
 * @details This facade wraps existing KUA_GraphicsApi candidate-query and Canvas input subscription operations.
 * Candidate results are copied into caller-owned buffers and values. Input subscriptions use explicit tokens and
 * callback-scoped event snapshots. The client does not own the host table, retain model pointers, change
 * selection/view/document state, dispatch to the GUI thread, or promise pixel-visible/topmost picking.
 *
 * @see KUA_GraphicsApi
 */

/**
 * @page kua_canvas_candidate_client C++ Canvas and geometric GAL client
 * @brief Query geometric candidates and manage explicit GAL input subscriptions through the KUA C++ Graphics client.
 *
 * @details The header-only client wraps one existing ABI v1 operation and
 * converts its exact result domain to @ref kua::canvas_candidate_result.
 * The caller supplies all output storage. The host writes identity, layer
 * and bounds only for a unique match; no-match and ambiguous results update
 * only the candidate count; errors leave every output unchanged.
 *
 * This query uses native VIEW::Query() candidates and EDA_ITEM::HitTest()
 * geometry. It is not a pixel-visible or topmost hit-test: hidden per-item
 * GAL state and exact draw ordering are not available through this contract.
 * Do not use the result as authoritative hover identity or selection/action
 * dispatch. The returned UUID and bounds are moment-in-time copies.
 *
 * @section kua_canvas_candidate_example Example
 * @code{.cpp}
 * kua::canvas_client canvas(host);
 * char uuid[64]{}, item_class[128]{}, document[64]{}, sheet[512]{};
 * int32_t layer = 0, has_bounds = 0;
 * double left = 0.0, top = 0.0, right = 0.0, bottom = 0.0;
 * uint32_t count = 0;
 * const auto result = canvas.query_unique_item_candidate(
 *     kua::editor_frame_handle(context->editor_window), world_x, world_y, 2,
 *     uuid, sizeof(uuid), item_class, sizeof(item_class), document, sizeof(document),
 *     sheet, sizeof(sheet), &layer, &has_bounds, &left, &top, &right, &bottom, &count);
 * if (result == kua::canvas_candidate_result::unique)
 *     consume_candidate(uuid, item_class, document, sheet, layer);
 * @endcode
 *
 * @section kua_canvas_input_subscriptions Input-event subscriptions
 *
 * The same client can manage explicit subscriptions to native pointer and
 * keyboard events targeted at the editor's GAL canvas and its child windows.
 * Notifications run synchronously on the GUI thread before normal event
 * handling. The callback receives a callback-scoped event pointer; it must
 * return exactly 1 to consume the event, and every other result lets KiCad
 * process it normally. Keep extension-owned user_data valid until explicit
 * unsubscription succeeds or the editor/canvas is destroyed, closing starts,
 * or host shutdown removes the subscription. These wrappers use an explicit
 * token and do not provide RAII or retain callback state.
 *
 * @see kua::canvas_client
 * @see KUA_GraphicsApi
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <optional>

namespace kua
{

/**
 * @brief Exact result domain of the C ABI geometric candidate query.
 *
 * @details A query reports no match, one unique geometric candidate, multiple
 * ambiguous candidates, or an error. Ambiguous results never select a winner.
 */
enum class canvas_candidate_result : std::int32_t
{
    error = -1,
    no_match = 0,
    unique = 1,
    ambiguous = 2
};

/**
 * @brief Result of explicitly removing a Canvas input subscription.
 *
 * @details The native ABI returns 1 for removal and -1 for an invalid/stale
 * token or a GUI-thread violation. Zero is not a success result.
 */
enum class canvas_input_subscription_result : std::int32_t
{
    error = -1,
    removed = 1
};

/**
 * @brief Non-owning convenience client for geometric GAL queries and Canvas input subscriptions.
 *
 * @details The client borrows the immutable KUA_GraphicsApi table from a v1
 * KUA_HostApi. The host descriptor and graphics table must remain valid while
 * this client is used. It wraps one existing C ABI operation and preserves
 * that operation's caller-buffer and no-write semantics. Input subscriptions are separately optional and expose
 * explicit lifetime tokens; they do not add implicit RAII or retain user_data.
 *
 * Calls are synchronous and must be made on the owning editor's GUI thread.
 * A nonzero editor-frame token is still validated by the host for liveness and
 * editor ownership. The client does not queue calls or retain any output data.
 */
class canvas_client final
{
  public:
    /**
     * @brief Borrow the Graphics capability table from a v1 host descriptor.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * A null descriptor, non-v1 ABI or unavailable graphics table creates an unavailable client.
     */
    explicit canvas_client(const KUA_HostApi* host) noexcept
        : m_graphics(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->graphics : nullptr)
    {}

    /** @brief Test whether the geometric candidate-query function is available. */
    [[nodiscard]] bool available() const noexcept
    {
        return m_graphics && m_graphics->ui_canvas_query_unique_item_candidate;
    }

    /**
     * @brief Check whether both explicit Canvas input subscription callbacks are available.
     *
     * @details A subscription can be created only when the matching unsubscribe callback is also present, so callers
     * can explicitly release the token before their user_data is destroyed.
     */
    [[nodiscard]] bool input_subscriptions_available() const noexcept
    {
        return m_graphics && m_graphics->ui_canvas_input_subscribe && m_graphics->ui_canvas_input_unsubscribe;
    }

    /**
     * @brief Subscribe to native pointer and keyboard events on this editor's GAL canvas.
     *
     * @details The host observes events targeted at the canvas or its native child windows, not the editor's other UI.
     * The callback runs synchronously on the owning GUI thread before normal event handling. Its event pointer is
     * valid only for the callback; return exactly 1 to consume the event and any other value to let KiCad process it.
     * Keep extension-owned user_data alive until unsubscribe_input() succeeds or the host automatically ends the
     * subscription when the editor frame/canvas is destroyed, editor closing begins or host shutdown starts. The
     * client returns an explicit token; it does not own callback state or provide automatic RAII unsubscription.
     *
     * @param editor_frame Live primary Eeschema/PCB editor-frame handle with an available GAL canvas and VIEW.
     * @param callback Non-null KUA_UiCanvasInputCallback; it must be short, non-blocking and must not throw across the
     * C ABI.
     * @param user_data Extension-owned context forwarded unchanged to each callback; it may be null.
     * @return A nonzero canvas_input_subscription_token, or nullopt when the callback/table/frame/canvas/thread is
     * unavailable or rejected.
     * @see KUA_GraphicsApi::ui_canvas_input_subscribe
     */
    [[nodiscard]] std::optional<canvas_input_subscription_token> subscribe_input(editor_frame_handle editor_frame,
                                                                                 KUA_UiCanvasInputCallback callback,
                                                                                 void* user_data) const noexcept
    {
        if (!input_subscriptions_available() || !editor_frame || !callback)
            return std::nullopt;

        const auto token = m_graphics->ui_canvas_input_subscribe(editor_frame.value(), callback, user_data);
        if (token == 0)
            return std::nullopt;
        return canvas_input_subscription_token(token);
    }

    /**
     * @brief Remove an explicit Canvas input subscription.
     *
     * @details A successful removal suppresses future callbacks. The host also ends subscriptions automatically when
     * the frame/canvas is destroyed, editor closing begins or host shutdown starts. A stale token returns error.
     *
     * @param subscription Nonzero token returned by subscribe_input().
     * @return removed only when the native function returns 1; error for an invalid token, unavailable callback,
     * stale/unknown subscription, wrong thread or any other native result.
     * @see KUA_GraphicsApi::ui_canvas_input_unsubscribe
     */
    [[nodiscard]] canvas_input_subscription_result
    unsubscribe_input(canvas_input_subscription_token subscription) const noexcept
    {
        if (!m_graphics || !m_graphics->ui_canvas_input_unsubscribe || !subscription)
            return canvas_input_subscription_result::error;

        return m_graphics->ui_canvas_input_unsubscribe(subscription.value()) == 1
                   ? canvas_input_subscription_result::removed
                   : canvas_input_subscription_result::error;
    }

    /**
     * @brief Query the unique native geometric candidate at a GAL-world point.
     *
     * @details This is a typed wrapper around the existing C operation. It
     * uses native VIEW::Query() candidates and EDA_ITEM::HitTest() geometry;
     * it is not an authoritative pixel-visible or topmost hit test. Hidden
     * per-item GAL state and exact draw ordering are not available through
     * this contract. The call does not mutate the view, selection, document,
     * active tool or undo history.
     *
     * The host writes identity/layer/bounds only for one unique candidate.
     * For no match it writes only candidate_count=0. For ambiguous overlaps
     * it writes only candidate_count with the number of unique geometries.
     * On error it writes no output. This client forwards the caller's buffers
     * and scalar outputs unchanged so those no-write rules remain observable.
     *
     * @param editor_frame Live primary Eeschema or PCB Editor frame handle.
     * @param world_x Finite GAL-world X coordinate in internal units (IU).
     * @param world_y Finite GAL-world Y coordinate in internal units (IU).
     * @param accuracy_iu Non-negative native IU hit-test tolerance.
     * @param item_uuid Caller-owned buffer for the unique item's UUID; required for a unique result.
     * @param item_uuid_capacity Capacity of item_uuid in bytes, including the terminating NUL.
     * @param item_class Caller-owned buffer for the unique item's native class name; required for a unique result.
     * @param item_class_capacity Capacity of item_class in bytes, including the terminating NUL.
     * @param document_uuid Caller-owned buffer for the active root document UUID; required for a unique result.
     * @param document_uuid_capacity Capacity of document_uuid in bytes, including the terminating NUL.
     * @param sheet_path Caller-owned buffer for the active Eeschema sheet-instance path, or empty for PCB; required for
     * a unique result.
     * @param sheet_path_capacity Capacity of sheet_path in bytes, including the terminating NUL.
     * @param view_layer Receives the first native VIEW layer for the unique candidate.
     * @param has_bounds Receives 1 when the item has a valid native bounding box, otherwise 0.
     * @param left Receives the bounding-box left edge in world-space IU, or zero when has_bounds is 0.
     * @param top Receives the bounding-box top edge in world-space IU, or zero when has_bounds is 0.
     * @param right Receives the bounding-box right edge in world-space IU, or zero when has_bounds is 0.
     * @param bottom Receives the bounding-box bottom edge in world-space IU, or zero when has_bounds is 0.
     * @param candidate_count Receives zero, one, or the ambiguous unique-geometry count according to the result.
     * @return no_match when no geometry matches; unique when exactly one candidate is copied; ambiguous when more than
     * one matches; error when the capability, handle, arguments or native query is invalid.
     *
     * @example tests/native/test_kua_canvas_client.cpp
     */
    [[nodiscard]] canvas_candidate_result query_unique_item_candidate(
        editor_frame_handle editor_frame, double world_x, double world_y, std::int32_t accuracy_iu, char* item_uuid,
        std::uint32_t item_uuid_capacity, char* item_class, std::uint32_t item_class_capacity, char* document_uuid,
        std::uint32_t document_uuid_capacity, char* sheet_path, std::uint32_t sheet_path_capacity,
        std::int32_t* view_layer, std::int32_t* has_bounds, double* left, double* top, double* right, double* bottom,
        std::uint32_t* candidate_count) const noexcept
    {
        if (!available() || !editor_frame)
            return canvas_candidate_result::error;

        const std::int32_t result = m_graphics->ui_canvas_query_unique_item_candidate(
            editor_frame.value(), world_x, world_y, accuracy_iu, item_uuid, item_uuid_capacity, item_class,
            item_class_capacity, document_uuid, document_uuid_capacity, sheet_path, sheet_path_capacity, view_layer,
            has_bounds, left, top, right, bottom, candidate_count);

        switch (result) {
        case 0:
            return canvas_candidate_result::no_match;
        case 1:
            return canvas_candidate_result::unique;
        case 2:
            return canvas_candidate_result::ambiguous;
        default:
            return canvas_candidate_result::error;
        }
    }

  private:
    const KUA_GraphicsApi* m_graphics{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_CANVAS_CLIENT_HPP

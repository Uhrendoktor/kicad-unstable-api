/**
 * @page example_cpp_canvas_input C++ native canvas input subscription
 *
 * @brief Demonstrate move-only RAII observation of native GAL input events.
 *
 * The example subscribes to one primary editor's canvas, copies pointer event
 * coordinates into a C++ value, and preserves KiCad's event handling. Right
 * clicks are observed but deliberately not consumed. Reset and extension
 * shutdown remove subscriptions on the GUI thread.
 *
 * @see kua::observe_canvas_input
 * @see kua::canvas_input_subscription
 * @see KUA_GraphicsApi::ui_canvas_input_subscribe
 */

/**
 * @file canvas_input.cpp
 * @brief C++ extension example for the KUA native canvas input client.
 */

#include <kicad_unstable_api/canvas_input_client.hpp>
#include <kicad_unstable_api/plugin_metadata.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <utility>

namespace
{
constexpr std::size_t kMaxEditors = 8;

struct EditorWatch
{
    bool active{};
    std::uint32_t editor_kind{};
    kua::editor_frame_handle frame{};
    kua::canvas_input_subscription subscription;
};

const KUA_HostApi* g_host{};
std::array<EditorWatch, kMaxEditors> g_watches{};

void log_message(std::int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

void reset_watch(EditorWatch& watch)
{
    if (!watch.active)
        return;

    const auto result = watch.subscription.reset();
    if (result == kua::canvas_input_unsubscribe_result::error) {
        log_message(2, "canvas-input-example: native unsubscribe failed; retaining callback context");
        return;
    }

    watch.active = false;
    watch.editor_kind = KUA_EDITOR_UNKNOWN;
    watch.frame = {};
}

void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || !context->editor_window ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return;

    for (auto& watch : g_watches) {
        if (watch.active && watch.frame.value() == context->editor_window)
            return;
    }

    EditorWatch* available{};
    for (auto& watch : g_watches) {
        if (!watch.active) {
            available = &watch;
            break;
        }
    }

    if (!available) {
        log_message(2, "canvas-input-example: no free editor subscription slot");
        return;
    }

    const kua::editor_frame_handle frame(context->editor_window);
    auto subscription = kua::observe_canvas_input(
        g_host, frame,
        [](kua::editor_frame_handle editor, const kua::canvas_input_event& event) {
            if (event.event_kind == kua::canvas_input_event_kind::pointer_enter) {
                log_message(1, "canvas-input-example: pointer entered the GAL canvas");
            } else if (event.event_kind == kua::canvas_input_event_kind::right_down) {
                char message[224]{};
                std::snprintf(message, sizeof(message),
                              "canvas-input-example: right click frame=%llu screen=(%d,%d) canvas=(%d,%d) world=(%.0f,%.0f)",
                              static_cast<unsigned long long>(editor.value()),
                              event.screen_x, event.screen_y, event.canvas_x, event.canvas_y,
                              event.world_x, event.world_y);
                log_message(1, message);
            }

            // Observation is passive. KiCad still receives every native input event.
            return false;
        });

    if (!subscription) {
        log_message(2, "canvas-input-example: native canvas subscription was unavailable");
        return;
    }

    available->editor_kind = context->editor_kind;
    available->frame = frame;
    available->subscription = std::move(subscription);
    available->active = true;
    log_message(1, "canvas-input-example: subscribed to native GAL canvas input");
}

void on_editor_reset(std::uint32_t editor_kind)
{
    for (auto& watch : g_watches) {
        if (watch.active && watch.editor_kind == editor_kind)
            reset_watch(watch);
    }
}

std::int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->graphics ||
        !host->graphics->ui_canvas_input_subscribe || !host->graphics->ui_canvas_input_unsubscribe)
        return 0;

    g_host = host;
    for (auto& watch : g_watches)
        watch = {};
    return 1;
}

void shutdown_extension()
{
    for (auto& watch : g_watches)
        reset_watch(watch);

    g_host = nullptr;
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

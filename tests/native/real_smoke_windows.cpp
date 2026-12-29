#include "real_smoke_test_support.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>

namespace kua::smoke
{

WindowSmokeResult run_window_controls_smoke(SmokeRuntime& state, uint64_t frame_window)
{
    WindowSmokeResult result{};
    const int32_t top_level_initial =
        frame_window ? state.host->windows->ui_window_get_top_level_windows(frame_window, nullptr, 0) : -1;
    const uint64_t window_observer =
        frame_window ? state.host->windows->ui_window_observe(frame_window, &on_native_window_event, nullptr) : 0;
    const uint64_t dialog = frame_window ? state.host->windows->ui_window_create(frame_window, KUA_UI_WINDOW_DIALOG, -1,
                                                                                 "KUA dialog smoke", 0)
                                         : 0;
    // Whichever observer receives the show first removes both. A snapshot of
    // raw callback pointers would still invoke the second with revoked data.
    struct ObserverProbe
    {
        const KUA_WindowsApi* api;
        uint64_t dialog;
        uint64_t tokens[2]{};
        int calls{};
        int removed{};
    };
    ObserverProbe probe{state.host->windows, dialog};
    const auto remove_both = [](uint64_t window, uint32_t kind, void* data) {
        auto& current = *static_cast<ObserverProbe*>(data);
        if (window != current.dialog || kind != KUA_UI_WINDOW_SHOWN)
            return;
        ++current.calls;
        for (auto& token : current.tokens) {
            if (token && current.api->ui_window_unobserve(token) == 1) {
                token = 0;
                ++current.removed;
            }
        }
    };
    for (auto& token : probe.tokens)
        token = probe.api->ui_window_observe(frame_window, remove_both, &probe);
    const int32_t dialog_shown = dialog ? state.host->windows->ui_window_show(dialog, 1) : -1;
    const bool observer_removal_ok = probe.calls == 1 && probe.removed == 2;
    for (const auto token : probe.tokens) {
        if (token)
            probe.api->ui_window_unobserve(token);
    }
    if (!observer_removal_ok)
        record("window-observer-removal-failed", state.editor_kind, "expected one callback and two removals");
    const int32_t dialog_hidden = dialog ? state.host->windows->ui_window_show(dialog, 0) : -1;
    uint64_t top_level_windows[128]{};
    const int32_t top_level_count =
        frame_window ? state.host->windows->ui_window_get_top_level_windows(frame_window, top_level_windows, 128) : -1;
    bool dialog_enumerated = false;
    for (int32_t i = 0; i < top_level_count && i < 128; ++i)
        dialog_enumerated = dialog_enumerated || top_level_windows[i] == dialog;
    const int32_t dialog_destroyed = dialog ? state.host->windows->ui_window_destroy(dialog) : -1;
    char destroyed_class[64]{};
    const int32_t stale_dialog_handle =
        dialog ? state.host->windows->ui_window_get_class_name(dialog, destroyed_class, sizeof(destroyed_class)) : 0;
    // Child windows are destroyed synchronously by wxWindow::Destroy(), so
    // this probe verifies delivery of the native wxEVT_DESTROY notification.
    const uint64_t destroy_probe =
        frame_window
            ? state.host->windows->ui_window_create(frame_window, KUA_UI_WINDOW_PANEL, -1, "KUA destroy probe", 0)
            : 0;
    const int32_t destroy_probe_result = destroy_probe ? state.host->windows->ui_window_destroy(destroy_probe) : -1;
    char destroyed_probe_class[64]{};
    const int32_t stale_destroy_probe =
        destroy_probe ? state.host->windows->ui_window_get_class_name(destroy_probe, destroyed_probe_class,
                                                                      sizeof(destroyed_probe_class))
                      : 0;
    char expired_destroy_event_class[64]{};
    const int32_t expired_destroy_event_handle =
        state.last_destroy_event_handle
            ? state.host->windows->ui_window_get_class_name(
                  state.last_destroy_event_handle, expired_destroy_event_class, sizeof(expired_destroy_event_class))
            : 0;
    const uint64_t panel =
        frame_window ? state.host->windows->ui_window_create(frame_window, KUA_UI_WINDOW_PANEL, -1, "KUA UI smoke", 0)
                     : 0;
    const uint64_t unsupported_window_kind =
        panel ? state.host->windows->ui_window_create(panel, 0xFFFFFFFFu, -1, "unsupported", 0) : 0;

    // Exercise the four renderer factories through the renderer-neutral Preview table.
    // The smoke uses the currently open document as an independent snapshot source where a
    // matching schematic/board file exists beside it. The bridge owns a separate model and view.
    const KUA_PreviewApi* preview_api = state.host ? state.host->previews : nullptr;
    std::array<char, 4096> document_path_buffer{};
    const int32_t document_path_length =
        frame_window && state.host && state.host->editor && state.host->editor->ui_document_get_path
            ? state.host->editor->ui_document_get_path(frame_window, document_path_buffer.data(),
                                                       static_cast<uint32_t>(document_path_buffer.size()))
            : -1;

    std::filesystem::path document_path;
    std::filesystem::path project_path;
    std::filesystem::path schematic_path;
    std::filesystem::path board_path;
    bool schematic_file_exists = false;
    bool board_file_exists = false;

    if (document_path_length > 0) {
        document_path = std::filesystem::u8path(document_path_buffer.data());
        project_path = document_path;
        project_path.replace_extension(".kicad_pro");
        schematic_path = document_path;
        schematic_path.replace_extension(".kicad_sch");
        board_path = document_path;
        board_path.replace_extension(".kicad_pcb");

        schematic_file_exists = std::filesystem::exists(schematic_path);
        board_file_exists = std::filesystem::exists(board_path);
    }

    struct NativePreviewProbe
    {
        uint32_t kind{};
        uint64_t preview{};
        uint64_t window{};
        int32_t created{-2};
        int32_t sized{-1};
        int32_t loaded{-2};
        int32_t refreshed{-1};
        int32_t viewport_read{-1};
        int32_t viewport_set{-1};
        int32_t destroyed{-1};
        int32_t stale_preview{-2};
        int32_t stale_window{-2};
    };

    std::array<NativePreviewProbe, 4> native_preview_probes{{
        {KUA_PREVIEW_SYMBOL},
        {KUA_PREVIEW_SCHEMATIC},
        {KUA_PREVIEW_FOOTPRINT},
        {KUA_PREVIEW_PCB_LAYOUT},
    }};

    const bool require_native_previews = [] {
        const char* value = std::getenv("KUA_SMOKE_REQUIRE_NATIVE_PREVIEWS");
        return value && std::strcmp(value, "1") == 0;
    }();

    const auto path_to_utf8 = [](const std::filesystem::path& value) {
        const auto utf8 = value.u8string();
        return std::string(reinterpret_cast<const char*>(utf8.data()), utf8.size());
    };
    const bool schematic_editor = state.editor_kind == KUA_EDITOR_SCHEMATIC;
    const auto symbol_file = path_to_utf8(document_path.parent_path() / "preview.kicad_sym");
    if (require_native_previews && schematic_editor) {
        board_path = document_path.parent_path() / "modal_properties_smoke.kicad_pcb";
        board_file_exists = std::filesystem::exists(board_path);
    }
    const std::string project_path_utf8 = path_to_utf8(project_path);
    const std::string schematic_path_utf8 = path_to_utf8(schematic_path);
    const std::string board_path_utf8 = path_to_utf8(board_path);

    for (NativePreviewProbe& probe : native_preview_probes) {
        if (!panel || !frame_window || !preview_api || !preview_api->ui_preview_create)
            break;

        // The Blocks browser in Eeschema also needs PCBNew's board renderer.
        // No other foreign factories are required for these workflows.
        if (schematic_editor ? probe.kind == KUA_PREVIEW_FOOTPRINT
                             : probe.kind == KUA_PREVIEW_SYMBOL || probe.kind == KUA_PREVIEW_SCHEMATIC)
            continue;
        probe.created =
            preview_api->ui_preview_create(frame_window, panel, probe.kind, nullptr, &probe.preview, &probe.window);

        if (probe.created != 1)
            continue;

        probe.sized = state.host->windows->ui_window_set_size(probe.window, 320, 220);

        switch (probe.kind) {
        case KUA_PREVIEW_SYMBOL:
            probe.loaded = preview_api->ui_preview_load_symbol
                               ? preview_api->ui_preview_load_symbol(probe.preview, symbol_file.c_str(), "Preview", 1,
                                                                     KUA_PREVIEW_SYMBOL_BODY_NORMAL)
                               : -1;
            break;

        case KUA_PREVIEW_SCHEMATIC:
            if (schematic_file_exists && preview_api->ui_preview_load_schematic) {
                probe.loaded = preview_api->ui_preview_load_schematic(probe.preview, project_path_utf8.c_str(),
                                                                      schematic_path_utf8.c_str());
            } else {
                probe.loaded = 0;
            }
            break;

        case KUA_PREVIEW_FOOTPRINT:
            probe.loaded = preview_api->ui_preview_load_footprint
                               ? preview_api->ui_preview_load_footprint(probe.preview, "KuaPreview", "Preview")
                               : -1;
            break;

        case KUA_PREVIEW_PCB_LAYOUT:
            if (board_file_exists && preview_api->ui_preview_load_pcb_layout) {
                probe.loaded = preview_api->ui_preview_load_pcb_layout(probe.preview, project_path_utf8.c_str(),
                                                                       board_path_utf8.c_str());
            } else {
                probe.loaded = 0;
            }
            break;

        default:
            probe.loaded = -1;
            break;
        }

        if (probe.loaded == 1) {
            probe.refreshed = preview_api->ui_preview_fit && preview_api->ui_preview_fit(probe.preview) == 1 &&
                                      preview_api->ui_preview_refresh
                                  ? preview_api->ui_preview_refresh(probe.preview)
                                  : -1;

            KUA_PreviewViewport viewport{};
            viewport.struct_size = sizeof(viewport);
            probe.viewport_read = preview_api->ui_preview_get_viewport
                                      ? preview_api->ui_preview_get_viewport(probe.preview, &viewport)
                                      : -1;
            probe.viewport_set = probe.viewport_read == 1 && preview_api->ui_preview_set_viewport
                                     ? preview_api->ui_preview_set_viewport(probe.preview, &viewport)
                                     : -1;

#if defined(KUA_SMOKE_WITH_WX)
            wxYieldIfNeeded();
#endif
        }

        probe.destroyed = preview_api->ui_preview_destroy ? preview_api->ui_preview_destroy(probe.preview) : -1;
        probe.stale_preview = preview_api->ui_preview_refresh ? preview_api->ui_preview_refresh(probe.preview) : 0;

        char stale_preview_class[64]{};
        probe.stale_window = state.host->windows->ui_window_get_class_name(probe.window, stale_preview_class,
                                                                           sizeof(stale_preview_class));
    }

    const size_t common_preview_index = schematic_editor ? 0u : 2u;
    const size_t document_preview_index = schematic_editor ? 1u : 3u;
    const auto& board_preview = native_preview_probes[3];
    const bool cross_editor_board_ok =
        !schematic_editor ||
        (board_preview.created == 1 && board_preview.sized > 0 && board_preview.loaded == 1 &&
         board_preview.refreshed == 1 && board_preview.viewport_read == 1 && board_preview.viewport_set == 1 &&
         board_preview.destroyed > 0 && board_preview.stale_preview == -1 && board_preview.stale_window == -1);
    const bool all_preview_factories_unsupported =
        std::all_of(native_preview_probes.begin(), native_preview_probes.end(),
                    [](const NativePreviewProbe& probe) { return probe.created == 0 || probe.created == -2; });
    const bool expected_preview_factories_created = native_preview_probes[common_preview_index].created == 1 &&
                                                    native_preview_probes[document_preview_index].created == 1 &&
                                                    (!require_native_previews || cross_editor_board_ok);

    const bool native_preview_lifecycle_ok = expected_preview_factories_created &&
                                             native_preview_probes[common_preview_index].sized > 0 &&
                                             native_preview_probes[common_preview_index].destroyed > 0 &&
                                             native_preview_probes[common_preview_index].stale_preview == -1 &&
                                             native_preview_probes[common_preview_index].stale_window == -1 &&
                                             native_preview_probes[document_preview_index].sized > 0 &&
                                             native_preview_probes[document_preview_index].destroyed > 0 &&
                                             native_preview_probes[document_preview_index].stale_preview == -1 &&
                                             native_preview_probes[document_preview_index].stale_window == -1;

    const NativePreviewProbe& common_preview = native_preview_probes[common_preview_index];
    const bool native_preview_common_loads_ok = common_preview.loaded == 1 && common_preview.refreshed == 1 &&
                                                common_preview.viewport_read == 1 && common_preview.viewport_set == 1;

    const bool document_file_exists = schematic_editor ? schematic_file_exists : board_file_exists;
    const bool native_preview_document_loads_ok = document_file_exists
                                                      ? native_preview_probes[document_preview_index].loaded == 1
                                                      : native_preview_probes[document_preview_index].loaded == 0;
    const auto& document_preview = native_preview_probes[document_preview_index];
    const bool native_preview_document_seen = document_preview.loaded == 1 && document_preview.refreshed == 1 &&
                                              document_preview.viewport_read == 1 && document_preview.viewport_set == 1;

    const bool native_previews_ok =
        (preview_api && native_preview_probes[common_preview_index].created == 0 && all_preview_factories_unsupported &&
         !require_native_previews) ||
        (native_preview_lifecycle_ok && native_preview_common_loads_ok && native_preview_document_loads_ok &&
         (!require_native_previews || native_preview_document_seen));

    if (require_native_previews) {
        for (const auto& probe : native_preview_probes) {
            if (probe.created == -2)
                continue;

            const std::string details =
                "kind=" + std::to_string(probe.kind) + " create=" + std::to_string(probe.created) +
                " size=" + std::to_string(probe.sized) + " load=" + std::to_string(probe.loaded) +
                " refresh=" + std::to_string(probe.refreshed) + " viewport=" + std::to_string(probe.viewport_read) +
                "/" + std::to_string(probe.viewport_set) + " destroy=" + std::to_string(probe.destroyed) +
                " stale=" + std::to_string(probe.stale_preview) + "/" + std::to_string(probe.stale_window);
            record("native-preview-probe", state.editor_kind, details.c_str());
        }
    }

    if (require_native_previews && !native_previews_ok)
        record("native-preview-bridge-failed", state.editor_kind,
               "owning KIFACE failed its two renderer factories, model/viewport operations or lifetime checks");
    else if (expected_preview_factories_created)
        record("native-preview-bridge-live", state.editor_kind,
               "owning KIFACE renderer pair created; model loads, viewport and lifecycle checked");
    else if (all_preview_factories_unsupported)
        record("native-preview-bridge-unsupported", state.editor_kind,
               "stock KIFACE modules do not contain the optional KUA bridge");

    const uint64_t notebook =
        panel ? state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_NOTEBOOK, -1, "", 0) : 0;
    const uint64_t page =
        notebook ? state.host->windows->ui_window_create(notebook, KUA_UI_WINDOW_PANEL, -1, "", 0) : 0;
    const int32_t page_added =
        notebook && page ? state.host->windows->ui_notebook_add_page(notebook, page, "Native binding", 1) : -1;
    const uint64_t wrong_parent_page =
        panel ? state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_PANEL, -1, "wrong parent", 0) : 0;
    const int32_t reject_non_child_page =
        notebook && wrong_parent_page
            ? state.host->windows->ui_notebook_add_page(notebook, wrong_parent_page, "Invalid parent", 0)
            : -1;
    const uint64_t uninserted_page =
        notebook ? state.host->windows->ui_window_create(notebook, KUA_UI_WINDOW_PANEL, -1, "uninserted", 0) : 0;
    const int32_t reject_insert_past_end =
        notebook && uninserted_page
            ? state.host->windows->ui_notebook_insert_page(notebook, 99, uninserted_page, "Invalid index", 0)
            : -1;
    const int32_t reject_remove_past_end = notebook ? state.host->windows->ui_notebook_remove_page(notebook, 99) : -1;
    const int32_t reject_delete_past_end = notebook ? state.host->windows->ui_notebook_delete_page(notebook, 99) : -1;
    const int32_t page_count = notebook ? state.host->windows->ui_notebook_get_page_count(notebook) : -1;
    const int32_t page_selection = notebook ? state.host->windows->ui_notebook_get_selection(notebook) : -2;
    const uint64_t retrieved_page = notebook ? state.host->windows->ui_notebook_get_page(notebook, 0) : 0;
    char initial_page_text[96]{};
    const int32_t initial_page_text_read =
        notebook
            ? state.host->windows->ui_notebook_get_page_text(notebook, 0, initial_page_text, sizeof(initial_page_text))
            : -1;
    const int32_t page_text_set =
        notebook ? state.host->windows->ui_notebook_set_page_text(notebook, 0, "Native page renamed") : -1;
    char updated_page_text[96]{};
    const int32_t updated_page_text_read =
        notebook
            ? state.host->windows->ui_notebook_get_page_text(notebook, 0, updated_page_text, sizeof(updated_page_text))
            : -1;

    const uint64_t second_page =
        notebook ? state.host->windows->ui_window_create(notebook, KUA_UI_WINDOW_PANEL, -1, "second page", 0) : 0;
    const int32_t second_page_inserted =
        notebook && second_page ? state.host->windows->ui_notebook_insert_page(notebook, 0, second_page, "Second", 1)
                                : -1;
    const uint64_t retrieved_second_page =
        second_page_inserted > 0 ? state.host->windows->ui_notebook_get_page(notebook, 0) : 0;
    const int32_t second_page_selection = notebook ? state.host->windows->ui_notebook_get_selection(notebook) : -2;
    const int32_t second_page_removed =
        second_page_inserted > 0 ? state.host->windows->ui_notebook_remove_page(notebook, 0) : -1;
    char removed_page_class[64]{};
    const int32_t removed_page_still_live =
        second_page
            ? state.host->windows->ui_window_get_class_name(second_page, removed_page_class, sizeof(removed_page_class))
            : -1;
    const int32_t second_page_reinserted =
        second_page_removed > 0
            ? state.host->windows->ui_notebook_insert_page(notebook, 0, second_page, "Second restored", 1)
            : -1;
    const int32_t second_page_deleted =
        second_page_reinserted > 0 ? state.host->windows->ui_notebook_delete_page(notebook, 0) : -1;
#if defined(KUA_SMOKE_WITH_WX)
    if (second_page_deleted > 0)
        wxYieldIfNeeded();
#endif
    char deleted_page_class[64]{};
    const int32_t deleted_page_stale =
        second_page
            ? state.host->windows->ui_window_get_class_name(second_page, deleted_page_class, sizeof(deleted_page_class))
            : -1;
    const int32_t page_count_after_delete = notebook ? state.host->windows->ui_notebook_get_page_count(notebook) : -1;
    const int notebook_ops_ok =
        page_added > 0 && reject_non_child_page == -1 && reject_insert_past_end == -1 && reject_remove_past_end == -1 &&
        reject_delete_past_end == -1 && page_count == 1 && page_selection == 0 && retrieved_page == page &&
        initial_page_text_read > 0 && std::strcmp(initial_page_text, "Native binding") == 0 && page_text_set > 0 &&
        updated_page_text_read > 0 && std::strcmp(updated_page_text, "Native page renamed") == 0 &&
        second_page_inserted > 0 && retrieved_second_page == second_page && second_page_selection == 0 &&
        second_page_removed > 0 && removed_page_still_live > 0 && second_page_reinserted > 0 &&
        second_page_deleted > 0 && deleted_page_stale == -1 && page_count_after_delete == 1;

    char class_name[128]{};
    const int32_t class_read =
        notebook ? state.host->windows->ui_window_get_class_name(notebook, class_name, sizeof(class_name)) : -1;

    // Exercise every newly appended control/window operation with live native
    // wxWidgets objects. These checks run against both real editor processes.
    int native_controls_ok = 1;
    int text_control_ok = 1;
    int check_box_ok = 1;
    int choice_control_ok = 1;
    int common_window_ops_ok = 1;
    const uint64_t text_ctrl =
        panel ? state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_TEXT_CTRL, -1, "initial", 0) : 0;
    const uint64_t check_box =
        panel ? state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_CHECK_BOX, -1, "enabled", 0) : 0;
    const uint64_t choice = panel ? state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_CHOICE, -1, "", 0) : 0;

    char text_value[96]{};
    const int32_t text_set =
        text_ctrl ? state.host->windows->ui_text_ctrl_set_value(text_ctrl, "KUA native text round-trip") : -1;
    const int32_t text_get =
        text_ctrl ? state.host->windows->ui_text_ctrl_get_value(text_ctrl, text_value, sizeof(text_value)) : -1;
    text_control_ok = text_set > 0 && text_get > 0 && std::strcmp(text_value, "KUA native text round-trip") == 0;

    const int32_t checkbox_set_off = check_box ? state.host->windows->ui_check_box_set_value(check_box, 0) : -1;
    const int32_t checkbox_off = check_box ? state.host->windows->ui_check_box_get_value(check_box) : -1;
    const int32_t checkbox_set_on = check_box ? state.host->windows->ui_check_box_set_value(check_box, 7) : -1;
    const int32_t checkbox_on = check_box ? state.host->windows->ui_check_box_get_value(check_box) : -1;
    check_box_ok = checkbox_set_off > 0 && checkbox_off == 0 && checkbox_set_on > 0 && checkbox_on == 1;

    const int32_t choice_append_first = choice ? state.host->windows->ui_choice_append(choice, "first") : -1;
    const int32_t choice_append_second = choice ? state.host->windows->ui_choice_append(choice, "second") : -1;
    const int32_t choice_count = choice ? state.host->windows->ui_choice_get_count(choice) : -1;
    const int32_t choice_select = choice ? state.host->windows->ui_choice_set_selection(choice, 1) : -1;
    const int32_t choice_selection = choice ? state.host->windows->ui_choice_get_selection(choice) : -1;
    char choice_value[64]{};
    const int32_t choice_text =
        choice ? state.host->windows->ui_choice_get_string_selection(choice, choice_value, sizeof(choice_value)) : -1;
    const int32_t choice_clear = choice ? state.host->windows->ui_choice_clear(choice) : -1;
    const int32_t choice_empty_count = choice ? state.host->windows->ui_choice_get_count(choice) : -1;
    const int32_t choice_empty_selection = choice ? state.host->windows->ui_choice_get_selection(choice) : -2;
    choice_control_ok = choice_append_first > 0 && choice_append_second > 0 && choice_count == 2 && choice_select > 0 &&
                        choice_selection == 1 && choice_text > 0 && std::strcmp(choice_value, "second") == 0 &&
                        choice_clear > 0 && choice_empty_count == 0 && choice_empty_selection == -1;

    const int32_t disable_window = panel ? state.host->windows->ui_window_enable(panel, 0) : -1;
    const int32_t enable_window = panel ? state.host->windows->ui_window_enable(panel, 1) : -1;
    const int32_t raise_window = panel ? state.host->windows->ui_window_raise(panel) : -1;
    const int32_t focus_text = text_ctrl ? state.host->windows->ui_window_set_focus(text_ctrl) : -1;
    const int32_t set_window_size = panel ? state.host->windows->ui_window_set_size(panel, 321, 213) : -1;
    int32_t window_width = -1;
    int32_t window_height = -1;
    const int32_t get_window_size =
        panel ? state.host->windows->ui_window_get_size(panel, &window_width, &window_height) : -1;
    constexpr int32_t aliased_size_sentinel = -1234567;
    int32_t aliased_size_output = aliased_size_sentinel;
    const int32_t reject_aliased_size_outputs =
        panel ? state.host->windows->ui_window_get_size(panel, &aliased_size_output, &aliased_size_output) : -1;
    // These distinct, deliberately unaligned pointers overlap by three bytes.
    // The API must reject them before either output pointer can be dereferenced.
    alignas(int32_t) std::array<std::uint8_t, 2 * sizeof(int32_t)> partial_size_storage{};
    std::memset(partial_size_storage.data(), 0xA5, partial_size_storage.size());
    const auto partial_size_storage_sentinel = partial_size_storage;
    auto* partial_size_width = reinterpret_cast<int32_t*>(partial_size_storage.data());
    auto* partial_size_height = reinterpret_cast<int32_t*>(partial_size_storage.data() + 1);
    const int32_t reject_partial_size_outputs =
        panel ? state.host->windows->ui_window_get_size(panel, partial_size_width, partial_size_height) : -1;
    const int32_t reject_negative_width = panel ? state.host->windows->ui_window_set_size(panel, -7, 213) : -1;
    const int32_t reject_negative_height = panel ? state.host->windows->ui_window_set_size(panel, 321, -9) : -1;
    int32_t width_after_invalid_sizes = -1;
    int32_t height_after_invalid_sizes = -1;
    const int32_t get_size_after_invalid =
        panel ? state.host->windows->ui_window_get_size(panel, &width_after_invalid_sizes, &height_after_invalid_sizes)
              : -1;
    const int32_t set_window_position = panel ? state.host->windows->ui_window_set_position(panel, 37, 41) : -1;
    int32_t window_x = -1;
    int32_t window_y = -1;
    const int32_t get_window_position =
        panel ? state.host->windows->ui_window_get_position(panel, &window_x, &window_y) : -1;
    constexpr int32_t aliased_position_sentinel = -7654321;
    int32_t aliased_position_output = aliased_position_sentinel;
    const int32_t reject_aliased_position_outputs =
        panel ? state.host->windows->ui_window_get_position(panel, &aliased_position_output, &aliased_position_output)
              : -1;
    // These distinct, deliberately unaligned pointers overlap by one byte.
    // The API must reject them before either output pointer can be dereferenced.
    alignas(int32_t) std::array<std::uint8_t, 2 * sizeof(int32_t)> partial_position_storage{};
    std::memset(partial_position_storage.data(), 0x5A, partial_position_storage.size());
    const auto partial_position_storage_sentinel = partial_position_storage;
    auto* partial_position_x = reinterpret_cast<int32_t*>(partial_position_storage.data());
    auto* partial_position_y = reinterpret_cast<int32_t*>(partial_position_storage.data() + sizeof(int32_t) - 1);
    const int32_t reject_partial_position_outputs =
        panel ? state.host->windows->ui_window_get_position(panel, partial_position_x, partial_position_y) : -1;
    common_window_ops_ok =
        disable_window > 0 && enable_window > 0 && raise_window > 0 && focus_text > 0 && set_window_size > 0 &&
        get_window_size > 0 && window_width == 321 && window_height == 213 && reject_negative_width == -1 &&
        reject_negative_height == -1 && get_size_after_invalid > 0 && width_after_invalid_sizes == 321 &&
        height_after_invalid_sizes == 213 && reject_aliased_size_outputs == -1 &&
        aliased_size_output == aliased_size_sentinel && reject_partial_size_outputs == -1 &&
        partial_size_storage == partial_size_storage_sentinel && set_window_position > 0 && get_window_position > 0 &&
        window_x == 37 && window_y == 41 && reject_aliased_position_outputs == -1 &&
        aliased_position_output == aliased_position_sentinel && reject_partial_position_outputs == -1 &&
        partial_position_storage == partial_position_storage_sentinel;
    native_controls_ok =
        text_control_ok && check_box_ok && choice_control_ok && common_window_ops_ok && unsupported_window_kind == 0;

    const uint64_t list_control =
        panel ? state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_LIST_CTRL, -1, "", 0) : 0;
    const int32_t list_column_reference =
        list_control ? state.host->windows->ui_list_ctrl_append_column(list_control, "Reference", 110) : -1;
    const int32_t list_column_value =
        list_control ? state.host->windows->ui_list_ctrl_append_column(list_control, "Value", -2) : -1;
    const int32_t list_row_first =
        list_control ? state.host->windows->ui_list_ctrl_insert_item(list_control, 0, "R1") : -1;
    const int32_t list_row_second =
        list_control ? state.host->windows->ui_list_ctrl_insert_item(list_control, 1, "R2") : -1;
    const int32_t list_set_value =
        list_control ? state.host->windows->ui_list_ctrl_set_item_text(list_control, 0, 1, "10k") : -1;
    char list_cell_value[32]{};
    const int32_t list_get_value = list_control ? state.host->windows->ui_list_ctrl_get_item_text(
                                                      list_control, 0, 1, list_cell_value, sizeof(list_cell_value))
                                                : -1;
    char list_short_value[3]{};
    const int32_t list_get_short = list_control ? state.host->windows->ui_list_ctrl_get_item_text(
                                                      list_control, 0, 1, list_short_value, sizeof(list_short_value))
                                                : -1;
    const int32_t list_count_two = list_control ? state.host->windows->ui_list_ctrl_get_item_count(list_control) : -1;
    const int32_t list_select =
        list_control ? state.host->windows->ui_list_ctrl_set_item_selected(list_control, 1, 1) : -1;
    const int32_t list_selected = list_control ? state.host->windows->ui_list_ctrl_get_selected_item(list_control) : -2;
    const int32_t list_deselect =
        list_control ? state.host->windows->ui_list_ctrl_set_item_selected(list_control, 1, 0) : -1;
    const int32_t list_no_selection =
        list_control ? state.host->windows->ui_list_ctrl_get_selected_item(list_control) : -2;
    const int32_t list_delete_second =
        list_control ? state.host->windows->ui_list_ctrl_delete_item(list_control, 1) : -1;
    const int32_t list_count_one = list_control ? state.host->windows->ui_list_ctrl_get_item_count(list_control) : -1;
    const int32_t list_clear = list_control ? state.host->windows->ui_list_ctrl_delete_all_items(list_control) : -1;
    const int32_t list_count_zero = list_control ? state.host->windows->ui_list_ctrl_get_item_count(list_control) : -1;
    char invalid_list_text[8]{};
    const int32_t list_reject_invalid_row =
        list_control ? state.host->windows->ui_list_ctrl_get_item_text(list_control, 0, 0, invalid_list_text,
                                                                       sizeof(invalid_list_text))
                     : -1;
    const int32_t list_reject_invalid_column =
        list_control ? state.host->windows->ui_list_ctrl_set_item_text(list_control, 0, 3, "bad") : -1;
    const int32_t list_reject_wrong_handle =
        frame_window ? state.host->windows->ui_list_ctrl_get_item_count(frame_window) : 0;
    const bool list_control_ok = list_control != 0 && list_column_reference == 0 && list_column_value == 1 &&
                                 list_row_first == 0 && list_row_second == 1 && list_set_value == 1 &&
                                 list_get_value == 1 && std::strcmp(list_cell_value, "10k") == 0 &&
                                 list_get_short == 1 && std::strcmp(list_short_value, "10") == 0 &&
                                 list_count_two == 2 && list_select == 1 && list_selected == 1 && list_deselect == 1 &&
                                 list_no_selection == -1 && list_delete_second == 1 && list_count_one == 1 &&
                                 list_clear == 1 && list_count_zero == 0 && list_reject_invalid_row == -1 &&
                                 list_reject_invalid_column == -1 && list_reject_wrong_handle == -1;
    native_controls_ok = native_controls_ok && list_control_ok;

    int sizer_replacement_ok = 1;
    int sizer_owner_destroyed_ok = 1;
    int sizer_ownership_ok = 1;
#if defined(KUA_SMOKE_WITH_WX)
    const uint64_t old_root_sizer = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t old_nested_sizer = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t old_deep_sizer = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t old_deep_added =
        old_nested_sizer && old_deep_sizer
            ? state.host->windows->ui_sizer_add(old_nested_sizer, old_deep_sizer, 1, wxEXPAND, 0)
            : -1;
    const int32_t old_nested_added =
        old_root_sizer && old_nested_sizer
            ? state.host->windows->ui_sizer_add(old_root_sizer, old_nested_sizer, 1, wxEXPAND, 0)
            : -1;
    const int32_t old_sizer_attached =
        old_root_sizer ? state.host->windows->ui_window_set_sizer(panel, old_root_sizer) : -1;

    const uint64_t new_root_sizer = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t new_nested_sizer = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t new_deep_sizer = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t new_deep_added =
        new_nested_sizer && new_deep_sizer
            ? state.host->windows->ui_sizer_add(new_nested_sizer, new_deep_sizer, 1, wxEXPAND, 0)
            : -1;
    const int32_t new_nested_added =
        new_root_sizer && new_nested_sizer
            ? state.host->windows->ui_sizer_add(new_root_sizer, new_nested_sizer, 1, wxEXPAND, 0)
            : -1;
    const int32_t new_sizer_attached =
        new_root_sizer ? state.host->windows->ui_window_set_sizer(panel, new_root_sizer) : -1;
    const uint64_t late_sizer = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t late_sizer_added = new_deep_sizer && late_sizer
                                         ? state.host->windows->ui_sizer_add(new_deep_sizer, late_sizer, 1, wxEXPAND, 0)
                                         : -1;
    const int32_t old_root_stale =
        old_root_sizer ? state.host->windows->ui_sizer_add(old_root_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t old_nested_stale =
        old_nested_sizer ? state.host->windows->ui_sizer_add(old_nested_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t old_deep_stale =
        old_deep_sizer ? state.host->windows->ui_sizer_add(old_deep_sizer, frame_window, 0, 0, 0) : 0;
    sizer_replacement_ok = old_deep_added > 0 && old_nested_added > 0 && old_sizer_attached > 0 && new_deep_added > 0 &&
                           new_nested_added > 0 && new_sizer_attached > 0 && late_sizer_added > 0 &&
                           old_root_stale == -1 && old_nested_stale == -1 && old_deep_stale == -1;

    const uint64_t sizer_owner_a =
        state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_PANEL, -1, "KUA sizer owner A", 0);
    const uint64_t sizer_owner_b =
        state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_PANEL, -1, "KUA sizer owner B", 0);
    const uint64_t sizer_owner_c =
        state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_PANEL, -1, "KUA sizer owner C", 0);
    const uint64_t sizer_owner_d =
        state.host->windows->ui_window_create(panel, KUA_UI_WINDOW_PANEL, -1, "KUA sizer owner D", 0);
    const uint64_t sizer_foreign_window =
        sizer_owner_b ? state.host->windows->ui_window_create(sizer_owner_b, KUA_UI_WINDOW_BUTTON, -1, "foreign", 0)
                      : 0;
    const uint64_t sizer_owned_window =
        sizer_owner_a ? state.host->windows->ui_window_create(sizer_owner_a, KUA_UI_WINDOW_BUTTON, -1, "owned", 0) : 0;
    const uint64_t window_sizer_a = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t window_sizer_b = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t first_window_membership =
        window_sizer_a && sizer_owned_window
            ? state.host->windows->ui_sizer_add(window_sizer_a, sizer_owned_window, 0, 0, 0)
            : -1;
    const int32_t duplicate_window_membership =
        window_sizer_b && sizer_owned_window
            ? state.host->windows->ui_sizer_add(window_sizer_b, sizer_owned_window, 0, 0, 0)
            : -1;
    const int32_t window_sizer_a_attached =
        sizer_owner_a && window_sizer_a ? state.host->windows->ui_window_set_sizer(sizer_owner_a, window_sizer_a) : -1;
    const int32_t window_sizer_b_attached =
        sizer_owner_b && window_sizer_b ? state.host->windows->ui_window_set_sizer(sizer_owner_b, window_sizer_b) : -1;
    const int32_t window_sizer_same_owner =
        sizer_owner_a && window_sizer_a ? state.host->windows->ui_window_set_sizer(sizer_owner_a, window_sizer_a) : -1;
    const int32_t window_sizer_second_owner =
        sizer_owner_b && window_sizer_a ? state.host->windows->ui_window_set_sizer(sizer_owner_b, window_sizer_a) : 0;
    const int32_t foreign_window_membership =
        window_sizer_a && sizer_foreign_window
            ? state.host->windows->ui_sizer_add(window_sizer_a, sizer_foreign_window, 0, 0, 0)
            : -1;

    const uint64_t nested_sizer_a = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t nested_sizer_b = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t nested_child_sizer = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t nested_first_parent =
        nested_sizer_a && nested_child_sizer
            ? state.host->windows->ui_sizer_add(nested_sizer_a, nested_child_sizer, 1, wxEXPAND, 0)
            : -1;
    const int32_t nested_second_parent =
        nested_sizer_b && nested_child_sizer
            ? state.host->windows->ui_sizer_add(nested_sizer_b, nested_child_sizer, 1, wxEXPAND, 0)
            : -1;
    const int32_t nested_direct_window_root =
        sizer_owner_c && nested_child_sizer
            ? state.host->windows->ui_window_set_sizer(sizer_owner_c, nested_child_sizer)
            : -1;
    const int32_t nested_root_a_attached =
        sizer_owner_c && nested_sizer_a ? state.host->windows->ui_window_set_sizer(sizer_owner_c, nested_sizer_a) : -1;
    const int32_t nested_root_b_attached =
        sizer_owner_d && nested_sizer_b ? state.host->windows->ui_window_set_sizer(sizer_owner_d, nested_sizer_b) : -1;

    const uint64_t foreign_window_root = state.host->windows->ui_sizer_create(KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t foreign_window_root_add =
        foreign_window_root && sizer_foreign_window
            ? state.host->windows->ui_sizer_add(foreign_window_root, sizer_foreign_window, 0, 0, 0)
            : -1;
    const int32_t foreign_window_wrong_root =
        sizer_owner_a && foreign_window_root
            ? state.host->windows->ui_window_set_sizer(sizer_owner_a, foreign_window_root)
            : -1;
    const int32_t foreign_window_right_root =
        sizer_owner_b && foreign_window_root
            ? state.host->windows->ui_window_set_sizer(sizer_owner_b, foreign_window_root)
            : -1;

    sizer_ownership_ok = first_window_membership > 0 && duplicate_window_membership == -1 &&
                         window_sizer_a_attached > 0 && window_sizer_b_attached > 0 && window_sizer_same_owner > 0 &&
                         window_sizer_second_owner == -1 && foreign_window_membership == -1 &&
                         nested_first_parent > 0 && nested_second_parent == -1 && nested_direct_window_root == -1 &&
                         nested_root_a_attached > 0 && nested_root_b_attached > 0 && foreign_window_root_add > 0 &&
                         foreign_window_wrong_root == -1 && foreign_window_right_root > 0;
#endif

    result.top_level_initial = top_level_initial;
    result.window_observer = window_observer;
    result.dialog = dialog;
    result.dialog_shown = dialog_shown;
    result.dialog_hidden = dialog_hidden;
    result.dialog_enumerated = dialog_enumerated;
    result.dialog_destroyed = dialog_destroyed;
    result.stale_dialog_handle = stale_dialog_handle;
    result.destroy_probe = destroy_probe;
    result.destroy_probe_result = destroy_probe_result;
    result.stale_destroy_probe = stale_destroy_probe;
    result.expired_destroy_event_handle = expired_destroy_event_handle;
    result.panel = panel;
    result.notebook = notebook;
    result.page = page;
    result.page_added = page_added;
    result.page_count = page_count;
    result.notebook_ops_ok = notebook_ops_ok;
    std::snprintf(result.class_name, sizeof(result.class_name), "%s", class_name);
    result.class_read = class_read;
    result.native_controls_ok = native_controls_ok && observer_removal_ok;
    result.text_control_ok = text_control_ok;
    result.check_box_ok = check_box_ok;
    result.choice_control_ok = choice_control_ok;
    result.common_window_ops_ok = common_window_ops_ok;
    result.sizer_replacement_ok = sizer_replacement_ok;
    result.sizer_owner_destroyed_ok = sizer_owner_destroyed_ok;
    result.sizer_ownership_ok = sizer_ownership_ok;
    result.native_previews_ok = native_previews_ok;
#if defined(KUA_SMOKE_WITH_WX)
    result.new_root_sizer = new_root_sizer;
    result.new_nested_sizer = new_nested_sizer;
    result.new_deep_sizer = new_deep_sizer;
    result.late_sizer = late_sizer;
#endif
    return result;
}

void finish_window_smoke(SmokeRuntime& state, uint64_t frame_window, WindowSmokeResult& windows)
{
    const uint64_t panel = windows.panel;
    const uint64_t new_root_sizer = windows.new_root_sizer;
    const uint64_t new_nested_sizer = windows.new_nested_sizer;
    const uint64_t new_deep_sizer = windows.new_deep_sizer;
    const uint64_t late_sizer = windows.late_sizer;
    int sizer_owner_destroyed_ok = windows.sizer_owner_destroyed_ok;
    const int32_t panel_destroyed = panel ? state.host->windows->ui_window_destroy(panel) : -1;
#if defined(KUA_SMOKE_WITH_WX)
    const int32_t new_root_stale =
        new_root_sizer ? state.host->windows->ui_sizer_add(new_root_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t new_nested_stale =
        new_nested_sizer ? state.host->windows->ui_sizer_add(new_nested_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t new_deep_stale =
        new_deep_sizer ? state.host->windows->ui_sizer_add(new_deep_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t late_sizer_stale =
        late_sizer ? state.host->windows->ui_sizer_add(late_sizer, frame_window, 0, 0, 0) : 0;
    sizer_owner_destroyed_ok = panel_destroyed > 0 && new_root_stale == -1 && new_nested_stale == -1 &&
                               new_deep_stale == -1 && late_sizer_stale == -1;
#endif

    windows.panel_destroyed = panel_destroyed;
    windows.sizer_owner_destroyed_ok = sizer_owner_destroyed_ok;
}

} // namespace kua::smoke

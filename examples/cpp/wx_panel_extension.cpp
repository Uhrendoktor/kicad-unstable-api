/**
 * @file wx_panel_extension.cpp
 * @brief C++ extension using wxWidgets directly with a borrowed KUA parent.
 *
 * Build this example with examples/cpp/CMakeLists.txt and wxWidgets configured
 * to use the exact binary runtime loaded by the target KiCad installation.
 */

#include <kicad_unstable_api/plugin_metadata.h>
#include <kicad_unstable_api/kua.hpp>

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/weakref.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace
{

constexpr uint32_t kMaxSelectionItems = 64u;
constexpr uint32_t kItemUuidCapacity = 128u;
constexpr uint32_t kItemClassCapacity = 128u;
constexpr uint32_t kDocumentUuidCapacity = 128u;
constexpr uint32_t kSheetPathCapacity = 1024u;

struct SelectedItemIdentity
{
    std::string uuid;
    std::string item_class;
};

const KUA_HostApi* g_host{};
uint64_t g_editor_frame{};
uint32_t g_editor_kind{};
wxWeakRef<wxDialog> g_dialog;
wxWeakRef<wxButton> g_button;
wxWeakRef<wxButton> g_selection_button;
wxWeakRef<wxButton> g_symbol_button;

void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

bool read_selection_identity(uint64_t editor_frame, uint32_t index, SelectedItemIdentity& item,
                             std::string& document_uuid, std::string& sheet_path)
{
    char item_uuid[kItemUuidCapacity] = {};
    char item_class[kItemClassCapacity] = {};
    char current_document_uuid[kDocumentUuidCapacity] = {};
    char current_sheet_path[kSheetPathCapacity] = {};

    if (!g_host || !g_host->editor ||
        g_host->editor->ui_selection_get_item_identity(
            editor_frame, index, item_uuid, static_cast<uint32_t>(sizeof(item_uuid)), item_class,
            static_cast<uint32_t>(sizeof(item_class)), current_document_uuid,
            static_cast<uint32_t>(sizeof(current_document_uuid)), current_sheet_path,
            static_cast<uint32_t>(sizeof(current_sheet_path))) != 1 ||
        item_uuid[0] == '\0' || current_document_uuid[0] == '\0')
        return false;

    if (index == 0) {
        document_uuid = current_document_uuid;
        sheet_path = current_sheet_path;
    } else if (document_uuid != current_document_uuid || sheet_path != current_sheet_path) {
        return false;
    }

    item.uuid = item_uuid;
    item.item_class = item_class;
    return true;
}

bool set_item_selected(uint64_t editor_frame, const std::string& document_uuid, const std::string& sheet_path,
                       const SelectedItemIdentity& item, int32_t selected)
{
    return g_host && g_host->editor &&
           g_host->editor->ui_selection_set_item_selected(editor_frame, document_uuid.c_str(), sheet_path.c_str(),
                                                          item.uuid.c_str(), selected) == 1;
}

bool restore_selection(uint64_t editor_frame, const std::string& document_uuid, const std::string& sheet_path,
                       const std::vector<SelectedItemIdentity>& items)
{
    bool restored = true;

    for (const SelectedItemIdentity& item : items) {
        if (!set_item_selected(editor_frame, document_uuid, sheet_path, item, 1))
            restored = false;
    }

    return restored;
}

bool selection_matches_snapshot(uint64_t editor_frame, const std::string& document_uuid,
                                const std::string& sheet_path, const std::vector<SelectedItemIdentity>& items)
{
    if (!g_host || !g_host->editor ||
        g_host->editor->ui_selection_get_count(editor_frame) != static_cast<int32_t>(items.size()))
        return false;

    std::vector<bool> matched(items.size(), false);
    for (uint32_t current_index = 0; current_index < static_cast<uint32_t>(items.size()); ++current_index) {
        SelectedItemIdentity current;
        std::string current_document_uuid;
        std::string current_sheet_path;

        if (!read_selection_identity(editor_frame, current_index, current, current_document_uuid, current_sheet_path) ||
            current_document_uuid != document_uuid || current_sheet_path != sheet_path)
            return false;

        bool found = false;
        for (std::size_t expected_index = 0; expected_index < items.size(); ++expected_index) {
            if (!matched[expected_index] && current.uuid == items[expected_index].uuid &&
                current.item_class == items[expected_index].item_class) {
                matched[expected_index] = true;
                found = true;
                break;
            }
        }

        if (!found)
            return false;
    }

    return true;
}

void round_trip_current_selection()
{
    if (!g_host || !g_host->editor || g_editor_frame == 0)
        return;

    const int32_t selection_count = g_host->editor->ui_selection_get_count(g_editor_frame);
    if (selection_count <= 0) {
        log_message(1, "KUA wxWidgets example: select at least one item before running the selection round-trip");
        return;
    }

    if (static_cast<uint32_t>(selection_count) > kMaxSelectionItems) {
        log_message(2, "KUA wxWidgets example: selection exceeds the 64-item safety limit; no change was made");
        return;
    }

    const int32_t modified_before = g_host->editor->ui_document_is_modified(g_editor_frame);
    if (modified_before < 0) {
        log_message(2, "KUA wxWidgets example: document modified state is unavailable; no change was made");
        return;
    }

    std::string document_uuid;
    std::string sheet_path;
    std::vector<SelectedItemIdentity> items;
    items.reserve(static_cast<std::size_t>(selection_count));

    for (int32_t index = 0; index < selection_count; ++index) {
        SelectedItemIdentity item;
        if (!read_selection_identity(g_editor_frame, static_cast<uint32_t>(index), item, document_uuid, sheet_path)) {
            log_message(2, "KUA wxWidgets example: selection identity is missing or spans ambiguous contexts");
            return;
        }

        items.push_back(item);
    }

    // Toggle the first item off and back on, then clear and rebuild the snapshot.
    // These KUA operations do not dispatch normal TOOL_MANAGER selection events.
    if (!set_item_selected(g_editor_frame, document_uuid, sheet_path, items.front(), 0)) {
        log_message(2, "KUA wxWidgets example: could not deselect the first item; selection was not cleared");
        return;
    }

    if (!set_item_selected(g_editor_frame, document_uuid, sheet_path, items.front(), 1)) {
        (void)restore_selection(g_editor_frame, document_uuid, sheet_path, items);
        log_message(3, "KUA wxWidgets example: failed to reselect the first item; attempted snapshot restoration");
        return;
    }

    if (g_host->editor->ui_selection_clear(g_editor_frame, document_uuid.c_str(), sheet_path.c_str()) != 1) {
        (void)restore_selection(g_editor_frame, document_uuid, sheet_path, items);
        log_message(3, "KUA wxWidgets example: native selection clear failed; attempted snapshot restoration");
        return;
    }

    if (g_host->editor->ui_selection_get_count(g_editor_frame) != 0) {
        (void)restore_selection(g_editor_frame, document_uuid, sheet_path, items);
        log_message(3, "KUA wxWidgets example: selection was not empty after clear; attempted snapshot restoration");
        return;
    }

    if (!restore_selection(g_editor_frame, document_uuid, sheet_path, items)) {
        log_message(3, "KUA wxWidgets example: could not restore every selected item");
        return;
    }

    if (!selection_matches_snapshot(g_editor_frame, document_uuid, sheet_path, items)) {
        log_message(3, "KUA wxWidgets example: restored selection does not match the original snapshot");
        return;
    }

    const int32_t modified_after = g_host->editor->ui_document_is_modified(g_editor_frame);
    if (modified_after != modified_before) {
        log_message(2, "KUA wxWidgets example: selection round-trip completed but document modified state changed");
        return;
    }

    log_message(1, "KUA wxWidgets example: selection set/clear round-trip restored every item; document unchanged");
}

/**
 * @brief Handle the example dialog's button click.
 *
 * @param event Native wxWidgets button event. The event is forwarded after
 * updating the dialog title.
 *
 * @return No value.
 *
 * @example examples/cpp/wx_panel_extension.cpp
 */
void on_button(wxCommandEvent& event)
{
    if (wxDialog* dialog = g_dialog.get())
        dialog->SetTitle("KUA wxWidgets example - clicked");

    event.Skip();
}

void on_selection_button(wxCommandEvent& event)
{
    round_trip_current_selection();
    event.Skip();
}

void on_symbol_editor_button(wxCommandEvent& event)
{
    if (g_host && g_host->editor && g_host->editor->ui_symbol_editor_open && g_editor_frame != 0 &&
        g_editor_kind == KUA_EDITOR_SCHEMATIC) {
        const uint64_t first_handle = g_host->editor->ui_symbol_editor_open(g_editor_frame);
        const uint64_t second_handle = g_host->editor->ui_symbol_editor_open(g_editor_frame);

        if (first_handle != 0 && first_handle == second_handle) {
            log_message(1, "KUA wxWidgets example: native Symbol Editor opened/reused with a stable root handle");
            if (wxDialog* dialog = g_dialog.get())
                dialog->SetTitle("KUA wxWidgets example - Symbol Editor active");
        } else {
            log_message(2, "KUA wxWidgets example: native Symbol Editor could not be opened or reused");
        }
    }

    event.Skip();
}

/**
 * @brief Validate the KUA capabilities needed by this example.
 *
 * @param host Process-lifetime KUA host descriptor supplied by the loader.
 *
 * @return Nonzero to accept the extension; zero to reject it.
 *
 * @example examples/cpp/wx_panel_extension.cpp
 */
int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->windows ||
        !host->windows->ui_window_get_native_window || !host->windows->ui_window_get_handle || !host->editor ||
        !host->editor->ui_selection_get_count || !host->editor->ui_selection_get_item_identity ||
        !host->editor->ui_selection_set_item_selected || !host->editor->ui_selection_clear ||
        !host->editor->ui_document_is_modified || !host->editor->ui_symbol_editor_open)
        return 0;

    g_host = host;
    return 1;
}

/**
 * @brief Create a native wxWidgets dialog owned by the current editor window.
 *
 * @param context Callback-scoped editor identity. The callback does not retain
 * this pointer; it copies the KUA window handle into a borrowed wrapper.
 *
 * @return No value. The callback is GUI-thread-only.
 *
 * @example examples/cpp/wx_panel_extension.cpp
 */
void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || g_dialog.get() ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return;

    const kua::borrowed_wx_window parent = kua::editor_window(g_host, context);
    wxWindow* native_parent = parent.get();

    if (!native_parent)
        return;

    // Round-trip the borrowed wxWidgets parent without retaining it or changing ownership.
    const uint64_t parent_handle = g_host->windows->ui_window_get_handle(native_parent);
    if (parent_handle == 0 || parent_handle != context->editor_window) {
        log_message(2, "KUA wxWidgets example: borrowed parent did not resolve to its original KUA handle");
        return;
    }

    g_editor_frame = parent_handle;
    g_editor_kind = context->editor_kind;

    // wxWidgets owns this dialog through its native parent relationship.
    // KUA and the wrapper do not own or extend the parent window's lifetime.
    auto* dialog = new wxDialog(native_parent, wxID_ANY, "KUA wxWidgets example", wxDefaultPosition, wxSize(480, 270));

    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* panel = new wxPanel(dialog, wxID_ANY);
    auto* panel_layout = new wxBoxSizer(wxVERTICAL);

    panel_layout->Add(new wxStaticText(panel, wxID_ANY, "This panel and its controls use wxWidgets directly."), 0,
                      wxALL, 12);
    panel_layout->Add(
        new wxStaticText(panel, wxID_ANY,
                         "Use the selection round-trip only while the editor is idle; it does not dispatch "
                         "TOOL_MANAGER events."),
        0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

    auto* button = new wxButton(panel, wxID_ANY, "Click");
    panel_layout->Add(button, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

    auto* selection_button = new wxButton(panel, wxID_ANY, "Round-trip current selection");
    panel_layout->Add(selection_button, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

    wxButton* symbol_button = nullptr;
    if (context->editor_kind == KUA_EDITOR_SCHEMATIC) {
        symbol_button = new wxButton(panel, wxID_ANY, "Open / focus Symbol Editor");
        panel_layout->Add(symbol_button, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
    }

    panel->SetSizer(panel_layout);
    layout->Add(panel, 1, wxEXPAND | wxALL, 8);
    dialog->SetSizerAndFit(layout);

    button->Bind(wxEVT_BUTTON, &on_button);
    selection_button->Bind(wxEVT_BUTTON, &on_selection_button);
    if (symbol_button)
        symbol_button->Bind(wxEVT_BUTTON, &on_symbol_editor_button);

    g_button = button;
    g_selection_button = selection_button;
    g_symbol_button = symbol_button;
    g_dialog = dialog;

    dialog->Show();
}

/**
 * @brief Release extension-owned event bindings and dialog state.
 *
 * @return No value. Native module code remains mapped after this callback;
 * the extension must still revoke callbacks and clear state.
 *
 * @example examples/cpp/wx_panel_extension.cpp
 */
void shutdown()
{
    if (wxButton* button = g_button.get())
        button->Unbind(wxEVT_BUTTON, &on_button);
    if (wxButton* selection_button = g_selection_button.get())
        selection_button->Unbind(wxEVT_BUTTON, &on_selection_button);
    if (wxButton* symbol_button = g_symbol_button.get())
        symbol_button->Unbind(wxEVT_BUTTON, &on_symbol_editor_button);
    if (wxDialog* dialog = g_dialog.get())
        dialog->Destroy();

    g_button = nullptr;
    g_selection_button = nullptr;
    g_symbol_button = nullptr;
    g_dialog = nullptr;
    g_editor_frame = 0;
    g_editor_kind = KUA_EDITOR_UNKNOWN;
    g_host = nullptr;
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown);

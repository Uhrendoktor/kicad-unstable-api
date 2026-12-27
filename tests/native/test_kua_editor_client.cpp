#include <kicad_unstable_api/editor_client.hpp>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstring>
#include <limits>

namespace
{
using namespace kua;
constexpr std::uint64_t frame = UINT64_C(0x100000077);
constexpr editor_frame_handle token(frame);
std::int32_t status = 1;
int mutations{};
bool fail_second{};
int path_calls{};
int field_mode{};
int field_calls{};
std::uint32_t expected_field_kind{KUA_UI_DOCUMENT_FIELD_REFERENCE};
std::string field_text;
int net_class_count_mode{};
int net_class_name_mode{};
int net_class_properties_mode{};

std::int32_t copy(const std::string& value, char* out, std::uint32_t capacity)
{
    if (out) {
        assert(capacity > value.size());
        std::memcpy(out, value.c_str(), value.size() + 1);
    } else {
        assert(capacity == 0);
    }
    return static_cast<std::int32_t>(value.size());
}

void read_document(KUA_HostApi& host, KUA_EditorApi& api)
{
    const editor_client client(&host, token);
    assert(client.available() && client.frame() == token);
    assert(!client.path() && !client.modified() && !client.selection_count() && !client.active_scope());
    assert(!client.sheet_paths("root") && !client.board_items() && !client.open_symbol_editor());
    api.ui_document_get_path = [](std::uint64_t f, char* out, std::uint32_t n) {
        if (f != frame)
            return -1;
        return copy(std::string(5000, 'a') + "\xc3\xa4.kicad_sch", out, n);
    };
    assert(client.path() == std::string(5000, 'a') + "\xc3\xa4.kicad_sch");
    assert(!editor_client(&host, editor_frame_handle(1)).path());
    api.ui_document_get_path = [](std::uint64_t, char* out, std::uint32_t) { return out ? 8 : 6; };
    assert(!client.path());
    api.ui_document_get_path = [](std::uint64_t, char* out, std::uint32_t capacity) {
        if (out)
            std::memset(out, 'X', capacity);
        return 2;
    };
    assert(!client.path());
    api.ui_document_get_path = [](std::uint64_t, char*, std::uint32_t) { return 0; };
    assert(client.path() == "");
    api.ui_document_is_modified = [](std::uint64_t) { return status; };
    for (auto v : {0, 1, -1, 2}) {
        status = v;
        const auto modified = client.modified();
        if (v == 0 || v == 1)
            assert(modified && *modified == (v == 1));
        else
            assert(!modified);
    }

    api.ui_document_get_identity = [](std::uint64_t, char* p, std::uint32_t n) { return copy("root", p, n); };
    assert(!client.active_scope());
    api.ui_schematic_get_current_sheet_path = [](std::uint64_t, char* p, std::uint32_t n) {
        ++path_calls;
        return copy("/root/b", p, n);
    };
    auto scope = client.active_scope();
    assert(scope && scope->document_uuid == "root" && scope->sheet_path == "/root/b" && path_calls == 2);
    api.ui_schematic_get_sheet_path_count = [](std::uint64_t f, const char* root, std::uint32_t* n) {
        assert(f == frame);
        if (std::strcmp(root, "root"))
            return -1;
        *n = 2;
        return 1;
    };
    api.ui_schematic_get_sheet_path_at = [](std::uint64_t, const char*, std::uint32_t i, char* p, std::uint32_t n) {
        if (i == 1 && fail_second)
            return 0;
        return copy(i == 0 ? "/root/a" : "/root/b", p, n);
    };
    const auto paths = client.sheet_paths("root");
    assert(paths && paths->size() == 2 && paths->front() == "/root/a" && paths->back() == "/root/b");
    fail_second = true;
    assert(!client.sheet_paths("root") && !client.sheet_paths("wrong"));
    fail_second = false;
    api.ui_symbol_editor_open = [](std::uint64_t f) { return f; };
    assert(client.open_symbol_editor() == token);

    host.editor_kind = KUA_EDITOR_PCB;
    api.ui_board_get_item_counts = [](std::uint64_t, std::uint64_t* f, std::uint64_t* t, std::uint64_t* d,
                                      std::uint64_t* z) {
        *f = frame;
        *t = 7;
        *d = 8;
        *z = 9;
        return 1;
    };
    const editor_client pcb(&host, token);
    auto board = pcb.active_scope();
    assert(board && board->sheet_path.empty() && path_calls == 2);
    const auto counts = pcb.board_items();
    assert(counts && counts->footprints == frame && counts->track_items == 7 && counts->drawings == 8 &&
           counts->zones == 9);
    host.editor_kind = KUA_EDITOR_SCHEMATIC;
}

void inspect_project_net_classes(const editor_client& client, KUA_EditorApi& api)
{
    api.ui_project_get_net_class_count = nullptr;
    assert(!client.project_net_classes());

    api.ui_project_get_net_class_name = [](std::uint64_t f, std::uint32_t index, char* buffer, std::uint32_t capacity) {
        assert(f == frame);
        if (index > 1)
            return -1;
        if (net_class_name_mode == 1 && index == 1 && buffer) {
            const std::string changed = "changed";
            const auto copied = std::min(changed.size(), static_cast<std::size_t>(capacity - 1));
            std::memcpy(buffer, changed.data(), copied);
            buffer[copied] = '\0';
            return static_cast<std::int32_t>(changed.size());
        }
        return copy(index == 0 ? "Default" : "Signal", buffer, capacity);
    };
    api.ui_project_get_net_class_properties = [](std::uint64_t f, std::uint32_t index,
                                                 KUA_NetClassProperties* properties) {
        assert(f == frame && properties && index < 2);
        if (net_class_properties_mode == 1 && index == 1)
            return 0;
        properties->is_default = net_class_properties_mode == 2 ? 2 : (index == 0 ? 1 : 0);
        properties->clearance_iu = index == 0 ? 200000 : -1;
        properties->track_width_iu = index == 0 ? 250000 : 300000;
        properties->via_diameter_iu = -1;
        properties->via_drill_iu = -1;
        properties->microvia_diameter_iu = -1;
        properties->microvia_drill_iu = -1;
        properties->diff_pair_width_iu = 400000;
        properties->diff_pair_gap_iu = 150000;
        properties->diff_pair_via_gap_iu = -1;
        return 1;
    };

    api.ui_project_get_net_class_count = [](std::uint64_t f) {
        assert(f == frame);
        if (net_class_count_mode == 1)
            return -1;
        return net_class_count_mode == 2 ? 0 : 2;
    };
    net_class_count_mode = 1;
    assert(!client.project_net_classes());
    net_class_count_mode = 2;
    auto none = client.project_net_classes();
    assert(none && none->empty());

    net_class_count_mode = 0;
    net_class_name_mode = 0;
    net_class_properties_mode = 0;
    auto classes = client.project_net_classes();
    assert(classes && classes->size() == 2);
    assert(classes->at(0).name == "Default" && classes->at(0).properties.is_default);
    assert(classes->at(0).properties.clearance_iu == 200000);
    assert(classes->at(1).name == "Signal" && !classes->at(1).properties.is_default);
    assert(classes->at(1).properties.clearance_iu == -1);
    assert(classes->at(1).properties.track_width_iu == 300000);

    net_class_name_mode = 1;
    assert(!client.project_net_classes());
    net_class_name_mode = 0;
    net_class_properties_mode = 1;
    assert(!client.project_net_classes());
    net_class_properties_mode = 2;
    assert(!client.project_net_classes());
    net_class_properties_mode = 0;
    api.ui_project_get_net_class_properties = nullptr;
    assert(!client.project_net_classes());
}

void inspect_builtin_fields(const editor_client& client, KUA_EditorApi& api, const item_ref& item)
{
    api.ui_document_get_builtin_field_value = [](std::uint64_t f, const char* document, const char* sheet,
                                                 const char* uuid, std::uint32_t kind, std::int32_t* found,
                                                 char* buffer, std::uint32_t capacity) {
        assert(f == frame && std::strcmp(document, "root") == 0 && std::strcmp(sheet, "/root/b") == 0);
        assert(std::strcmp(uuid, "same-symbol") == 0 && kind == expected_field_kind && found);
        ++field_calls;

        if (field_mode == 6)
            return -1;
        if (field_mode == 0) {
            *found = 0;
            return 0;
        }
        if (field_mode == 5) {
            *found = 2;
            return 0;
        }

        *found = 1;
        std::string text = field_text;
        if (field_mode == 3 && buffer)
            text = "changed";
        if (buffer) {
            if (field_mode == 4) {
                std::memset(buffer, 0x7f, capacity);
            } else {
                assert(capacity > 0);
                const auto written = std::min(text.size(), static_cast<std::size_t>(capacity - 1));
                std::memcpy(buffer, text.data(), written);
                buffer[written] = '\0';
            }
        }
        return static_cast<std::int32_t>(text.size());
    };

    field_calls = 0;
    field_mode = 0;
    auto absent = client.builtin_field(item, builtin_field_kind::reference);
    assert(absent && !absent->found && absent->value.empty() && field_calls == 1);

    field_mode = 1;
    expected_field_kind = KUA_UI_DOCUMENT_FIELD_VALUE;
    field_text.clear();
    auto empty = client.builtin_field(item, builtin_field_kind::value);
    assert(empty && empty->found && empty->value.empty() && field_calls == 3);

    field_mode = 2;
    field_text = "R_\xc2\xb5";
    expected_field_kind = KUA_UI_DOCUMENT_FIELD_FOOTPRINT;
    auto value = client.builtin_field(item, builtin_field_kind::footprint);
    assert(value && value->found && value->value == field_text && field_calls == 5);

    field_mode = 3;
    expected_field_kind = KUA_UI_DOCUMENT_FIELD_DATASHEET;
    field_text = "x";
    assert(!client.builtin_field(item, builtin_field_kind::datasheet) && field_calls == 7);

    field_mode = 4;
    expected_field_kind = KUA_UI_DOCUMENT_FIELD_DESCRIPTION;
    field_text = "unterminated";
    assert(!client.builtin_field(item, builtin_field_kind::description) && field_calls == 9);

    field_mode = 5;
    expected_field_kind = KUA_UI_DOCUMENT_FIELD_REFERENCE;
    assert(!client.builtin_field(item, builtin_field_kind::reference) && field_calls == 10);
    field_mode = 6;
    assert(!client.builtin_field(item, builtin_field_kind::reference) && field_calls == 11);

    const auto calls = field_calls;
    assert(!client.builtin_field(item, static_cast<builtin_field_kind>(999)) && field_calls == calls);
    const item_ref invalid{item.scope, std::string("bad\0uuid", 8)};
    assert(!client.builtin_field(invalid, builtin_field_kind::reference) && field_calls == calls);
}

void use_items(const editor_client& client, KUA_EditorApi& api)
{
    api.ui_selection_get_count = [](std::uint64_t) { return status; };
    status = -1;
    assert(!client.selection());
    status = 0;
    assert(client.selection()->empty());
    status = 2;
    assert(!client.selection());
    api.ui_selection_get_item_identity = [](std::uint64_t f, std::uint32_t i, char* uuid, std::uint32_t u, char* type,
                                            std::uint32_t t, char* doc, std::uint32_t d, char* sheet, std::uint32_t s) {
        assert(f == frame);
        if (i > 1 || (i == 1 && fail_second))
            return -1;
        copy("same-symbol", uuid, u);
        copy("SCH_SYMBOL", type, t);
        copy("root", doc, d);
        copy(i == 0 ? "/root/a" : "/root/b", sheet, s);
        return 1;
    };
    const auto selected = client.selection();
    assert(selected && selected->size() == 2 && selected->at(0).class_name == "SCH_SYMBOL");
    fail_second = true;
    assert(!client.selection() && !client.selected(2));
    const auto a = selected->front().item;
    const auto b = selected->back().item;
    assert(a.uuid == b.uuid && a.scope.sheet_path != b.scope.sheet_path);
    inspect_builtin_fields(client, api, b);

    api.ui_document_get_item_class = [](std::uint64_t, const char*, const char* sheet, const char*, char* p,
                                        std::uint32_t n) {
        return std::strcmp(sheet, "/root/b") == 0 ? copy("SCH_SYMBOL", p, n) : 0;
    };
    assert(client.item_class(a) == "" && client.item_class(b) == "SCH_SYMBOL");
    api.ui_document_get_item_bounds = [](std::uint64_t, const char*, const char*, const char*, std::int32_t* has,
                                         double* l, double* t, double* r, double* bottom) {
        *has = 1;
        *l = *t = *r = *bottom = 3;
        return status;
    };
    status = 1;
    auto bounds = client.bounds(b);
    assert(bounds && bounds->found && bounds->rect && bounds->rect->right == 3);
    status = 0;
    bounds = client.bounds(b);
    assert(bounds && !bounds->found && !bounds->rect);
    status = -1;
    assert(!client.bounds(b));
    api.ui_selection_get_item_bounds = [](std::uint64_t, std::uint32_t, std::int32_t* has, double*, double*, double*,
                                          double*) {
        *has = 0;
        return status;
    };
    status = 0;
    assert(!client.selection_bounds(0));
    status = 1;
    auto no_box = client.selection_bounds(0);
    assert(no_box && no_box->found && !no_box->rect);
    api.ui_selection_set_item_selected = [](std::uint64_t f, const char* doc, const char* sheet, const char* id,
                                            std::int32_t yes) {
        assert(f == frame && std::strcmp(id, "same-symbol") == 0 && std::strcmp(doc, "root") == 0);
        assert(std::strcmp(sheet, "/root/b") == 0 && (yes == 0 || yes == 1));
        ++mutations;
        return status;
    };
    api.ui_selection_clear = [](std::uint64_t, const char*, const char*) { return status; };
    api.ui_document_focus_item = [](std::uint64_t, const char*, const char*, const char*, double) { return status; };
    api.ui_document_focus_items = [](std::uint64_t f, const char*, const char*, const char* const* ids, std::uint32_t n,
                                     double margin) {
        assert(f == frame && n == 256 && margin == 0.2 && !std::strcmp(ids[255], "same-symbol"));
        return 1;
    };

    for (auto v : {1, 0, -1, 17}) {
        status = v;
        const auto result = v == 1   ? editor_result::applied
                            : v == 0 ? editor_result::not_applied
                                     : editor_result::error;
        assert(client.set_selected(b, v == 1) == result && client.focus(b) == result);
        assert(client.clear_selection(b.scope) == (v == 1 ? editor_result::applied : editor_result::error));
    }
    assert(client.set_selected({b.scope, std::string("ab\0cd", 5)}, true) == editor_result::error && mutations == 4);
    assert(client.focus(std::vector<item_ref>{a, b}) == editor_result::error);
    assert(client.focus(std::vector<item_ref>(256, b), 0.2) == editor_result::applied);
    assert(client.focus(std::vector<item_ref>(257, b)) == editor_result::error);
    assert(client.focus(b, std::numeric_limits<double>::quiet_NaN()) == editor_result::error);
}

void observe_and_inspect(const editor_client& client, KUA_EditorApi& api)
{
    int calls{};
    const auto callback = [](std::uint64_t, std::uint32_t, std::int32_t, void* data) { ++*static_cast<int*>(data); };
    api.ui_selection_observe = [](std::uint64_t f, KUA_UiSelectionEventCallback cb, void* data) {
        cb(f, KUA_UI_SELECTION_CHANGED, 1, data);
        return f;
    };
    assert(!client.observe(callback, &calls) && calls == 0);
    api.ui_selection_unobserve = [](std::uint64_t handle) { return handle == frame ? 1 : -1; };
    const auto observer = client.observe(callback, &calls);
    assert(observer && calls == 1 && client.unobserve(*observer) && !client.unobserve({}));
    api.ui_action_get_count = [](std::uint64_t) { return 1; };
    api.ui_action_get_descriptor = [](std::uint64_t, std::uint32_t i, KUA_UiActionDescriptor* d, char* p,
                                      std::uint32_t n, char* g, std::uint32_t m) {
        if (i > 0)
            return 0;
        d->action_id = 42;
        copy("example", p, n);
        copy("", g, m);
        return 1;
    };
    assert(client.action_count() == 1 && !client.action(1)->descriptor);
    auto action = client.action(0);
    assert(action && action->descriptor && action->descriptor->action_id == 42 && action->name == "example" &&
           action->group.empty());
}
} // namespace

int main()
{
    KUA_HostApi host{};
    KUA_EditorApi api{};
    host.editor = &api;
    host.editor_kind = KUA_EDITOR_SCHEMATIC;
    assert(!editor_client(&host, token).available());
    host.abi_version = KUA_EXTENSION_ABI_V1;
    assert(!editor_client(nullptr, token).available() && !editor_client(&host, {}).available());
    read_document(host, api);
    const editor_client client(&host, token);
    inspect_project_net_classes(client, api);
    use_items(client, api);
    observe_and_inspect(client, api);
}

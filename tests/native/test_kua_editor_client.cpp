#include <kicad_unstable_api/schematic_tools.h>
#include <kicad_unstable_api/editor_client.hpp>

#ifdef NDEBUG
#undef NDEBUG
#endif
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
int symbol_reads{};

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
    assert(!client.root_schematic_path());
    api.ui_schematic_get_root_path = [](std::uint64_t f, char* out, std::uint32_t n) {
        if (f != frame)
            return -1;
        return copy(std::string("/design/root.kicad_sch"), out, n);
    };
    assert(client.root_schematic_path() == "/design/root.kicad_sch");
    assert(!editor_client(&host, editor_frame_handle(1)).root_schematic_path());
    api.ui_schematic_get_root_path = [](std::uint64_t, char* out, std::uint32_t) {
        return out ? 23 : 0;
    };
    assert(!client.root_schematic_path());
    api.ui_schematic_get_root_path = [](std::uint64_t, char*, std::uint32_t) { return 0; };
    const auto unsaved_root = client.root_schematic_path();
    assert(unsaved_root && unsaved_root->empty());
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
    const std::string catalog = "/tmp/power.kicad_sym";
    assert(!client.open_library_symbol("Power", "Regulator", catalog));
    api.ui_symbol_editor_open_symbol = [](uint64_t f, const char* lib, const char* item, const char* file) {
        assert(f == frame && std::string(lib) == "Power" && std::string(item) == "Regulator");
        return std::string(file) == "/tmp/power.kicad_sym" ? frame : UINT64_C(0);
    };
    assert(client.open_library_symbol("Power", "Regulator", catalog) == token);
    assert(!client.open_library_symbol("Power", "Regulator", "/other"));
    assert(!client.open_library_symbol("Power", std::string("Regulator\0x", 11), catalog));
    assert(!client.open_library_symbol("", "Regulator", catalog));
    assert(!client.open_library_symbol(std::string(256, 'x'), "Regulator", catalog));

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
    const KUA_SchematicToolsV1 tools{nullptr,
                                     [](uint64_t id, const char*, const char*, double x, double y) -> int32_t {
                                         return id == frame && x == 15 && y == -10 ? 1 : 0;
                                     },
                                     nullptr};
    assert(tools.select_symbol_at(token.value(), "root", "/sheet/", 15, -10) == 1);
    assert(tools.select_symbol_at(token.value(), "root", "/sheet/", 0, 0) == 0);
    KUA_HostApi host{};
    KUA_EditorApi api{};
    host.editor = &api;
    host.editor_kind = KUA_EDITOR_SCHEMATIC;
    assert(!editor_client(&host, token).available());
    host.abi_version = KUA_EXTENSION_ABI_V1;
    assert(!editor_client(nullptr, token).available() && !editor_client(&host, {}).available());
    read_document(host, api);
    const editor_client client(&host, token);
    const item_ref symbol{{"root", "/root/child"}, "instance"};
    assert(!client.symbol(symbol));
    symbol_reads = 0;
    api.ui_schematic_read_symbol = [](uint64_t f, const char* doc, const char* path, const char* id,
                                      KUA_SchematicSymbolVisitor copy, void* context) {
        if (f != frame || std::string(doc) != "root")
            return -1;
        const bool child = std::string(path) == "/root/child" && std::string(id) == "instance";
        const bool root = std::string(path) == "/root" && std::string(id) == "root-instance";
        if (!child && !root)
            return -1;
        ++symbol_reads;
        std::string value = root ? "root-rail" : "${VOLTAGE}";
        const KUA_SymbolFieldView fields[] = {{"Rail", value.c_str()}, {"Empty", ""}};
        const KUA_SchematicSymbolView view{"/project/top.kicad_sch", "power", "Rail", root ? "X2" : "X1", fields, 2};
        const auto accepted = copy(&view, context);
        value.clear();
        return accepted;
    };
    const auto snapshot = client.symbol(symbol);
    assert(snapshot && snapshot->library == "power" && snapshot->name == "Rail" && snapshot->reference == "X1" &&
           snapshot->fields.size() == 2 && snapshot->fields.front().second == "${VOLTAGE}" &&
           snapshot->fields.back().second.empty());
    assert(!client.symbol({{"root", "/root/other"}, "instance"}));

    // KUA's selected root occurrence carries an empty item path even though
    // the live Eeschema editor identifies its root sheet as "/root".
    api.ui_schematic_get_current_sheet_path = [](uint64_t, char* p, uint32_t n) { return copy("/root", p, n); };
    const item_ref root_symbol{{"root", ""}, "root-instance"};
    const auto root_snapshot = client.symbol(root_symbol);
    assert(root_snapshot && root_snapshot->reference == "X2" && root_snapshot->fields.front().second == "root-rail");
    assert(symbol_reads == 2);

    // Empty identity must not be guessed as the root when a child sheet is active.
    api.ui_schematic_get_current_sheet_path = [](uint64_t, char* p, uint32_t n) { return copy("/root/1", p, n); };
    assert(!client.symbol(root_symbol));
    assert(symbol_reads == 2);
    use_items(client, api);
    observe_and_inspect(client, api);
}

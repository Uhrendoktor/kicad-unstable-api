#include <kicad_unstable_api/preview_client.hpp>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstring>
#include <limits>
#include <utility>

namespace
{
using namespace kua;
constexpr std::uint64_t kFrame = UINT64_C(0x100000077);
constexpr std::uint64_t kParent = UINT64_C(0x100000088);
constexpr std::uint64_t kPreview = UINT64_C(0x100000099);
constexpr std::uint64_t kWindow = UINT64_C(0x1000000aa);

std::int32_t g_create_result{1};
int g_symbol_loads{}, g_schematic_loads{}, g_footprint_loads{}, g_board_loads{};
int g_fit_calls{}, g_refresh_calls{}, g_viewport_get_calls{}, g_viewport_set_calls{}, g_destroy_calls{};

std::int32_t fake_create(std::uint64_t frame, std::uint64_t parent, std::uint32_t kind,
                         const KUA_PreviewOptions* options, std::uint64_t* preview, std::uint64_t* window)
{
    assert(frame == kFrame && parent == kParent);
    assert(options && options->struct_size == sizeof(KUA_PreviewOptions) && options->flags == 0);
    if (g_create_result != 1)
        return g_create_result;
    assert(kind >= KUA_PREVIEW_SYMBOL && kind <= KUA_PREVIEW_PCB_LAYOUT);
    *preview = kPreview;
    *window = kWindow;
    return 1;
}

std::int32_t fake_symbol(std::uint64_t preview, const char* library, const char* symbol, std::int32_t unit,
                         std::uint32_t body)
{
    ++g_symbol_loads;
    assert(preview == kPreview && std::strcmp(library, "Device") == 0 && std::strcmp(symbol, "R") == 0);
    assert(unit == 2 && body == KUA_PREVIEW_SYMBOL_BODY_DEMORGAN);
    return 1;
}

std::int32_t fake_schematic(std::uint64_t preview, const char* project, const char* schematic)
{
    ++g_schematic_loads;
    assert(preview == kPreview && std::strcmp(project, "fixture.kicad_pro") == 0);
    assert(std::strcmp(schematic, "fixture.kicad_sch") == 0);
    return 1;
}

std::int32_t fake_footprint(std::uint64_t preview, const char* library, const char* footprint)
{
    ++g_footprint_loads;
    assert(preview == kPreview && std::strcmp(library, "Resistor_SMD") == 0);
    assert(std::strcmp(footprint, "R_0603_1608Metric") == 0);
    return 1;
}

std::int32_t fake_board(std::uint64_t preview, const char* project, const char* board)
{
    ++g_board_loads;
    assert(preview == kPreview && std::strcmp(project, "fixture.kicad_pro") == 0);
    assert(std::strcmp(board, "fixture.kicad_pcb") == 0);
    return 0;
}

std::int32_t fake_fit(std::uint64_t preview)
{
    ++g_fit_calls;
    return preview == kPreview ? 1 : -1;
}
std::int32_t fake_refresh(std::uint64_t preview)
{
    ++g_refresh_calls;
    return preview == kPreview ? 1 : -1;
}

std::int32_t fake_get_viewport(std::uint64_t preview, KUA_PreviewViewport* viewport)
{
    ++g_viewport_get_calls;
    if (preview != kPreview || !viewport || viewport->struct_size != sizeof(*viewport))
        return -1;
    viewport->center_x_iu = 100.0;
    viewport->center_y_iu = -200.0;
    viewport->scale = 0.25;
    return 1;
}

std::int32_t fake_set_viewport(std::uint64_t preview, const KUA_PreviewViewport* viewport)
{
    ++g_viewport_set_calls;
    return preview == kPreview && viewport && viewport->struct_size == sizeof(*viewport) &&
                   viewport->center_x_iu == 400.0 && viewport->center_y_iu == -500.0 && viewport->scale == 0.5
               ? 1
               : -1;
}

std::int32_t fake_destroy(std::uint64_t preview)
{
    ++g_destroy_calls;
    return preview == kPreview ? 1 : -1;
}

KUA_PreviewApi make_api()
{
    KUA_PreviewApi api{};
    api.ui_preview_create = &fake_create;
    api.ui_preview_load_symbol = &fake_symbol;
    api.ui_preview_load_schematic = &fake_schematic;
    api.ui_preview_load_footprint = &fake_footprint;
    api.ui_preview_load_pcb_layout = &fake_board;
    api.ui_preview_fit = &fake_fit;
    api.ui_preview_refresh = &fake_refresh;
    api.ui_preview_get_viewport = &fake_get_viewport;
    api.ui_preview_set_viewport = &fake_set_viewport;
    api.ui_preview_destroy = &fake_destroy;
    return api;
}

void test_each_source(const preview_client& client)
{
    const window_handle parent(kParent);

    auto symbol = client.create(parent, preview_kind::symbol);
    assert(symbol.status == preview_create_status::created && symbol.widget);
    assert(symbol.widget->kind() == preview_kind::symbol && symbol.widget->window().value() == kWindow);
    assert(symbol.widget->load(symbol_preview_source{"Device", "R", 2, preview_symbol_body_style::demorgan}) ==
           preview_status::applied);
    assert(symbol.widget->load(footprint_preview_source{"Resistor_SMD", "R_0603_1608Metric"}) == preview_status::error);
    assert(symbol.widget->destroy() == preview_status::applied);

    auto schematic = client.create(parent, preview_kind::schematic);
    assert(schematic.status == preview_create_status::created && schematic.widget);
    assert(schematic.widget->load(schematic_preview_source{"fixture.kicad_pro", "fixture.kicad_sch"}) ==
           preview_status::applied);
    assert(schematic.widget->destroy() == preview_status::applied);

    auto footprint = client.create(parent, preview_kind::footprint);
    assert(footprint.status == preview_create_status::created && footprint.widget);
    assert(footprint.widget->load(footprint_preview_source{"Resistor_SMD", "R_0603_1608Metric"}) ==
           preview_status::applied);
    assert(footprint.widget->fit() == preview_status::applied);
    assert(footprint.widget->refresh() == preview_status::applied);
    const auto viewport = footprint.widget->viewport();
    assert(viewport && viewport->center_x_iu == 100.0 && viewport->center_y_iu == -200.0 && viewport->scale == 0.25);
    assert(footprint.widget->set_viewport({400.0, -500.0, 0.5}) == preview_status::applied);

    preview_widget moved(std::move(*footprint.widget));
    assert(moved && !*footprint.widget && moved.window().value() == kWindow);
    assert(moved.destroy() == preview_status::applied && !moved);

    auto board = client.create(parent, preview_kind::pcb_layout);
    assert(board.status == preview_create_status::created && board.widget);
    assert(board.widget->load(pcb_layout_preview_source{"fixture.kicad_pro", "fixture.kicad_pcb"}) ==
           preview_status::not_applied);
    assert(board.widget->destroy() == preview_status::applied);

    assert(g_symbol_loads == 1 && g_schematic_loads == 1 && g_footprint_loads == 1 && g_board_loads == 1);
    assert(g_fit_calls == 1 && g_refresh_calls == 1 && g_viewport_get_calls == 1 && g_viewport_set_calls == 1);
    assert(g_destroy_calls == 4);
}
} // namespace

int main()
{
    KUA_PreviewApi api = make_api();
    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.previews = &api;
    const editor_frame_handle frame(kFrame);
    preview_client client(&host, frame);
    assert(client.available());
    assert(!preview_client(nullptr, frame).available());
    assert(!preview_client(&host, {}).available());

    KUA_HostApi wrong_version = host;
    wrong_version.abi_version = 99;
    assert(!preview_client(&wrong_version, frame).available());

    g_create_result = 0;
    auto unsupported = client.create(window_handle(kParent), preview_kind::symbol);
    assert(unsupported.status == preview_create_status::unsupported && !unsupported.widget);
    g_create_result = -1;
    auto rejected = client.create(window_handle(kParent), preview_kind::symbol);
    assert(rejected.status == preview_create_status::error && !rejected.widget);
    g_create_result = 1;
    assert(client.create({}, preview_kind::symbol).status == preview_create_status::error);
    assert(client.create(window_handle(kParent), static_cast<preview_kind>(99)).status == preview_create_status::error);
    assert(client.create(window_handle(kParent), preview_kind::symbol, preview_options{1}).status ==
           preview_create_status::error);

    test_each_source(client);
    assert(!detail::valid_preview_string(std::string("invalid\0path", 12)));
    assert(!detail::valid_viewport({0.0, 0.0, std::numeric_limits<double>::quiet_NaN()}));
    return 0;
}

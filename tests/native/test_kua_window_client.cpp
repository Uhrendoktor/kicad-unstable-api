#include <kicad_unstable_api/sizer_client.hpp>
#include <kicad_unstable_api/window_client.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace
{
std::uint64_t g_created_handle{};
std::uint64_t g_last_parent{};
std::uint32_t g_last_kind{};
std::int32_t g_last_id{};
std::int32_t g_last_style{};
std::int32_t g_last_show{};
std::uint64_t g_last_window{};
const char* g_last_text{};
std::int32_t g_show_result{1};
std::int32_t g_destroy_result{1};
std::int32_t g_text_result{1};
std::uint32_t g_create_calls{};
std::uint32_t g_show_calls{};
std::uint32_t g_destroy_calls{};
std::uint32_t g_text_calls{};
std::array<std::uint64_t, 4> g_child_tokens{UINT64_C(0x301), UINT64_C(0x302), UINT64_C(0x303), UINT64_C(0x304)};
std::vector<std::int32_t> g_child_count_sequence;
std::uint32_t g_child_calls{};
std::uint64_t g_child_parent{};
bool g_child_write_zero_token{};

std::uint64_t g_sizer_created_token{UINT64_C(0x501)};
std::uint32_t g_sizer_create_kind{};
std::int32_t g_sizer_orientation{};
std::int32_t g_sizer_rows{};
std::int32_t g_sizer_cols{};
std::int32_t g_sizer_vgap{};
std::int32_t g_sizer_hgap{};
std::uint32_t g_sizer_create_calls{};
std::uint64_t g_last_sizer{};
std::uint64_t g_last_sizer_child{};
std::uint64_t g_last_sizer_window{};
std::int32_t g_sizer_proportion{};
std::int32_t g_sizer_flags{};
std::int32_t g_sizer_border{};
std::int32_t g_sizer_add_result{1};
std::int32_t g_sizer_set_root_result{1};
std::uint32_t g_sizer_add_calls{};
std::uint32_t g_sizer_set_root_calls{};
std::int32_t g_layout_result{1};
std::uint32_t g_layout_calls{};

std::uint64_t fake_create(std::uint64_t parent, std::uint32_t kind, std::int32_t id, const char* text,
                          std::int32_t style)
{
    ++g_create_calls;
    g_last_parent = parent;
    g_last_kind = kind;
    g_last_id = id;
    g_last_text = text;
    g_last_style = style;
    return g_created_handle;
}

std::int32_t fake_show(std::uint64_t window, std::int32_t show)
{
    ++g_show_calls;
    g_last_window = window;
    g_last_show = show;
    return g_show_result;
}

std::int32_t fake_destroy(std::uint64_t window)
{
    ++g_destroy_calls;
    g_last_window = window;
    return g_destroy_result;
}

std::int32_t fake_set_text(std::uint64_t window, const char* text)
{
    ++g_text_calls;
    g_last_window = window;
    g_last_text = text;
    return g_text_result;
}
std::uint64_t fake_sizer_create(std::uint32_t kind, std::int32_t orientation, std::int32_t rows,
                                 std::int32_t cols, std::int32_t vgap, std::int32_t hgap)
{
    ++g_sizer_create_calls;
    g_sizer_create_kind = kind;
    g_sizer_orientation = orientation;
    g_sizer_rows = rows;
    g_sizer_cols = cols;
    g_sizer_vgap = vgap;
    g_sizer_hgap = hgap;
    return g_sizer_created_token;
}

std::int32_t fake_sizer_add(std::uint64_t sizer, std::uint64_t child, std::int32_t proportion,
                            std::int32_t flags, std::int32_t border)
{
    ++g_sizer_add_calls;
    g_last_sizer = sizer;
    g_last_sizer_child = child;
    g_sizer_proportion = proportion;
    g_sizer_flags = flags;
    g_sizer_border = border;
    return g_sizer_add_result;
}

std::int32_t fake_window_set_sizer(std::uint64_t window, std::uint64_t sizer)
{
    ++g_sizer_set_root_calls;
    g_last_sizer_window = window;
    g_last_sizer = sizer;
    return g_sizer_set_root_result;
}

std::int32_t fake_window_layout(std::uint64_t window)
{
    ++g_layout_calls;
    g_last_window = window;
    return g_layout_result;
}

std::int32_t fake_get_children(std::uint64_t parent, std::uint64_t* handles, std::uint32_t capacity)
{
    ++g_child_calls;
    g_child_parent = parent;
    if (parent != 7)
        return -1;

    if (g_child_count_sequence.empty())
        return -1;
    const auto sequence_index = std::min<std::size_t>(g_child_calls - 1, g_child_count_sequence.size() - 1);
    const auto count = g_child_count_sequence[sequence_index];
    if (count < 0)
        return count;

    if (handles) {
        const auto copied = std::min<std::uint32_t>(static_cast<std::uint32_t>(count), capacity);
        std::copy_n(g_child_tokens.begin(), copied, handles);
        if (g_child_write_zero_token && copied > 0)
            handles[0] = 0;
    }
    return count;
}

} // namespace

int main()
{
    using kua::window_client;
    using kua::window_handle;
    using kua::window_operation_result;
    using kua::sizer_client;
    using kua::sizer_operation_result;
    using kua::sizer_orientation;

    window_client null_client(nullptr);
    sizer_client null_sizers(nullptr);
    if (null_sizers.available() || null_sizers.create_box(sizer_orientation::horizontal).has_value() ||
        null_sizers.add_window(kua::sizer_handle(1), window_handle(1), 0, 0, 0) !=
            sizer_operation_result::error)
        return 28;
    if (null_client.available() || null_client.create(window_handle(1), 2, -1, "child", 0).has_value())
        return 1;
    if (null_client.show(window_handle(1), true) != window_operation_result::error ||
        null_client.destroy(window_handle(1)) != window_operation_result::error)
        return 2;
    if (null_client.children(window_handle(1)).has_value())
        return 20;

    KUA_HostApi host{};
    KUA_WindowsApi windows{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.windows = &windows;
    window_client client(&host);
    if (!client.available())
        return 3;

    // An empty capability table is harmless: absent functions map to failure without a call.
    if (client.create(window_handle(1), 2, -1, "child", 0).has_value() ||
        client.show(window_handle(1), true) != window_operation_result::error)
        return 4;

    windows.ui_window_create = fake_create;
    windows.ui_window_show = fake_show;
    windows.ui_window_destroy = fake_destroy;
    windows.ui_window_set_text = fake_set_text;
    windows.ui_window_get_children = fake_get_children;
    windows.ui_window_layout = fake_window_layout;
    windows.ui_sizer_create = fake_sizer_create;
    windows.ui_sizer_add = fake_sizer_add;
    windows.ui_window_set_sizer = fake_window_set_sizer;

    sizer_client sizers(&host);
    if (!sizers.available())
        return 29;

    if (client.create(window_handle{}, 2, -1, "child", 0).has_value() || g_create_calls != 0)
        return 5;

    g_created_handle = 0;
    if (client.create(window_handle(7), KUA_UI_WINDOW_PANEL, -1, nullptr, 0).has_value() || g_create_calls != 1)
        return 6;

    constexpr std::uint64_t created_token = UINT64_C(0x1020304050607080);
    g_created_handle = created_token;
    const char* construction_text = "plugin child";
    const auto child = client.create(window_handle(7), KUA_UI_WINDOW_PANEL, -1, construction_text, 23);
    if (!child || child->value() != created_token || g_create_calls != 2 || g_last_parent != 7 ||
        g_last_kind != KUA_UI_WINDOW_PANEL || g_last_id != -1 || g_last_style != 23 || g_last_text != construction_text)
        return 7;

    if (client.show(*child, true) != window_operation_result::applied || g_last_window != created_token ||
        g_last_show != 1)
        return 8;
    g_show_result = 0;
    if (client.show(*child, false) != window_operation_result::not_applied || g_last_show != 0)
        return 9;
    g_show_result = -1;
    if (client.show(*child, true) != window_operation_result::error)
        return 10;
    if (client.show(window_handle{}, true) != window_operation_result::error || g_show_calls != 3)
        return 11;

    g_destroy_result = 1;
    if (client.destroy(*child) != window_operation_result::applied || g_last_window != created_token)
        return 12;
    g_destroy_result = 0;
    if (client.destroy(*child) != window_operation_result::not_applied)
        return 13;
    g_destroy_result = -1;
    if (client.destroy(*child) != window_operation_result::error)
        return 14;
    if (client.destroy(window_handle{}) != window_operation_result::error || g_destroy_calls != 3)
        return 15;

    const char* label = "renamed";
    g_text_result = 1;
    if (client.set_text(*child, label) != window_operation_result::applied || g_last_text != label ||
        g_last_window != created_token)
        return 16;
    g_text_result = -1;
    if (client.set_text(*child, label) != window_operation_result::error)
        return 17;
    if (client.set_text(*child, nullptr) != window_operation_result::error || g_text_calls != 2)
        return 18;

    // A valid parent with no direct children is different from an unavailable or
    // invalid snapshot and returns an empty vector.
    g_child_count_sequence = {0};
    g_child_calls = 0;
    const auto empty_children = client.children(window_handle(7));
    if (!empty_children || !empty_children->empty() || g_child_calls != 1 || g_child_parent != 7)
        return 21;

    // The first native count query reports two children; the copy call sees the
    // list grow to three, so the client retries with the larger capacity.
    g_child_count_sequence = {2, 3, 3};
    g_child_calls = 0;
    const auto growing_children = client.children(window_handle(7));
    if (!growing_children || growing_children->size() != 3 || g_child_calls != 3 ||
        (*growing_children)[0].value() != g_child_tokens[0] || (*growing_children)[1].value() != g_child_tokens[1] ||
        (*growing_children)[2].value() != g_child_tokens[2])
        return 22;

    // If the list grows on the retry as well, do not return a truncated snapshot.
    g_child_count_sequence = {2, 3, 4};
    g_child_calls = 0;
    if (client.children(window_handle(7)).has_value() || g_child_calls != 3)
        return 23;

    // A zero token is never exposed as a child handle, even if the native host
    // reports a successful positive count.
    g_child_count_sequence = {1, 1};
    g_child_calls = 0;
    g_child_write_zero_token = true;
    if (client.children(window_handle(7)).has_value())
        return 24;
    g_child_write_zero_token = false;

    g_child_count_sequence = {-1};
    g_child_calls = 0;
    if (client.children(window_handle(7)).has_value())
        return 25;
    g_child_count_sequence = {1, 1};
    g_child_calls = 0;
    if (client.children(window_handle{}).has_value() || g_child_calls != 0)
        return 26;
    if (client.children(window_handle(8)).has_value())
        return 27;

    // Layout preserves the native three-way result: a successful layout, a
    // valid no-change result, and an invalid/stale/thread error.
    g_layout_result = 1;
    if (client.layout(*child) != window_operation_result::applied || g_last_window != created_token)
        return 30;
    g_layout_result = 0;
    if (client.layout(*child) != window_operation_result::not_applied)
        return 31;
    g_layout_result = -1;
    if (client.layout(*child) != window_operation_result::error)
        return 32;
    if (client.layout(window_handle{}) != window_operation_result::error || g_layout_calls != 3)
        return 33;

    g_sizer_created_token = UINT64_C(0x501);
    const auto box = sizers.create_box(sizer_orientation::horizontal);
    if (!box || box->value() != g_sizer_created_token || g_sizer_create_kind != KUA_UI_SIZER_BOX ||
        g_sizer_orientation != 0x0004 || g_sizer_rows != 0 || g_sizer_cols != 0)
        return 34;

    g_sizer_created_token = UINT64_C(0x502);
    const auto grid = sizers.create_flex_grid(0, 2, 12, 8);
    if (!grid || grid->value() != g_sizer_created_token || g_sizer_create_kind != KUA_UI_SIZER_FLEX_GRID ||
        g_sizer_orientation != 0 || g_sizer_rows != 0 || g_sizer_cols != 2 || g_sizer_vgap != 12 ||
        g_sizer_hgap != 8 || g_sizer_create_calls != 2)
        return 35;

    g_sizer_add_result = 1;
    if (sizers.add_window(*grid, *child, 2, 0x20f0, 7) != sizer_operation_result::applied ||
        g_last_sizer != grid->value() || g_last_sizer_child != child->value() || g_sizer_proportion != 2 ||
        g_sizer_flags != 0x20f0 || g_sizer_border != 7)
        return 36;
    if (sizers.add_sizer(*grid, *box, 1, 0x2000, 3) != sizer_operation_result::applied ||
        g_last_sizer != grid->value() || g_last_sizer_child != box->value() || g_sizer_proportion != 1 ||
        g_sizer_flags != 0x2000 || g_sizer_border != 3)
        return 37;
    g_sizer_add_result = -1;
    if (sizers.add_window(*grid, *child, 0, 0, 0) != sizer_operation_result::error)
        return 38;
    if (sizers.add_window(kua::sizer_handle{}, *child, 0, 0, 0) != sizer_operation_result::error ||
        g_sizer_add_calls != 3)
        return 39;

    g_sizer_set_root_result = 1;
    if (sizers.set_root_sizer(*child, *grid) != sizer_operation_result::applied ||
        g_last_sizer_window != child->value() || g_last_sizer != grid->value())
        return 40;
    g_sizer_set_root_result = -1;
    if (sizers.set_root_sizer(*child, *grid) != sizer_operation_result::error)
        return 41;
    if (sizers.set_root_sizer(window_handle{}, *grid) != sizer_operation_result::error ||
        g_sizer_set_root_calls != 2)
        return 42;

    host.abi_version = 0;
    window_client wrong_version(&host);
    if (wrong_version.available() || wrong_version.show(*child, true) != window_operation_result::error ||
        wrong_version.children(window_handle(7)).has_value())
        return 19;

    sizer_client wrong_sizers(&host);
    if (wrong_sizers.available() ||
        wrong_sizers.create_flex_grid(0, 1, 0, 0).has_value() ||
        wrong_sizers.add_sizer(kua::sizer_handle(1), kua::sizer_handle(2), 0, 0, 0) !=
            sizer_operation_result::error)
        return 43;

    return 0;
}

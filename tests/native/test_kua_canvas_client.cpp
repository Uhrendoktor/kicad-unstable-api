#include <kicad_unstable_api/canvas_client.hpp>

#include <cstdint>
#include <cstring>

namespace
{
std::int32_t g_result = 1;
std::uint64_t g_frame{};
double g_world_x{};
double g_world_y{};
std::int32_t g_accuracy{};
char* g_uuid{};
std::uint32_t g_uuid_capacity{};
char* g_class{};
std::uint32_t g_class_capacity{};
char* g_document{};
std::uint32_t g_document_capacity{};
char* g_sheet{};
std::uint32_t g_sheet_capacity{};
std::int32_t* g_layer{};
std::int32_t* g_has_bounds{};
double* g_left{};
double* g_top{};
double* g_right{};
double* g_bottom{};
std::uint32_t* g_count{};
std::uint32_t g_calls{};

std::int32_t fake_query(std::uint64_t frame, double world_x, double world_y, std::int32_t accuracy, char* uuid,
                        std::uint32_t uuid_capacity, char* item_class, std::uint32_t class_capacity, char* document,
                        std::uint32_t document_capacity, char* sheet, std::uint32_t sheet_capacity, std::int32_t* layer,
                        std::int32_t* has_bounds, double* left, double* top, double* right, double* bottom,
                        std::uint32_t* count)
{
    ++g_calls;
    g_frame = frame;
    g_world_x = world_x;
    g_world_y = world_y;
    g_accuracy = accuracy;
    g_uuid = uuid;
    g_uuid_capacity = uuid_capacity;
    g_class = item_class;
    g_class_capacity = class_capacity;
    g_document = document;
    g_document_capacity = document_capacity;
    g_sheet = sheet;
    g_sheet_capacity = sheet_capacity;
    g_layer = layer;
    g_has_bounds = has_bounds;
    g_left = left;
    g_top = top;
    g_right = right;
    g_bottom = bottom;
    g_count = count;

    if (g_result == 0) {
        if (count)
            *count = 0;
        return 0;
    }
    if (g_result == 2) {
        if (count)
            *count = 3;
        return 2;
    }
    if (g_result != 1)
        return g_result;

    if (uuid && uuid_capacity >= 5)
        std::memcpy(uuid, "item", 5);
    if (item_class && class_capacity >= 9)
        std::memcpy(item_class, "SCH_LINE", 9);
    if (document && document_capacity >= 9)
        std::memcpy(document, "document", 9);
    if (sheet && sheet_capacity >= 6)
        std::memcpy(sheet, "/root", 6);
    if (layer)
        *layer = 42;
    if (has_bounds)
        *has_bounds = 1;
    if (left)
        *left = 10.0;
    if (top)
        *top = 20.0;
    if (right)
        *right = 30.0;
    if (bottom)
        *bottom = 40.0;
    if (count)
        *count = 1;
    return 1;
}

bool unchanged(const char* uuid, const char* item_class, const char* document, const char* sheet, std::int32_t layer,
               std::int32_t has_bounds, double left, double top, double right, double bottom, std::uint32_t count,
               std::uint32_t expected_count)
{
    return std::strcmp(uuid, "uuid-sentinel") == 0 && std::strcmp(item_class, "class-sentinel") == 0 &&
           std::strcmp(document, "document-sentinel") == 0 && std::strcmp(sheet, "sheet-sentinel") == 0 &&
           layer == -11 && has_bounds == -12 && left == -13.0 && top == -14.0 && right == -15.0 && bottom == -16.0 &&
           count == expected_count;
}
} // namespace

int main()
{
    using kua::canvas_candidate_result;
    using kua::canvas_client;
    using kua::editor_frame_handle;

    canvas_client null_client(nullptr);
    if (null_client.available() ||
        null_client.query_unique_item_candidate(editor_frame_handle(1), 0.0, 0.0, 0, nullptr, 0, nullptr, 0, nullptr, 0,
                                                nullptr, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                                nullptr) != canvas_candidate_result::error)
        return 1;

    KUA_HostApi host{};
    KUA_GraphicsApi graphics{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.graphics = &graphics;
    canvas_client client(&host);
    if (client.available() ||
        client.query_unique_item_candidate(editor_frame_handle(1), 0.0, 0.0, 0, nullptr, 0, nullptr, 0, nullptr, 0,
                                           nullptr, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                           nullptr) != canvas_candidate_result::error)
        return 2;

    graphics.ui_canvas_query_unique_item_candidate = fake_query;
    if (!client.available())
        return 3;
    if (client.query_unique_item_candidate(editor_frame_handle{}, 1.0, 2.0, 3, nullptr, 0, nullptr, 0, nullptr, 0,
                                           nullptr, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                           nullptr) != canvas_candidate_result::error ||
        g_calls != 0)
        return 4;

    char uuid[32] = "uuid-sentinel";
    char item_class[32] = "class-sentinel";
    char document[32] = "document-sentinel";
    char sheet[32] = "sheet-sentinel";
    std::int32_t layer = -11;
    std::int32_t has_bounds = -12;
    double left = -13.0, top = -14.0, right = -15.0, bottom = -16.0;
    std::uint32_t count = 0xabcdefu;

    g_result = 1;
    if (client.query_unique_item_candidate(editor_frame_handle(0x1234), 12.5, -24.5, 7, uuid, sizeof(uuid), item_class,
                                           sizeof(item_class), document, sizeof(document), sheet, sizeof(sheet), &layer,
                                           &has_bounds, &left, &top, &right, &bottom,
                                           &count) != canvas_candidate_result::unique)
        return 5;
    if (g_calls != 1 || g_frame != 0x1234 || g_world_x != 12.5 || g_world_y != -24.5 || g_accuracy != 7 ||
        g_uuid != uuid || g_uuid_capacity != sizeof(uuid) || g_class != item_class ||
        g_class_capacity != sizeof(item_class) || g_document != document || g_document_capacity != sizeof(document) ||
        g_sheet != sheet || g_sheet_capacity != sizeof(sheet) || g_layer != &layer || g_has_bounds != &has_bounds ||
        g_left != &left || g_top != &top || g_right != &right || g_bottom != &bottom || g_count != &count)
        return 6;
    if (std::strcmp(uuid, "item") != 0 || std::strcmp(item_class, "SCH_LINE") != 0 ||
        std::strcmp(document, "document") != 0 || std::strcmp(sheet, "/root") != 0 || layer != 42 || has_bounds != 1 ||
        left != 10.0 || top != 20.0 || right != 30.0 || bottom != 40.0 || count != 1)
        return 7;

    std::strcpy(uuid, "uuid-sentinel");
    std::strcpy(item_class, "class-sentinel");
    std::strcpy(document, "document-sentinel");
    std::strcpy(sheet, "sheet-sentinel");
    layer = -11;
    has_bounds = -12;
    left = -13.0;
    top = -14.0;
    right = -15.0;
    bottom = -16.0;
    count = 0xabcdefu;
    g_result = 0;
    if (client.query_unique_item_candidate(editor_frame_handle(0x1234), 1.0, 2.0, 0, uuid, sizeof(uuid), item_class,
                                           sizeof(item_class), document, sizeof(document), sheet, sizeof(sheet), &layer,
                                           &has_bounds, &left, &top, &right, &bottom,
                                           &count) != canvas_candidate_result::no_match)
        return 8;
    if (!unchanged(uuid, item_class, document, sheet, layer, has_bounds, left, top, right, bottom, count, 0))
        return 9;

    std::strcpy(uuid, "uuid-sentinel");
    std::strcpy(item_class, "class-sentinel");
    std::strcpy(document, "document-sentinel");
    std::strcpy(sheet, "sheet-sentinel");
    layer = -11;
    has_bounds = -12;
    left = -13.0;
    top = -14.0;
    right = -15.0;
    bottom = -16.0;
    count = 0xabcdefu;
    g_result = 2;
    if (client.query_unique_item_candidate(editor_frame_handle(0x1234), 1.0, 2.0, 0, uuid, sizeof(uuid), item_class,
                                           sizeof(item_class), document, sizeof(document), sheet, sizeof(sheet), &layer,
                                           &has_bounds, &left, &top, &right, &bottom,
                                           &count) != canvas_candidate_result::ambiguous)
        return 10;
    if (!unchanged(uuid, item_class, document, sheet, layer, has_bounds, left, top, right, bottom, count, 3))
        return 11;

    std::strcpy(uuid, "uuid-sentinel");
    std::strcpy(item_class, "class-sentinel");
    std::strcpy(document, "document-sentinel");
    std::strcpy(sheet, "sheet-sentinel");
    layer = -11;
    has_bounds = -12;
    left = -13.0;
    top = -14.0;
    right = -15.0;
    bottom = -16.0;
    count = 0xabcdefu;
    g_result = -1;
    if (client.query_unique_item_candidate(editor_frame_handle(0x1234), 1.0, 2.0, 0, uuid, sizeof(uuid), item_class,
                                           sizeof(item_class), document, sizeof(document), sheet, sizeof(sheet), &layer,
                                           &has_bounds, &left, &top, &right, &bottom,
                                           &count) != canvas_candidate_result::error ||
        !unchanged(uuid, item_class, document, sheet, layer, has_bounds, left, top, right, bottom, count, 0xabcdefu))
        return 12;

    g_result = 99;
    if (client.query_unique_item_candidate(editor_frame_handle(0x1234), 1.0, 2.0, 0, uuid, sizeof(uuid), item_class,
                                           sizeof(item_class), document, sizeof(document), sheet, sizeof(sheet), &layer,
                                           &has_bounds, &left, &top, &right, &bottom,
                                           &count) != canvas_candidate_result::error)
        return 13;

    host.abi_version = 0;
    canvas_client wrong_version(&host);
    if (wrong_version.available() ||
        wrong_version.query_unique_item_candidate(editor_frame_handle(0x1234), 1.0, 2.0, 0, uuid, sizeof(uuid),
                                                  item_class, sizeof(item_class), document, sizeof(document), sheet,
                                                  sizeof(sheet), &layer, &has_bounds, &left, &top, &right, &bottom,
                                                  &count) != canvas_candidate_result::error)
        return 14;

    return 0;
}

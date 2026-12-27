#include <kicad_unstable_api/core_client.hpp>

#include <cstdint>
#include <cstring>

namespace
{
std::int32_t g_level{};
const char* g_message{};
std::uint32_t g_log_calls{};

void fake_log(std::int32_t level, const char* message)
{
    ++g_log_calls;
    g_level = level;
    g_message = message;
}

std::uint64_t g_editor_frame{};
char* g_editor_buffer{};
std::uint32_t g_editor_capacity{};
std::uint32_t g_editor_call_count{};
KUA_Status g_modified_status = KUA_STATUS_WRONG_THREAD;
std::int32_t g_modified_value = -1;
const char* g_editor_document_uuid{};
std::uint32_t g_editor_index{};
std::uint32_t g_sheet_path_count_value = 3;
std::int32_t g_sheet_path_count_status = 1;
std::int32_t g_sheet_path_at_result = -1;

void record_editor_call(std::uint64_t frame, char* buffer, std::uint32_t capacity)
{
    g_editor_frame = frame;
    g_editor_buffer = buffer;
    g_editor_capacity = capacity;
    ++g_editor_call_count;
}

void copy_utf8_prefix(char* buffer, std::uint32_t capacity, const char* text)
{
    if (!buffer || capacity == 0)
        return;

    std::uint32_t length = 0;
    while (text[length] != '\0')
        ++length;
    const std::uint32_t copied = capacity - 1 < length ? capacity - 1 : length;
    std::memcpy(buffer, text, copied);
    buffer[copied] = '\0';
}

std::int32_t fake_document_path(std::uint64_t frame, char* buffer, std::uint32_t capacity)
{
    constexpr char path[] = "board.kicad_pcb";
    record_editor_call(frame, buffer, capacity);
    copy_utf8_prefix(buffer, capacity, path);
    return static_cast<std::int32_t>(sizeof(path) - 1);
}

KUA_Status fake_document_is_modified(std::uint64_t frame, std::int32_t* is_modified)
{
    record_editor_call(frame, nullptr, 0);
    if (!is_modified)
        return KUA_STATUS_INVALID_ARGUMENT;
    if (g_modified_status != KUA_STATUS_OK)
        return g_modified_status;
    if (g_modified_value != 0 && g_modified_value != 1)
        return KUA_STATUS_INTERNAL_ERROR;
    *is_modified = g_modified_value;
    return KUA_STATUS_OK;
}

std::int32_t fake_document_identity(std::uint64_t frame, char* buffer, std::uint32_t capacity)
{
    constexpr char uuid[] = "01234567-89ab-cdef-0123-456789abcdef";
    record_editor_call(frame, buffer, capacity);
    copy_utf8_prefix(buffer, capacity, uuid);
    return static_cast<std::int32_t>(sizeof(uuid) - 1);
}

std::int32_t fake_current_sheet_path(std::uint64_t frame, char* buffer, std::uint32_t capacity)
{
    constexpr char path[] = "/root/child";
    record_editor_call(frame, buffer, capacity);
    copy_utf8_prefix(buffer, capacity, path);
    return static_cast<std::int32_t>(sizeof(path) - 1);
}

std::int32_t fake_sheet_path_count(std::uint64_t frame, const char* document_uuid, std::uint32_t* count)
{
    ++g_editor_call_count;
    g_editor_frame = frame;
    g_editor_document_uuid = document_uuid;
    if (g_sheet_path_count_status == 1 && count)
        *count = g_sheet_path_count_value;
    return g_sheet_path_count_status;
}

std::int32_t fake_sheet_path_at(std::uint64_t frame, const char* document_uuid, std::uint32_t index, char* buffer,
                                std::uint32_t capacity)
{
    constexpr char path[] = "/root/child";
    ++g_editor_call_count;
    g_editor_frame = frame;
    g_editor_document_uuid = document_uuid;
    g_editor_index = index;
    g_editor_buffer = buffer;
    g_editor_capacity = capacity;
    if (g_sheet_path_at_result > 0)
        copy_utf8_prefix(buffer, capacity, path);
    return g_sheet_path_at_result;
}
} // namespace

int main()
{
    using kua::core_client;
    using kua::editor_kind;

    core_client null_client(nullptr);
    if (null_client.available() || !null_client.host_build_tag().empty() ||
        null_client.editor() != editor_kind::unknown)
        return 1;
    null_client.log(3, "ignored");
    if (g_log_calls != 0)
        return 2;

    KUA_HostApi host{};
    core_client missing_core(&host);
    if (missing_core.available() || missing_core.editor() != editor_kind::unknown)
        return 3;

    KUA_CoreApi core{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.core = &core;
    core.abi_version = 0;
    core_client wrong_core_version(&host);
    if (wrong_core_version.available())
        return 4;

    core.abi_version = KUA_EXTENSION_ABI_V1;
    core.host_build_tag = "kicad-nightly-test-build";
    core.editor_kind = KUA_EDITOR_SCHEMATIC;
    core_client client(&host);
    if (!client.available() || client.host_build_tag() != "kicad-nightly-test-build" ||
        client.editor() != editor_kind::schematic)
        return 5;

    core.editor_kind = KUA_EDITOR_PCB;
    if (client.editor() != editor_kind::pcb)
        return 6;
    core.editor_kind = KUA_EDITOR_SYMBOL_EDITOR;
    if (client.editor() != editor_kind::symbol_editor)
        return 7;
    core.editor_kind = KUA_EDITOR_UNKNOWN;
    if (client.editor() != editor_kind::unknown)
        return 8;
    core.editor_kind = 99;
    if (client.editor() != editor_kind::unknown)
        return 9;

    // An absent callback and a null message are harmless no-ops.
    client.log(2, "not delivered");
    if (g_log_calls != 0)
        return 10;

    core.log = fake_log;
    const char* diagnostic = "core client diagnostic";
    client.log(7, diagnostic);
    if (g_log_calls != 1 || g_level != 7 || g_message != diagnostic ||
        std::strcmp(g_message, "core client diagnostic") != 0)
        return 11;

    client.log(4, nullptr);
    if (g_log_calls != 1)
        return 12;

    host.abi_version = 0;
    core_client wrong_host_version(&host);
    if (wrong_host_version.available() || wrong_host_version.editor() != editor_kind::unknown)
        return 13;
    wrong_host_version.log(1, "ignored");
    if (g_log_calls != 1)
        return 14;

    // The Editor document-context client borrows the optional fixed-layout v1 table.
    kua::editor_document_client null_editor_client(nullptr);
    if (null_editor_client.available() ||
        null_editor_client.document_path(kua::editor_frame_handle(42), nullptr, 0) != -1 ||
        null_editor_client.document_is_modified(kua::editor_frame_handle(42)).has_value() ||
        null_editor_client.document_identity(kua::editor_frame_handle(42), nullptr, 0) != -1 ||
        null_editor_client.current_sheet_path(kua::editor_frame_handle(42), nullptr, 0) != -1 ||
        null_editor_client.sheet_path_count(kua::editor_frame_handle(42), "root-uuid").has_value() ||
        null_editor_client.sheet_path_at(kua::editor_frame_handle(42), "root-uuid", 0, nullptr, 0) != -1)
        return 15;

    KUA_HostApi editor_host{};
    KUA_EditorApi editor_api{};
    editor_host.abi_version = KUA_EXTENSION_ABI_V1;
    kua::editor_document_client missing_editor_client(&editor_host);
    if (missing_editor_client.available())
        return 16;

    editor_host.editor = &editor_api;
    kua::editor_document_client editor_client(&editor_host);
    if (!editor_client.available() || editor_client.document_path(kua::editor_frame_handle(42), nullptr, 0) != -1 ||
        editor_client.document_is_modified(kua::editor_frame_handle(42)).has_value() ||
        editor_client.document_identity(kua::editor_frame_handle(42), nullptr, 0) != -1 ||
        editor_client.current_sheet_path(kua::editor_frame_handle(42), nullptr, 0) != -1 ||
        editor_client.sheet_path_count(kua::editor_frame_handle(42), "root-uuid").has_value() ||
        editor_client.sheet_path_at(kua::editor_frame_handle(42), "root-uuid", 0, nullptr, 0) != -1)
        return 17;

    const kua::editor_frame_handle frame(0x1234);
    const std::uint32_t calls_before_invalid_frame = g_editor_call_count;
    if (editor_client.document_path(kua::editor_frame_handle{}, nullptr, 0) != -1 ||
        editor_client.document_is_modified(kua::editor_frame_handle{}).has_value() ||
        editor_client.document_identity(kua::editor_frame_handle{}, nullptr, 0) != -1 ||
        editor_client.current_sheet_path(kua::editor_frame_handle{}, nullptr, 0) != -1 ||
        editor_client.sheet_path_count(kua::editor_frame_handle{}, "root-uuid").has_value() ||
        editor_client.sheet_path_at(kua::editor_frame_handle{}, "root-uuid", 0, nullptr, 0) != -1 ||
        editor_client.sheet_path_count(frame, nullptr).has_value() ||
        editor_client.sheet_path_at(frame, nullptr, 0, nullptr, 0) != -1 ||
        g_editor_call_count != calls_before_invalid_frame)
        return 18;

    editor_api.ui_document_get_path = fake_document_path;
    editor_api.ui_document_is_modified = fake_document_is_modified;
    editor_api.ui_document_get_identity = fake_document_identity;
    editor_api.ui_schematic_get_current_sheet_path = fake_current_sheet_path;
    editor_api.ui_schematic_get_sheet_path_count = fake_sheet_path_count;
    editor_api.ui_schematic_get_sheet_path_at = fake_sheet_path_at;

    char document_path[64]{};
    const std::int32_t path_length = editor_client.document_path(frame, document_path, sizeof(document_path));
    if (path_length != 15 || std::strcmp(document_path, "board.kicad_pcb") != 0 || g_editor_frame != frame.value() ||
        g_editor_buffer != document_path || g_editor_capacity != sizeof(document_path))
        return 19;
    if (editor_client.document_path(frame, nullptr, 0) != path_length || g_editor_buffer != nullptr ||
        g_editor_capacity != 0)
        return 20;

    char short_path[5]{};
    if (editor_client.document_path(frame, short_path, sizeof(short_path)) != path_length ||
        std::strcmp(short_path, "boar") != 0 || g_editor_buffer != short_path ||
        g_editor_capacity != sizeof(short_path))
        return 28;

    char document_uuid[64]{};
    const std::int32_t uuid_length = editor_client.document_identity(frame, document_uuid, sizeof(document_uuid));
    if (uuid_length != 36 || std::strcmp(document_uuid, "01234567-89ab-cdef-0123-456789abcdef") != 0 ||
        g_editor_frame != frame.value() || g_editor_buffer != document_uuid)
        return 21;

    char sheet_path[64]{};
    const std::int32_t sheet_length = editor_client.current_sheet_path(frame, sheet_path, sizeof(sheet_path));
    if (sheet_length != 11 || std::strcmp(sheet_path, "/root/child") != 0 || g_editor_frame != frame.value() ||
        g_editor_buffer != sheet_path)
        return 22;

    // Sheet-path enumeration preserves optional count and the C ABI's at() result domain.
    const char* root_document_uuid = "01234567-89ab-cdef-0123-456789abcdef";
    const auto count = editor_client.sheet_path_count(frame, root_document_uuid);
    if (count != std::optional<std::uint32_t>{3} || g_editor_frame != frame.value() ||
        g_editor_document_uuid != root_document_uuid)
        return 31;
    g_sheet_path_count_value = 0;
    if (editor_client.sheet_path_count(frame, root_document_uuid) != std::optional<std::uint32_t>{0})
        return 32;
    g_sheet_path_count_status = -1;
    if (editor_client.sheet_path_count(frame, root_document_uuid).has_value())
        return 33;
    g_sheet_path_count_status = 1;
    g_sheet_path_count_value = 3;

    g_sheet_path_at_result = 11;
    char indexed_path[64]{};
    if (editor_client.sheet_path_at(frame, root_document_uuid, 1, indexed_path, sizeof(indexed_path)) != 11 ||
        std::strcmp(indexed_path, "/root/child") != 0 || g_editor_frame != frame.value() ||
        g_editor_document_uuid != root_document_uuid || g_editor_index != 1 || g_editor_buffer != indexed_path ||
        g_editor_capacity != sizeof(indexed_path))
        return 34;
    if (editor_client.sheet_path_at(frame, root_document_uuid, 1, nullptr, 0) != 11 || g_editor_buffer != nullptr ||
        g_editor_capacity != 0)
        return 35;
    char short_indexed_path[5]{};
    if (editor_client.sheet_path_at(frame, root_document_uuid, 1, short_indexed_path, sizeof(short_indexed_path)) !=
            11 ||
        std::strcmp(short_indexed_path, "/roo") != 0)
        return 36;
    char unchanged_indexed_path[] = "keep";
    g_sheet_path_at_result = 0;
    if (editor_client.sheet_path_at(frame, root_document_uuid, 99, unchanged_indexed_path,
                                    sizeof(unchanged_indexed_path)) != 0 ||
        std::strcmp(unchanged_indexed_path, "keep") != 0 || g_editor_index != 99)
        return 37;
    g_sheet_path_at_result = -1;
    if (editor_client.sheet_path_at(frame, root_document_uuid, 1, unchanged_indexed_path,
                                    sizeof(unchanged_indexed_path)) != -1 ||
        std::strcmp(unchanged_indexed_path, "keep") != 0)
        return 38;
    g_sheet_path_at_result = 11;

    g_modified_status = KUA_STATUS_OK;
    g_modified_value = 1;
    if (editor_client.document_is_modified(frame) != std::optional<bool>{true} || g_editor_frame != frame.value())
        return 23;
    g_modified_value = 0;
    if (editor_client.document_is_modified(frame) != std::optional<bool>{false})
        return 24;
    std::int32_t modified_sentinel = 42;
    g_modified_status = KUA_STATUS_INVALID_HANDLE;
    if (editor_api.ui_document_is_modified(frame.value(), &modified_sentinel) != KUA_STATUS_INVALID_HANDLE ||
        modified_sentinel != 42 || editor_client.document_is_modified(frame).has_value())
        return 25;
    g_modified_status = KUA_STATUS_WRONG_THREAD;
    if (editor_client.document_is_modified(frame).has_value())
        return 26;
    if (editor_api.ui_document_is_modified(frame.value(), nullptr) != KUA_STATUS_INVALID_ARGUMENT)
        return 39;

    editor_host.abi_version = 0;
    kua::editor_document_client wrong_editor_host_version(&editor_host);
    if (wrong_editor_host_version.available() || wrong_editor_host_version.document_path(frame, nullptr, 0) != -1 ||
        wrong_editor_host_version.document_is_modified(frame).has_value())
        return 27;

    return 0;
}

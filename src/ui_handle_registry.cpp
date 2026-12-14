#include "ui_handle_registry.h"

namespace kua::proxy_internal
{
uint64_t UiHandleRegistry::allocate_token() noexcept
{
    if (m_next_token == 0)
        return 0;

    return m_next_token++;
}

uint64_t UiHandleRegistry::register_handle(void* pointer, UiHandleKind kind, void* frame, wxWindow* owner_window)
{
    if (!pointer)
        return 0;

    for (auto& [handle, entry] : m_entries) {
        if (entry.pointer == pointer && entry.kind == kind) {
            if (!entry.frame)
                entry.frame = frame;
            if (!entry.owner_window)
                entry.owner_window = owner_window;
            return handle;
        }
    }

    const uint64_t handle = allocate_token();
    if (handle == 0)
        return 0;

    UiHandleEntry entry{};
    entry.kind = kind;
    entry.pointer = pointer;
    entry.frame = frame;
    entry.owner_window = owner_window;
    m_entries.emplace(handle, entry);
    return handle;
}

UiHandleEntry* UiHandleRegistry::find(uint64_t handle, UiHandleKind kind) noexcept
{
    const auto it = m_entries.find(handle);
    if (it == m_entries.end() || it->second.kind != kind)
        return nullptr;
    return &it->second;
}

wxWindow* UiHandleRegistry::find_window(uint64_t handle) noexcept
{
    UiHandleEntry* entry = find(handle, UiHandleKind::Window);
    return entry ? static_cast<wxWindow*>(entry->pointer) : nullptr;
}

UiHandleRegistry& ui_handle_registry()
{
    static UiHandleRegistry registry;
    return registry;
}

uint64_t allocate_ui_token() { return ui_handle_registry().allocate_token(); }

uint64_t register_ui_handle(void* pointer, UiHandleKind kind, void* frame, wxWindow* owner_window)
{
    return ui_handle_registry().register_handle(pointer, kind, frame, owner_window);
}

UiHandleEntry* find_ui_handle(uint64_t handle, UiHandleKind kind) { return ui_handle_registry().find(handle, kind); }

wxWindow* find_ui_window(uint64_t handle) { return ui_handle_registry().find_window(handle); }

} // namespace kua::proxy_internal

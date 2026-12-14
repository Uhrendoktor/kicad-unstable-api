#pragma once

#include <cstdint>
#include <unordered_map>

#include <wx/sizer.h>
#include <wx/window.h>

namespace kua::proxy_internal
{

enum class UiHandleKind
{
    Window,
    Sizer,
    MenuBar,
    Menu,
    AuiManager,
    PropertyGrid
};

struct UiHandleEntry
{
    UiHandleKind kind{};
    void* pointer{};
    void* frame{};
    wxWindow* owner_window{};
    wxSizer* parent_sizer{};
    bool menu_owned{};
    bool menu_attached{};
    bool menu_popup_active{};
    uint64_t menu_parent{};
};

// One editor-process registry owns opaque UI handles and their shared token ID space.
// IDs are monotonic and never reused; exhaustion fails closed instead of aliasing a live handle.
class UiHandleRegistry
{
  public:
    using Entries = std::unordered_map<uint64_t, UiHandleEntry>;

    Entries& entries() noexcept { return m_entries; }
    uint64_t allocate_token() noexcept;
    uint64_t register_handle(void* pointer, UiHandleKind kind, void* frame, wxWindow* owner_window);
    UiHandleEntry* find(uint64_t handle, UiHandleKind kind) noexcept;
    wxWindow* find_window(uint64_t handle) noexcept;

  private:
    Entries m_entries;
    uint64_t m_next_token{1};
};

UiHandleRegistry& ui_handle_registry();
uint64_t allocate_ui_token();
uint64_t register_ui_handle(
    void* pointer,
    UiHandleKind kind,
    void* frame,
    wxWindow* owner_window = nullptr
);
UiHandleEntry* find_ui_handle(uint64_t handle, UiHandleKind kind);
wxWindow* find_ui_window(uint64_t handle);

} // namespace kua::proxy_internal

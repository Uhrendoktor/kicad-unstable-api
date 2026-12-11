#include "sizer_api.h"

#include "kicad_unstable_api/extension_api.h"

#include <wx/sizer.h>
#include <wx/window.h>

namespace kua::proxy_internal
{
namespace
{

bool sizer_contains(wxSizer* root, wxSizer* target)
{
    if (!root || !target)
        return false;
    if (root == target)
        return true;

    const wxSizerItemList& children = root->GetChildren();
    for (wxSizerItemList::compatibility_iterator node = children.GetFirst();
         node; node = node->GetNext())
    {
        wxSizerItem* item = node->GetData();
        if (item && item->IsSizer() && sizer_contains(item->GetSizer(), target))
            return true;
    }

    return false;
}

bool sizer_windows_belong_to_editor(wxSizer* sizer, wxWindow* owner_window)
{
    if (!sizer || !owner_window)
        return false;

    const wxSizerItemList& children = sizer->GetChildren();
    for (wxSizerItemList::compatibility_iterator node = children.GetFirst();
         node; node = node->GetNext())
    {
        wxSizerItem* item = node->GetData();
        if (!item)
            continue;

        if (item->IsWindow())
        {
            if (!window_belongs_to_editor_access(item->GetWindow(), owner_window))
                return false;
        }
        else if (item->IsSizer() &&
                 !sizer_windows_belong_to_editor(item->GetSizer(), owner_window))
        {
            return false;
        }
    }

    return true;
}

} // namespace

void* create_native_sizer(uint32_t kind, int32_t orientation,
                          int32_t rows, int32_t cols, int32_t vgap, int32_t hgap)
{
    if (kind == KUA_UI_SIZER_BOX)
        return new wxBoxSizer(orientation);

    if (kind == KUA_UI_SIZER_FLEX_GRID && rows >= 0 && cols >= 0 && vgap >= 0 && hgap >= 0)
        return new wxFlexGridSizer(rows, cols, vgap, hgap);

    return nullptr;
}

int32_t ui_sizer_add(uint64_t sizer_handle, uint64_t child_handle,
                     int32_t proportion, int32_t flags, int32_t border)
{
    SizerAddAccess access{};
    if (resolve_sizer_add_access(sizer_handle, child_handle, &access) != 1)
        return -1;

    auto* sizer = static_cast<wxSizer*>(access.sizer);
    if (!sizer)
        return -1;

    if (access.child_kind == SizerChildKind::Window)
    {
        auto* child_window = static_cast<wxWindow*>(access.child);
        // wxWindow permits membership in only one sizer. Check before Add():
        // wxSizer::DoInsert() can continue after SetContainingSizer() rejects
        // a second owner, so relying on wxWidgets alone is unsafe.
        if (!child_window || child_window->GetContainingSizer())
            return -1;

        auto* owner_window = static_cast<wxWindow*>(access.sizer_owner_window);
        if (owner_window && !window_belongs_to_editor_access(child_window, owner_window))
            return -1;

        sizer->Add(child_window, proportion, flags, border);
    }
    else if (access.child_kind == SizerChildKind::Sizer)
    {
        auto* child_sizer = static_cast<wxSizer*>(access.child);
        // Sizer trees are single-parent. Track the relation even before the
        // root is attached to a window; owner_window alone cannot detect an
        // unattached nested sizer being inserted into a second parent.
        if (!child_sizer || access.child_owner_window || access.child_parent_sizer ||
            sizer_contains(sizer, child_sizer) || sizer_contains(child_sizer, sizer))
            return -1;

        if (!sizer->Add(child_sizer, proportion, flags, border))
            return -1;

        record_sizer_parent(child_handle, sizer);
        if (access.sizer_owner_window)
            set_sizer_tree_owner(child_sizer, access.sizer_owner_window, access.sizer_frame);
    }
    else
    {
        return -1;
    }

    return 1;
}

int32_t ui_window_set_sizer(uint64_t window_handle, uint64_t sizer_handle)
{
    SizerWindowAccess access{};
    if (resolve_sizer_window_access(window_handle, sizer_handle, &access) != 1)
        return -1;

    auto* window = static_cast<wxWindow*>(access.window);
    auto* new_sizer = static_cast<wxSizer*>(access.sizer);
    if (!window || !new_sizer || access.sizer_parent_sizer ||
        (access.sizer_owner_window && access.sizer_owner_window != window))
        return -1;

    wxSizer* old_sizer = window->GetSizer();
    if (old_sizer == new_sizer)
        return 1;

    // SetSizer() deletes the old root by default. Neither tree may contain the
    // other during replacement, otherwise deleting the old root would leave
    // an item in the new tree pointing at freed memory.
    if (old_sizer && (sizer_contains(old_sizer, new_sizer) ||
                      sizer_contains(new_sizer, old_sizer)))
        return -1;

    // wxWidgets asserts that every sizer-managed window is a descendant of
    // the root owner. Validate the complete tree before calling SetSizer().
    if (!sizer_windows_belong_to_editor(new_sizer, window))
        return -1;

    if (old_sizer)
        forget_sizer_tree_handles(old_sizer);

    window->SetSizer(new_sizer);
    set_sizer_tree_owner(new_sizer, window, access.frame);
    return 1;
}

} // namespace kua::proxy_internal

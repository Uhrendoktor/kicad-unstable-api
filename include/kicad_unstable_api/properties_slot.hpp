#pragma once

/**
 * @file properties_slot.hpp
 * @brief Manage a plugin-owned child alongside the editor's Properties grid.
 */
#include <kicad_unstable_api/kua.hpp>
#include <kicad_unstable_api/properties_client.hpp>
#include <wx/sizer.h>
#include <wx/weakref.h>
#include <utility>

namespace kua
{
/**
 * @brief A single plugin-owned control in an editor's current Properties layout.
 * @tparam Child wxWindow subclass constructed with the resolved parent as its first argument.
 * @details Use only on the GUI thread. The host owns the panel, grid and layout.
 * The slot never reparents or hides host children. Release it during editor reset.
 * If KiCad rebuilds its layout, call refresh() before reading the existing control.
 * If the panel itself was replaced, call attach() and repopulate from the plugin's model.
 * @see properties_client::panel_for
 */
template <class Child> class properties_slot final
{
  public:
    /** @brief Start with no child or borrowed panel. */
    properties_slot() = default;
    properties_slot(const properties_slot&) = delete;
    properties_slot& operator=(const properties_slot&) = delete;
    /** @brief Remove only the plugin child if the editor is still alive. */
    ~properties_slot() { reset(); }

    /**
     * @brief Attach once to the live panel, initially hidden.
     * @tparam Args Plugin control constructor argument types.
     * @param host Current extension host.
     * @param frame Owning primary editor root.
     * @param args Arguments following the wx parent.
     * @return True when the child is available in this editor.
     */
    template <class... Args> bool attach(const KUA_HostApi* host, editor_frame_handle frame, Args&&... args)
    {
        if (refresh(host, frame))
            return true;
        const auto token = properties_client(host).panel_for(frame);
        if (!token)
            return false;
        auto* parent = borrowed_wx_window(host, token->value()).get();
        if (!parent || parent->IsBeingDeleted() || !parent->GetSizer())
            return false;
        auto* child = new Child(parent, std::forward<Args>(args)...);
        child->Hide();
        parent->GetSizer()->Add(child, 1, wxEXPAND);
        m_panel = *token;
        m_child = child;
        return true;
    }

    /**
     * @brief Restore a detached child without recreating its controls or losing focus.
     * @param host Current extension host.
     * @param frame Owning primary editor root.
     * @return True for the original live child. False requires a new attachment.
     */
    bool refresh(const KUA_HostApi* host, editor_frame_handle frame)
    {
        if (!get())
            return false;
        const auto token = properties_client(host).panel_for(frame);
        auto* parent = token ? borrowed_wx_window(host, token->value()).get() : nullptr;
        if (!parent || parent != m_child->GetParent() || parent->IsBeingDeleted() || !parent->GetSizer()) {
            reset();
            return false;
        }
        m_panel = *token;
        if (!m_child->GetContainingSizer()) {
            parent->GetSizer()->Add(m_child.get(), 1, wxEXPAND);
            parent->Layout();
        }
        return true;
    }

    /** @brief Detach the child before releasing it. Safe to repeat after editor destruction. */
    void reset()
    {
        auto* child = get();
        m_child = nullptr;
        m_panel = {};
        if (!child)
            return;
        auto* parent = child->GetParent();
        if (!parent || parent->IsBeingDeleted())
            return;
        if (auto* sizer = child->GetContainingSizer())
            sizer->Detach(child);
        child->Hide();
        child->Destroy();
        parent->Layout();
    }

    /** @brief Access the control. @return Live plugin child or null. */
    [[nodiscard]] Child* get() const { return m_child && !m_child->IsBeingDeleted() ? m_child.get() : nullptr; }
    /** @brief Query liveness. @return True for a live plugin control. */
    explicit operator bool() const { return get() != nullptr; }
    /** @brief Access a previously checked control. @return Borrowed plugin child. */
    Child* operator->() const { return get(); }
    /** @brief Identify the containing host panel. @return Borrowed panel handle or zero. */
    [[nodiscard]] window_handle panel() const { return get() ? m_panel : window_handle{}; }

  private:
    wxWeakRef<Child> m_child;
    window_handle m_panel{};
};
} // namespace kua

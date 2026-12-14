#ifndef KICAD_UNSTABLE_API_CPP17_HPP
#define KICAD_UNSTABLE_API_CPP17_HPP

/*
 * Exact-build C++17 interop for KUA lifecycle callbacks.
 *
 * This header deliberately exposes only a borrowed wxWidgets base window.
 * It does not expose KiCad implementation classes or create a C++ ABI.
 */
#include <kicad_unstable_api/extension_api.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include <wx/thread.h>
#include <wx/weakref.h>
#include <wx/window.h>

namespace kua
{

/**
 * @brief Non-owning, weak reference to a native wxWidgets window.
 *
 * The reference is valid only on the GUI thread. It expires when wxWidgets
 * destroys the referenced window. It never destroys or prolongs that window.
 */
class BorrowedWindow final
{
  public:
    BorrowedWindow() noexcept = default;

    /**
     * @brief Resolve the borrowed window while it is live on the GUI thread.
     * @return The live window, or nullptr for a wrong-thread/expired reference.
     */
    wxWindow* get() const noexcept
    {
        if (!wxIsMainThread())
            return nullptr;

        wxWindow* window = m_window.get();
        if (!window || window->IsBeingDeleted())
            return nullptr;

        return window;
    }

    bool expired() const noexcept { return get() == nullptr; }

  private:
    explicit BorrowedWindow(wxWindow* window) noexcept : m_window(window) {}

    wxWeakRef<wxWindow> m_window;

    friend class EditorContext;
};

/**
 * @brief Copy of editor identity plus a weak borrowed wxWidgets parent.
 *
 * Create this value inside on_editor_window_created(). It does not retain the
 * callback structure or any KiCad implementation pointer.
 */
class EditorContext final
{
  public:
    /**
     * @brief Validate a callback snapshot and capture its live wxWindow parent.
     * @return An editor context, or std::nullopt for an invalid context,
     *         absent parent, or call outside the GUI thread.
     */
    static std::optional<EditorContext> from(const KUA_EditorContext* context) noexcept
    {
        constexpr std::size_t frame_end =
            offsetof(KUA_EditorContext, frame) + sizeof(((KUA_EditorContext*) nullptr)->frame);

        if (!context || context->struct_size < frame_end || !context->frame || !wxIsMainThread())
            return std::nullopt;

        auto* frame = static_cast<wxWindow*>(context->frame);
        if (frame->IsBeingDeleted())
            return std::nullopt;

        return EditorContext(context->editor_kind, context->class_id, BorrowedWindow(frame));
    }

    uint32_t editor_kind() const noexcept { return m_editor_kind; }
    int32_t class_id() const noexcept { return m_class_id; }

    /**
     * @brief Obtain a copy of the weak native parent reference.
     * @return A borrowed weak reference while the parent remains live.
     */
    std::optional<BorrowedWindow> native_parent() const noexcept
    {
        if (m_parent.expired())
            return std::nullopt;

        return m_parent;
    }

  private:
    EditorContext(uint32_t editor_kind, int32_t class_id, BorrowedWindow parent) noexcept
        : m_editor_kind(editor_kind), m_class_id(class_id), m_parent(std::move(parent))
    {
    }

    uint32_t m_editor_kind{};
    int32_t m_class_id{};
    BorrowedWindow m_parent;
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_CPP17_HPP

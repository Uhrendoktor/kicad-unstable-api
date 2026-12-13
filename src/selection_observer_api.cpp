#include "selection_observer_api.h"

#include <kicad_unstable_api/extension_api.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <eda_draw_frame.h>
#include <eda_item.h>
#include <tool/selection.h>
#include <wx/timer.h>
#include <wx/weakref.h>

namespace
{

constexpr int kSelectionObserverPollIntervalMs = 100;

struct SelectionItemIdentity
{
    std::uintptr_t address{};
    std::string uuid;

    bool operator==( const SelectionItemIdentity& aOther ) const
    {
        return address == aOther.address && uuid == aOther.uuid;
    }
};

struct SelectionSnapshot
{
    std::vector<SelectionItemIdentity> items;
    SelectionItemIdentity primary_item;

    bool operator==( const SelectionSnapshot& aOther ) const
    {
        return items == aOther.items && primary_item == aOther.primary_item;
    }
};

SelectionItemIdentity identify_item( EDA_ITEM* aItem )
{
    if( !aItem )
        return {};

    return { reinterpret_cast<std::uintptr_t>( aItem ), aItem->m_Uuid.AsStdString() };
}

SelectionSnapshot capture_selection_snapshot( EDA_DRAW_FRAME* aFrame )
{
    SelectionSnapshot snapshot;

    if( !aFrame )
        return snapshot;

    const SELECTION& selection = aFrame->GetCurrentSelection();
    snapshot.items.reserve( selection.GetSize() );

    for( EDA_ITEM* item : selection.Items() )
    {
        if( item )
            snapshot.items.push_back( identify_item( item ) );
    }

    std::sort( snapshot.items.begin(), snapshot.items.end(),
               []( const SelectionItemIdentity& a, const SelectionItemIdentity& b )
               {
                   if( a.address != b.address )
                       return a.address < b.address;

                   return a.uuid < b.uuid;
               } );

    // Clear() can leave GetLastAddedItem() pointing at a removed/deleted item.
    // Dereference it only after confirming its address is still in the live snapshot.
    EDA_ITEM* primaryItem = selection.GetLastAddedItem();

    if( primaryItem )
    {
        const std::uintptr_t primaryAddress = reinterpret_cast<std::uintptr_t>( primaryItem );
        const auto found = std::find_if(
                snapshot.items.begin(), snapshot.items.end(),
                [primaryAddress]( const SelectionItemIdentity& item )
                {
                    return item.address == primaryAddress;
                } );

        if( found != snapshot.items.end() )
            snapshot.primary_item = identify_item( primaryItem );
    }

    return snapshot;
}

class KuaSelectionObserverTimer final : public wxTimer
{
public:
    KuaSelectionObserverTimer( EDA_DRAW_FRAME* aFrame, uint64_t aEditorFrameHandle,
                               kua::proxy_internal::NativeSelectionEventDispatch aDispatch ) :
            m_frame( aFrame ),
            m_editor_frame_handle( aEditorFrameHandle ),
            m_dispatch( aDispatch ),
            m_snapshot( capture_selection_snapshot( aFrame ) )
    {}

    void set_keep_alive( const std::shared_ptr<KuaSelectionObserverTimer>& aSelf )
    {
        m_keep_alive = aSelf;
    }

    void reset_snapshot( EDA_DRAW_FRAME* aFrame )
    {
        m_snapshot = capture_selection_snapshot( aFrame );
    }

    void Notify() override
    {
        // A callback may unobserve the final token or destroy the frame. Retain
        // this timer until Notify() has returned even if the registry releases it.
        const std::shared_ptr<KuaSelectionObserverTimer> keep_alive = m_keep_alive.lock();

        if( !keep_alive )
        {
            Stop();
            return;
        }

        wxWindow* liveFrame = m_frame.get();

        if( !liveFrame || liveFrame->IsBeingDeleted() )
        {
            Stop();
            return;
        }

        SelectionSnapshot current =
                capture_selection_snapshot( static_cast<EDA_DRAW_FRAME*>( liveFrame ) );

        if( current == m_snapshot )
            return;

        // Update before invoking extension code; reentrant changes are observed
        // on the next timer tick rather than recursively in this dispatch.
        m_snapshot = std::move( current );

        if( m_dispatch )
            m_dispatch( m_editor_frame_handle, KUA_UI_SELECTION_CHANGED );
    }

private:
    wxWeakRef<wxWindow> m_frame;
    uint64_t m_editor_frame_handle{};
    kua::proxy_internal::NativeSelectionEventDispatch m_dispatch{};
    SelectionSnapshot m_snapshot;
    std::weak_ptr<KuaSelectionObserverTimer> m_keep_alive;
};

std::unordered_map<uint64_t, std::shared_ptr<KuaSelectionObserverTimer>> g_selection_observer_timers;

} // namespace

namespace kua::proxy_internal
{

bool ensure_native_selection_observer( EDA_DRAW_FRAME* aFrame, uint64_t aEditorFrameHandle,
                                       NativeSelectionEventDispatch aDispatch )
{
    if( !aFrame || !aEditorFrameHandle || !aDispatch )
        return false;

    const auto existing = g_selection_observer_timers.find( aEditorFrameHandle );

    if( existing != g_selection_observer_timers.end() )
    {
        if( existing->second->IsRunning() )
            return true;

        existing->second->reset_snapshot( aFrame );
        return existing->second->Start( kSelectionObserverPollIntervalMs );
    }

    auto timer = std::make_shared<KuaSelectionObserverTimer>( aFrame, aEditorFrameHandle, aDispatch );
    timer->set_keep_alive( timer );

    if( !timer->Start( kSelectionObserverPollIntervalMs ) )
        return false;

    g_selection_observer_timers.emplace( aEditorFrameHandle, std::move( timer ) );
    return true;
}

void release_native_selection_observer( uint64_t aEditorFrameHandle )
{
    const auto it = g_selection_observer_timers.find( aEditorFrameHandle );

    if( it == g_selection_observer_timers.end() )
        return;

    it->second->Stop();
    g_selection_observer_timers.erase( it );
}

} // namespace kua::proxy_internal

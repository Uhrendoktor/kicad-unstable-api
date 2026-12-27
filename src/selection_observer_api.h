#pragma once

#include <cstdint>

class EDA_DRAW_FRAME;

namespace kua::proxy_internal
{

using NativeSelectionEventDispatch = void (*)(uint64_t editor_frame, uint32_t event_kind);

// Start one frame-scoped GUI timer while at least one selection observer is active.
// It compares selected item identities and the native primary item without using TOOL_MANAGER.
bool ensure_native_selection_observer(EDA_DRAW_FRAME* frame, uint64_t editor_frame_handle,
                                      NativeSelectionEventDispatch dispatch);

// Pause sampling while a primary editor close event is being dispatched. The
// timer remains registered so an accepted close can revoke it on destruction,
// while a veto can resume the same observer tokens from a fresh snapshot.
bool pause_native_selection_observer(uint64_t editor_frame_handle);

// Stop and remove the timer when the last observer is removed or its editor frame is destroyed.
void release_native_selection_observer(uint64_t editor_frame_handle);

} // namespace kua::proxy_internal

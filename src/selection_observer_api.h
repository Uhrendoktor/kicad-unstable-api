#pragma once

#include <cstdint>

class EDA_DRAW_FRAME;

namespace kua::proxy_internal
{

using NativeSelectionEventDispatch = void (*)(uint64_t editor_frame, uint32_t event_kind);

// Register one passive native TOOL_MANAGER listener for this editor frame.
// The manager takes ownership of the listener; it has no dependency on the
// KUA handle registry and dispatches only through the supplied callback.
bool ensure_native_selection_observer(EDA_DRAW_FRAME* frame, uint64_t editor_frame_handle,
                                      NativeSelectionEventDispatch dispatch);

} // namespace kua::proxy_internal

#pragma once

#include "kicad_unstable_api/extension_api.h"

namespace kua::proxy_internal
{

uint64_t ui_selection_observe(uint64_t editor_frame,
                              KUA_UiSelectionEventCallback callback,
                              void* user_data);
int32_t ui_selection_unobserve(uint64_t observer);
void ui_selection_forget_frame(void* frame);

} // namespace kua::proxy_internal

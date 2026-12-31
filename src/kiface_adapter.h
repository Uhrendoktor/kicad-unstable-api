#pragma once

#include "kicad_unstable_api/extension_api.h"
#include "kicad_unstable_api/schematic_tools.h"

struct KUA_SchematicBridgeV2;

struct KIFACE;
class PGM_BASE;
class KIWAY;
class wxWindow;

namespace kua::proxy_internal
{

KIFACE* load_original_kiface(int* version, int kiway_version, PGM_BASE* program);
void* original_preview_getter() noexcept;
void* original_symbol_opener() noexcept;
const KUA_SchematicBridgeV2* schematic_bridge() noexcept;
const KUA_SchematicUiV1* schematic_ui() noexcept;
const KUA_SchematicToolsV1* schematic_tools() noexcept;
bool smoke_logging_enabled();
void log_runtime_message(int level, const char* message);
int32_t get_kiface_action_count();
int32_t get_kiface_action_descriptor(uint32_t index, KUA_UiActionDescriptor* descriptor, char* action_name,
                                     uint32_t action_name_capacity, char* action_group, uint32_t action_group_capacity);
KUA_HostApi make_host_api();
uint32_t current_editor_kind();
void disable_gui_callbacks_for_shutdown();
void destroy_all_overlays_for_shutdown();
void notify_extensions_window_created(const KUA_EditorContext& context);
void initialize_extensions(PGM_BASE* program, KIWAY* kiway);
void shutdown_extensions();
void notify_extensions_reset();
void notify_editor_window_created(wxWindow* window, int class_id, PGM_BASE* program, KIWAY* kiway);

} // namespace kua::proxy_internal

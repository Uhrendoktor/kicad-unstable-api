#pragma once

#include "kicad_unstable_api/extension_api.h"

struct KIFACE;
class PGM_BASE;
class KIWAY;
class wxWindow;

namespace kua::proxy_internal
{

KIFACE* load_original_kiface(int* version, int kiway_version, PGM_BASE* program);
bool smoke_logging_enabled();
void log_runtime_message(int level, const char* message);
KUA_HostApi make_host_api();
uint64_t extension_service_register(void* host_context, const char* service_id, uint32_t service_version,
                                    const void* service_api, uint32_t service_api_size);
int32_t extension_service_unregister(void* host_context, uint64_t registration);
int32_t extension_service_find(void* host_context, const char* service_id, uint32_t min_version, uint32_t max_version,
                               uint64_t* registration, uint32_t* service_version, const void** service_api,
                               uint32_t* service_api_size);
uint64_t extension_service_observe(void* host_context, const char* service_id, uint32_t min_version,
                                   uint32_t max_version, KUA_ExtensionServiceAvailabilityCallback callback,
                                   void* user_data);
int32_t extension_service_unobserve(void* host_context, uint64_t subscription);
uint32_t current_editor_kind();
void disable_gui_callbacks_for_shutdown();
void destroy_all_overlays_for_shutdown();
void notify_extensions_window_created(const KUA_EditorContext& context);
void initialize_extensions(PGM_BASE* program, KIWAY* kiway);
void shutdown_extensions();
void notify_extensions_reset();
void notify_editor_window_created(wxWindow* window, int class_id, PGM_BASE* program, KIWAY* kiway);

} // namespace kua::proxy_internal

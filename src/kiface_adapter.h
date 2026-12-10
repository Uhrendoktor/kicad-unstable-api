#pragma once

struct KIFACE;
class PGM_BASE;
class KIWAY;
class wxWindow;

namespace kua::proxy_internal
{

KIFACE* load_original_kiface(int* version, int kiway_version, PGM_BASE* program);
bool smoke_logging_enabled();
void log_runtime_message(int level, const char* message);
void initialize_extensions(PGM_BASE* program, KIWAY* kiway);
void shutdown_extensions();
void notify_extensions_reset();
void notify_editor_window_created(wxWindow* window, int class_id, PGM_BASE* program, KIWAY* kiway);

} // namespace kua::proxy_internal

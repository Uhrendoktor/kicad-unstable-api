#pragma once

#include "editor_api.h"
#include "kicad_unstable_api/extension_api.h"

#if !defined(KUA_SYNTHETIC_ABI)
#include <memory>
#include <wx/event.h>

class wxWindow;
class wxPropertyGridEvent;
#endif

namespace kua::proxy_internal
{

#if !defined(KUA_SYNTHETIC_ABI)

// Shared event handlers are retained by the proxy's binding-token registry.
// Their self-reference keeps callbacks safe when unbind is requested by the
// extension from inside the callback currently being dispatched.
constexpr uint32_t kUiPropertyGridChangingEvent = 0xFFFFFFFFu;

class PropertyGridEventHandler : public wxEvtHandler,
                                 public std::enable_shared_from_this<PropertyGridEventHandler>
{
public:
    PropertyGridEventHandler() = default;

    uint64_t grid_handle{};
    uint32_t event_kind{};
    KUA_UiPropertyGridEventCallback callback{};
    KUA_UiPropertyGridChangingCallback changing_callback{};
    void* user_data{};

    void on_property_grid_event(wxPropertyGridEvent& event);
    void on_property_grid_changing_event(wxPropertyGridEvent& event);
};

bool bind_property_grid_event(wxWindow* event_target, uint32_t event_kind,
                              PropertyGridEventHandler* handler);
bool unbind_property_grid_event(wxWindow* event_target, uint32_t event_kind,
                                PropertyGridEventHandler* handler);

#endif


// Resolve a borrowed PropertyGrid pointer from the proxy-owned opaque handle.
// The pointer is valid only for the current synchronous GUI-thread call.
void* resolve_property_grid_handle(uint64_t grid_handle);

int32_t ui_property_grid_append_string(uint64_t grid_handle, const char* label,
                                       const char* name, const char* value);

int32_t ui_property_grid_append_bool(uint64_t grid_handle, const char* label,
                                     const char* name, int32_t value);

int32_t ui_property_grid_append_int(uint64_t grid_handle, const char* label,
                                    const char* name, int64_t value);

int32_t ui_property_grid_append_float(uint64_t grid_handle, const char* label,
                                      const char* name, double value);

int32_t ui_property_grid_set_string(uint64_t grid_handle, const char* name, const char* value);

int32_t ui_property_grid_get_string(uint64_t grid_handle, const char* name,
                                    char* buffer, uint32_t capacity);

int32_t ui_property_grid_delete(uint64_t grid_handle, const char* name);

int32_t ui_property_grid_set_bool(uint64_t grid_handle, const char* name, int32_t value);

int32_t ui_property_grid_get_bool(uint64_t grid_handle, const char* name, int32_t* value);

int32_t ui_property_grid_set_int(uint64_t grid_handle, const char* name, int64_t value);

int32_t ui_property_grid_get_int(uint64_t grid_handle, const char* name, int64_t* value);

int32_t ui_property_grid_set_float(uint64_t grid_handle, const char* name, double value);

int32_t ui_property_grid_get_float(uint64_t grid_handle, const char* name, double* value);

int32_t ui_property_grid_set_label(uint64_t grid_handle, const char* name, const char* label);

int32_t ui_property_grid_get_label(uint64_t grid_handle, const char* name,
                                   char* buffer, uint32_t capacity);

int32_t ui_property_grid_set_help(uint64_t grid_handle, const char* name, const char* help);

int32_t ui_property_grid_get_help(uint64_t grid_handle, const char* name,
                                  char* buffer, uint32_t capacity);

int32_t ui_property_grid_set_attribute_string(uint64_t grid_handle, const char* name,
                                              const char* attribute, const char* value);

int32_t ui_property_grid_get_attribute_string(uint64_t grid_handle, const char* name,
                                              const char* attribute, char* buffer,
                                              uint32_t capacity);

int32_t ui_property_grid_set_attribute_bool(uint64_t grid_handle, const char* name,
                                            const char* attribute, int32_t value);

int32_t ui_property_grid_get_attribute_bool(uint64_t grid_handle, const char* name,
                                            const char* attribute, int32_t* value);

int32_t ui_property_grid_set_attribute_int(uint64_t grid_handle, const char* name,
                                           const char* attribute, int64_t value);

int32_t ui_property_grid_get_attribute_int(uint64_t grid_handle, const char* name,
                                           const char* attribute, int64_t* value);

int32_t ui_property_grid_set_attribute_float(uint64_t grid_handle, const char* name,
                                             const char* attribute, double value);

int32_t ui_property_grid_get_attribute_float(uint64_t grid_handle, const char* name,
                                             const char* attribute, double* value);

int32_t ui_property_grid_clear_attribute(uint64_t grid_handle, const char* name,
                                         const char* attribute);

int32_t ui_property_grid_append_category(uint64_t grid_handle, const char* label,
                                         const char* name);

int32_t ui_property_grid_append_string_in_category(uint64_t grid_handle, const char* category_name,
                                                    const char* label, const char* name,
                                                    const char* value);

int32_t ui_property_grid_append_bool_in_category(uint64_t grid_handle, const char* category_name,
                                                 const char* label, const char* name, int32_t value);

int32_t ui_property_grid_append_int_in_category(uint64_t grid_handle, const char* category_name,
                                                const char* label, const char* name, int64_t value);

int32_t ui_property_grid_append_float_in_category(uint64_t grid_handle, const char* category_name,
                                                  const char* label, const char* name, double value);

int32_t ui_property_grid_get_property_index(uint64_t grid_handle, const char* name);

int32_t ui_property_grid_insert_string_before(uint64_t grid_handle, const char* before_name,
                                              const char* label, const char* name,
                                              const char* value);

int32_t ui_property_grid_insert_bool_before(uint64_t grid_handle, const char* before_name,
                                            const char* label, const char* name, int32_t value);

int32_t ui_property_grid_insert_int_before(uint64_t grid_handle, const char* before_name,
                                           const char* label, const char* name, int64_t value);

int32_t ui_property_grid_insert_float_before(uint64_t grid_handle, const char* before_name,
                                             const char* label, const char* name, double value);

} // namespace kua::proxy_internal

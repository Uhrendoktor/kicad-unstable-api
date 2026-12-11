#pragma once

#include <cstdint>

namespace kua::proxy_internal
{

// Resolved metadata is a borrowed snapshot of the proxy-owned handle registry.
// Native pointers are valid only for this synchronous GUI-thread call.
enum class SizerChildKind : uint32_t
{
    Window = 1,
    Sizer = 2
};

struct SizerAddAccess
{
    void* sizer{};
    void* child{};
    void* sizer_owner_window{};
    void* sizer_frame{};
    void* child_owner_window{};
    void* child_parent_sizer{};
    SizerChildKind child_kind{};
};

struct SizerWindowAccess
{
    void* window{};
    void* sizer{};
    void* frame{};
    void* sizer_owner_window{};
    void* sizer_parent_sizer{};
};

int32_t resolve_sizer_add_access(uint64_t sizer_handle, uint64_t child_handle,
                                 SizerAddAccess* access);

int32_t resolve_sizer_window_access(uint64_t window_handle, uint64_t sizer_handle,
                                    SizerWindowAccess* access);

bool window_belongs_to_editor_access(void* window, void* editor_frame);

// These helpers are the only mutation path for sizer ownership metadata. The
// underlying registry and its recursive teardown remain private to the proxy.
void record_sizer_parent(uint64_t child_handle, void* parent_sizer);
void set_sizer_tree_owner(void* sizer, void* owner_window, void* frame);
void forget_sizer_tree_handles(void* sizer);

// Construct a native sizer. The proxy wraps/registers the returned pointer.
void* create_native_sizer(uint32_t kind, int32_t orientation,
                          int32_t rows, int32_t cols, int32_t vgap, int32_t hgap);

int32_t ui_sizer_add(uint64_t sizer_handle, uint64_t child_handle,
                     int32_t proportion, int32_t flags, int32_t border);

int32_t ui_window_set_sizer(uint64_t window_handle, uint64_t sizer_handle);

} // namespace kua::proxy_internal

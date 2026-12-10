#pragma once

#include <filesystem>

namespace kua::proxy_internal
{

using ModuleAnchor = void (*)();

// Owns one native dynamic-library reference. Failed or rejected extension
// candidates are unloaded automatically; successfully initialized extensions
// retain their module for the lifetime of the host. A released handle remains
// mapped until the host process exits because native vtables may outlive KIFACE.
class NativeModule final
{
  public:
    NativeModule() noexcept = default;
    explicit NativeModule(const std::filesystem::path& path);
    ~NativeModule();

    NativeModule(const NativeModule&) = delete;
    NativeModule& operator=(const NativeModule&) = delete;
    NativeModule(NativeModule&& other) noexcept;
    NativeModule& operator=(NativeModule&& other) noexcept;

    bool open(const std::filesystem::path& path);
    void reset() noexcept;
    void* release() noexcept;
    void* symbol(const char* name) const noexcept;
    explicit operator bool() const noexcept;

  private:
    void* m_handle{};
};

std::filesystem::path current_module_path(ModuleAnchor anchor);
std::filesystem::path original_module_path(const std::filesystem::path& proxy_path);

} // namespace kua::proxy_internal

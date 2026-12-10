#include "module_loader.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <cstddef>
#include <string>
#include <utility>

namespace kua::proxy_internal
{

NativeModule::NativeModule(const std::filesystem::path& path)
{
    open(path);
}

NativeModule::~NativeModule()
{
    reset();
}

NativeModule::NativeModule(NativeModule&& other) noexcept : m_handle(std::exchange(other.m_handle, nullptr))
{
}

NativeModule& NativeModule::operator=(NativeModule&& other) noexcept
{
    if (this != &other)
    {
        reset();
        m_handle = std::exchange(other.m_handle, nullptr);
    }

    return *this;
}

bool NativeModule::open(const std::filesystem::path& path)
{
    reset();

    if (path.empty())
        return false;

#if defined(_WIN32)
    m_handle = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
#else
    m_handle = dlopen(path.c_str(), RTLD_NOW | RTLD_GLOBAL);
#endif

    return m_handle != nullptr;
}

void NativeModule::reset() noexcept
{
    if (!m_handle)
        return;

#if defined(_WIN32)
    FreeLibrary(static_cast<HMODULE>(m_handle));
#else
    dlclose(m_handle);
#endif

    m_handle = nullptr;
}

void* NativeModule::release() noexcept
{
    return std::exchange(m_handle, nullptr);
}

void* NativeModule::symbol(const char* name) const noexcept
{
    if (!m_handle || !name || !*name)
        return nullptr;

#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(m_handle), name));
#else
    return dlsym(m_handle, name);
#endif
}

NativeModule::operator bool() const noexcept
{
    return m_handle != nullptr;
}

std::filesystem::path current_module_path(ModuleAnchor anchor)
{
    if (!anchor)
        return {};

#if defined(_WIN32)
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(anchor), &module))
        return {};

    std::wstring buffer(32768, L'\0');
    DWORD length = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || static_cast<std::size_t>(length) >= buffer.size())
        return {};

    buffer.resize(length);
    return std::filesystem::path(buffer);
#else
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(anchor), &info) == 0 || !info.dli_fname)
        return {};

    return std::filesystem::absolute(info.dli_fname);
#endif
}

std::filesystem::path original_module_path(const std::filesystem::path& proxy_path)
{
    const auto parent = proxy_path.parent_path();
    const auto extension = proxy_path.extension();
    const auto stem = proxy_path.stem().string();
    return parent / (stem + ".original" + extension.string());
}

} // namespace kua::proxy_internal

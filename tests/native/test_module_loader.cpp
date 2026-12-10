#include "module_loader.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>

namespace
{
void module_loader_test_anchor()
{
}

[[noreturn]] void fail(const std::string& message)
{
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
}

void check(bool condition, const std::string& message)
{
    if (!condition)
        fail(message);
}
} // namespace

int main(int argc, char** argv)
{
    check(argc == 2, "expected the test module path");

    const auto executable_path =
        kua::proxy_internal::current_module_path(&module_loader_test_anchor);
    check(!executable_path.empty(), "could not resolve the executable module path");
    check(executable_path.is_absolute() && std::filesystem::is_regular_file(executable_path),
          "executable module path is not an existing absolute file");
    check(kua::proxy_internal::current_module_path(nullptr).empty(),
          "null module anchor should not resolve");

    const std::filesystem::path module_path(argv[1]);
    const auto expected_original = module_path.parent_path() /
        (module_path.stem().string() + ".original" + module_path.extension().string());
    check(kua::proxy_internal::original_module_path(module_path) == expected_original,
          "preserved-module path mapping mismatch");

    kua::proxy_internal::NativeModule missing;
    check(!missing.open(module_path.string() + ".missing"),
          "nonexistent native module unexpectedly loaded");

    kua::proxy_internal::NativeModule module(module_path);
    check(static_cast<bool>(module), "test native module did not load");
    check(module.symbol("KUA_symbol_that_does_not_exist") == nullptr,
          "missing symbol unexpectedly resolved");

    using ValueFunction = int (*)();
    auto value_function = reinterpret_cast<ValueFunction>(
        module.symbol("kua_test_native_module_value"));
    check(value_function != nullptr, "exported test function was not found");
    check(value_function() == 8675309, "exported native function returned the wrong value");

    kua::proxy_internal::NativeModule moved(std::move(module));
    check(!module && moved, "move construction did not transfer module ownership");

    kua::proxy_internal::NativeModule assigned(module_path);
    assigned = std::move(moved);
    check(!moved && assigned, "move assignment did not transfer module ownership");

    assigned.reset();
    check(!assigned, "reset did not unload the module handle");

    kua::proxy_internal::NativeModule retained(module_path);
    void* retained_handle = retained.release();
    check(!retained && retained_handle != nullptr,
          "release did not transfer the process-lifetime module reference");

    std::cout << "PASS: native module path resolution, loading, symbol lookup and RAII ownership.\n";
    return 0;
}

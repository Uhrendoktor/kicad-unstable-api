#include "module_loader.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace
{
void module_loader_test_anchor() {}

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


struct PathMappingCase
{
    std::filesystem::path input;
    std::filesystem::path expected;
};

void check_original_module_path_cases()
{
    const std::vector<PathMappingCase> cases{
        {std::filesystem::path("_eeschema.kiface"), std::filesystem::path("_eeschema.original.kiface")},
        {std::filesystem::path("nested") / "libkicad.so",
         std::filesystem::path("nested") / "libkicad.original.so"},
        {std::filesystem::path("release") / "archive.v2.so",
         std::filesystem::path("release") / "archive.v2.original.so"},
        {std::filesystem::path("extension") / "addon", std::filesystem::path("extension") / "addon.original"},
        {std::filesystem::path("module.dll"), std::filesystem::path("module.original.dll")},
    };

    for (const auto& test_case : cases) {
        check(kua::proxy_internal::original_module_path(test_case.input) == test_case.expected,
              "preserved-module path mapping mismatch for " + test_case.input.string());
    }
}

using SetUnloadMarker = void (*)(const char*);

SetUnloadMarker marker_setter(kua::proxy_internal::NativeModule& module)
{
    return reinterpret_cast<SetUnloadMarker>(module.symbol("kua_test_set_unload_marker"));
}

void check_unloaded(const std::filesystem::path& marker_path, const std::string& context)
{
    check(std::filesystem::is_regular_file(marker_path), context + ": module destructor did not create its marker");

    std::ifstream marker(marker_path);
    std::string value;
    std::getline(marker, value);
    check(value == "unloaded", context + ": module destructor marker has an unexpected value");
}
} // namespace

int main(int argc, char** argv)
{
    check(argc == 2, "expected the test module path");
    check_original_module_path_cases();

    const auto executable_path = kua::proxy_internal::current_module_path(&module_loader_test_anchor);
    check(!executable_path.empty(), "could not resolve the executable module path");
    check(executable_path.is_absolute() && std::filesystem::is_regular_file(executable_path),
          "executable module path is not an existing absolute file");
    check(kua::proxy_internal::current_module_path(nullptr).empty(), "null module anchor should not resolve");

    const std::filesystem::path module_path(argv[1]);
    const auto expected_original =
        module_path.parent_path() / (module_path.stem().string() + ".original" + module_path.extension().string());
    check(kua::proxy_internal::original_module_path(module_path) == expected_original,
          "preserved-module path mapping mismatch");

    const auto marker_base =
        std::filesystem::temp_directory_path() /
        ("kua-module-loader-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto rejected_marker = marker_base.string() + ".rejected";
    const auto reset_marker = marker_base.string() + ".reset";

    kua::proxy_internal::NativeModule missing;
    check(!missing.symbol(nullptr), "null symbol name unexpectedly resolved on an empty module");
    check(!missing.symbol(""), "empty symbol name unexpectedly resolved on an empty module");
    check(!missing.open(std::filesystem::path{}), "empty native module path unexpectedly loaded");
    check(!missing, "empty native module path left a module handle behind");
    check(!missing.open(module_path.string() + ".missing"), "nonexistent native module unexpectedly loaded");
    check(!missing, "failed native module path left a module handle behind");

    // Model an extension candidate rejected after loading because its entry point is absent.
    {
        kua::proxy_internal::NativeModule rejected(module_path);
        check(static_cast<bool>(rejected), "rejected-candidate test module did not load");
        auto set_marker = marker_setter(rejected);
        check(set_marker != nullptr, "unload marker setter was not found");
        set_marker(rejected_marker.c_str());
        check(rejected.symbol("KUA_missing_extension_entry_point") == nullptr,
              "missing extension entry point unexpectedly resolved");
    }
    check_unloaded(rejected_marker, "rejected candidate");

    kua::proxy_internal::NativeModule module(module_path);
    check(static_cast<bool>(module), "test native module did not load");
    check(module.symbol("KUA_symbol_that_does_not_exist") == nullptr, "missing symbol unexpectedly resolved");

    using ValueFunction = int (*)();
    auto value_function = reinterpret_cast<ValueFunction>(module.symbol("kua_test_native_module_value"));
    check(value_function != nullptr, "exported test function was not found");
    check(value_function() == 8675309, "exported native function returned the wrong value");

    kua::proxy_internal::NativeModule moved(std::move(module));
    check(!module && moved, "move construction did not transfer module ownership");

    kua::proxy_internal::NativeModule assigned(module_path);
    assigned = std::move(moved);
    check(!moved && assigned, "move assignment did not transfer module ownership");

    check(!assigned.symbol(nullptr), "null symbol name unexpectedly resolved on a loaded module");
    check(!assigned.symbol(""), "empty symbol name unexpectedly resolved on a loaded module");

    auto set_marker = marker_setter(assigned);
    check(set_marker != nullptr, "unload marker setter was not found after move assignment");
    set_marker(reset_marker.c_str());

    assigned.reset();
    check(!assigned, "reset did not clear the module handle");
    check_unloaded(reset_marker, "explicit reset");

    const auto empty_replacement_marker = marker_base.string() + ".empty-replacement";
    {
        kua::proxy_internal::NativeModule empty_replacement(module_path);
        check(static_cast<bool>(empty_replacement), "empty-replacement test module did not load");
        auto set_empty_marker = marker_setter(empty_replacement);
        check(set_empty_marker != nullptr, "empty-replacement unload marker setter was not found");
        set_empty_marker(empty_replacement_marker.c_str());
        check(!empty_replacement.open(std::filesystem::path{}),
              "empty replacement path unexpectedly opened");
        check(!empty_replacement, "empty replacement path retained the previous module");
    }
    check_unloaded(empty_replacement_marker, "empty replacement path");

    const auto failed_replacement_marker = marker_base.string() + ".failed-replacement";
    {
        kua::proxy_internal::NativeModule failed_replacement(module_path);
        check(static_cast<bool>(failed_replacement), "failed-replacement test module did not load");
        auto set_failed_marker = marker_setter(failed_replacement);
        check(set_failed_marker != nullptr, "failed-replacement unload marker setter was not found");
        set_failed_marker(failed_replacement_marker.c_str());
        check(!failed_replacement.open(module_path.string() + ".missing"),
              "nonexistent replacement path unexpectedly opened");
        check(!failed_replacement, "failed replacement path retained the previous module");
    }
    check_unloaded(failed_replacement_marker, "failed replacement path");

    kua::proxy_internal::NativeModule retained(module_path);
    void* retained_handle = retained.release();
    check(!retained && retained_handle != nullptr, "release did not transfer the process-lifetime module reference");

    std::cout << "PASS: native module path resolution, loading, symbol lookup, rejected-candidate cleanup and RAII "
                 "ownership.\n";
    return 0;
}

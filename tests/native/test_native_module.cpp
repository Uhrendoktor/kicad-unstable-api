#if defined(_WIN32)
#define KUA_TEST_EXPORT __declspec(dllexport)
#else
#define KUA_TEST_EXPORT __attribute__((visibility("default")))
#endif

#include <fstream>
#include <string>

namespace
{
std::string g_unload_marker_path;

struct ModuleLifetimeProbe
{
    ~ModuleLifetimeProbe()
    {
        if (!g_unload_marker_path.empty())
            std::ofstream(g_unload_marker_path) << "unloaded\n";
    }
};

ModuleLifetimeProbe g_module_lifetime_probe;
} // namespace

extern "C" KUA_TEST_EXPORT void kua_test_set_unload_marker(const char* path)
{
    g_unload_marker_path = path ? path : "";
}

extern "C" KUA_TEST_EXPORT int kua_test_native_module_value()
{
    return 8675309;
}

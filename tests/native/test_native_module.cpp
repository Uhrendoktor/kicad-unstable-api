#if defined(_WIN32)
#define KUA_TEST_EXPORT __declspec(dllexport)
#else
#define KUA_TEST_EXPORT __attribute__((visibility("default")))
#endif

extern "C" KUA_TEST_EXPORT int kua_test_native_module_value()
{
    return 8675309;
}

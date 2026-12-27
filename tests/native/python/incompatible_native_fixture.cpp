#define PY_SSIZE_T_CLEAN
#include <Python.h>

namespace
{

PyModuleDef_Slot slots[] = {
    {Py_mod_multiple_interpreters, Py_MOD_MULTIPLE_INTERPRETERS_NOT_SUPPORTED},
    {0, nullptr},
};

PyModuleDef definition = {
    PyModuleDef_HEAD_INIT,
    "kua_incompatible_native_fixture",
    "Test-only extension that explicitly refuses subinterpreter imports.",
    0,
    nullptr,
    slots,
    nullptr,
    nullptr,
    nullptr,
};

} // namespace

PyMODINIT_FUNC PyInit_kua_incompatible_native_fixture()
{
    return PyModuleDef_Init(&definition);
}

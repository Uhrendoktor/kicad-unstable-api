#define PY_SSIZE_T_CLEAN
#include <Python.h>

namespace
{

struct ModuleState
{
    Py_ssize_t value;
};

PyObject* next_value(PyObject* module, PyObject*)
{
    auto* state = static_cast<ModuleState*>(PyModule_GetState(module));
    if (!state) {
        PyErr_SetString(PyExc_RuntimeError, "native dependency fixture has no module state");
        return nullptr;
    }
    if (state->value == PY_SSIZE_T_MAX) {
        PyErr_SetString(PyExc_OverflowError, "native dependency fixture counter overflow");
        return nullptr;
    }
    return PyLong_FromSsize_t(++state->value);
}

int initialize_module(PyObject* module)
{
    auto* state = static_cast<ModuleState*>(PyModule_GetState(module));
    if (!state) {
        PyErr_SetString(PyExc_RuntimeError, "native dependency fixture failed to allocate module state");
        return -1;
    }
    state->value = 0;
    return 0;
}

PyMethodDef methods[] = {
    {"next_value", next_value, METH_NOARGS, "Return the next value in this interpreter's module-local counter."},
    {nullptr, nullptr, 0, nullptr},
};

PyModuleDef_Slot slots[] = {
    {Py_mod_exec, reinterpret_cast<void*>(initialize_module)},
    {Py_mod_multiple_interpreters, Py_MOD_PER_INTERPRETER_GIL_SUPPORTED},
    {0, nullptr},
};

PyModuleDef definition = {
    PyModuleDef_HEAD_INIT,
    "kua_native_dependency_fixture",
    "Test-only compiled dependency with explicit own-GIL subinterpreter support.",
    sizeof(ModuleState),
    methods,
    slots,
    nullptr,
    nullptr,
    nullptr,
};

} // namespace

PyMODINIT_FUNC PyInit_kua_native_dependency_fixture()
{
    return PyModuleDef_Init(&definition);
}

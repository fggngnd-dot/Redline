// Lets Ubuntu's own Blender package (4.0.2+dfsg, Python 3.12) run Mantaflow.
// That build registers Mantaflow's Python module with PyImport_AppendInittab
// after Python has started, which Python 3.12 treats as fatal ("may not be
// called after Py_Initialize"), so every fluid bake aborts. Preloaded, this
// registers the module straight into sys.modules instead. Not needed with
// Blender's own downloads from blender.org.
//
//   gcc -shared -fPIC -o manta_shim.so manta_shim.c $(python3.12-config --includes) -ldl -Wl,--unresolved-symbols=ignore-all
//   MANTA_SHIM=$PWD/manta_shim.so tools/fire/bake.sh engine /tmp/fire assets/textures/fire
#define _GNU_SOURCE
#include <Python.h>
#include <dlfcn.h>
#include <stdio.h>
typedef int (*fn_t)(const char*, PyObject*(*)(void));
int PyImport_AppendInittab(const char* name, PyObject* (*initfunc)(void))
{
    if (!Py_IsInitialized()) {
        fn_t real = (fn_t)dlsym(RTLD_NEXT, "PyImport_AppendInittab");
        return real(name, initfunc);
    }
    PyGILState_STATE g = PyGILState_Ensure();
    PyObject* mods = PyImport_GetModuleDict();
    if (!PyDict_GetItemString(mods, name)) {
        PyObject* m = initfunc();
        if (m && PyModule_Check(m)) PyDict_SetItemString(mods, name, m);
        else if (m) { /* multi-phase def */
            PyObject* spec_name = PyUnicode_FromString(name);
            PyObject* mm = PyModule_FromDefAndSpec((PyModuleDef*)m, NULL);
            (void)spec_name; if (mm) { PyModule_ExecDef(mm, (PyModuleDef*)m); PyDict_SetItemString(mods, name, mm);} }
        if (PyErr_Occurred()) PyErr_Print();
        fprintf(stderr, "[shim] registered %s late\n", name);
    }
    PyGILState_Release(g);
    return 0;
}

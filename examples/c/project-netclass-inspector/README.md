# Project net-class inspector

A C11 native extension that reads the project's explicit net classes from either
Eeschema or PCB Editor.

The example logs the class count, each class name and the nine explicit PCB
routing dimensions in internal units (IU). Index zero is the default class;
named classes follow KiCad's native lexical map order. A dimension of `-1`
means that the class does not explicitly define it.

This is a read-only snapshot. It does not expose a `NET_SETTINGS` or
`NETCLASS` pointer, calculate inherited/effective values, enumerate net
assignments, or mutate project settings.

Build with the other C11 examples:

```sh
cmake -S examples/c -B build/examples-c -DCMAKE_BUILD_TYPE=Release
cmake --build build/examples-c --target kua_project_netclass_inspector --parallel
```

The example requires a live project with project net settings. An editor opened
without a project reports zero classes.

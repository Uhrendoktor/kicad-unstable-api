# Project net-class inspector (C11)

This example reads the explicit project net-class snapshot from the current primary Eeschema or PCB Editor frame. It uses only the KUA C ABI:

- ui_project_get_net_class_count enumerates the default plus named project classes.
- ui_project_get_net_class_name supports a required-length query and bounded UTF-8 copy.
- ui_project_get_net_class_properties copies fixed-width IU dimensions and the default-class flag.

Index zero is the default class; named classes follow the native map's lexical name order. Dimension value -1 means the property is not explicitly set. The snapshot contains only nine PCB routing dimensions; it omits schematic wire/bus widths, descriptions, colors, line style, priority and all other NETCLASS metadata.

Query these operations synchronously on the editor GUI thread; each call resolves the live frame's owning project and returns copied values, so the example does not retain settings pointers.

This is a read-only settings snapshot, not an effective-rule resolver. It does not return net-to-class assignments, pattern/composite classes, inherited or board-resolved values, setters, or a persistent NETCLASS handle. Values are copied during the GUI-thread call and may change after the project settings are edited or reloaded; query them again when needed.

Build with:

    cmake -S examples/c/project-netclass-inspector -B build/project-netclass-inspector
    cmake --build build/project-netclass-inspector --config Release

Load the generated native module through the normal KUA plugin manifest flow.

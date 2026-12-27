#pragma once

// Each production KIFACE module is compiled against one editor's native KiCad
// model. The real proxy builder selects the kind from the matching editor entry
// in KiCad's compile_commands.json. The same proxy translation units are built
// for both editors, but their editor-specific types and operations must never
// be mixed in one module.
#define KUA_EDITOR_KIND_PCB 1
#define KUA_EDITOR_KIND_SCHEMATIC 2

#ifndef KUA_EDITOR_KIND
#error "KUA_EDITOR_KIND must be explicitly set to KUA_EDITOR_KIND_PCB or KUA_EDITOR_KIND_SCHEMATIC"
#endif

#if KUA_EDITOR_KIND != KUA_EDITOR_KIND_PCB && KUA_EDITOR_KIND != KUA_EDITOR_KIND_SCHEMATIC
#error "KUA_EDITOR_KIND must be KUA_EDITOR_KIND_PCB or KUA_EDITOR_KIND_SCHEMATIC"
#endif

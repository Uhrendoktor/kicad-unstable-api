"""Live mixed-plugin example: Python forwards copied selection identities to native UI.

The native binding owns the wxWidgets/AUI pane. This module owns only the
editor-hook policy and chooses which copied schematic symbol identities to
display. No KiCad or wxWidgets object is retained across callbacks.
"""

import kua


def initialize(native):
    """Retain this plugin interpreter's native binding before editor creation.

    KUA calls initialize once while loading the plugin. The native module is
    specific to this extension; the editor-scoped pane is created later.
    """
    global ui
    ui = native


def on_editor_created():
    """Publish the first selection snapshot after KUA has set current_editor."""
    on_selection_changed()


def on_selection_changed():
    """Send copied document, sheet and symbol UUID values to the native pane.

    The native callback receives ordinary strings only. It never receives live
    KiCad items, C++ pointers or wxWidgets objects from the Python selection.
    """
    editor = kua.current_editor
    symbols = [item.uuid for item in editor.selection() if item.item_class == "SCH_SYMBOL"]
    ui.show_selection(editor.document_uuid(), editor.sheet_path(), symbols)


def on_editor_reset():
    """Release any editor-owned pane when its context is reset or creation rolls back.

    The native close operation is intentionally safe when no pane was opened.
    """
    ui.close_pane()


def shutdown():
    """Perform final plugin cleanup and record that the mixed plugin stopped.

    Shutdown may follow editor reset, so closing the pane a second time must
    remain harmless.
    """
    ui.close_pane()
    kua.host.core().log(1, "Block selection stopped")

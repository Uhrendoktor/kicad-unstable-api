"""Small mixed extension. The native component owns UI and Python chooses the symbols."""

import kua


def initialize(native):
    global ui
    ui = native


def on_editor_created():
    on_selection_changed()


def on_selection_changed():
    editor = kua.current_editor
    symbols = [item.uuid for item in editor.selection() if item.item_class == "SCH_SYMBOL"]
    ui.show_selection(editor.document_uuid(), editor.sheet_path(), symbols)


def on_editor_reset():
    ui.close_pane()


def shutdown():
    ui.close_pane()
    kua.host.core().log(1, "Block selection stopped")

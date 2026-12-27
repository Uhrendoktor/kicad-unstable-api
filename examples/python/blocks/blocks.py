"""Live mixed-plugin example: Python forwards copied selection identities to native UI.

The native binding owns the wxWidgets/AUI pane. This module owns the
selection-subscription handle and chooses which copied schematic symbol
identities to display. No KiCad or wxWidgets object is retained across callbacks.
"""

import kua


_editor = None
_selection_subscription = None


def initialize(native):
    """Retain this plugin interpreter's native binding before editor creation.

    KUA calls initialize once while loading the plugin. The native module is
    specific to this extension; the editor-scoped pane is created later.
    """
    global ui
    ui = native


def _publish_selection(items):
    """Send copied document, sheet and symbol UUID values to the native pane.

    The callback receives copied SelectionItem values in this plugin's
    subinterpreter. The native binding receives ordinary strings only; it never
    receives KiCad items, C++ pointers or wxWidgets objects.
    """
    if _editor is None:
        return
    symbols = [item.uuid for item in items if item.item_class == "SCH_SYMBOL"]
    ui.show_selection(_editor.document_uuid(), _editor.sheet_path(), symbols)


def on_editor_created():
    """Subscribe after KUA publishes current_editor, then publish the initial snapshot."""
    global _editor, _selection_subscription
    _editor = kua.current_editor
    if _editor is None:
        raise RuntimeError("KUA did not publish current_editor before on_editor_created")
    _selection_subscription = _editor.subscribe_selection(_publish_selection)
    _publish_selection(_editor.selection())


def on_editor_reset():
    """Release the callback handle and editor-owned pane on reset or rollback.

    KUA revokes the native observer before this hook. reset() is deliberately
    idempotent, including when editor creation failed after registration.
    """
    global _editor, _selection_subscription
    if _selection_subscription is not None:
        _selection_subscription.reset()
        _selection_subscription = None
    _editor = None
    ui.close_pane()


def shutdown():
    """Perform final plugin cleanup and record that the mixed plugin stopped.

    Shutdown may follow editor reset, so closing the pane a second time must
    remain harmless.
    """
    ui.close_pane()
    kua.host.core().log(1, "Block selection stopped")

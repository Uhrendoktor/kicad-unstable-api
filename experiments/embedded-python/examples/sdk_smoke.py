"""Pure-Python smoke fixture for the embedded KUA SDK module."""

import kua

_calls = 0


def document_path():
    context = kua.current_editor
    return kua.host.editor().document_path(context.window())


def selection_count():
    return kua.host.editor().selection_count(kua.current_editor.window())


def selection_item_at(index):
    return kua.host.editor().selection_item_at(kua.current_editor.window(), index)


def document_is_modified():
    return kua.host.editor().document_is_modified(kua.current_editor.window())


def editor_context():
    context = kua.current_editor
    return context.raw_kind(), context.window().value()


def api_versions():
    return kua.API_VERSION, kua.HOST_ABI_VERSION


def host_metadata():
    host = kua.host
    return host.abi_version(), host.host_build_tag(), host.raw_editor_kind()


def log(level, message):
    kua.host.core().log(level, message)


def increment():
    global _calls
    _calls += 1
    return _calls

def sdk_documentation():
    return (
        kua.EditorClient.document_is_modified.__doc__,
        kua.EditorClient.document_path.__doc__,
    )

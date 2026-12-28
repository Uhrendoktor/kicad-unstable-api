"""Pure-Python smoke fixture for the embedded KUA SDK module."""

import ast
import inspect
import pathlib

import kua

_calls = 0
_fail_next_editor_created = False
_fail_next_editor_reset = False
_editor_reset_count = 0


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

def _signature(node):
    """Compare names, types and optional arguments without evaluating SDK defaults."""
    args = node.args
    positional = args.posonlyargs + args.args
    defaults = [None] * (len(positional) - len(args.defaults)) + args.defaults

    def annotation(value):
        if value is None:
            return None
        name = ast.unparse(value).replace("typing.", "").replace("kua.", "")
        return (name.replace("Tuple[", "tuple[").replace("List[", "list[")
                .replace("collections.abc.Sequence[", "list[")
                .replace("collections.abc.Callable[", "Callable[")
                .replace("SupportsInt | SupportsIndex", "int")
                .replace("SupportsFloat | SupportsIndex", "float"))

    return ([(arg.arg, annotation(arg.annotation), default is not None)
             for arg, default in zip(positional + args.kwonlyargs, defaults + args.kw_defaults)
             if arg.arg not in ("self", "cls")], annotation(node.returns))


def _assert_signature_matches(stub_callable, runtime_callable, owner, name):
    # pybind11 publishes the signature on the method, not via __signature__.
    # Object-valued defaults have a non-Python repr, e.g. <kua.Item object at ...>.
    import re
    line = (runtime_callable.__doc__ or "").splitlines()[0]
    line = re.sub(r"<kua\.[^>]+ object at 0x[0-9a-fA-F]+>", "object()", line)
    line = re.sub(r"<(?:kua\.)?\w+\.[^>]+: -?[0-9]+>", "enum_default", line)
    try:
        actual = ast.parse(f"def {line}: pass").body[0]
    except SyntaxError as error:
        raise AssertionError(f"{owner}.{name}: unrecognized signature {line!r}") from error
    if actual.name != name or _signature(actual) != _signature(stub_callable):
        raise AssertionError(
            f"{owner}.{name}: expected {_signature(stub_callable)}, got {line!r}"
        )


def _assert_docstring_matches(expected, actual, owner, name):
    expected_text = " ".join(expected.replace("(final class)", "").split())
    actual_text = " ".join((actual or "").split())
    if expected_text and expected_text not in actual_text:
        raise AssertionError(
            f"{owner}.{name}: generated stub documentation is not present in the runtime docstring"
        )


def generated_surface_parity(stub_path):
    """Compare every generated public SDK class/member/signature/doc with live pybind11."""
    source = pathlib.Path(stub_path).read_text(encoding="utf-8")
    stub = ast.parse(source, filename=str(stub_path))

    stub_classes = {
        node.name: node for node in stub.body
        if isinstance(node, ast.ClassDef) and not node.name.startswith("_")
    }

    def check_names(owner, expected, actual):
        if expected != actual:
            raise AssertionError(
                f"{owner}: missing {sorted(expected - actual)}, unexpected {sorted(actual - expected)}"
            )

    def fields(node):
        return {
            child.target.id for child in node.body
            if isinstance(child, ast.AnnAssign) and isinstance(child.target, ast.Name)
        }

    check_names("kua", set(stub_classes) | fields(stub), {n for n in vars(kua) if not n.startswith("_")})
    for class_name, class_node in stub_classes.items():
        runtime_class = getattr(kua, class_name)
        if not inspect.isclass(runtime_class) or runtime_class.__module__ != "kua":
            raise AssertionError(f"kua.{class_name} is not a bound SDK class")
        _assert_docstring_matches(
            ast.get_docstring(class_node) or "",
            inspect.getdoc(runtime_class) or "",
            class_name,
            "<class>",
        )

        if hasattr(runtime_class, "__members__"):
            members = {
                target.id for child in class_node.body if isinstance(child, ast.Assign)
                for target in child.targets if isinstance(target, ast.Name)
            }
            check_names(class_name, members, set(runtime_class.__members__))
        else:
            check_names(class_name, fields(class_node), {
                name for name, value in vars(runtime_class).items()
                if not name.startswith("_") and inspect.isdatadescriptor(value)
            })

        expected_methods = {
            node.name: node for node in class_node.body
            if isinstance(node, ast.FunctionDef) and not node.name.startswith("_")
        }
        runtime_methods = {
            name: value for name, value in vars(runtime_class).items()
            if not name.startswith("_") and callable(value)
        }
        check_names(class_name, set(expected_methods), set(runtime_methods))

        for method_name, method_node in expected_methods.items():
            runtime_method = runtime_methods[method_name]
            _assert_signature_matches(method_node, runtime_method, class_name, method_name)
            _assert_docstring_matches(
                ast.get_docstring(method_node) or "",
                inspect.getdoc(runtime_method) or "",
                class_name,
                method_name,
            )

        for node in class_node.body:
            if isinstance(node, ast.FunctionDef) and node.name == "__init__":
                _assert_signature_matches(node, runtime_class.__init__, class_name, "__init__")


def sdk_documentation():
    return (
        kua.EditorClient.document_is_modified.__doc__,
        kua.EditorClient.document_path.__doc__,
    )


def _rejects(error, function, *args):
    try:
        function(*args)
    except error:
        return
    raise AssertionError(f"{function} failed to raise {error.__name__}")


def _check_graphics_overlay(editor):
    overlay = editor.create_overlay()
    assert overlay.is_nonzero()
    try:
        editor.set_overlay_style(
            overlay,
            kua.GraphicsColor(0.1, 0.6, 1.0, 1.0),
            kua.GraphicsColor(0.1, 0.6, 1.0, 0.2),
            10000.0,
            True,
            True,
        )
        _rejects(
            RuntimeError,
            editor.set_overlay_style,
            overlay,
            kua.GraphicsColor(0.1, 0.6, 1.0, 1.0),
            kua.GraphicsColor(0.1, 0.6, 1.0, 0.2),
            -1.0,
            True,
            True,
        )
        points = [
            kua.GraphicsPoint(0.0, 0.0),
            kua.GraphicsPoint(100000.0, 0.0),
            kua.GraphicsPoint(100000.0, 100000.0),
            kua.GraphicsPoint(0.0, 100000.0),
        ]
        editor.draw_line(overlay, points[0], points[2])
        editor.draw_circle(overlay, points[0], 50000.0)
        _rejects(RuntimeError, editor.draw_circle, overlay, points[0], -1.0)
        editor.draw_rectangle(overlay, points[0], points[2])
        editor.draw_segment(overlay, points[1], points[3], 5000.0)
        editor.draw_arc(overlay, points[0], 40000.0, 0.0, 180.0)
        editor.draw_polygon(overlay, points)
        editor.draw_polyline(overlay, points)
        editor.draw_bitmap_text(overlay, "KUA", 0, 0, 0.0, 10000, 12000)
        _rejects(RuntimeError, editor.draw_polygon, overlay, [])
        _rejects(
            ValueError,
            editor.draw_bitmap_text,
            overlay,
            "x" * 4097,
            0,
            0,
            0.0,
            10000,
            12000,
        )
        editor.clear_overlay(overlay)
    finally:
        editor.destroy_overlay(overlay)


def _check_properties_categories_and_attributes(editor):
    category = "KUA_PYTHON_SDK_CATEGORY"
    rows = ["KUA_PYTHON_SDK_TEXT", "KUA_PYTHON_SDK_BOOL", "KUA_PYTHON_SDK_INT", "KUA_PYTHON_SDK_FLOAT"]
    category_created = False
    created_rows = []
    try:
        _rejects(ValueError, editor.property_append_category, "", category)
        editor.property_append_category("KUA Python SDK", category)
        category_created = True
        editor.property_append_string_in_category(category, "SDK text", rows[0], "value Ω")
        created_rows.append(rows[0])
        editor.property_append_bool_in_category(category, "SDK flag", rows[1], True)
        created_rows.append(rows[1])
        editor.property_append_int_in_category(category, "SDK count", rows[2], 12345)
        created_rows.append(rows[2])
        editor.property_append_float_in_category(category, "SDK gain", rows[3], 1.25)
        created_rows.append(rows[3])

        assert editor.property_text(rows[0]) == "value Ω"
        assert editor.property_bool(rows[1]) is True
        assert editor.property_int(rows[2]) == 12345
        assert editor.property_float(rows[3]) == 1.25

        editor.property_set_attribute_string(rows[0], "KUA_SDK_STRING_ATTR", "Ω value")
        editor.property_set_attribute_bool(rows[1], "KUA_SDK_BOOL_ATTR", True)
        editor.property_set_attribute_int(rows[2], "KUA_SDK_INT_ATTR", 987)
        editor.property_set_attribute_float(rows[3], "KUA_SDK_FLOAT_ATTR", 2.5)
        assert editor.property_attribute_string(rows[0], "KUA_SDK_STRING_ATTR") == "Ω value"
        assert editor.property_attribute_bool(rows[1], "KUA_SDK_BOOL_ATTR") is True
        assert editor.property_attribute_int(rows[2], "KUA_SDK_INT_ATTR") == 987
        assert editor.property_attribute_float(rows[3], "KUA_SDK_FLOAT_ATTR") == 2.5
        editor.property_clear_attribute(rows[0], "KUA_SDK_STRING_ATTR")
        _rejects(RuntimeError, editor.property_attribute_string, rows[0], "KUA_SDK_STRING_ATTR")
    finally:
        for name in reversed(created_rows):
            editor.property_remove(name)
        if category_created:
            editor.property_remove(category)


def check_editor():
    import dependency_probe

    global saved_editor
    saved_editor = editor = kua.current_editor
    _check_graphics_overlay(editor)
    expected_dependency_version = "1.0.0" if editor.kind() == kua.EditorKind.schematic else "2.0.0"
    assert dependency_probe.VERSION == expected_dependency_version
    assert editor.path() == document_path()[1]
    assert editor.modified() == (document_is_modified() == 1)
    items = editor.selection()
    assert items and len(items) == selection_count()
    assert all(item.document_uuid == editor.document_uuid() and
               item.sheet_path == editor.sheet_path() for item in items)
    if editor.kind() == kua.EditorKind.pcb:
        assert not editor.sheet_path()
        counts = editor.board_counts()
        assert (counts.footprints, counts.track_items, counts.drawings, counts.zones) == (1, 2, 3, 4)
        _rejects(RuntimeError, editor.sheet_paths)
        _rejects(RuntimeError, editor.view_center)
        return

    assert editor.menus() == [("Tools", 3)]
    pane, = editor.panes()
    assert editor.pane_caption(pane) == "Blocks"
    expected_perspective = "layout:" + ("dock-state-" * 40) + "Ω"
    assert editor.save_perspective() == expected_perspective
    assert editor.load_perspective(expected_perspective, False) is True
    assert editor.load_perspective("not-the-saved-perspective") is False
    _rejects(ValueError, editor.load_perspective, "invalid\0perspective")
    assert editor.window_size(pane) == (300, 200)
    editor.show_pane(pane)
    editor.set_focus(pane)
    assert editor.property_text("Name") == "a" * 350
    assert editor.property_bool("Flag") is False
    assert editor.property_int("Count") == 1 << 40
    assert editor.property_float("Gain") == 1.5
    _check_properties_categories_and_attributes(editor)
    _rejects(ValueError, editor.property_text, "bad\0name")
    assert editor.candidate(0, 0).count == 0
    hit = editor.candidate(1, 0)
    assert hit.count == 1 and hit.item.uuid == items[0].uuid and hit.view_layer == 4
    ambiguous = editor.candidate(2, 0)
    assert ambiguous.count == 2 and not ambiguous.item.uuid
    assert editor.sheet_paths() == ["/root/1", "/root/2"]
    symbol = editor.item(items[0].uuid)
    assert symbol.item_class == "SCH_SYMBOL"
    other = editor.item(symbol.uuid, "/root/2")
    assert other.sheet_path != symbol.sheet_path
    assert editor.bounds(other).right == 40
    _rejects(KeyError, editor.item, "absent")
    _rejects(RuntimeError, editor.item, "embedded\0nul")
    _rejects(RuntimeError, editor.focus, [symbol, other])
    _rejects(ValueError, editor.focus, [])
    _rejects(ValueError, editor.focus, items, float("nan"))
    assert editor.focus(items)
    assert editor.focus([symbol], 0.2) is False
    editor.clear_selection()
    assert editor.set_selected(symbol)
    assert editor.set_selected(symbol, False)
    _rejects(RuntimeError, editor.set_selected, other)
    assert editor.open_symbol_editor().value() == 303
    assert editor.view_center() == (10, 20)
    assert editor.to_screen(*editor.to_world(8, 12)) == (8, 12)
    assert editor.to_world(2, 4, absolute=False) == (1, 2)
    assert editor.view_scale() == 2
    editor.set_view_scale(1)
    editor.set_view_center(4, 8)
    editor.fit_bounds(editor.viewport())
    editor.refresh()


def _record_native(value):
    global native_value
    native_value = value


def check_reset():
    assert not fire_native(2)
    assert native_value == 1
    assert kua.current_editor is None
    _rejects(RuntimeError, saved_editor.selection)


def check_wrong_thread():
    assert not fire_native(3)
    _rejects(RuntimeError, kua.current_editor.selection)
    _rejects(RuntimeError, kua.current_editor.modified)


def check_blocks():
    """Run the real consumer's symbol generator inside its private interpreter."""
    import kicad_blocks as blocks

    editor = kua.current_editor
    symbol, = (i for i in editor.selection() if i.item_class == "SCH_SYMBOL")
    assert symbol.sheet_path in editor.sheet_paths()
    pins = blocks.parse_pins("IN:input, OUT:output")
    library = blocks.render_symbol_library("Demo", "Demo", symbol.uuid, pins)
    assert symbol.uuid in library
    assert set(blocks.facade_pin_connection_points(pins)) == {"IN", "OUT"}


def check_no_blocks():
    import importlib.util
    assert importlib.util.find_spec("kicad_blocks") is None


def initialize(native):
    global native_module
    native_module = native
    if kua.host.editor_kind() == kua.EditorKind.schematic:
        global on_canvas_input
        def on_canvas_input(event):
            if event.event_kind == kua.CanvasEventKind.left_down:
                return kua.current_editor.candidate(event.world_x, event.world_y).count == 1
            return None


_events = []


def fail_next_editor_created():
    """Make the next editor-created hook fail after its initial setup work."""
    global _fail_next_editor_created
    _fail_next_editor_created = True


def editor_context_is_missing():
    return kua.current_editor is None


def editor_reset_count():
    return _editor_reset_count


def stale_editor_handler_is_rejected():
    return not fire_native(2)


def on_editor_created():
    global fire_native, _fail_next_editor_created, _fail_next_editor_reset
    assert native_module.plugin_id()
    if hasattr(native_module, "make_handler"):
        fire_native = native_module.make_handler(_record_native)
        assert fire_native(1) and native_value == 1
    _events.append(kua.current_editor.window().value())
    if _fail_next_editor_created:
        _fail_next_editor_created = False
        _fail_next_editor_reset = True
        raise RuntimeError("expected editor creation failure")


def on_editor_reset():
    global _editor_reset_count, _fail_next_editor_reset
    assert kua.current_editor is None
    _editor_reset_count += 1
    _events.append(0)
    if _fail_next_editor_reset:
        _fail_next_editor_reset = False
        raise RuntimeError("expected editor reset cleanup failure")


def on_selection_changed():
    _events.append(len(kua.current_editor.selection()))


def queue_gui():
    assert kua.current_editor.post_to_gui(lambda: _events.append(len(kua.current_editor.selection()) + 10))


def events():
    return _events


_selection_subscriptions = {}
_selection_subscription_events = []


def register_selection_subscription(tag, self_remove=False, raises=False):
    """Register a test listener that records its copied snapshot by interpreter."""
    holder = {}

    def callback(items):
        copied = ";".join(
            "|".join((item.uuid, item.item_class, item.document_uuid, item.sheet_path))
            for item in items
        )
        _selection_subscription_events.append(f"{tag}:{copied}")
        if raises:
            raise RuntimeError("expected selection subscription callback exception")
        if self_remove:
            holder["subscription"].reset()

    subscription = kua.current_editor.subscribe_selection(callback)
    holder["subscription"] = subscription
    _selection_subscriptions[tag] = subscription
    return subscription.active()


def unregister_selection_subscription(tag):
    return _selection_subscriptions[tag].reset()


def selection_subscription_active(tag):
    return _selection_subscriptions[tag].active()


def selection_subscription_events():
    return list(_selection_subscription_events)


def clear_selection_subscription_events():
    _selection_subscription_events.clear()


def subscribe_selection_from_wrong_thread():
    try:
        kua.current_editor.subscribe_selection(lambda _items: None)
    except RuntimeError as error:
        return str(error)
    raise AssertionError("selection subscription registration was accepted off the GUI thread")


def sdk_window_operations():
    client = kua.host.window()
    created = client.create(
        kua.current_editor.window(),
        kua.WindowKind.panel,
        -1,
        "Python-created KUA child",
        23,
    )
    if not client.available() or not created.has_window:
        raise AssertionError("KUA native window creation did not return an opaque child handle")

    shown = int(client.show(created.window, True))
    unchanged = int(client.show(created.window, False))
    changed_text = int(client.set_text(created.window, "Updated Python child"))
    destroyed = int(client.destroy(created.window))
    stale_show = int(client.show(created.window, True))
    return (
        client.available(),
        created.has_window,
        created.window.value(),
        shown,
        unchanged,
        changed_text,
        destroyed,
        stale_show,
    )

"""Pure-Python smoke fixture for the embedded KUA SDK module."""

import ast
import inspect
import pathlib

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

def _normalize_type_text(value):
    """Normalize equivalent C++/pybind and Python annotation spellings."""
    result = value.strip()
    result = result.replace("typing.", "").replace("kua::python_sdk::", "")
    result = result.replace("kua.", "").replace("std::string", "str")
    result = result.replace("std::int32_t", "int").replace("std::uint32_t", "int")
    result = result.replace("std::uint64_t", "int").replace("std::size_t", "int")
    result = "".join(result.split())
    if result.startswith("tuple["):
        result = "Tuple[" + result[len("tuple[") :]
    # pybind11 advertises accepted Python numeric protocols; the generated
    # public stub keeps canonical Python int/float annotations.
    if result == "SupportsInt|SupportsIndex":
        return "int"
    if result == "SupportsFloat|SupportsIndex":
        return "float"
    return result


def _split_top_level(value, separator=","):
    """Split a signature fragment while respecting nested type/default expressions."""
    result = []
    start_index = 0
    stack = []
    quote = None
    escaped = False
    pairs = {")": "(", "]": "[", "}": "{", ">": "<"}
    for index, character in enumerate(value):
        if quote is not None:
            if escaped:
                escaped = False
            elif character == "\\":
                escaped = True
            elif character == quote:
                quote = None
            continue
        if character in ("'", '"'):
            quote = character
        elif character in "([{<":
            stack.append(character)
        elif character in ")]}>":
            if stack and stack[-1] == pairs[character]:
                stack.pop()
        elif character == separator and not stack:
            result.append(value[start_index:index].strip())
            start_index = index + 1
    tail = value[start_index:].strip()
    if tail:
        result.append(tail)
    return result


def _find_top_level_character(value, target):
    """Find a delimiter outside nested types/containers and quoted defaults."""
    stack = []
    quote = None
    escaped = False
    pairs = {")": "(", "]": "[", "}": "{", ">": "<"}
    for index, character in enumerate(value):
        if quote is not None:
            if escaped:
                escaped = False
            elif character == "\\":
                escaped = True
            elif character == quote:
                quote = None
            continue
        if character in ("'", '"'):
            quote = character
        elif character in "([{<":
            stack.append(character)
        elif character in ")]}>":
            if stack and stack[-1] == pairs[character]:
                stack.pop()
        elif character == target and not stack:
            if target == ":" and (
                (index > 0 and value[index - 1] == ":")
                or (index + 1 < len(value) and value[index + 1] == ":")
            ):
                continue
            if target == "=" and (
                (index > 0 and value[index - 1] in "=!<>")
                or (index + 1 < len(value) and value[index + 1] == "=")
            ):
                continue
            return index
    return -1


def _parse_pybind_signature(runtime_callable, owner, name):
    """Read pybind11's runtime signature header from __doc__."""
    runtime_doc = getattr(runtime_callable, "__doc__", "") or ""
    signature_line = next((line.strip() for line in runtime_doc.splitlines() if "(" in line), "")
    if not signature_line:
        raise AssertionError(f"{owner}.{name}: pybind11 emitted no signature header in __doc__")

    # pybind11 may prefix overloads with "1.", "2.", etc.
    if ". " in signature_line and signature_line.split(". ", 1)[0].isdigit():
        signature_line = signature_line.split(". ", 1)[1]

    open_paren = signature_line.find("(")
    if open_paren < 1:
        raise AssertionError(f"{owner}.{name}: malformed pybind11 signature: {signature_line!r}")

    depth = 0
    close_paren = -1
    quote = None
    escaped = False
    for index in range(open_paren, len(signature_line)):
        character = signature_line[index]
        if quote is not None:
            if escaped:
                escaped = False
            elif character == "\\":
                escaped = True
            elif character == quote:
                quote = None
            continue
        if character in ("'", '"'):
            quote = character
        elif character == "(":
            depth += 1
        elif character == ")":
            depth -= 1
            if depth == 0:
                close_paren = index
                break
    if close_paren < 0:
        raise AssertionError(f"{owner}.{name}: unbalanced pybind11 signature: {signature_line!r}")

    emitted_name = signature_line[:open_paren].strip().split(".")[-1]
    if emitted_name != name:
        raise AssertionError(
            f"{owner}.{name}: pybind11 signature names {emitted_name!r}: {signature_line!r}"
        )

    parameters = []
    parameter_text = signature_line[open_paren + 1 : close_paren]
    for item in _split_top_level(parameter_text):
        if item == "/":
            continue
        colon = _find_top_level_character(item, ":")
        equal = _find_top_level_character(item, "=")
        if colon < 0:
            parameter_name = item.split("=", 1)[0].strip()
            annotation = None
        else:
            parameter_name = item[:colon].strip()
            annotation_end = equal if equal >= 0 else len(item)
            annotation = item[colon + 1 : annotation_end].strip()
        has_default = equal >= 0
        parameters.append((parameter_name, annotation, has_default))

    suffix = signature_line[close_paren + 1 :].strip()
    return_type = suffix[2:].strip() if suffix.startswith("->") else None
    return parameters, return_type, signature_line


def _assert_signature_matches(stub_callable, runtime_callable, owner, name):
    args = stub_callable.args
    positional = list(args.posonlyargs) + list(args.args)
    keyword_only = list(args.kwonlyargs)
    expected_args = positional + keyword_only
    if expected_args and expected_args[0].arg in ("self", "cls"):
        expected_args = expected_args[1:]

    positional_default_count = len(args.defaults)
    positional_defaults = (
        {arg.arg for arg in positional[len(positional) - positional_default_count :]}
        if positional_default_count
        else set()
    )
    keyword_defaults = {
        arg.arg for arg, default in zip(keyword_only, args.kw_defaults)
        if default is not None
    }
    expected_defaults = positional_defaults | keyword_defaults

    emitted_parameters, emitted_return, signature_line = _parse_pybind_signature(
        runtime_callable, owner, name
    )
    if emitted_parameters and emitted_parameters[0][0] in ("self", "cls"):
        emitted_parameters = emitted_parameters[1:]

    expected_names = [arg.arg for arg in expected_args]
    emitted_names = [parameter[0] for parameter in emitted_parameters]
    if emitted_names != expected_names:
        raise AssertionError(
            f"{owner}.{name}: signature parameter names differ; "
            f"stub={expected_names}, runtime={emitted_names}, signature={signature_line!r}"
        )

    emitted_defaults = {
        parameter_name for parameter_name, _annotation, has_default in emitted_parameters if has_default
    }
    if emitted_defaults != expected_defaults:
        raise AssertionError(
            f"{owner}.{name}: default-argument set differs; "
            f"stub={sorted(expected_defaults)}, runtime={sorted(emitted_defaults)}, "
            f"signature={signature_line!r}"
        )

    for expected_arg, (_runtime_name, runtime_type, _has_default) in zip(expected_args, emitted_parameters):
        if expected_arg.annotation is None:
            continue
        expected_type = _normalize_type_text(ast.unparse(expected_arg.annotation))
        actual_type = _normalize_type_text(runtime_type or "")
        is_generic_tuple = expected_type.startswith("Tuple[") and actual_type in ("tuple", "Tuple")
        if expected_type != actual_type and not is_generic_tuple:
            raise AssertionError(
                f"{owner}.{name}: parameter type differs for {expected_arg.arg}; "
                f"stub={expected_type!r}, runtime={actual_type!r}, signature={signature_line!r}"
            )

    if stub_callable.returns is not None:
        expected_return = _normalize_type_text(ast.unparse(stub_callable.returns))
        actual_return = _normalize_type_text(emitted_return or "")
        is_generic_tuple = expected_return.startswith("Tuple[") and actual_return in ("tuple", "Tuple")
        if expected_return != actual_return and not is_generic_tuple:
            raise AssertionError(
                f"{owner}.{name}: return type differs; "
                f"stub={expected_return!r}, runtime={actual_return!r}, signature={signature_line!r}"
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
    runtime_classes = {
        name: value for name, value in vars(kua).items()
        if inspect.isclass(value) and value.__module__ == "kua"
    }
    if set(runtime_classes) != set(stub_classes):
        raise AssertionError(
            "public SDK class surface differs; "
            f"stub={sorted(stub_classes)}, runtime={sorted(runtime_classes)}"
        )

    class_count = 0
    method_count = 0
    field_count = 0
    enum_member_count = 0
    for class_name, class_node in stub_classes.items():
        runtime_class = runtime_classes[class_name]
        class_count += 1
        _assert_docstring_matches(
            ast.get_docstring(class_node) or "",
            inspect.getdoc(runtime_class) or "",
            class_name,
            "<class>",
        )

        is_enum = any(ast.unparse(base).startswith("enum.") for base in class_node.bases)
        expected_methods = {
            node.name: node for node in class_node.body
            if isinstance(node, ast.FunctionDef) and not node.name.startswith("_")
        }
        runtime_methods = {
            name: value for name, value in vars(runtime_class).items()
            if not name.startswith("_") and callable(value)
        }
        if set(runtime_methods) != set(expected_methods):
            raise AssertionError(
                f"{class_name}: public methods differ; "
                f"stub={sorted(expected_methods)}, runtime={sorted(runtime_methods)}"
            )

        for method_name, method_node in expected_methods.items():
            runtime_method = runtime_methods[method_name]
            _assert_signature_matches(method_node, runtime_method, class_name, method_name)
            _assert_docstring_matches(
                ast.get_docstring(method_node) or "",
                inspect.getdoc(runtime_method) or "",
                class_name,
                method_name,
            )
            method_count += 1

        # Constructors are public API too. The .pyi includes self, whereas
        # inspect.signature(runtime_class) reports the callable constructor.
        constructor_nodes = [
            node for node in class_node.body
            if isinstance(node, ast.FunctionDef) and node.name == "__init__"
        ]
        if len(constructor_nodes) > 1:
            emitted_parameters, _return_type, signature_line = _parse_pybind_signature(
                runtime_class.__init__, class_name, "__init__"
            )
            emitted_names = [parameter[0] for parameter in emitted_parameters]
            if emitted_names == ["*args", "**kwargs"]:
                if class_name not in (
                    "WindowHandle", "AuiManagerHandle", "MenuBarHandle", "MenuHandle"
                ) or len(constructor_nodes) != 2:
                    raise AssertionError(
                        f"{class_name}: unexpected generic overloaded constructor signature {signature_line!r}"
                    )
                # pybind11 uses a generic wrapper when multiple __init__ overloads
                # are registered. The smoke fixture exercises each generated
                # empty/copy overload and rejects any private numeric-token constructor.
            else:
                for constructor_node in constructor_nodes:
                    _assert_signature_matches(
                        constructor_node, runtime_class.__init__, class_name, "__init__"
                    )
        elif constructor_nodes:
            _assert_signature_matches(
                constructor_nodes[0], runtime_class.__init__, class_name, "__init__"
            )

        for attribute in class_node.body:
            if isinstance(attribute, ast.AnnAssign) and isinstance(attribute.target, ast.Name):
                if not hasattr(runtime_class, attribute.target.id):
                    raise AssertionError(f"{class_name}.{attribute.target.id}: field missing at runtime")
                field_count += 1
            elif is_enum and isinstance(attribute, ast.Assign):
                for target in attribute.targets:
                    if isinstance(target, ast.Name):
                        if not hasattr(runtime_class, target.id):
                            raise AssertionError(f"{class_name}.{target.id}: enum member missing at runtime")
                        enum_member_count += 1

    module_attributes = [
        node for node in stub.body
        if isinstance(node, ast.AnnAssign) and isinstance(node.target, ast.Name)
    ]
    for attribute in module_attributes:
        if not hasattr(kua, attribute.target.id):
            raise AssertionError(f"kua.{attribute.target.id}: generated module attribute missing at runtime")

    return (class_count, method_count, field_count, enum_member_count, len(module_attributes))


def sdk_documentation():
    return (
        kua.EditorClient.document_is_modified.__doc__,
        kua.EditorClient.document_path.__doc__,
    )

def sdk_aui_operations():
    global _aui_manager_snapshot
    client = kua.host.aui()
    empty_manager = kua.AuiManagerHandle()
    empty_count = client.pane_count(empty_manager)
    if empty_manager.value() != 0 or empty_manager.is_nonzero() or empty_count.has_value:
        raise AssertionError("an empty AUI manager handle must remain invalid")

    manager_result = client.manager_for(kua.current_editor.window())
    if not client.available() or not manager_result.has_manager:
        raise AssertionError("native AUI manager lookup failed for the current editor")
    _aui_manager_snapshot = manager_result.manager

    copied_manager = kua.AuiManagerHandle(manager_result.manager)
    try:
        kua.AuiManagerHandle(9101)
        numeric_manager_constructor_rejected = False
    except TypeError:
        numeric_manager_constructor_rejected = True

    count = client.pane_count(manager_result.manager)
    first = client.pane_window(manager_result.manager, 0)
    second = client.pane_window(manager_result.manager, 1)
    missing = client.pane_window(manager_result.manager, 99)
    return (
        client.available(),
        manager_result.has_manager,
        manager_result.manager.value(),
        count.has_value,
        count.count,
        first.has_window,
        first.window.value(),
        second.has_window,
        second.window.value(),
        missing.has_window,
        not empty_count.has_value
        and copied_manager.value() == manager_result.manager.value()
        and numeric_manager_constructor_rejected,
    )


_aui_manager_snapshot = None


def sdk_aui_thread_guard():
    client = kua.host.aui()
    return (
        client.available()
        and _aui_manager_snapshot is not None
        and not client.pane_count(_aui_manager_snapshot).has_value
    )


def sdk_menu_operations():
    global _menu_bar_snapshot, _menu_snapshot
    client = kua.host.menus()
    empty_bar = kua.MenuBarHandle()
    empty_menu = kua.MenuHandle()
    if (
        empty_bar.value() != 0
        or empty_bar.is_nonzero()
        or empty_menu.value() != 0
        or empty_menu.is_nonzero()
        or client.menu_bar_count(empty_bar).has_value
        or client.item_count(empty_menu).has_value
    ):
        raise AssertionError("empty menu handles must remain invalid zero-valued sentinels")

    bar_result = client.menu_bar_for(kua.current_editor.window())
    if not client.available() or not bar_result.has_menu_bar:
        raise AssertionError("native menu-bar lookup failed for the current editor")
    _menu_bar_snapshot = bar_result.menu_bar

    copied_bar = kua.MenuBarHandle(bar_result.menu_bar)
    try:
        kua.MenuBarHandle(8101)
        numeric_bar_constructor_rejected = False
    except TypeError:
        numeric_bar_constructor_rejected = True

    bar_count = client.menu_bar_count(bar_result.menu_bar)
    if not bar_count.has_value:
        raise AssertionError("native menu-bar count query failed")

    if kua.current_editor.kind() == kua.EditorKind.pcb:
        if bar_count.count != 0:
            raise AssertionError("PCB fixture should expose a valid empty menu bar")
        missing_menu = client.menu_at(bar_result.menu_bar, 0)
        missing_title = client.menu_bar_title(bar_result.menu_bar, 0)
        if missing_menu.has_menu or missing_title.has_text:
            raise AssertionError("empty menu bar unexpectedly returned a menu or title")
        _menu_snapshot = None
        return (
            copied_bar.value() == bar_result.menu_bar.value()
            and numeric_bar_constructor_rejected
            and client.menu_bar_count(bar_result.menu_bar).has_value
        )

    if bar_count.count != 2:
        raise AssertionError("schematic fixture should expose File and Edit menus")
    file_menu = client.menu_at(bar_result.menu_bar, 0)
    edit_menu = client.menu_at(bar_result.menu_bar, 1)
    missing_menu = client.menu_at(bar_result.menu_bar, 99)
    file_title = client.menu_bar_title(bar_result.menu_bar, 0)
    edit_title = client.menu_bar_title(bar_result.menu_bar, 1)
    if (
        not file_menu.has_menu
        or not edit_menu.has_menu
        or missing_menu.has_menu
        or not file_title.has_text
        or file_title.text != "File"
        or not edit_title.has_text
        or edit_title.text != "Edit"
    ):
        raise AssertionError("menu-bar attached-menu or copied-title queries returned invalid data")

    copied_menu = kua.MenuHandle(file_menu.menu)
    try:
        kua.MenuHandle(8110)
        numeric_menu_constructor_rejected = False
    except TypeError:
        numeric_menu_constructor_rejected = True
    _menu_snapshot = file_menu.menu

    file_count = client.item_count(file_menu.menu)
    edit_count = client.item_count(edit_menu.menu)
    open_label = client.item_label(file_menu.menu, 42)
    save_label = client.item_label(file_menu.menu, 43)
    missing_label = client.item_label(file_menu.menu, 99)
    open_enabled = client.item_enabled(file_menu.menu, 42)
    save_enabled = client.item_enabled(file_menu.menu, 43)
    open_checked = client.item_checked(file_menu.menu, 42)
    save_checked = client.item_checked(file_menu.menu, 43)
    missing_enabled = client.item_enabled(file_menu.menu, 99)
    if (
        not file_count.has_value
        or file_count.count != 3
        or not edit_count.has_value
        or edit_count.count != 0
        or not open_label.has_text
        or open_label.text != "Open"
        or not save_label.has_text
        or save_label.text != "Save"
        or missing_label.has_text
        or not open_enabled.has_value
        or not open_enabled.value
        or not save_enabled.has_value
        or save_enabled.value
        or not open_checked.has_value
        or open_checked.value
        or not save_checked.has_value
        or not save_checked.value
        or missing_enabled.has_value
    ):
        raise AssertionError("read-only menu item count, label or enabled/checked snapshot was invalid")

    return (
        copied_bar.value() == bar_result.menu_bar.value()
        and copied_menu.value() == file_menu.menu.value()
        and numeric_bar_constructor_rejected
        and numeric_menu_constructor_rejected
    )


_menu_bar_snapshot = None
_menu_snapshot = None


def sdk_menu_thread_guard():
    client = kua.host.menus()
    return (
        client.available()
        and _menu_bar_snapshot is not None
        and not client.menu_bar_count(_menu_bar_snapshot).has_value
        and (
            _menu_snapshot is None
            or not client.item_count(_menu_snapshot).has_value
        )
    )


def sdk_notebook_operations():
    windows = kua.host.window()
    notebooks = kua.host.notebooks()
    created = windows.create(
        kua.current_editor.window(),
        kua.WindowKind.notebook,
        -1,
        "Python notebook",
        0,
    )
    if not notebooks.available() or not created.has_window:
        raise AssertionError("native notebook creation or notebook API availability failed")

    first_page = windows.create(created.window, kua.WindowKind.panel, -1, "First page", 0)
    second_page = windows.create(created.window, kua.WindowKind.panel, -1, "Second page", 0)
    if not first_page.has_window or not second_page.has_window:
        raise AssertionError("notebook page windows must be created as direct children")

    empty_count = notebooks.page_count(created.window)
    added = int(notebooks.add_page(created.window, first_page.window, "Primary Ω", True))
    inserted = int(notebooks.insert_page(created.window, 0, second_page.window, "Secondary", False))
    count = notebooks.page_count(created.window)
    selected_after_insert = notebooks.selection(created.window)
    selected = int(notebooks.set_selection(created.window, 0))
    selection_after_set = notebooks.selection(created.window)

    page_one = notebooks.page(created.window, 1)
    page_zero_text = notebooks.page_text(created.window, 0)
    page_one_text = notebooks.page_text(created.window, 1)
    renamed = int(notebooks.set_page_text(created.window, 1, "Renamed Ω"))
    renamed_text = notebooks.page_text(created.window, 1)

    detached = int(notebooks.remove_page(created.window, 0))
    count_after_detach = notebooks.page_count(created.window)
    remaining_page = notebooks.page(created.window, 0)
    detached_page_still_live = int(windows.show(second_page.window, True))

    deleted = int(notebooks.delete_page(created.window, 0))
    deleted_page_stale = int(windows.show(first_page.window, True))
    count_after_delete = notebooks.page_count(created.window)
    selection_after_delete = notebooks.selection(created.window)
    missing_page = notebooks.page(created.window, 0)

    if (
        not empty_count.has_value or empty_count.count != 0
        or added != 1 or inserted != 1
        or not count.has_value or count.count != 2
        or selected_after_insert != 1
        or selected != 1 or selection_after_set != 0
        or not page_one.has_page or page_one.page.value() != first_page.window.value()
        or not page_zero_text.has_text or page_zero_text.text != "Secondary"
        or not page_one_text.has_text or page_one_text.text != "Primary Ω"
        or renamed != 1 or not renamed_text.has_text or renamed_text.text != "Renamed Ω"
        or detached != 1 or not count_after_detach.has_value or count_after_detach.count != 1
        or not remaining_page.has_page or remaining_page.page.value() != first_page.window.value()
        or detached_page_still_live != 1
        or deleted != 1 or deleted_page_stale != -1
        or not count_after_delete.has_value or count_after_delete.count != 0
        or selection_after_delete != -1 or missing_page.has_page
    ):
        raise AssertionError("notebook page lifecycle, selection, count or copied label semantics differ")

    return True


def sdk_property_operations():
    client = kua.host.properties()
    frame = kua.current_editor.window()

    if not client.available():
        raise AssertionError("native Properties capability is unavailable")

    panel = client.panel_for(frame)
    if not panel.is_nonzero():
        raise AssertionError("Properties panel lookup failed for the current editor")
    empty_panel = client.panel_for(kua.WindowHandle())
    if empty_panel.is_nonzero():
        raise AssertionError("invalid editor frame unexpectedly resolved a Properties panel")

    resolved = client.grid_for(panel)
    invalid_grid = client.grid_for(kua.WindowHandle())
    if not resolved.has_grid or not resolved.grid.is_nonzero() or invalid_grid.has_grid:
        raise AssertionError("PropertyGrid lookup did not preserve valid versus empty handles")

    grid = resolved.grid
    copied_grid = kua.PropertyGridHandle(grid)
    try:
        kua.PropertyGridHandle(grid.value())
        numeric_grid_constructor_rejected = False
    except TypeError:
        numeric_grid_constructor_rejected = True
    if copied_grid.value() != grid.value() or not numeric_grid_constructor_rejected:
        raise AssertionError("PropertyGridHandle copy or opaque-token constructor policy changed")

    applied = kua.PropertyOperationResult.applied
    not_applied = kua.PropertyOperationResult.not_applied
    error = kua.PropertyOperationResult.error

    if client.append_string(grid, "Status", "status", "initial") != applied:
        raise AssertionError("append_string did not preserve native success")
    editor_label = "action" if kua.current_editor.kind() == kua.EditorKind.schematic else "board"
    updated_text = f"{editor_label}-updated"
    if client.set_string(grid, "status", updated_text) != applied:
        raise AssertionError("set_string did not preserve native success")
    string_value = client.get_string(grid, "status")
    if string_value.status != applied or string_value.text != updated_text:
        raise AssertionError("get_string did not return an owned UTF-8 copy")

    if client.append_bool(grid, "Enabled", "enabled", True) != applied:
        raise AssertionError("append_bool did not preserve native success")
    if client.set_bool(grid, "enabled", False) != applied:
        raise AssertionError("set_bool did not preserve the Boolean update")
    bool_value = client.get_bool(grid, "enabled")
    if bool_value.status != applied or bool_value.value:
        raise AssertionError("get_bool did not preserve the current false value")
    if client.set_bool(grid, "count", True) != not_applied:
        raise AssertionError("set_bool did not preserve native type mismatch")
    if client.get_bool(grid, "count").status != not_applied:
        raise AssertionError("get_bool did not distinguish type mismatch from error")

    wide_integer = 0x1020304050607080
    if client.append_int(grid, "Count", "count", wide_integer) != applied:
        raise AssertionError("append_int did not preserve the signed 64-bit value")
    updated_integer = 0x112233445566778
    if client.set_int(grid, "count", updated_integer) != applied:
        raise AssertionError("set_int did not preserve the signed 64-bit update")
    int_value = client.get_int(grid, "count")
    if int_value.status != applied or int_value.value != updated_integer:
        raise AssertionError("get_int did not return the copied signed 64-bit value")
    if client.set_int(grid, "enabled", 7) != not_applied:
        raise AssertionError("set_int did not preserve native type mismatch")
    if client.get_int(grid, "enabled").status != not_applied:
        raise AssertionError("get_int did not distinguish type mismatch from error")

    if client.append_float(grid, "Rate", "rate", 1.25) != applied:
        raise AssertionError("append_float did not preserve native success")
    if client.set_float(grid, "rate", 3.5) != applied:
        raise AssertionError("set_float did not preserve the floating-point update")
    float_value = client.get_float(grid, "rate")
    if float_value.status != applied or abs(float_value.value - 3.5) > 1e-12:
        raise AssertionError("get_float did not return the copied floating-point value")
    if client.set_float(grid, "enabled", 2.0) != not_applied:
        raise AssertionError("set_float did not preserve native type mismatch")
    if client.get_float(grid, "enabled").status != not_applied:
        raise AssertionError("get_float did not distinguish type mismatch from error")

    index_zero = client.property_index(grid, "status")
    missing_index = client.property_index(grid, "missing")
    if not index_zero.has_value or index_zero.index != 0 or missing_index.has_value:
        raise AssertionError("property_index did not preserve valid zero and missing-property results")

    if client.remove(grid, "status") != applied or client.remove(grid, "missing") != not_applied:
        raise AssertionError("remove did not preserve deleted versus absent property results")
    if client.append_string(invalid_grid.grid, "Invalid", "invalid", "value") != error:
        raise AssertionError("an empty PropertyGrid handle was accepted")

    if client.set_label(grid, "status", "Status label") != applied:
        raise AssertionError("set_label did not preserve native success")
    label = client.get_label(grid, "status")
    if label.status != applied or label.text != "Status label":
        raise AssertionError("get_label did not return an owned label copy")
    if client.set_help(grid, "status", "Help text") != applied:
        raise AssertionError("set_help did not preserve native success")
    help_text = client.get_help(grid, "status")
    if help_text.status != applied or help_text.text != "Help text":
        raise AssertionError("get_help did not return an owned help-text copy")

    if client.set_attribute_string(grid, "status", "unit", "mm") != applied:
        raise AssertionError("set_attribute_string did not preserve native success")
    string_attribute = client.get_attribute_string(grid, "status", "unit")
    if string_attribute.status != applied or string_attribute.text != "mm":
        raise AssertionError("get_attribute_string did not return an owned value")
    if client.set_attribute_bool(grid, "status", "visible", True) != applied:
        raise AssertionError("set_attribute_bool did not preserve native success")
    bool_attribute = client.get_attribute_bool(grid, "status", "visible")
    if bool_attribute.status != applied or not bool_attribute.value:
        raise AssertionError("get_attribute_bool did not return the copied value")
    if client.set_attribute_int(grid, "status", "precision", wide_integer) != applied:
        raise AssertionError("set_attribute_int did not preserve the signed 64-bit value")
    int_attribute = client.get_attribute_int(grid, "status", "precision")
    if int_attribute.status != applied or int_attribute.value != wide_integer:
        raise AssertionError("get_attribute_int did not preserve the signed 64-bit value")
    if client.set_attribute_float(grid, "status", "scale", 6.25) != applied:
        raise AssertionError("set_attribute_float did not preserve native success")
    float_attribute = client.get_attribute_float(grid, "status", "scale")
    if float_attribute.status != applied or abs(float_attribute.value - 6.25) > 1e-12:
        raise AssertionError("get_attribute_float did not return the copied value")
    if client.clear_attribute(grid, "status", "unit") != applied:
        raise AssertionError("clear_attribute did not preserve native success")
    return True


def sdk_property_thread_guard():
    client = kua.host.properties()
    frame = kua.current_editor.window()
    panel = client.panel_for(frame)
    grid = client.grid_for(frame)
    return client.available() and not panel.is_nonzero() and not grid.has_grid


def sdk_window_children():
    client = kua.host.window()
    snapshot = client.children(kua.current_editor.window())
    copied_snapshot = kua.WindowChildrenResult(snapshot)
    invalid = client.children(kua.WindowHandle())
    if (
        copied_snapshot.has_snapshot != snapshot.has_snapshot
        or [child.value() for child in copied_snapshot.children]
        != [child.value() for child in snapshot.children]
    ):
        raise AssertionError("copying WindowChildrenResult must preserve its snapshot values")
    return (
        client.available(),
        snapshot.has_snapshot,
        [child.value() for child in snapshot.children],
        invalid.has_snapshot,
        len(invalid.children),
    )


def sdk_sizer_operations():
    windows = kua.host.window()
    sizers = kua.host.sizers()
    panel = windows.create(
        kua.current_editor.window(),
        kua.WindowKind.panel,
        -1,
        "Sizer panel",
        0,
    )
    if not panel.has_window:
        raise AssertionError("KUA native panel creation failed for sizer fixture")

    label = windows.create(
        panel.window,
        kua.WindowKind.static_text,
        -1,
        "Sizer-managed label",
        0,
    )
    if not label.has_window:
        raise AssertionError("KUA native child creation failed for sizer fixture")

    box = sizers.create_box(kua.SizerOrientation.vertical)
    grid = sizers.create_flex_grid(0, 1, 12, 4)
    if not sizers.available() or not box.is_nonzero() or not grid.is_nonzero():
        raise AssertionError("native KUA sizer creation did not return opaque handles")

    copied_grid = kua.SizerHandle(grid)
    if copied_grid.value() != grid.value():
        raise AssertionError("copying a SizerHandle must preserve its opaque token")

    flags = 0x2000  # wxEXPAND from the wxWidgets runtime bundled with KiCad.
    added_window = int(sizers.add_window(grid, label.window, 1, flags, 5))
    added_sizer = int(sizers.add_sizer(grid, box, 0, flags, 0))
    attached = int(sizers.set_root_sizer(panel.window, grid))
    layout = int(windows.layout(panel.window))
    return (
        sizers.available(),
        panel.has_window,
        label.has_window,
        box.value(),
        grid.value(),
        copied_grid.value() == grid.value(),
        added_window,
        added_sizer,
        attached,
        layout,
    )


def sdk_window_operations():
    client = kua.host.window()
    empty_handle = kua.WindowHandle()
    rejected_empty_parent = client.create(
        empty_handle,
        kua.WindowKind.panel,
        -1,
        "must not create",
        23,
    )
    if empty_handle.value() != 0 or empty_handle.is_nonzero() or rejected_empty_parent.has_window:
        raise AssertionError("an empty WindowHandle must remain zero and cannot create native controls")

    default_result = kua.WindowCreateResult()
    if default_result.has_window or default_result.window.value() != 0:
        raise AssertionError("a default WindowCreateResult must contain an empty handle")

    created = client.create(
        kua.current_editor.window(),
        kua.WindowKind.panel,
        -1,
        "Python-created KUA child",
        23,
    )
    if not client.available() or not created.has_window:
        raise AssertionError("KUA native window creation did not return an opaque child handle")

    copied_window = kua.WindowHandle(created.window)
    copied_result = kua.WindowCreateResult(True, copied_window)
    if copied_window.value() != created.window.value() or not copied_result.has_window:
        raise AssertionError("WindowHandle copy and WindowCreateResult value constructors must preserve the token")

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
        empty_handle.value() == 0
        and not empty_handle.is_nonzero()
        and not rejected_empty_parent.has_window
        and not default_result.has_window
        and default_result.window.value() == 0
        and copied_window.value() == created.window.value()
        and copied_result.has_window
        and copied_result.window.value() == created.window.value(),
    )

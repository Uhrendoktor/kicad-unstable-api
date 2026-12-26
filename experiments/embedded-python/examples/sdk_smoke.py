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
    actual = ast.parse(f"def {line}: pass").body[0]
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
        constructor_node = next(
            (
                node for node in class_node.body
                if isinstance(node, ast.FunctionDef) and node.name == "__init__"
            ),
            None,
        )
        if constructor_node is not None:
            _assert_signature_matches(constructor_node, runtime_class.__init__, class_name, "__init__")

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

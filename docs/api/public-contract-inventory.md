# Public API documentation contract audit

The C API reference is a consumer-facing view of the declarations in
`include/kicad_unstable_api/extension_api.h`. Its function index must cover the
same capability-table operations, and each public operation must keep complete
Doxygen metadata beside its declaration.

Run the validator from the repository root:

```sh
python tools/validate_public_api_docs.py
python -m unittest discover -s tests -p 'test_public_api_contract_docs.py' -v
python -m unittest discover -s tests -p 'test_cpp_typed_handles_documentation.py' -v
```

The validator parses the public C header with a C grammar and walks the eight
capability-table declarations. It checks each operation's Doxygen brief,
parameter names and order, return description, and example/see paths. It then
compares the extracted operation set with the reference's function index and
checks the published operation count.

The same structured parse now also inventories the fixed-layout public C
declarations: all 17 structs and their 104 data fields; 17 named enums and two
anonymous enums (AUI flags and the KUA status constants), with 115 enumerators;
all seven public callback typedefs, the four lifecycle callback fields in
`KUA_ExtensionApi`, and the documented fixed-width `KUA_Status` typedef.
Doxygen brief/parameter/return/example contracts are checked for callable
typedefs and lifecycle fields, while each type, field and enumerator must have
a non-empty brief. The plugin registration macros and ABI version macro are
checked for their parameter and brief contracts as well. The conditional
export-visibility macro `KUA_EXTENSION_EXPORT` is counted once while both
Windows (`__declspec(dllexport)`) and non-Windows
`__attribute__((visibility("default")))` definitions are checked against the
shared Doxygen brief before the conditional group. This supplements the
188-operation index audit; it does not claim that declarations are implemented
or validated by live-editor tests.

The C++ borrowed-window SDK has a separate structured inventory check in
`tools/validate_cpp_sdk_docs.py`, exercised by
`tests/test_cpp_sdk_documentation.py`. It inventories the public
`borrowed_wx_window` class and all five public callables, checks exact return
and parameter types/names, cv/noexcept/explicit qualifiers, immediately
preceding Doxygen briefs, complete parameter/return tags, and canonical example
paths. The tests also prove that a new public callable or a signature/documentation
regression fails the audit. This narrow C++ inventory does not establish semantic
depth for every contract or validate live-editor behavior.

The public C++ opaque-handle facade in `include/kicad_unstable_api/typed_handles.hpp`
has a separate declaration inventory in `tools/validate_cpp_typed_handles_docs.py`,
exercised by `tests/test_cpp_typed_handles_documentation.py`. It checks the
`opaque_handle<Tag>` class, all handle aliases and private-domain tag declarations,
the invalid-value constant, public constructor/accessor/comparison signatures,
their immediately preceding Doxygen parameter/return contracts, and references to
the canonical contract document and test. This is a declaration/documentation
audit only: it does not validate host token liveness, native resource ownership,
or live-editor invalidation behavior.

This is a structured declaration/documentation audit, not a test of private
implementation fragments or source formatting. Native behavior remains the
responsibility of the compiled CTest and exact-source live-editor checks.

When intentionally adding or removing a capability-table operation, update the
ABI/reference deliberately, adjust the expected count in the validator, provide
complete Doxygen tags and a buildable example link, and add the appropriate
compiled or live-editor test. Do not treat this inventory as proof that a
declared operation works against a particular KiCad build.

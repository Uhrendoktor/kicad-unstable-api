# Public API documentation contract audit

The C API reference is a consumer-facing view of the declarations in
`include/kicad_unstable_api/extension_api.h`. Its function index must cover the
same capability-table operations, and each public operation must keep complete
Doxygen metadata beside its declaration.

Run the validator from the repository root:

```sh
python tools/validate_public_api_docs.py
python tools/validate_cpp_sdk_docs.py
python -m unittest discover -s tests -p 'test_*docs.py' -v
```

The validator parses the public C header with a C grammar and walks the eight
capability-table declarations. It checks each operation's Doxygen brief,
parameter names and order, return description, and example/see paths. It then
compares the extracted operation set with the reference's function index and
checks the published operation count.

The same structured parse now also inventories the fixed-layout public C
declarations: all 16 structs and their 94 data fields; 16 named enums, the
anonymous AUI flag enum and all 98 enumerators; all seven public callback
typedefs; and the four lifecycle callback fields in `KUA_ExtensionApi`.
Doxygen brief/parameter/return/example contracts are checked for callable
typedefs and lifecycle fields, while each type, field and enumerator must have
a non-empty brief. The plugin registration macros and ABI version macro are
checked for their parameter and brief contracts as well. This supplements the
188-operation index audit; it does not claim that declarations are implemented
or validated by live-editor tests.

The public C++ SDK surface in `include/kicad_unstable_api/kua.hpp` is checked
separately against the reviewed `cpp-sdk-contract-manifest.json`. The manifest
covers one public class, four public members and one free function. The validator
requires each signature exactly once, a non-empty Doxygen brief, exact `@param`
name/order and non-empty descriptions, a non-empty `@return` for return-bearing
declarations, and the canonical C++ example path. It also checks the public
member/free-function counts so an unmanifested declaration cannot be added
silently. This validates inventory and tag presence, not the semantic depth of
every prose contract or native runtime behavior.

This is a structured declaration/documentation audit, not a test of private
implementation fragments or source formatting. Native behavior remains the
responsibility of the compiled CTest and exact-source live-editor checks.

When intentionally adding or removing a capability-table operation, update the
ABI/reference deliberately, adjust the expected count in the validator, provide
complete Doxygen tags and a buildable example link, and add the appropriate
compiled or live-editor test. Do not treat this inventory as proof that a
declared operation works against a particular KiCad build.

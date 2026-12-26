# Public API documentation contract audit

The C API reference is a consumer-facing view of the declarations in
`include/kicad_unstable_api/extension_api.h`. Its function index must cover the
same capability-table operations, and each public operation must keep complete
Doxygen metadata beside its declaration.

Run the validator from the repository root:

```sh
python tools/validate_public_api_docs.py
python -m unittest discover -s tests -p 'test_public_api_contract_docs.py' -v
```

The validator parses the public C header with a C grammar and walks the eight
capability-table declarations. It checks each operation's Doxygen brief,
parameter names and order, return description, and example/see paths. It then
compares the extracted operation set with the reference's function index and
checks the published operation count.

This is a structured declaration/documentation audit, not a test of private
implementation fragments or source formatting. Native behavior remains the
responsibility of the compiled CTest and exact-source live-editor checks.

When intentionally adding or removing a capability-table operation, update the
ABI/reference deliberately, adjust the expected count in the validator, provide
complete Doxygen tags and a buildable example link, and add the appropriate
compiled or live-editor test. Do not treat this inventory as proof that a
declared operation works against a particular KiCad build.

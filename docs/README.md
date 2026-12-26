# Documentation

This directory contains the project documentation and API reference.

Run the repository checks from its root:

~~~sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
python -m unittest discover -s tests -p "test_*.py" -v
~~~

The Python unit suite focuses on behavioral, integration, fixture-integrity, and
tooling tests. It deliberately does not parse implementation or public-header
source text to assert code fragments or documentation layout. Native API and
lifecycle behavior is validated by compiled C/C++ tests and CTest targets,
including **tests/native/test_c11_sample_lifecycle.cpp**.

Validation evidence has distinct levels. Do not treat them as interchangeable:

1. **Portable adapter/ABI checks** exercise the C ABI, KIFACE forwarding,
   module-loader logic and installer behavior on the configured CI platforms.
2. **Exact-source production checks** compile the complete proxy against a
   pinned KiCad build and run the native Eeschema/PCB smoke tests on that
   production runtime.
3. **Platform production checks** must validate the complete native proxy,
   module loading and platform-specific runtime/signing behavior on each
   supported platform.

# Platform loader — maintainer record

This path is retained for issue-link compatibility. The authoritative loader,
build and rollback material is maintained in the [platform validation proposal](native-ui-platform-audits.md#native-windows-and-macos-production-proxy-validation),
the [native validation history](native-validation-history.md), and the
[native-loader workflow](../.github/workflows/native-loader.yml).

The KIFACE proxy must be built against the exact KiCad source/build and
wxWidgets runtime used by the target installation. Validate only in disposable
install/build trees and preserve reversible backups. Portable adapter tests do
not substitute for exact-source production builds, module loading, or live
Eeschema/PCB Editor smoke tests.

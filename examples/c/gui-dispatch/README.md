@page example_c_gui_dispatch GUI-thread dispatch (C11)

# GUI-thread dispatch (C11)

This small C11 extension demonstrates the `KUA_DispatchApi.post_to_gui`
contract. When an editor lifecycle callback runs, the sample queues a second
callback for the KiCad GUI event loop. The KiCad log first records
`callback-queued`, then records `callback-ran` when the deferred callback is
delivered.

A return value of `1` means the request was queued; it does not mean the
callback has already run. A return value of `0` means the host rejected the
request (for example, because dispatch is disabled during shutdown).

The callback receives a static `user_data` structure owned by the extension.
It remains valid for the loaded module's lifetime, so the sample does not
allocate memory or retain a stack pointer for later delivery. Only one request
is outstanding at a time; the state is not overwritten while the callback is
pending.

The API may be called from another thread, but this minimal example queues
from `on_editor_window_created` to show deferred execution without introducing
a platform-specific worker-thread implementation. The queued callback itself
always runs on the editor GUI thread.

Queued callbacks have no cancellation token. If editor shutdown begins before
delivery, the host may suppress the callback. Keep `user_data` alive until it
runs or the extension/host shutdown path has made further delivery impossible.
The sample's static state is intentionally not freed from the shutdown
callback.

The sample logs only copied editor identifiers; it does not use a window
handle after the callback, modify document data, or invoke editor UI operations.

## Build

From the repository root:

```sh
cmake -S examples/c/gui-dispatch -B build/gui-dispatch -DCMAKE_BUILD_TYPE=Release
cmake --build build/gui-dispatch --config Release --parallel
```

Install the generated module and manifest through the normal KUA plugin flow
in a disposable KiCad installation, then inspect the KiCad log for
`gui-dispatch:` records.

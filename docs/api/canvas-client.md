# C++ canvas candidate client

`canvas_client.hpp` is a narrow, header-only C++ facade over the existing
`KUA_GraphicsApi::ui_canvas_query_unique_item_candidate` operation. It adds
a typed editor-frame handle and a result enum; it does not add a C ABI member,
own native objects, or provide a second graphics API.

## Contract

Construct the client from the process-lifetime `KUA_HostApi` supplied to the
extension initializer. The client is available only when the descriptor uses
ABI v1 and the host supplies the geometric candidate-query function. The
descriptor and its graphics table must remain valid while the client is used.

Call `query_unique_item_candidate` synchronously on the owning editor's GUI
thread. Pass the live primary Eeschema or PCB Editor frame as a
`kua::editor_frame_handle`, finite world-space IU coordinates, and a
non-negative IU tolerance. The host still validates frame liveness, editor
ownership, input ranges, buffer capacities and overlapping output ranges.

The return enum preserves the C ABI result domain:

| Result | Meaning | Output writes |
|---|---|---|
| `no_match` | No native model geometry matched. | Only `candidate_count`, set to zero. |
| `unique` | Exactly one geometric candidate matched. | Identity strings, layer, bounds and count. |
| `ambiguous` | More than one distinct geometry matched. | Only `candidate_count`, set to the ambiguous count. |
| `error` | Invalid arguments/handle/thread, unavailable native view, short buffer, or other rejected query. | None. |

All string buffers and scalar outputs remain caller-owned. The client forwards
their pointers and capacities without clearing or initializing them, so the
host's documented no-write behavior remains observable. Re-query after editor
or document changes; the copied values are snapshots, not persistent item
handles.

This is a geometry-candidate query, **not** a pixel-visible or topmost GAL
hit-test. It does not expose per-item hidden state or draw-priority ordering
and must not be used as authoritative hover identity or selection/action
dispatch.

## Example

```cpp
#include <kicad_unstable_api/canvas_client.hpp>

kua::canvas_client canvas(host);
char uuid[64]{}, item_class[128]{}, document[64]{}, sheet[512]{};
int32_t layer = 0, has_bounds = 0;
double left = 0.0, top = 0.0, right = 0.0, bottom = 0.0;
uint32_t count = 0;

const auto result = canvas.query_unique_item_candidate(
    kua::editor_frame_handle(context->editor_window), world_x, world_y, 2,
    uuid, sizeof(uuid), item_class, sizeof(item_class), document, sizeof(document),
    sheet, sizeof(sheet), &layer, &has_bounds, &left, &top, &right, &bottom, &count);
if (result == kua::canvas_candidate_result::unique)
    report_candidate(uuid, item_class, document, sheet, layer);
```

A fake-table contract test is provided in
[`test_kua_canvas_client.cpp`](../../tests/native/test_kua_canvas_client.cpp).
The existing exact-source paired-editor smoke also cross-checks this C++
client against native `VIEW::Query()` and `EDA_ITEM::HitTest()` results in
Eeschema and PCB Editor.

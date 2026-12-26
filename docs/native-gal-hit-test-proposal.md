# Native GAL item hit-test and hover contract

**Status:** pinned-source audit and integration proposal; no KUA item hit-test or hover-state API is implemented by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** #31, section 3 — native GAL item hit-testing and hover state.

## Decision

KiCad already has the two core pieces for model-item picking:

1. `KIGFX::VIEW::Query(BOX2I, vector<LAYER_ITEM_PAIR>&)` supplies spatial candidates from the visible, non-display-only GAL layers.
2. `EDA_ITEM::HitTest(VECTOR2I, accuracy)` supplies the model object's native point-hit test, rather than approximating the object's shape with its bounding box.

Those functions make a native hit-test feasible, but a direct KUA implementation using only the currently exposed `VIEW` accessors cannot yet promise correct visual hit-testing. The pinned implementation has two important gaps for a public hit-test contract:

- `VIEW::Hide()` sets a per-item `HIDDEN` flag. The vector `VIEW::Query()` skips hidden layers, but does not explicitly reject per-item `HIDDEN` state. `VIEW::IsVisible()` checks the separate `VISIBLE` bit and therefore is not a sufficient filter for an item hidden with `VIEW::Hide()`. The `VIEW_ITEM_DATA` definition that holds these flags is private to `common/view/view.cpp`; a consumer sees only an incomplete pointer from `VIEW_ITEM::viewPrivData()`.
- The vector query documents top-to-bottom render order and walks layers in reverse render order, but its per-layer R-tree visitor order is not explicitly sorted by an item's draw priority. Overlapping items on the same layer can therefore require a KiCad-owned ordering helper before KUA can promise that the returned item is always the exact pixel-visible topmost object.

The safe next step is a small KiCad-owned GAL hit-test helper (or equivalent exported view operation) that applies item visibility and actual draw ordering, then returns borrowed candidates only for the duration of a GUI-thread call. KUA can wrap its result as copied UUID/class/document/sheet/layer/bounds values over the existing append-only C ABI. KUA must not return an `EDA_ITEM*`, `VIEW_ITEM*`, `VIEW*` or GAL pointer to an extension.

This is a bounded implementation prerequisite, not a claim that hit-testing or hover state is already available.

## 1. Pinned KiCad source audit

### Spatial candidate query

[`include/view/view.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view.h) declares two `VIEW::Query` overloads:

- The vector overload returns `VIEW::LAYER_ITEM_PAIR` entries containing a borrowed `VIEW_ITEM*` and its GAL layer.
- The callback overload visits items, but does not provide the layer with each callback and walks the ordered layers in the opposite direction to the vector overload. It is not the appropriate overload for a top-to-bottom pick result.

The vector overload's documentation says results are sorted according to rendering order, with objects on top returned first. In the pinned implementation, [`common/view/view.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/view/view.cpp#L743-L770) iterates `m_orderedLayers.rbegin()`, skips layers marked display-only or invisible, and asks each layer's R-tree for objects intersecting the requested `BOX2I`. This is an efficient broad phase: the caller should query a small box around the pointer, not scan the full view.

The query can return the same `VIEW_ITEM*` more than once when an item is rendered on multiple layers. A hit-test wrapper must deduplicate candidates by native pointer during the call, retaining the first layer reported for that item. The pointer is only a temporary deduplication key; it must never be cached in extension state or copied across the C ABI.

[`include/view/view_rtree.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view_rtree.h) shows that the R-tree query is a bounding-box candidate search. It is not a geometric point-hit test. The broad phase must therefore be followed by the item's own hit-test method.

### Exact model-item test and copied identity

[`include/eda_item.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/eda_item.h) declares:

- `EDA_ITEM::HitTest(const VECTOR2I&, int accuracy)` for a native point test;
- `EDA_ITEM::GetBoundingBox()` for an orthogonal model-space bounding box;
- the immutable `m_Uuid` KIID and runtime `GetClass()` identity.

The base `HitTest` implementation returns false; concrete schematic and board item classes override it where their geometry is pickable. A wrapper must test an actual `EDA_ITEM`, not arbitrary `VIEW_ITEM` helpers such as selection rectangles, menus, floating overlays or preview groups. Use the item's native geometry test after the spatial query; do not treat a bounding-box intersection as a successful hit.

KUA already has useful local precedents in `src/editor_api.cpp`: `find_editor_view()` resolves the registered primary editor view and verifies that the canvas still references it; `ui_selection_get_item_identity()` copies KIID, runtime class, root document UUID and the available Eeschema sheet path; `ui_selection_get_item_bounds()` returns a native `BOX2I` as scalar IU coordinates. A hit-test API should reuse the same validated frame access and UTF-8 bounded-buffer conventions, rather than introducing a second handle registry or a persistent native item handle.

For Eeschema, a hit result belongs to the active `SCH_EDIT_FRAME` sheet context. Where a unique sheet-instance path is available, copy the active `SCH_SHEET_PATH::Path()` as a KIID path; when the item's sheet context cannot be resolved uniquely, report an explicit ambiguous/empty path rather than inventing one. For PCB Editor, return the board's root UUID and an empty sheet path, matching the document-identity contract already used by KUA.

### Visibility and ordering caveats

The `VIEW_ITEM_DATA` class is defined inside [`common/view/view.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/view/view.cpp#L61-L105), not in the public view headers. It stores distinct `VISIBLE`, `HIDDEN` and `OVERLAY_HIDDEN` state. The public `VIEW::IsVisible()` accessor tests only `VISIBLE`; `VIEW::IsHiddenOnOverlay()` tests only `OVERLAY_HIDDEN`. The pinned `VIEW::Hide()` implementation sets `HIDDEN`, while the vector `VIEW::Query()` filters layer visibility but has no per-item hidden-state test. A hit-test implementation that returns such a candidate could report an object which the user cannot currently see.

The view data also stores `m_drawPriority`, but the vector-query implementation relies on R-tree traversal within a layer and does not explicitly sort those same-layer candidates by that priority. Layer order alone is not enough to prove the precise stacking order of every overlapping item.

These are reasons to add a narrowly scoped KiCad helper rather than access private view data, depend on implementation layout, infer hidden state from a different flag, or promise stronger ordering than the native query provides. A suitable upstream contract would be something like `VIEW::HitTest(point, accuracy, results)` or `VIEW::QueryHitTest(rect, point, accuracy, results)`, implemented inside KiCad where `VIEW_ITEM_DATA` and the real draw ordering are available. It should return only currently hit-testable model items in actual visual order, including a layer ID and borrowed item pointer for the duration of the call.

## 2. Recommended KUA C ABI

After KiCad provides the visibility/order helper, KUA can add one append-only host-table function. An illustrative signature is:

```c
int32_t ui_canvas_hit_test(
    uint64_t editor_frame_handle,
    double world_x, double world_y,
    int32_t accuracy_iu,
    char* item_uuid, uint32_t item_uuid_capacity,
    char* item_class, uint32_t item_class_capacity,
    char* document_uuid, uint32_t document_uuid_capacity,
    char* sheet_path, uint32_t sheet_path_capacity,
    int32_t* view_layer,
    int32_t* has_bounds,
    double* left, double* top, double* right, double* bottom);
```

The exact parameter grouping can be refined during implementation; the semantic contract should be fixed first:

- Input coordinates are world-space KiCad IU values. The existing canvas input callback already supplies these coordinates; other callers can use `ui_view_to_world()`. The wrapper rounds the finite double point to native integer IU coordinates only after checking representable range.
- `accuracy_iu` is a non-negative integer IU tolerance passed to the native `EDA_ITEM::HitTest()`. The broad-phase query rectangle must be expanded by at least that tolerance, with checked/saturating coordinate arithmetic so a point near integer limits cannot overflow.
- Return `1` for one model item hit, `0` for no model item at the point, and `-1` for invalid handles, malformed values, invalid output pointers/ranges or insufficient buffers.
- Return the first distinct exact hit in the order supplied by KiCad's authoritative hit-test helper. Include the GAL layer from the helper so an extension can diagnose or style layer-specific interactions.
- Copy UUID, runtime class, document UUID, optional/ambiguous sheet path and the item's native bounding box into caller-owned outputs. Set `has_bounds` to distinguish a valid box from an item whose bounds are unavailable.
- Do not return or retain a native item pointer. The UUID/class tuple is a snapshot, not a durable object handle; callers must re-query before acting on a later pointer event.
- Validate all output pointer ranges for overlap and all string capacities before writing any output. Invalid input must leave caller buffers unchanged. A no-hit result should not partially populate output fields.
- Run only on the owning editor GUI thread and reject Symbol Editor, stale, foreign or closing editor handles consistently with the existing primary-frame document/view functions.

A hit-test call is a read-only query. It must not change native selection, hover flags, view state, the modified bit, undo history, active tool or event propagation.

### Hover and context-menu use

Do not create a second mouse/key injection path or a global KUA hover registry. The extension can consume the existing canvas pointer-move callbacks from PR #82, call `ui_canvas_hit_test()` with the callback's world coordinates, and compare the returned item UUID with the previous UUID it owns for that editor. On an identity transition, the extension can update its own GAL overlay and use the existing native popup-menu API on right-click. This keeps pointer delivery, model picking, hover presentation and menu display as separate operations.

A later optional hover helper could coalesce repeated pointer-move queries inside KiCad, but it should be justified by profiling and must retain the same opaque-handle, GUI-thread and callback-cancellation guarantees.

This passive hit-test is not native tool dispatch. It does not activate selection, move, snap, drag, place or commit operations. TOOL_MANAGER/ACTION_MANAGER integration remains a separate requirement under #3 and #31.

## 3. Implementation sequence

1. **Add the missing KiCad view helper.** Expose a small exported operation that checks per-item `HIDDEN` state and returns true visual ordering, including same-layer draw priority. Do not expose `VIEW_ITEM_DATA` or its flags as a public layout.
2. **Implement the KUA bridge.** Reuse `find_editor_view()`, current document identity logic and UTF-8 output helpers. Keep temporary candidate pointers inside one GUI-thread call; deduplicate items rendered on multiple layers.
3. **Wire pointer hover in the extension.** Use PR #82's pointer callback and the copied hit-test result. Track only UUID values and update the extension-owned overlay when the identity changes.
4. **Keep tool operations separate.** Once a native TOOL_MANAGER adapter exists, it can decide how a hit-test result is used for native selection or actions. Do not implement those operations in the passive query.

If upstream KiCad cannot provide the visibility and stacking guarantees, KUA should expose a documented candidate-query API instead and must not describe it as exact topmost-item hit-testing.

## 4. Acceptance tests

The pinned live Eeschema and PCB Editor smoke should exercise all of the following against real model objects:

- Hit a known visible schematic item and PCB item at a point inside their native geometry. Compare UUID, runtime class, root document identity, available sheet path, GAL layer and `GetBoundingBox()` values against the same native object.
- Probe a point inside the item's bounding box but outside its geometry; the native `HitTest()` must reject it.
- Probe outside the document, between items and on a non-model GAL helper; return no hit without writing caller outputs.
- Probe overlapping items on different GAL layers and on the same layer; verify the authoritative KiCad visual order, not merely the first R-tree candidate.
- Add an item to multiple rendering layers; verify that it appears only once in the hit result.
- Hide an item with `VIEW::Hide()`, hide its layer, and mark a layer display-only; none of those cases may produce a user-visible hit.
- Verify zero and positive accuracy radii, fractional world coordinates, negative coordinates and near-limit coordinates without integer overflow.
- Reject stale/foreign editor handles, NaN/infinite coordinates, negative/overflowing accuracy, overlapping output ranges and undersized string buffers with no partial writes.
- Repeat mouse movement over the same object and across object boundaries; verify stable UUID identity and overlay transitions without modifying selection or document state.
- Close the frame, destroy subscriptions, unload the extension and shut down KIFACE; verify stale handles/callbacks are rejected and graceful shutdown remains clean.

Run the exact-source production proxy compile, Eeschema/PCB live smoke and graceful KIFACE shutdown, plus the Ubuntu/Windows/macOS C ABI and adapter matrix. A unit test over fabricated `VIEW_ITEM` objects is useful for helper logic but cannot replace the real-editor acceptance test.

## Pinned source references

All paths below refer to KiCad source mirror revision `b7066f886375b186ca8fa469de3a6382f6bba400`.

- [`VIEW::Query` declarations and ordering contract](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view.h#L115-L139)
- [Vector-query layer traversal, display-only and layer-visibility filtering](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/view/view.cpp#L743-L770)
- [Callback-query traversal direction](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/view/view.cpp#L774-L788)
- [GAL R-tree rectangle candidate query](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view_rtree.h#L82-L126)
- [`VIEW_ITEM_DATA` visibility and draw-priority storage](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/view/view.cpp#L61-L105)
- [`VIEW::Hide`, `IsVisible` and `IsHiddenOnOverlay`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/view/view.cpp#L2575-L2614)
- [`VIEW::IsVisible` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view.h#L153-L165)
- [`VIEW_ITEM` model-type flags and view bounding box](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view_item.h)
- [Native `EDA_ITEM::HitTest` overloads, bounding box and identity](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/eda_item.h#L300-L360)
- [Eeschema current sheet access](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.h#L468-L486) and [sheet UUID-path access](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L410-L430)
- [KUA's validated editor-view resolver and document identity helper](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/editor_api.cpp)
- [KUA's current public C ABI](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/include/kicad_unstable_api/extension_api.h)


## Candidate-source re-verification (2026-12-25)

The hit-test boundary was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

- [`VIEW::Query()`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/view/view.cpp#L745-L773) queries the per-layer item indexes and visits visible, non-display-only layers in reverse layer-render order, so higher layers are considered first. Its result is a `VIEW_ITEM*` and layer pair; it does not return a stable painter-order index for items within the same layer.
- [`VIEW::IsVisible()`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/view/view.cpp#L2614-L2619) checks the view's private `VISIBLE` registration flag. This is distinct from an editor item's semantic hidden state. For example, [`SCH_PIN::IsVisible()`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_pin.cpp#L669-L680) resolves a separate per-pin `m_hidden` override or the library pin's visibility. Other item kinds have their own visibility semantics.
- The new KIFACE `HandleApiRequest()` route does not add a renderer hit-test or expose the GAL/VIEW painter stack.

Therefore the existing KUA unique-candidate query remains an approximate geometry/selection aid, not an authoritative visible/topmost item hit test. The complete API still needs a KiCad-owned query that combines per-item visibility, view/layer visibility, and the actual same-layer rendering order before KUA can claim the root hit-test requirement. No root checklist item is satisfied by this source audit.


## 3. Latest upstream-master re-verification (2026-12-25)

The accepted production pin and the newest upstream source are separate evidence sets:

- **Accepted production pin used by KUA exact-source validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest KiCad source mirror audited here:** [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond the accepted production pin.

This addendum is a source-only audit of upstream master; it does not claim that KUA has built or live-tested that newer KiCad revision. The accepted production pin remains the runtime evidence boundary.

### 3.1 The public GAL candidate query still does not expose the painter's ordering keys

The current vector `VIEW::Query(BOX2I, vector<LAYER_ITEM_PAIR>&)` remains the same broad phase: it walks the view's ordered layers in reverse, skips display-only and invisible layers, and appends every intersecting item as a raw `VIEW_ITEM*` plus layer pair ([declaration and ordering contract](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/view/view.h#L115-L139), [implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L745-L773)). It delegates within each layer to the R-tree candidate query. It does not sort the returned same-layer items by the renderer's private draw-priority or return a resolved visible-pixel winner.

The renderer does have ordering machinery, but it is a separate representation:

- `VIEW::Add()` allocates a draw-priority (or accepts an explicit one) and stores it in the private `VIEW_ITEM_DATA::m_drawPriority` ([registration and storage](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L367-L385)).
- Retained-scene key construction also records `VIEW_ITEM::ViewOrderTiebreak()`; the public base method describes it as a stable tiebreak for items drawing the same shapes in the same place ([key construction](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L230-L254), [base method](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/view/view_item.h#L158-L166)). `EDA_ITEM` specializes that tie-break with its UUID hash ([override](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/eda_item.h#L300-L318)).

These keys help the renderer establish deterministic scene order; they are not included in `LAYER_ITEM_PAIR` and are not applied by `VIEW::Query()`. A consumer cannot reproduce authoritative painter order by sorting candidates using `ViewOrderTiebreak()` alone: that is only a same-shape tiebreaker, not the complete per-view draw priority, layer stack, clipping, overlay and actual rendered coverage.

### 3.2 Hidden-state visibility remains split and the hidden bit is still private

`VIEW::Hide(item, true, ...)` sets `VIEW_ITEM_DATA::HIDDEN` (and optionally the separate `OVERLAY_HIDDEN` bit) ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L2587-L2610)). But `VIEW::IsVisible()` reads only the `VISIBLE` registration flag, while `VIEW::IsHiddenOnOverlay()` reads only `OVERLAY_HIDDEN` ([both implementations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L2614-L2627), [public declarations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/view/view.h#L153-L167)). There is no public query for the ordinary `HIDDEN` bit. `VIEW_ITEM_DATA` remains private to `common/view/view.cpp`; `VIEW_ITEM::viewPrivData()` returns an incomplete pointer and is not a supported visibility value API ([declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/view/view_item.h#L164-L167)).

Thus checking `IsVisible()` and `IsHiddenOnOverlay()` still cannot distinguish all items hidden by `VIEW::Hide()`. The newer master changes in unrelated GAL/viewer code do not add a generic per-item hidden-state accessor or a combined "actually rendered" predicate.

### 3.3 Editor selection collectors are not a generic GAL topmost-hit service

There are native selection paths, but they answer editor selection-policy questions rather than a reusable pixel-visible pick query:

- Eeschema `SCH_SELECTION_TOOL::CollectHits()` computes a pixel/grid tolerance and asks `SCH_COLLECTOR` to scan the current schematic screen (or current symbol's draw-item container). `SCH_COLLECTOR::Inspect()` applies the model item's `EDA_ITEM::HitTest()`; later selection filtering checks editor-specific visibility, unit/body-style, lock and selectability rules ([collector entry point](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/tools/sch_selection_tool.cpp#L1808-L1848), [model collector](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_collectors.cpp#L119-L175), [selection filters](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/tools/sch_selection_tool.cpp#L1852-L1890)).
- PCB `PCB_SELECTION_TOOL::collectAtPoint()` asks `GENERAL_COLLECTOR` to traverse board model objects, then applies selection and display-option filters. The collector contains per-kind visibility, layer and footprint rules ([point collector path](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/tools/pcb_selection_tool.cpp#L1684-L1705), [model collector](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/collectors.cpp#L158-L250)).

These are valuable native precedents for per-editor selection semantics, but they do not return the GAL renderer's exact pixel-visible top item and do not provide a stable KUA-facing handle/value contract. KUA must not imitate the collectors or maintain an independent copy of KiCad's selection policies to claim visual hit-testing.

### 3.4 Updated disposition

The current-master audit confirms rather than closes the hit-test gap:

- Layer visibility and reverse layer traversal are available in the vector `VIEW::Query()` result.
- Same-layer painter order remains private to the renderer's draw-priority/scene-key machinery and is not emitted by the candidate query.
- The ordinary `HIDDEN` flag remains inaccessible through a public per-item query; `IsVisible()` and `IsHiddenOnOverlay()` cover separate flags only.
- Eeschema/PCB selection collectors remain model- and editor-policy-based, not a generic GAL pixel-visible pick service.

A KiCad-owned helper or exported `VIEW` method is still required. It should combine actual per-item hidden/visible state, layer state, clipping/viewport visibility and exact same-layer painter ordering, then return a short-lived native candidate set for the KUA host to copy into UUID/class/document/sheet/layer/bounds values. No `EDA_ITEM*`, `VIEW_ITEM*`, `VIEW*` or private `VIEW_ITEM_DATA*` may cross the C ABI.

No KUA ABI, runtime behavior, fixtures, source pin or root/consumer checklist item changes in this audit.

## 4. Current KiCad master re-verification — d51e9b (2026-12-25)

The prior GAL hit-test source audit was pinned at **0ddb26684c89ade26b0667bcb0920ddc01bd20d7**. Current KiCad source mirror master is **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**; the accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The compare from 0ddb266 to d51e9b contains **three commits / 33 changed paths**: PCB tuning-pattern transaction cleanup, field-URL presentation resolution, and the member-requirement declaration for PCB via stacks. It does **not** change:

- `common/view/view.cpp`, `include/view/view.h`, `include/view/view_item.h` or GAL renderer/draw-priority code;
- Eeschema/PCB collectors or selection-tool point-query paths;
- per-item hidden-state representation, layer ordering or viewport clipping code.

The earlier findings therefore remain current:

- Public `VIEW::Query()` returns geometric candidates and layer visibility information; it does not produce the actual visible-pixel winner.
- The ordinary `HIDDEN` bit remains private to view implementation state. `IsVisible()` and `IsHiddenOnOverlay()` represent different flags and do not provide a complete rendered-visibility test.
- Same-layer painter/draw-priority order is not exposed as a stable per-item sort key in the query result.
- Eeschema `SCH_SELECTION_TOOL::CollectHits()` and PCB `PCB_SELECTION_TOOL::collectAtPoint()` implement editor selection policies, not a generic GAL topmost-pixel hit-test service.

A KiCad-owned helper or exported native VIEW service is still required to combine hidden/visible state, layer state, clipping/viewport visibility and exact painter ordering. KUA must receive only copied identity/value results; native `EDA_ITEM*`, `VIEW_ITEM*`, `VIEW*` and private `VIEW_ITEM_DATA*` must remain inside KiCad.

This delta adds no topmost-hit service or stable KUA contract. It does not change KUA runtime, source pin, or root #3 / consumer #31 checklist state, and does not claim that KUA has built or live-tested d51e9b.


## 5. Latest upstream-master re-verification — `c00f0ef` (2026-12-25)

The accepted KUA production/runtime source pin remains [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23). KiCad source-mirror master has advanced from the preceding GAL audit at [`d51e9b12d9b4faa595033c7013ee7b1300b05f2f`](https://github.com/KiCad/kicad-source-mirror/tree/d51e9b12d9b4faa595033c7013ee7b1300b05f2f) to [`c00f0efac3309830e4c27f9150dc68a0b7f4dbe6`](https://github.com/KiCad/kicad-source-mirror/tree/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6).

The [upstream compare](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...c00f0efac3309830e4c27f9150dc68a0b7f4dbe6) contains **five commits / 14 changed paths**. Every changed path is under `pcbnew/` or `qa/tests/api/`; the changed set adds the PCB collision command/handler and its DRC geometry traversal, including:

- `api/proto/board/board_commands.proto` — `CheckItemCollisions`, `ItemCollisionQuery` and copied collision result messages.
- `pcbnew/api/api_handler_board_collisions.cpp` — model-item collision handling for existing or proposed board items, optional clearance, requested board layers and optional explicit target UUIDs. Results describe collided item identity, layer, geometric distance and collision position.
- `pcbnew/drc/drc_provider.h/.cpp` — `DRC_PROVIDER::IsGeometryItem()` and `ForEachGeometryItem()` to classify and enumerate board geometry for DRC/collision use.
- `qa/tests/api/test_api_collision.cpp` — API-level collision contract tests, including non-geometric item rejection and an invisible PCB field as an explicit collision target.

The compare does **not** change `common/view/view.cpp`, `include/view/view.h`, `include/view/view_item.h`, the GAL renderer/draw-priority code, or the Eeschema/PCB editor point-selection collectors. The exact changed paths are all PCB API/DRC/test code; no GAL view or Eeschema selection source appears in the diff.

### 5.1 Board collision geometry is not screen-point picking

The new command is a document/model collision query, not an interactive hit-test:

- Its request contains board identity, proposed or existing item descriptions, clearance, board layers and optional target item UUIDs. It has no cursor/screen point, view handle, viewport or GAL layer-item query input.
- The handler resolves model items and computes effective geometric shapes, using `DRC_PROVIDER::ForEachGeometryItem()` for board-geometry enumeration and `DRC_RTREE`; it does not ask `KIGFX::VIEW::Query()` for point candidates or apply renderer draw order.
- `DRC_PROVIDER::IsGeometryItem()` is a DRC geometry type-eligibility predicate. It does not expose a GAL item's rendered visibility, clipping state or painter-order key.
- The handler's explicit-target path skips a `PCB_FIELD` whose model-level `PCB_FIELD::IsVisible()` reports false. That narrow text-field rule is not an accessor for the private `VIEW_ITEM_DATA::HIDDEN` bit set by `VIEW::Hide()`, and it is not a combined predicate for whether an item contributes pixels in the current viewport.
- The collision position and actual shape distance are geometric collision results, not the topmost item at a mouse location.

The new API therefore adds useful board collision/DRC behavior but does not provide a reusable GAL hit-test service. The previous visibility and ordering findings remain unchanged: the ordinary `HIDDEN` flag is still private to view implementation state, and same-layer painter/draw-priority order is not exposed as a stable per-item sort key in `VIEW::Query()`.

### 5.2 Updated disposition

A KiCad-owned helper or exported native VIEW operation is still required to combine per-item hidden/visible state, layer state, clipping/viewport visibility and exact same-layer painter ordering, then return short-lived native candidates for KUA to copy into UUID/class/document/sheet/layer/bounds values. Neither the new board collision command nor the DRC geometry iterator supplies that service.

This is source-only re-verification. It does not add a KUA GAL hit-test capability, change the accepted production pin, or close the root #3 / consumer #31 hit-testing gate. It does not claim that KUA has built or live-tested KiCad master `c00f0ef`.

## 6. Latest upstream-master re-verification — `b720909` (2026-12-25)

The GAL hit-test source boundary was last rechecked at `c00f0ef`. The current KiCad source-mirror master is [`b720909b6cf1e733af35e37b4d6fc0b513bb8731`](https://github.com/KiCad/kicad-source-mirror/tree/b720909b6cf1e733af35e37b4d6fc0b513bb8731). The accepted KUA production/runtime pin remains [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23).

The [upstream compare from the prior GAL audit](https://github.com/KiCad/kicad-source-mirror/compare/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6...b720909b6cf1e733af35e37b4d6fc0b513bb8731) contains **five commits / eight changed paths**:

- 3D viewer/preview: `3d-viewer/3d_rendering/opengl/create_scene.cpp` and `utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp` adjust hole plugs and preview lighting.
- PCB Calculator: `pcb_calculator/calculator_panels/panel_pth_size.cpp`, `panel_pth_size.fbp` and `panel_pth_size_base.cpp` adjust layout sizing.
- PCB toolbar: `pcbnew/toolbars_pcb_editor.cpp` removes Barcode from the default toolbar.
- DRC exclusion serialization: `pcbnew/pcb_marker.cpp` and `qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp` preserve every item UUID associated with an exclusion marker instead of truncating the list to four named IDs.

The complete changed-path set does **not** include `common/view/view.cpp`, `include/view/view.h`, `include/view/view_item.h`, GAL renderer/draw-priority code, Eeschema/PCB selection collectors, or the editor point-selection tools. In particular, the DRC change in `PCB_MARKER::FromProto()` reconstructs the marker's associated KIID vector from the complete protobuf `items()` list and passes it to `SetItems(ids)`; its regression test checks a DRC violation containing more than four item IDs. It changes exclusion identity round-tripping, not view visibility, clipping, point-hit geometry, or painter order.

The preceding `c00f0ef` audit remains applicable: `CheckItemCollisions` and `DRC_PROVIDER::ForEachGeometryItem()` provide model-space board collision geometry, not a cursor-point query or GAL render-order result. Neither that collision API nor this subsequent DRC/preview/UI delta adds access to the private `VIEW_ITEM_DATA::HIDDEN` state or an authoritative same-layer painter-order winner.

### 6.1 Updated disposition

The latest upstream delta does not change the required KiCad-owned view helper. A supported service must still combine actual per-item visibility, layer visibility, clipping/viewport visibility and exact painter ordering, then return short-lived native candidates for KUA to copy into value-only identity and geometry outputs. KUA must not inspect private view storage or present geometric candidates as visible/topmost picks.

This is source-only re-verification. It does not change the accepted production pin, KUA ABI/runtime, or the root #3 / consumer #31 hit-testing acceptance state. It does not claim that KUA has built or live-tested KiCad master `b720909`.

## Current upstream-master re-verification — `1ed62b5` (2026-12-26)
The previous GAL visibility/topmost audit ended at KiCad master `b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current upstream master is `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](`https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46`) contains **18 commits / 37 changed paths**. Several changed schematic files implement group rotate/mirror/move and connection cleanup, and `eeschema/sch_sheet.cpp` tightens the match between sheet pins and no-connect markers. The remaining delta concerns local history, PADS/board import, connectivity/DRC, CLI symbol variants and related QA fixtures.

None of the changed paths includes `common/view/view.cpp`, `include/view/view.h`, `include/view/view_item.h`, `common/gal/`, GAL rendering or painter-order code, Eeschema/PCB screen-point selection collectors, or the renderer's hidden-item/layer visibility path. The schematic group transformations operate on model selections and native edit tools; the no-connect fix is an exact model-coordinate match. Neither provides an authoritative visible-pixel or topmost-item query.

The prior GAL boundary remains unchanged at `1ed62b5`: public `VIEW::Query()` still supplies geometric candidates, not a result filtered by each item's hidden state, clipping/viewport visibility and actual painter order. `CheckItemCollisions` remains model-space DRC geometry rather than screen-point hit testing. A KiCad-owned view helper is still required before KUA can promise exact visible/topmost identity.

This is source-only re-verification. It adds no KUA GAL API, does not change the accepted production pin, and does not close root #3 / consumer #31 hit-testing acceptance. It does not claim an exact-source build or live-editor test against `1ed62b5`.

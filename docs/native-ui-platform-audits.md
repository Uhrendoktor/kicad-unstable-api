# Native UI and platform source audits

This volume groups related source audits and integration proposals to keep the maintainer documentation navigable. Each section retains its own source baseline, evidence, limitations and acceptance criteria. The presence of an audit here does not mean the proposed capability is implemented or accepted.

## Contents

- [Native GAL item hit-test and hover contract](#native-gal-item-hit-test-and-hover-contract)
- [Native preview renderer and ownership boundary](#native-preview-renderer-and-ownership-boundary)
- [Native library-browser integration point](#native-library-browser-integration-point)
- [Native Windows and macOS production-proxy validation](#native-windows-and-macos-production-proxy-validation)

---

<a id="native-gal-item-hit-test-and-hover-contract"></a>

## Native GAL item hit-test and hover contract

**Status:** pinned-source audit and integration proposal; no KUA item hit-test or hover-state API is implemented by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** #31, section 3 — native GAL item hit-testing and hover state.

### Decision

KiCad already has the two core pieces for model-item picking:

1. `KIGFX::VIEW::Query(BOX2I, vector<LAYER_ITEM_PAIR>&)` supplies spatial candidates from the visible, non-display-only GAL layers.
2. `EDA_ITEM::HitTest(VECTOR2I, accuracy)` supplies the model object's native point-hit test, rather than approximating the object's shape with its bounding box.

Those functions make a native hit-test feasible, but a direct KUA implementation using only the currently exposed `VIEW` accessors cannot yet promise correct visual hit-testing. The pinned implementation has two important gaps for a public hit-test contract:

- `VIEW::Hide()` sets a per-item `HIDDEN` flag. The vector `VIEW::Query()` skips hidden layers, but does not explicitly reject per-item `HIDDEN` state. `VIEW::IsVisible()` checks the separate `VISIBLE` bit and therefore is not a sufficient filter for an item hidden with `VIEW::Hide()`. The `VIEW_ITEM_DATA` definition that holds these flags is private to `common/view/view.cpp`; a consumer sees only an incomplete pointer from `VIEW_ITEM::viewPrivData()`.
- The vector query documents top-to-bottom render order and walks layers in reverse render order, but its per-layer R-tree visitor order is not explicitly sorted by an item's draw priority. Overlapping items on the same layer can therefore require a KiCad-owned ordering helper before KUA can promise that the returned item is always the exact pixel-visible topmost object.

The safe next step is a small KiCad-owned GAL hit-test helper (or equivalent exported view operation) that applies item visibility and actual draw ordering, then returns borrowed candidates only for the duration of a GUI-thread call. KUA can wrap its result as copied UUID/class/document/sheet/layer/bounds values over the existing append-only C ABI. KUA must not return an `EDA_ITEM*`, `VIEW_ITEM*`, `VIEW*` or GAL pointer to an extension.

This is a bounded implementation prerequisite, not a claim that hit-testing or hover state is already available.

### 1. Pinned KiCad source audit

#### Spatial candidate query

[`include/view/view.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view.h) declares two `VIEW::Query` overloads:

- The vector overload returns `VIEW::LAYER_ITEM_PAIR` entries containing a borrowed `VIEW_ITEM*` and its GAL layer.
- The callback overload visits items, but does not provide the layer with each callback and walks the ordered layers in the opposite direction to the vector overload. It is not the appropriate overload for a top-to-bottom pick result.

The vector overload's documentation says results are sorted according to rendering order, with objects on top returned first. In the pinned implementation, [`common/view/view.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/view/view.cpp#L743-L770) iterates `m_orderedLayers.rbegin()`, skips layers marked display-only or invisible, and asks each layer's R-tree for objects intersecting the requested `BOX2I`. This is an efficient broad phase: the caller should query a small box around the pointer, not scan the full view.

The query can return the same `VIEW_ITEM*` more than once when an item is rendered on multiple layers. A hit-test wrapper must deduplicate candidates by native pointer during the call, retaining the first layer reported for that item. The pointer is only a temporary deduplication key; it must never be cached in extension state or copied across the C ABI.

[`include/view/view_rtree.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view_rtree.h) shows that the R-tree query is a bounding-box candidate search. It is not a geometric point-hit test. The broad phase must therefore be followed by the item's own hit-test method.

#### Exact model-item test and copied identity

[`include/eda_item.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/eda_item.h) declares:

- `EDA_ITEM::HitTest(const VECTOR2I&, int accuracy)` for a native point test;
- `EDA_ITEM::GetBoundingBox()` for an orthogonal model-space bounding box;
- the immutable `m_Uuid` KIID and runtime `GetClass()` identity.

The base `HitTest` implementation returns false; concrete schematic and board item classes override it where their geometry is pickable. A wrapper must test an actual `EDA_ITEM`, not arbitrary `VIEW_ITEM` helpers such as selection rectangles, menus, floating overlays or preview groups. Use the item's native geometry test after the spatial query; do not treat a bounding-box intersection as a successful hit.

KUA already has useful local precedents in `src/editor_api.cpp`: `find_editor_view()` resolves the registered primary editor view and verifies that the canvas still references it; `ui_selection_get_item_identity()` copies KIID, runtime class, root document UUID and the available Eeschema sheet path; `ui_selection_get_item_bounds()` returns a native `BOX2I` as scalar IU coordinates. A hit-test API should reuse the same validated frame access and UTF-8 bounded-buffer conventions, rather than introducing a second handle registry or a persistent native item handle.

For Eeschema, a hit result belongs to the active `SCH_EDIT_FRAME` sheet context. Where a unique sheet-instance path is available, copy the active `SCH_SHEET_PATH::Path()` as a KIID path; when the item's sheet context cannot be resolved uniquely, report an explicit ambiguous/empty path rather than inventing one. For PCB Editor, return the board's root UUID and an empty sheet path, matching the document-identity contract already used by KUA.

#### Visibility and ordering caveats

The `VIEW_ITEM_DATA` class is defined inside [`common/view/view.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/view/view.cpp#L61-L105), not in the public view headers. It stores distinct `VISIBLE`, `HIDDEN` and `OVERLAY_HIDDEN` state. The public `VIEW::IsVisible()` accessor tests only `VISIBLE`; `VIEW::IsHiddenOnOverlay()` tests only `OVERLAY_HIDDEN`. The pinned `VIEW::Hide()` implementation sets `HIDDEN`, while the vector `VIEW::Query()` filters layer visibility but has no per-item hidden-state test. A hit-test implementation that returns such a candidate could report an object which the user cannot currently see.

The view data also stores `m_drawPriority`, but the vector-query implementation relies on R-tree traversal within a layer and does not explicitly sort those same-layer candidates by that priority. Layer order alone is not enough to prove the precise stacking order of every overlapping item.

These are reasons to add a narrowly scoped KiCad helper rather than access private view data, depend on implementation layout, infer hidden state from a different flag, or promise stronger ordering than the native query provides. A suitable upstream contract would be something like `VIEW::HitTest(point, accuracy, results)` or `VIEW::QueryHitTest(rect, point, accuracy, results)`, implemented inside KiCad where `VIEW_ITEM_DATA` and the real draw ordering are available. It should return only currently hit-testable model items in actual visual order, including a layer ID and borrowed item pointer for the duration of the call.

### 2. Recommended KUA C ABI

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

#### Hover and context-menu use

Do not create a second mouse/key injection path or a global KUA hover registry. The extension can consume the existing canvas pointer-move callbacks from PR #82, call `ui_canvas_hit_test()` with the callback's world coordinates, and compare the returned item UUID with the previous UUID it owns for that editor. On an identity transition, the extension can update its own GAL overlay and use the existing native popup-menu API on right-click. This keeps pointer delivery, model picking, hover presentation and menu display as separate operations.

A later optional hover helper could coalesce repeated pointer-move queries inside KiCad, but it should be justified by profiling and must retain the same opaque-handle, GUI-thread and callback-cancellation guarantees.

This passive hit-test is not native tool dispatch. It does not activate selection, move, snap, drag, place or commit operations. TOOL_MANAGER/ACTION_MANAGER integration remains a separate requirement under #3 and #31.

### 3. Implementation sequence

1. **Add the missing KiCad view helper.** Expose a small exported operation that checks per-item `HIDDEN` state and returns true visual ordering, including same-layer draw priority. Do not expose `VIEW_ITEM_DATA` or its flags as a public layout.
2. **Implement the KUA bridge.** Reuse `find_editor_view()`, current document identity logic and UTF-8 output helpers. Keep temporary candidate pointers inside one GUI-thread call; deduplicate items rendered on multiple layers.
3. **Wire pointer hover in the extension.** Use PR #82's pointer callback and the copied hit-test result. Track only UUID values and update the extension-owned overlay when the identity changes.
4. **Keep tool operations separate.** Once a native TOOL_MANAGER adapter exists, it can decide how a hit-test result is used for native selection or actions. Do not implement those operations in the passive query.

If upstream KiCad cannot provide the visibility and stacking guarantees, KUA should expose a documented candidate-query API instead and must not describe it as exact topmost-item hit-testing.

### 4. Acceptance tests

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

### Pinned source references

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


### Candidate-source re-verification (2026-12-25)

The hit-test boundary was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

- [`VIEW::Query()`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/view/view.cpp#L745-L773) queries the per-layer item indexes and visits visible, non-display-only layers in reverse layer-render order, so higher layers are considered first. Its result is a `VIEW_ITEM*` and layer pair; it does not return a stable painter-order index for items within the same layer.
- [`VIEW::IsVisible()`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/view/view.cpp#L2614-L2619) checks the view's private `VISIBLE` registration flag. This is distinct from an editor item's semantic hidden state. For example, [`SCH_PIN::IsVisible()`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_pin.cpp#L669-L680) resolves a separate per-pin `m_hidden` override or the library pin's visibility. Other item kinds have their own visibility semantics.
- The new KIFACE `HandleApiRequest()` route does not add a renderer hit-test or expose the GAL/VIEW painter stack.

Therefore the existing KUA unique-candidate query remains an approximate geometry/selection aid, not an authoritative visible/topmost item hit test. The complete API still needs a KiCad-owned query that combines per-item visibility, view/layer visibility, and the actual same-layer rendering order before KUA can claim the root hit-test requirement. No root checklist item is satisfied by this source audit.


### 3. Latest upstream-master re-verification (2026-12-25)

The accepted production pin and the newest upstream source are separate evidence sets:

- **Accepted production pin used by KUA exact-source validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest KiCad source mirror audited here:** [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond the accepted production pin.

This addendum is a source-only audit of upstream master; it does not claim that KUA has built or live-tested that newer KiCad revision. The accepted production pin remains the runtime evidence boundary.

#### 3.1 The public GAL candidate query still does not expose the painter's ordering keys

The current vector `VIEW::Query(BOX2I, vector<LAYER_ITEM_PAIR>&)` remains the same broad phase: it walks the view's ordered layers in reverse, skips display-only and invisible layers, and appends every intersecting item as a raw `VIEW_ITEM*` plus layer pair ([declaration and ordering contract](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/view/view.h#L115-L139), [implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L745-L773)). It delegates within each layer to the R-tree candidate query. It does not sort the returned same-layer items by the renderer's private draw-priority or return a resolved visible-pixel winner.

The renderer does have ordering machinery, but it is a separate representation:

- `VIEW::Add()` allocates a draw-priority (or accepts an explicit one) and stores it in the private `VIEW_ITEM_DATA::m_drawPriority` ([registration and storage](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L367-L385)).
- Retained-scene key construction also records `VIEW_ITEM::ViewOrderTiebreak()`; the public base method describes it as a stable tiebreak for items drawing the same shapes in the same place ([key construction](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L230-L254), [base method](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/view/view_item.h#L158-L166)). `EDA_ITEM` specializes that tie-break with its UUID hash ([override](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/eda_item.h#L300-L318)).

These keys help the renderer establish deterministic scene order; they are not included in `LAYER_ITEM_PAIR` and are not applied by `VIEW::Query()`. A consumer cannot reproduce authoritative painter order by sorting candidates using `ViewOrderTiebreak()` alone: that is only a same-shape tiebreaker, not the complete per-view draw priority, layer stack, clipping, overlay and actual rendered coverage.

#### 3.2 Hidden-state visibility remains split and the hidden bit is still private

`VIEW::Hide(item, true, ...)` sets `VIEW_ITEM_DATA::HIDDEN` (and optionally the separate `OVERLAY_HIDDEN` bit) ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L2587-L2610)). But `VIEW::IsVisible()` reads only the `VISIBLE` registration flag, while `VIEW::IsHiddenOnOverlay()` reads only `OVERLAY_HIDDEN` ([both implementations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/view/view.cpp#L2614-L2627), [public declarations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/view/view.h#L153-L167)). There is no public query for the ordinary `HIDDEN` bit. `VIEW_ITEM_DATA` remains private to `common/view/view.cpp`; `VIEW_ITEM::viewPrivData()` returns an incomplete pointer and is not a supported visibility value API ([declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/view/view_item.h#L164-L167)).

Thus checking `IsVisible()` and `IsHiddenOnOverlay()` still cannot distinguish all items hidden by `VIEW::Hide()`. The newer master changes in unrelated GAL/viewer code do not add a generic per-item hidden-state accessor or a combined "actually rendered" predicate.

#### 3.3 Editor selection collectors are not a generic GAL topmost-hit service

There are native selection paths, but they answer editor selection-policy questions rather than a reusable pixel-visible pick query:

- Eeschema `SCH_SELECTION_TOOL::CollectHits()` computes a pixel/grid tolerance and asks `SCH_COLLECTOR` to scan the current schematic screen (or current symbol's draw-item container). `SCH_COLLECTOR::Inspect()` applies the model item's `EDA_ITEM::HitTest()`; later selection filtering checks editor-specific visibility, unit/body-style, lock and selectability rules ([collector entry point](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/tools/sch_selection_tool.cpp#L1808-L1848), [model collector](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_collectors.cpp#L119-L175), [selection filters](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/tools/sch_selection_tool.cpp#L1852-L1890)).
- PCB `PCB_SELECTION_TOOL::collectAtPoint()` asks `GENERAL_COLLECTOR` to traverse board model objects, then applies selection and display-option filters. The collector contains per-kind visibility, layer and footprint rules ([point collector path](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/tools/pcb_selection_tool.cpp#L1684-L1705), [model collector](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/collectors.cpp#L158-L250)).

These are valuable native precedents for per-editor selection semantics, but they do not return the GAL renderer's exact pixel-visible top item and do not provide a stable KUA-facing handle/value contract. KUA must not imitate the collectors or maintain an independent copy of KiCad's selection policies to claim visual hit-testing.

#### 3.4 Updated disposition

The current-master audit confirms rather than closes the hit-test gap:

- Layer visibility and reverse layer traversal are available in the vector `VIEW::Query()` result.
- Same-layer painter order remains private to the renderer's draw-priority/scene-key machinery and is not emitted by the candidate query.
- The ordinary `HIDDEN` flag remains inaccessible through a public per-item query; `IsVisible()` and `IsHiddenOnOverlay()` cover separate flags only.
- Eeschema/PCB selection collectors remain model- and editor-policy-based, not a generic GAL pixel-visible pick service.

A KiCad-owned helper or exported `VIEW` method is still required. It should combine actual per-item hidden/visible state, layer state, clipping/viewport visibility and exact same-layer painter ordering, then return a short-lived native candidate set for the KUA host to copy into UUID/class/document/sheet/layer/bounds values. No `EDA_ITEM*`, `VIEW_ITEM*`, `VIEW*` or private `VIEW_ITEM_DATA*` may cross the C ABI.

No KUA ABI, runtime behavior, fixtures, source pin or root/consumer checklist item changes in this audit.

### 4. Current KiCad master re-verification — d51e9b (2026-12-25)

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


### 5. Latest upstream-master re-verification — `c00f0ef` (2026-12-25)

The accepted KUA production/runtime source pin remains [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23). KiCad source-mirror master has advanced from the preceding GAL audit at [`d51e9b12d9b4faa595033c7013ee7b1300b05f2f`](https://github.com/KiCad/kicad-source-mirror/tree/d51e9b12d9b4faa595033c7013ee7b1300b05f2f) to [`c00f0efac3309830e4c27f9150dc68a0b7f4dbe6`](https://github.com/KiCad/kicad-source-mirror/tree/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6).

The [upstream compare](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...c00f0efac3309830e4c27f9150dc68a0b7f4dbe6) contains **five commits / 14 changed paths**. Every changed path is under `pcbnew/` or `qa/tests/api/`; the changed set adds the PCB collision command/handler and its DRC geometry traversal, including:

- `api/proto/board/board_commands.proto` — `CheckItemCollisions`, `ItemCollisionQuery` and copied collision result messages.
- `pcbnew/api/api_handler_board_collisions.cpp` — model-item collision handling for existing or proposed board items, optional clearance, requested board layers and optional explicit target UUIDs. Results describe collided item identity, layer, geometric distance and collision position.
- `pcbnew/drc/drc_provider.h/.cpp` — `DRC_PROVIDER::IsGeometryItem()` and `ForEachGeometryItem()` to classify and enumerate board geometry for DRC/collision use.
- `qa/tests/api/test_api_collision.cpp` — API-level collision contract tests, including non-geometric item rejection and an invisible PCB field as an explicit collision target.

The compare does **not** change `common/view/view.cpp`, `include/view/view.h`, `include/view/view_item.h`, the GAL renderer/draw-priority code, or the Eeschema/PCB editor point-selection collectors. The exact changed paths are all PCB API/DRC/test code; no GAL view or Eeschema selection source appears in the diff.

#### 5.1 Board collision geometry is not screen-point picking

The new command is a document/model collision query, not an interactive hit-test:

- Its request contains board identity, proposed or existing item descriptions, clearance, board layers and optional target item UUIDs. It has no cursor/screen point, view handle, viewport or GAL layer-item query input.
- The handler resolves model items and computes effective geometric shapes, using `DRC_PROVIDER::ForEachGeometryItem()` for board-geometry enumeration and `DRC_RTREE`; it does not ask `KIGFX::VIEW::Query()` for point candidates or apply renderer draw order.
- `DRC_PROVIDER::IsGeometryItem()` is a DRC geometry type-eligibility predicate. It does not expose a GAL item's rendered visibility, clipping state or painter-order key.
- The handler's explicit-target path skips a `PCB_FIELD` whose model-level `PCB_FIELD::IsVisible()` reports false. That narrow text-field rule is not an accessor for the private `VIEW_ITEM_DATA::HIDDEN` bit set by `VIEW::Hide()`, and it is not a combined predicate for whether an item contributes pixels in the current viewport.
- The collision position and actual shape distance are geometric collision results, not the topmost item at a mouse location.

The new API therefore adds useful board collision/DRC behavior but does not provide a reusable GAL hit-test service. The previous visibility and ordering findings remain unchanged: the ordinary `HIDDEN` flag is still private to view implementation state, and same-layer painter/draw-priority order is not exposed as a stable per-item sort key in `VIEW::Query()`.

#### 5.2 Updated disposition

A KiCad-owned helper or exported native VIEW operation is still required to combine per-item hidden/visible state, layer state, clipping/viewport visibility and exact same-layer painter ordering, then return short-lived native candidates for KUA to copy into UUID/class/document/sheet/layer/bounds values. Neither the new board collision command nor the DRC geometry iterator supplies that service.

This is source-only re-verification. It does not add a KUA GAL hit-test capability, change the accepted production pin, or close the root #3 / consumer #31 hit-testing gate. It does not claim that KUA has built or live-tested KiCad master `c00f0ef`.

### 6. Latest upstream-master re-verification — `b720909` (2026-12-25)

The GAL hit-test source boundary was last rechecked at `c00f0ef`. The current KiCad source-mirror master is [`b720909b6cf1e733af35e37b4d6fc0b513bb8731`](https://github.com/KiCad/kicad-source-mirror/tree/b720909b6cf1e733af35e37b4d6fc0b513bb8731). The accepted KUA production/runtime pin remains [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23).

The [upstream compare from the prior GAL audit](https://github.com/KiCad/kicad-source-mirror/compare/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6...b720909b6cf1e733af35e37b4d6fc0b513bb8731) contains **five commits / eight changed paths**:

- 3D viewer/preview: `3d-viewer/3d_rendering/opengl/create_scene.cpp` and `utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp` adjust hole plugs and preview lighting.
- PCB Calculator: `pcb_calculator/calculator_panels/panel_pth_size.cpp`, `panel_pth_size.fbp` and `panel_pth_size_base.cpp` adjust layout sizing.
- PCB toolbar: `pcbnew/toolbars_pcb_editor.cpp` removes Barcode from the default toolbar.
- DRC exclusion serialization: `pcbnew/pcb_marker.cpp` and `qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp` preserve every item UUID associated with an exclusion marker instead of truncating the list to four named IDs.

The complete changed-path set does **not** include `common/view/view.cpp`, `include/view/view.h`, `include/view/view_item.h`, GAL renderer/draw-priority code, Eeschema/PCB selection collectors, or the editor point-selection tools. In particular, the DRC change in `PCB_MARKER::FromProto()` reconstructs the marker's associated KIID vector from the complete protobuf `items()` list and passes it to `SetItems(ids)`; its regression test checks a DRC violation containing more than four item IDs. It changes exclusion identity round-tripping, not view visibility, clipping, point-hit geometry, or painter order.

The preceding `c00f0ef` audit remains applicable: `CheckItemCollisions` and `DRC_PROVIDER::ForEachGeometryItem()` provide model-space board collision geometry, not a cursor-point query or GAL render-order result. Neither that collision API nor this subsequent DRC/preview/UI delta adds access to the private `VIEW_ITEM_DATA::HIDDEN` state or an authoritative same-layer painter-order winner.

#### 6.1 Updated disposition

The latest upstream delta does not change the required KiCad-owned view helper. A supported service must still combine actual per-item visibility, layer visibility, clipping/viewport visibility and exact painter ordering, then return short-lived native candidates for KUA to copy into value-only identity and geometry outputs. KUA must not inspect private view storage or present geometric candidates as visible/topmost picks.

This is source-only re-verification. It does not change the accepted production pin, KUA ABI/runtime, or the root #3 / consumer #31 hit-testing acceptance state. It does not claim that KUA has built or live-tested KiCad master `b720909`.

### Current upstream-master re-verification — `1ed62b5` (2026-12-26)
The previous GAL visibility/topmost audit ended at KiCad master `b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current upstream master is `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46) contains **18 commits / 37 changed paths**. Several changed schematic files implement group rotate/mirror/move and connection cleanup, and `eeschema/sch_sheet.cpp` tightens the match between sheet pins and no-connect markers. The remaining delta concerns local history, PADS/board import, connectivity/DRC, CLI symbol variants and related QA fixtures.

None of the changed paths includes `common/view/view.cpp`, `include/view/view.h`, `include/view/view_item.h`, `common/gal/`, GAL rendering or painter-order code, Eeschema/PCB screen-point selection collectors, or the renderer's hidden-item/layer visibility path. The schematic group transformations operate on model selections and native edit tools; the no-connect fix is an exact model-coordinate match. Neither provides an authoritative visible-pixel or topmost-item query.

The prior GAL boundary remains unchanged at `1ed62b5`: public `VIEW::Query()` still supplies geometric candidates, not a result filtered by each item's hidden state, clipping/viewport visibility and actual painter order. `CheckItemCollisions` remains model-space DRC geometry rather than screen-point hit testing. A KiCad-owned view helper is still required before KUA can promise exact visible/topmost identity.

This is source-only re-verification. It adds no KUA GAL API, does not change the accepted production pin, and does not close root #3 / consumer #31 hit-testing acceptance. It does not claim an exact-source build or live-editor test against `1ed62b5`.

---

<a id="native-preview-renderer-and-ownership-boundary"></a>

## Native preview renderer and ownership boundary

**Status:** pinned-source audit plus a partial KUA implementation. The KUA feature branch now exposes KiCad's existing native PCB footprint preview as an opaque child-window capability; native Eeschema symbol/schematic and full-board/design-block previews remain unimplemented.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** #31, section 2 — independent native symbol, schematic and PCB preview surfaces.

### Decision

KiCad already renders native previews, but the widgets and renderer implementations are not a general extension SDK:

- Eeschema's `SYMBOL_PREVIEW_WIDGET`, `SCH_PREVIEW_PANEL` and `SCH_VIEW` are unexported implementation classes compiled into the Eeschema KIFACE.
- PCBNew's concrete `FOOTPRINT_PREVIEW_PANEL`, `PCB_DRAW_PANEL_GAL`, `PCB_VIEW` and the `FOOTPRINT_PREVIEW_WIDGET` wrapper are also implementation classes. The common footprint preview header does contain one explicitly exported C++ interface, `FOOTPRINT_PREVIEW_PANEL_BASE`, but its methods expose KiCad and wxWidgets C++ types and native pointers.
- `KIGFX::VIEW` and `EDA_DRAW_PANEL_GAL` are public headers but are not marked with an export annotation in the audited declarations. A public header alone is not proof that its constructor, vtable or out-of-line methods are linkable from an independently loaded KUA module.

KUA should **not** link directly to these widget classes or expose their pointers through `KUA_HostApi`. For Eeschema symbol/schematic previews and full-board preview, the safe direction remains a KiCad-owned factory that constructs the unexported renderer inside the owning KIFACE.

There is one bounded exception already present in KiCad: the explicitly exported `FOOTPRINT_PREVIEW_PANEL_BASE::Create(wxWindow*, KIWAY&)` factory. KUA now calls this exact-build C++ seam only inside its per-build host proxy, retains the native interface pointer in a host-owned record, and exposes three C ABI operations that return/use only an opaque tracked wxWindow handle. The extension never receives the base pointer, `LIB_ID`, board, GAL, view or other KiCad C++ object. This is a footprint-only operation; it does not supply a symbol, schematic, assembled-board or design-block preview.

This source-backed boundary therefore has a partial implementation, not a generic preview-context implementation.

### 1. Pinned KiCad source audit

#### Eeschema symbol preview

`SYMBOL_PREVIEW_WIDGET` is declared as a plain `wxPanel` subclass, without `APIEXPORT` or `KICOMMON_API`. It accepts a borrowed `KIWAY*`, exposes `DisplaySymbol(const LIB_ID&, ...)` and `DisplayPart(const LIB_SYMBOL*, ...)`, and returns an `EDA_DRAW_PANEL_GAL*` from `GetCanvas()`. The constructor and implementation are in `eeschema/widgets/symbol_preview_widget.cpp`; CMake lists that source under `EESCHEMA_WIDGETS`, which is incorporated into the Eeschema KIFACE object target.

The implementation does create an independent preview canvas and view:

- The widget owns a child `SCH_PREVIEW_PANEL`.
- `SCH_PREVIEW_PANEL` creates a standalone `KIGFX::SCH_VIEW(nullptr)`, attaches it to its own GAL and constructs a `KIGFX::SCH_PAINTER`.
- The widget loads a symbol through `PROJECT_SCH::SymbolLibAdapter(&m_kiway->Prj())->LoadSymbol(LIB_ID)`, flattens it into an owned `LIB_SYMBOL` copy, and adds that copy to the preview view.
- It applies Eeschema render settings/theme and uses the preview symbol's own bounding box to fit and center the independent view.

This is useful implementation precedent: a preview should own a separate model copy, painter, view and GAL canvas rather than reusing the active editor's view. It is not safe for KUA to instantiate directly: `SYMBOL_PREVIEW_WIDGET`, `SCH_PREVIEW_PANEL`, `SCH_VIEW`, `EDA_DRAW_PANEL_GAL` and `KIGFX::VIEW` are not declared as exported extension interfaces, and the widget is compiled into the Eeschema KIFACE.

The related `SCH_DESIGN_BLOCK_PREVIEW_WIDGET` and `PCB_DESIGN_BLOCK_PREVIEW_WIDGET` are also internal KIFACE widgets. The former uses the same `SCH_PREVIEW_PANEL` rendering stack and loads a schematic from a `DESIGN_BLOCK` file; the latter owns a `BOARD` loaded from a design-block file and renders it through a `PCB_DRAW_PANEL_GAL`/PCB view. They demonstrate native schematic-fragment and PCB design-block previews, but they are tied to the design-block model and are not general loaders for arbitrary multi-sheet schematics or PCB layouts.

#### PCB footprint preview

The footprint implementation has a slightly different boundary:

- `FOOTPRINT_PREVIEW_WIDGET` is a plain `wxPanel` subclass in `include/widgets/footprint_preview_widget.h`; it is not marked for export.
- `FOOTPRINT_PREVIEW_PANEL_BASE` is marked `APIEXPORT`. Its static `Create(wxWindow*, KIWAY&)` factory asks the PCB KIFACE to create `FRAME_FOOTPRINT_PREVIEW` and casts the returned window to the base interface.
- The concrete `FOOTPRINT_PREVIEW_PANEL` lives in `pcbnew/footprint_preview_panel.h/.cpp`. It derives from `PCB_DRAW_PANEL_GAL`, `KIWAY_HOLDER` and `FOOTPRINT_PREVIEW_PANEL_BASE`, and is compiled into the PCBNew KIFACE.

The concrete panel is deliberately isolated from the active board: its constructor creates a separate `BOARD` marked `BOARD_USE::FPHOLDER`; footprint rendering adds preview-owned footprint instances to that dummy board and the panel's own view. `DisplayFootprint(LIB_ID)` loads from the current project's footprint library adapter, then fits and refreshes the preview canvas. The implementation uses the PCB painter and the project's display/grid settings. This is a credible upstream backend for a native footprint preview, but it does not expose a general full-board preview loader.

The exported base is only a narrow, build-specific C++ interface, not a stable plug-in contract. Its virtual methods include `std::map<wxString, wxString>`, `std::shared_ptr<FOOTPRINT>`, `LIB_ID const&`, and return raw `EDA_DRAW_PANEL_GAL*` and `BOARD*` pointers, as well as native `KIGFX::COLOR4D` references. The factory accepts `KIWAY&`. Those types carry KiCad/wxWidgets ABI, allocator, lifetime and version coupling across the module boundary. Even though the class is explicitly annotated for export, KUA must not forward those object layouts or pointers to separately built extensions. Any internal use would first require exact-binary export verification and a same-build adapter owned by KiCad.

#### Renderer and build visibility

The audited KiCad top-level CMake configuration sets C++ visibility to `hidden` and hides inline visibility; explicit export annotations are therefore significant. `APIEXPORT` expands to `__declspec(dllexport)` on Windows and default ELF visibility on GCC/Clang. This makes the footprint base an intentional exported surface, but it does not make its C++ signatures version-independent.

The main renderer building blocks are also native C++ implementation types:

| Component | Source observation | KUA reuse decision |
|---|---|---|
| `SYMBOL_PREVIEW_WIDGET` | Unannotated `wxPanel`; Eeschema-specific settings, KIWAY and symbol-library adapter. | Do not link or construct from KUA. Reuse its behavior inside an upstream Eeschema-owned factory. |
| `SCH_PREVIEW_PANEL` / `SCH_VIEW` | Unannotated Eeschema canvas/view classes; the preview panel creates its own GAL, view and painter. | Internal renderer backend only. |
| `FOOTPRINT_PREVIEW_WIDGET` | Unannotated common wrapper; owns a PCB-KIFACE preview panel and status UI. | Do not construct across the KUA module boundary. |
| `FOOTPRINT_PREVIEW_PANEL_BASE` | Explicitly `APIEXPORT` abstract class and KIWAY factory; methods expose C++ standard-library, wxWidgets and KiCad types. | Useful upstream implementation seam, not a KUA C ABI. Exact packaged export still needs platform verification. |
| `FOOTPRINT_PREVIEW_PANEL` | Concrete PCB KIFACE class with an isolated FPHOLDER board and its own GAL view/painter. | Keep construction, ownership and destruction in PCBNew. |
| `EDA_DRAW_PANEL_GAL`, `KIGFX::VIEW`, `SCH_VIEW`, `PCB_VIEW` | Public headers but no export annotation on the audited class declarations. | Do not call as dynamically linked KUA implementation classes. |

The pinned source references below allow the conclusions to be rechecked against the exact editor revision.

### 2. Recommended upstream preview service

KiCad should own the preview registry, native windows, renderer backends and model snapshots. KUA should expose a small C-facing value API that forwards to that service. The service should be available from each owning KIFACE, so Eeschema constructs schematic/symbol preview renderers and PCBNew constructs footprint/board renderers.

#### Preview identity and lifetime

A preview is not an editor and must not borrow the editor's GAL view. Create a distinct opaque preview-context handle, associated with its parent KUA window and owning KIFACE. The preview service owns:

- its child wxWindow/panel;
- a private native model snapshot or preview-owned model objects;
- the GAL canvas, renderer/painter, view and render settings;
- resize, refresh and destruction handling.

Destroying the preview, parent window, owning editor/KIFACE or extension invalidates the handle and releases its model, painter, GAL and view on the GUI thread. A preview must not retain an editor canvas, a live `EDA_DRAW_FRAME*`, a `KIWAY*` or extension-owned model pointer beyond a documented callback.

#### Typed loads

Use typed, bounded load requests and return success/error plus a copied identity snapshot:

1. **Symbol:** library nickname + item name (or a canonical `LIB_ID` string), optional unit/body-style selection. Load through KiCad's symbol-library service, flatten/copy the symbol and render the copy in an isolated `SCH_VIEW`.
2. **Footprint:** library nickname + item name. Load through KiCad's footprint-library service into an isolated preview-owned board/view, following the existing FPHOLDER pattern.
3. **Schematic:** load an immutable schematic/sheet-tree snapshot or a file into a preview-owned `SCHEMATIC` / `SCH_SCREEN` graph. Preserve the root sheet and hierarchy; never borrow the active editor's mutable screen graph.
4. **PCB:** load a board snapshot or file into a preview-owned `BOARD` and PCB view. Do not reparent the active board or reuse its live item pointers.

The C ABI should carry fixed-width scalars and UTF-8 strings with explicit capacities, not `LIB_SYMBOL*`, `FOOTPRINT*`, `BOARD*`, `SCH_SCREEN*`, `VIEW*`, `GAL*` or `wxWindow*`. A KUA handle identifies the host-owned preview object; all renderer and model pointers stay inside KiCad.

#### Independent view operations

Expose preview-scoped operations for fit-to-content, scale, center/pan, viewport query and refresh. Reuse the scalar semantics already established by `ui_view_get_viewport`, `ui_view_set_scale`, `ui_view_set_center` and `ui_view_fit_bounds`, but route them to the preview's own view. Handle resize by resizing the GAL before recomputing fit, as the footprint preview does with a deferred fit after its size event.

Preview theme and render settings should be copied/derived at creation time. Changing the preview camera, visibility or loaded content must not change the active document, selection, editor view, undo stack, modified flag or project state.

### 3. Suggested delivery sequence

1. **Symbol preview first.** Add a KiCad-owned factory that embeds the existing Eeschema symbol-preview rendering behavior in a caller-supplied parent window and returns an opaque preview handle. Expose symbol load by value `LIB_ID`, unit/body style, fit, view query/set and refresh.
2. **Footprint preview second.** Wrap the existing PCB `FRAME_FOOTPRINT_PREVIEW` implementation behind the same preview-context contract. Do not expose `FOOTPRINT_PREVIEW_PANEL_BASE*`, `BOARD*` or `EDA_DRAW_PANEL_GAL*` through KUA.
3. **Schematic and PCB document previews.** Add separate in-memory snapshot/import paths for multi-sheet schematics and complete boards. Keep these out of the first library-symbol preview milestone; they have additional hierarchy, project-library and board-connectivity requirements.
4. **Ownership/lifecycle.** Tie handles to parent window generation and editor/KIFACE lifecycle, invalidate pending loads on destroy, and reject stale/foreign handles.

An initial C API shape could be `ui_preview_create(parent, kind)`, `ui_preview_load_symbol(handle, lib_id, unit, body_style)`, `ui_preview_load_footprint(handle, lib_id)`, typed schematic/board load methods, `ui_preview_get_viewport`, `ui_preview_set_view`, `ui_preview_fit`, `ui_preview_refresh` and `ui_preview_destroy`. These names are illustrative; the ownership and isolation contract matters more than the spelling.

### 4. Acceptance tests

- Render a real library symbol and footprint into plugin-owned parent panels in live Eeschema/PCB Editor.
- Resize the parent repeatedly and verify fit/viewport updates without stale GAL access.
- Load a second item into the same preview and prove old preview-owned model objects are released before replacement.
- Open two independent previews and prove their cameras, theme settings and content are independent.
- While previewing, capture the active document UUID/path/modified flag, selection snapshot, active editor viewport and undo state; verify all remain unchanged.
- Verify malformed/unknown library IDs, failed file loads, invalid preview kinds and undersized result buffers fail without mutating preview or editor state.
- Destroy the preview explicitly, destroy its parent window, close the editor and shut down KIFACE; verify stale handles fail and no callback touches a destroyed panel.
- Run the exact-source live smoke for the renderer backend that owns the preview, plus the Ubuntu/Windows/macOS C ABI and adapter matrix. A header-only or synthetic renderer test is not sufficient.

### Pinned source references

All paths below refer to KiCad source mirror revision `b7066f886375b186ca8fa469de3a6382f6bba400`.

- [Global hidden C++ visibility](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)
- [`APIEXPORT` platform definitions](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/import_export.h#L26-L35)
- [Eeschema `SYMBOL_PREVIEW_WIDGET` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/symbol_preview_widget.h#L36-L70)
- [Eeschema symbol preview construction, fit and symbol loading](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/symbol_preview_widget.cpp#L38-L130) and [symbol copy/load/render path](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/symbol_preview_widget.cpp#L167-L260)
- [`SCH_PREVIEW_PANEL` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_preview_panel.h#L37-L54) and [standalone SCH_VIEW/GAL/painter construction](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_preview_panel.cpp#L33-L70)
- [`SCH_VIEW` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_view.h#L94-L124)
- [Schematic design-block preview widget](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/sch_design_block_preview_widget.h#L38-L78) and [design-block schematic load/render path](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/sch_design_block_preview_widget.cpp#L193-L227)
- [Eeschema preview widget source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L344-L360) and [Eeschema KIFACE object target](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L701-L710)
- [Footprint wrapper and exported base declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/widgets/footprint_preview_widget.h#L41-L164)
- [Footprint wrapper and KIWAY KIFACE factory](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/widgets/footprint_preview_widget.cpp#L29-L39) and [factory/dynamic cast](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/widgets/footprint_preview_widget.cpp#L146-L160)
- [Common footprint widget source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/CMakeLists.txt#L767-L789)
- [Concrete PCB footprint preview panel](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_preview_panel.h#L49-L80), [dummy-board/own-view rendering and fit](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_preview_panel.cpp#L50-L164), and [library load/refresh path](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_preview_panel.cpp#L187-L214)
- [PCB footprint preview source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/CMakeLists.txt#L566-L570)
- [PCB design-block preview widget](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/widgets/pcb_design_block_preview_widget.h#L38-L80) and [board-from-design-block render path](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/widgets/pcb_design_block_preview_widget.cpp#L164-L222)
- [Unannotated native GAL canvas base](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/class_draw_panel_gal.h#L76-L112) and [VIEW operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view.h#L217-L293)
- [Unannotated PCB view](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/pcb_view.h#L31-L54)


### Candidate-source re-verification (2026-12-25)

The renderer/export boundary above was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

- [`SYMBOL_PREVIEW_WIDGET`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/symbol_preview_widget.h#L36-L70) remains an unannotated `wxPanel` subclass compiled into Eeschema. [`SCH_PREVIEW_PANEL`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_preview_panel.h#L37-L61) remains an unannotated `EDA_DRAW_PANEL_GAL` subclass.
- [`FOOTPRINT_PREVIEW_WIDGET`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/widgets/footprint_preview_widget.h#L41-L110) remains unannotated. The lower-level [`FOOTPRINT_PREVIEW_PANEL_BASE`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/widgets/footprint_preview_widget.h#L115-L161) remains explicitly `APIEXPORT`, but its methods still expose `wxString`, `std::map`, `std::shared_ptr<FOOTPRINT>`, `LIB_ID`, and raw `EDA_DRAW_PANEL_GAL*` / `BOARD*` values. It remains an internal same-build seam, not a stable C ABI for independently built extensions.
- The concrete [`FOOTPRINT_PREVIEW_PANEL`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/footprint_preview_panel.h#L49-L73) remains owned by PCBNew, and the Eeschema preview implementations remain in KIFACE-specific source lists. Top-level hidden C++ visibility remains enabled ([`CMakeLists.txt`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/CMakeLists.txt#L297-L298)).

No candidate-source change creates a KUA-safe preview-context factory. The required upstream design remains a KiCad-owned per-KIFACE preview factory returning an opaque token and copied values, with renderer/model/GAL/window pointers kept inside the owning editor. This remains a source audit, not a preview API implementation.


### 5. Latest upstream-master re-verification (2026-12-25)

The accepted production source pin and the newest upstream source are separate evidence sets:

- **Accepted production pin used by KUA exact-source validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest KiCad source mirror audited here:** [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond the accepted production pin.

This is a source-only audit of upstream master, not evidence that KUA has built or live-tested that newer KiCad revision. The accepted production pin remains the runtime evidence boundary.

#### 5.1 Footprint preview has a reusable exported KIFACE factory

The latest source retains a more concrete footprint-preview seam than a generic renderer proposal might suggest. `FOOTPRINT_PREVIEW_PANEL_BASE` is explicitly `APIEXPORT` and exposes a static `Create(wxWindow* parent, KIWAY&)` factory ([public base and methods](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/widgets/footprint_preview_widget.h)). The factory asks the PCB KIFACE to `CreateKiWindow(..., FRAME_FOOTPRINT_PREVIEW, ...)` and dynamically casts the returned wxWindow to the exported base ([cross-KIFACE factory implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/widgets/footprint_preview_widget.cpp)). PCBNew handles that frame ID by creating `FOOTPRINT_PREVIEW_PANEL::New` ([KIFACE window factory](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/pcbnew.cpp)); the concrete panel is a wx/GAL panel with an independently owned dummy board and view ([panel declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/footprint_preview_panel.h), [render/load/fit implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/footprint_preview_panel.cpp)).

In particular, `DisplayFootprint(const LIB_ID&)` loads the selected nickname/item through the current project's configured footprint-library adapter, renders it into the preview-owned board/view, and fits the viewport; resize handling performs a deferred refit after GAL resize. This is a genuine existing native factory for a **configured-library footprint preview**, not merely an internal panel class with no cross-KIFACE creation path.

However, `FOOTPRINT_PREVIEW_PANEL_BASE` is still a native C++ interface, not a KUA C ABI. Its virtual surface includes `wxString`, `std::map`, `std::shared_ptr<FOOTPRINT>`, `LIB_ID`, and raw `EDA_DRAW_PANEL_GAL*` / `BOARD*` values. A KUA adapter must not pass those types or pointers to extensions. A narrow host-side candidate is to call the exported factory inside the exact-build KUA host, restrict native calls to `DisplayFootprint(LIB_ID)`, `RefreshAll()` and copied scalar/color values, retain the native object only in a host-owned opaque preview record, and expose its child window only through the existing borrowed-wx-window contract. Never expose `GetCanvas()`, `GetBoard()`, `DisplayFootprints(shared_ptr<FOOTPRINT>)` or the base-class pointer through the C ABI.

This is a **candidate native-to-KUA mapping**, not an implemented KUA preview capability. Before adopting it, prove the exact symbols and RTTI/dynamic-cast path against the pinned production KIFACE binaries, test missing-PCB-KIFACE and failed-library-load behavior, and run resize/parent-destroy/editor-close/KIFACE-shutdown smoke in Eeschema and PCB Editor. The panel depends on the active project and configured footprint library table; it is not an arbitrary plugin-provider renderer.

#### 5.2 Symbol and schematic preview remain Eeschema-internal

The Eeschema `SYMBOL_PREVIEW_WIDGET` remains an unannotated implementation class compiled into the Eeschema module ([declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/widgets/symbol_preview_widget.h), [implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/widgets/symbol_preview_widget.cpp)). It constructs the unannotated `SCH_PREVIEW_PANEL`, owns an internal schematic GAL view/painter, copies a library symbol and fits it to the preview. The `SCH_PREVIEW_PANEL` constructor itself creates an empty `SCH_VIEW(nullptr)` and renderer; it is not a document-load or exported preview-context API ([declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_preview_panel.h), [implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_preview_panel.cpp)). The current Eeschema `CreateKiWindow` switch has no matching symbol-preview factory; it does expose `FRAME_SCH_VIEWER`, but that creates a full viewer frame rather than an embeddable preview-context handle with an in-memory content-load contract. Schematic and symbol preview therefore still need a KiCad-owned exported/frame-scoped preview factory with explicit content-copy and lifetime semantics.

#### 5.3 Updated delivery order

The source evidence suggests refining the proposed sequence:

1. **Footprint preview first:** validate the existing `FOOTPRINT_PREVIEW_PANEL_BASE::Create` cross-KIFACE seam in the exact KUA host and expose only a KUA handle, `LIB_ID`-based load, refresh and borrowed child window. If the binary/lifetime tests fail, request an explicit KiCad-owned C-compatible/frame service instead.
2. **Symbol preview next:** request a KiCad-owned Eeschema KIFACE factory; do not link the extension to `SYMBOL_PREVIEW_WIDGET` or `SCH_PREVIEW_PANEL`.
3. **Schematic and full-board previews later:** add native snapshot/import paths and independently owned views only after the simple library-preview contexts pass all document/selection/undo isolation and cleanup tests.

No preview C ABI, runtime behavior, source pin or root checklist item changes in this audit.


### 6. Current KiCad master re-verification (2026-12-25)

The previous section 5 audit ended at source mirror commit **0ddb26684c89ade26b0667bcb0920ddc01bd20d7**. The current master tip is now [**d51e9b12d9b4faa595033c7013ee7b1300b05f2f**](https://github.com/KiCad/kicad-source-mirror/tree/d51e9b12d9b4faa595033c7013ee7b1300b05f2f). The accepted production pin used by KUA exact-source validation remains **984d9ebb915cfca766b15527c391174a8afaab23**; this is an upstream-source review only.

- The current tip is **69 commits / 191 changed files** beyond the accepted production pin.
- The delta from the prior audited tip **0ddb26684c89ade26b0667bcb0920ddc01bd20d7** to current master is **three commits / 33 changed files**: [**f1071ac5732b8f95982ed0d2360ede483bc5fa6c**](https://github.com/KiCad/kicad-source-mirror/commit/f1071ac5732b8f95982ed0d2360ede483bc5fa6c), “pcbnew: remove a tuning pattern when its last track is deleted”; [**e3efa3e925e51ac46897204142e0c7146b124539**](https://github.com/KiCad/kicad-source-mirror/commit/e3efa3e925e51ac46897204142e0c7146b124539), “resolve text variables everywhere a field's URL is opened”; and [**d51e9b12d9b4faa595033c7013ee7b1300b05f2f**](https://github.com/KiCad/kicad-source-mirror/commit/d51e9b12d9b4faa595033c7013ee7b1300b05f2f), “pcbnew: remove a microvia stack when its last via is deleted”.
- The first commit changes PCB commit/generator cleanup, global deletion and its QA test. The second changes field URL resolution in dialog/property UI paths. The third changes only `pcbnew/generators/pcb_via_stack.h`, declaring that a microvia-stack generator requires members. **None of these three commits changes a preview widget, preview panel, preview renderer, KIFACE preview factory or preview-specific CMake source list.** No preview-related path appears in the 33-file delta.

#### 6.1 Footprint preview factory remains the only exported native preview seam

The current declarations and implementations were checked directly at **d51e9b**. The only commit after `e3efa3e` changes `pcbnew/generators/pcb_via_stack.h`, so these preview declarations, implementations and CMake paths are unchanged:

- [FOOTPRINT_PREVIEW_PANEL_BASE](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/include/widgets/footprint_preview_widget.h) remains explicitly **APIEXPORT** and exposes **Create(wxWindow*, KIWAY&)**, **DisplayFootprint(const LIB_ID&)**, **RefreshAll()**, **GetCanvas()** and **GetBoard()**.
- [FOOTPRINT_PREVIEW_PANEL_BASE::Create](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/common/widgets/footprint_preview_widget.cpp) asks **KIWAY::KiFACE(KIWAY::FACE_PCB)** to create **FRAME_FOOTPRINT_PREVIEW** and then **dynamic_cast**s the returned wxWindow to the exported base.
- The concrete [FOOTPRINT_PREVIEW_PANEL](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/pcbnew/footprint_preview_panel.h) remains owned by PCBNew. Its [constructor and library-load implementation](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/pcbnew/footprint_preview_panel.cpp) use a preview-owned dummy BOARD and separate view; **DisplayFootprint(LIB_ID)** loads through the current project's configured footprint-library adapter and refreshes/fits the private preview.

This confirms a real configured-project footprint-preview seam exists. It does **not** make the C++ base an extension ABI: its virtual surface still exposes wxString, std::map, std::shared_ptr<FOOTPRINT>, LIB_ID, EDA_DRAW_PANEL_GAL*, BOARD* and color references. An acceptable KUA adapter would have to remain inside the exact-build host, keep the base and all native pointers in a host-owned opaque record, and expose only a KUA preview handle, bounded UTF-8 LIB_ID load, copied scalar/color values, refresh and an existing borrowed child-window handle. It must not forward the base pointer or its C++ values to separately built extensions. Exact packaged symbol/RTTI availability and all failure/parent-destruction/editor-close/KIFACE-shutdown cases still require live validation before implementation.

#### 6.2 Symbol and schematic preview remain internal to Eeschema

- [SYMBOL_PREVIEW_WIDGET](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/eeschema/widgets/symbol_preview_widget.h) remains an unannotated wxPanel subclass. Its [implementation](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/eeschema/widgets/symbol_preview_widget.cpp) creates its own SCH_PREVIEW_PANEL, copies/loads a symbol through the project library adapter and fits it to the independent canvas, but exposes native C++ pointers and is compiled into Eeschema.
- [SCH_PREVIEW_PANEL](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/eeschema/sch_preview_panel.h) remains an unannotated EDA_DRAW_PANEL_GAL subclass.
- Eeschema's [CreateKiWindow switch](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/eeschema/eeschema.cpp) exposes FRAME_SCH_VIEWER, which constructs a full SYMBOL_VIEWER_FRAME; it does not add a reusable embeddable symbol-preview factory or preview-context handle.

KiCad global C++ visibility remains hidden ([top-level CMake](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/CMakeLists.txt)); explicit APIEXPORT declarations therefore remain material. The footprint preview base is an exported same-build C++ seam, not a version-independent KUA contract. Symbol/schematic previews still need a KiCad-owned Eeschema factory/service.

#### 6.3 Updated disposition

The current-master delta does not alter the previous recommendation:

1. Validate the existing exported footprint-preview factory in the exact KUA host first, without forwarding its C++ interface or pointers through the C ABI.
2. Request a KiCad-owned Eeschema preview factory for library symbols.
3. Defer arbitrary schematic and full-board preview contexts until independently owned model snapshots, renderers and teardown paths are available.

No preview C ABI, runtime behavior, source pin or root #3 / consumer #31 acceptance checkbox changes in this re-verification. It does not claim that KUA has built or live-tested KiCad master **d51e9b**.

### 7. Latest KiCad master re-verification — Windows 3D file preview is a separate path (b720909, 2026-12-26)

Section 6 audited the EDA preview factories through KiCad source mirror master **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**. Current upstream master is **b720909b6cf1e733af35e37b4d6fc0b513bb8731**. The accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The source compare from d51e9b to b720909 contains **10 commits / 22 changed paths**. Two changed paths contain “preview” or affect 3D preview/rendering; neither adds or changes an Eeschema symbol/schematic preview widget or the PCB footprint preview factory:

#### 7.1 Windows 3D model file-preview handler

Commit [e50cb19](https://github.com/KiCad/kicad-source-mirror/commit/e50cb19c08df241172a390c76ebb6fcd1e47866f) changes only the lighting setup in [`KICAD_3D_PREVIEW_HANDLER::InitializeOpenCascadeComponents()`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp#L405-L430): it replaces the default headlight with directional key/fill lights and ambient lighting so off-axis faces are distinguishable.

This class is the Windows shell `IPreviewHandler` for opening a **3D model file** in a host-provided native `HWND`. Its `LoadAndDisplay3DContent()` creates the OpenCascade window/view and asynchronously imports a model file path. The changed code is therefore a platform file-preview integration and its private 3D rendering setup. It is not a factory for an Eeschema library-symbol preview, schematic preview context or PCB editor footprint-preview panel; it exposes no KUA extension callback, opaque preview handle or C ABI.

#### 7.2 Board 3D-rendering plug correction

Commit [6215791](https://github.com/KiCad/kicad-source-mirror/commit/6215791ea05a7bbf2da45a9db92dd4daa6943b4f) changes [`RENDER_3D_OPENGL::backfillPostMachine()`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/3d-viewer/3d_rendering/opengl/create_scene.cpp#L461-L470). It skips generating a hole plug when `plugR <= holeOuterR`, avoiding a coincident shell/Z-fighting case for holes without post-machining. This is board 3D scene construction, not a 2D GAL preview widget or a new preview-context API.

#### 7.3 EDA preview factories remain at the section 6 boundary

The remaining changed paths in the d51e9b → b720909 delta cover the PCB collision-query API, DRC exclusion-marker restoration, PCB Calculator and toolbar behavior. None changes:

- [`FOOTPRINT_PREVIEW_PANEL_BASE`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/include/widgets/footprint_preview_widget.h#L115-L163) or its [PCB `CreateKiWindow` factory implementation](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/common/widgets/footprint_preview_widget.cpp#L146-L161). It remains the only explicitly exported EDA footprint-preview C++ seam, and it remains same-build C++ with native types—not a C extension ABI.
- Eeschema [`SYMBOL_PREVIEW_WIDGET`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/widgets/symbol_preview_widget.h), which remains an unannotated wxPanel subclass compiled into Eeschema.
- [`SCH_PREVIEW_PANEL`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/sch_preview_panel.h), which remains an unannotated GAL panel rather than an exported preview factory.

The Windows COM preview handler and board 3D scene renderer must not be used as evidence that KiCad now exports a reusable EDA preview provider. The section 6 disposition is unchanged: KUA may first validate the existing footprint preview base inside the exact-build host behind an opaque handle; symbol/schematic previews still require an Eeschema-owned factory; arbitrary schematic and full-board preview contexts remain deferred.

This is source-only re-verification against KiCad master `b720909`. It changes no KUA preview ABI/runtime, accepted production pin or root #3 / consumer #31 acceptance checkbox, and does not claim that KUA has built or live-tested that upstream revision.


### 8. Current KiCad master re-verification — `1ed62b5` (2026-12-26)

The previous preview audit ended at KiCad source-mirror master
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current upstream master is
[`1ed62b5336bb1915348f6e3bf1c2b564a0921b46`](https://github.com/KiCad/kicad-source-mirror/tree/1ed62b5336bb1915348f6e3bf1c2b564a0921b46).
The accepted KUA production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison from `b720909` to `1ed62b5`](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46)
contains **18 commits / 37 changed paths**. The Eeschema changes include
group-aware move/rotate/mirror and connectivity cleanup in the native edit
tools, sheet-pin/no-connect matching, PADS/Target 3001 import fixes, and a
CLI-job change that loads project symbol libraries before applying variants.
The latter is an export-job library-loading correction; it is not a preview
factory, preview-context API, or provider registration route.

**None of the 37 changed paths touches the EDA preview path**:
`include/widgets/footprint_preview_widget.h`,
`common/widgets/footprint_preview_widget.cpp`,
`pcbnew/footprint_preview_panel.h/.cpp`,
`eeschema/widgets/symbol_preview_widget.h/.cpp`,
`eeschema/sch_preview_panel.h/.cpp`, the Eeschema/PCB `CreateKiWindow`
factories, or their relevant CMake source lists. The earlier `b720909`
review of the Windows 3D file-preview handler and board 3D scene lighting
therefore remains a separate integration path and is not evidence of a new
embeddable EDA preview service in this later delta.

#### 8.1 Disposition unchanged

- The exported `FOOTPRINT_PREVIEW_PANEL_BASE::Create(wxWindow*, KIWAY&)`
  remains a same-build C++ seam whose virtual methods expose wxWidgets,
  STL and KiCad-native types. It may be called only inside the exact-build
  KUA host and retained behind a host-owned opaque preview record; those
  C++ objects and pointers must not cross the C ABI.
- Symbol/schematic preview still requires an Eeschema-owned factory or
  service with copied-content, independent-view, GUI-thread and teardown
  contracts. The unannotated internal widgets are not extension APIs.
- Exact-build symbol/RTTI availability, failed library loads, borrowed-child
  lifetime, resize, parent destruction, editor close and KIFACE shutdown
  still require live validation before adopting even the footprint path.

This is source-only re-verification against KiCad master `1ed62b5`. It adds
no KUA preview operation or runtime behavior, changes no accepted source pin,
and changes no root #3 / consumer #31 acceptance status.

---


### Current KiCad master re-verification — b221dae (2026-12-27)

The prior preview-source re-verification ended at KiCad source mirror b720909b6cf1e733af35e37b4d6fc0b513bb8731. Current upstream master is b221dae1030be378ecad4850ce568f31275511ba. The exact [compare](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...b221dae1030be378ecad4850ce568f31275511ba) contains **20 commits / 42 changed paths**.

The changed paths include schematic edit/move/selection tools and other editor/CLI/board fixes, but do **not** include the native preview implementations or their Eeschema/PCB source-list files:

- eeschema/widgets/symbol_preview_widget.h/.cpp
- eeschema/sch_preview_panel.h/.cpp
- eeschema/widgets/sch_design_block_preview_widget.h/.cpp
- pcbnew/widgets/pcb_design_block_preview_widget.h/.cpp
- pcbnew/footprint_preview_panel.h/.cpp
- eeschema/CMakeLists.txt or pcbnew/CMakeLists.txt

The top-level KiCad CMakeLists.txt did change, but it still sets CMAKE_CXX_VISIBILITY_PRESET "hidden" and CMAKE_VISIBILITY_INLINES_HIDDEN ON at lines 297–298. The symbol/schematic preview widget declarations remain ordinary unannotated classes compiled into the Eeschema KIFACE. No KIFACE preview factory, exported symbol/schematic preview interface, or C ABI preview service was introduced by this upstream interval.

#### Native interaction is already implemented by the renderer

The existing widgets are the correct visual and input target, not a static renderer. This is also the exact widget used by KiCad's own symbol-browser panel: Eeschema's `PANEL_SYMBOL_CHOOSER` constructs `SYMBOL_PREVIEW_WIDGET` directly and calls `DisplaySymbol()` with the selected library ID, unit and body style. The native browser therefore uses the same component Blocks should embed, rather than a different renderer.

- SYMBOL_PREVIEW_WIDGET creates its own SCH_PREVIEW_PANEL; the panel creates a private SCH_VIEW, attaches it to its GAL, owns an SCH_PAINTER, and creates KIGFX::WX_VIEW_CONTROLS.
- SCH_DESIGN_BLOCK_PREVIEW_WIDGET uses the same native SCH_PREVIEW_PANEL stack for the design-block schematic.
- WX_VIEW_CONTROLS installs native mouse-wheel and pan-gesture handlers. Its state machine includes DRAG_PANNING and DRAG_ZOOMING; the shared EDA_DRAW_PANEL_GAL view-controls path supports normal KiCad pan/zoom behavior, including wheel and platform gesture input.

This is the desired interaction model: each preview owns an independent GAL view/camera, and the renderer processes pointer, wheel and gesture input itself. KUA/Blocks should not synthesize pan/zoom transforms on a bitmap, capture the active editor canvas, or implement a second input controller. Native fit-to-content remains part of the preview widget's initial load/resize behavior; the service should also expose a preview-scoped fit/reset operation.

Pinned current-master sources:

- [PANEL_SYMBOL_CHOOSER constructs the same SYMBOL_PREVIEW_WIDGET used by KiCad's symbol chooser](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/widgets/panel_symbol_chooser.cpp#L508-L534) and [loads the selected LIB_ID/unit/body style into it](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/widgets/panel_symbol_chooser.cpp#L698-L699).
- [SYMBOL_PREVIEW_WIDGET declaration](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/widgets/symbol_preview_widget.h) and [construction of the native preview panel](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/widgets/symbol_preview_widget.cpp#L38-L130).
- [SCH_PREVIEW_PANEL private GAL/view/painter and view-controls setup](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/sch_preview_panel.cpp#L41-L78).
- [SCH_DESIGN_BLOCK_PREVIEW_WIDGET declaration](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/widgets/sch_design_block_preview_widget.h) and [native design-block load/render path](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/widgets/sch_design_block_preview_widget.cpp).
- [WX_VIEW_CONTROLS native panning/zooming states and event declarations](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/include/view/wx_view_controls.h) and [mouse-wheel, drag and pan-gesture handling](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/common/view/wx_view_controls.cpp).
- [KiCad hidden C++ visibility settings](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/CMakeLists.txt#L297-L298).

#### Required integration remains a KiCad-owned factory

The source evidence confirms that the preview renderer and interaction already exist; the missing piece is a supported way for an independently loaded extension to obtain and control those native widgets. KUA must not include/link the unexported Eeschema classes or rely on private symbol lookup. KiCad needs to expose a per-KIFACE preview factory/service that:

1. Creates the existing native symbol, schematic and PCB preview widget implementations as children of a caller-supplied native parent, each with a separate preview-owned model/view/GAL lifecycle.
2. Loads a symbol by copied library identity (nickname/item, unit/body style), a schematic implementation by an owned file/snapshot identity, and a PCB layout by an owned board/file identity. The schematic path must preserve the design-block hierarchy; the board path must render a separate board snapshot.
3. Returns only an opaque preview handle and a KUA-tracked child-window handle. Native renderer/model/GAL/wxWindow pointers stay inside KiCad and the KUA host adapter.
4. Preserves native wheel, drag, touchpad and keyboard interaction, and supports preview-scoped fit/reset plus copied center/scale/viewport state without touching the active editor's camera, document, selection, modified flag or undo history.
5. Invalidates the preview handle and releases its model/view/painter on explicit destroy, parent destruction, editor reset and KIFACE shutdown.

The footprint-only KUA API is implemented on the active feature branch against the repository's existing exact-source pin. It uses the exported `FOOTPRINT_PREVIEW_PANEL_BASE` factory and never forwards its C++ interface across the extension ABI. This does **not** provide the symbol, schematic, full-board or complete design-block renderer requested by Blocks. Those preview contexts remain not implemented and still require appropriate Eeschema/PCB factories. This audit is source-only: it does not claim that KUA has built or live-tested KiCad master b221dae, and it does not close root #3 / consumer #31 preview acceptance.

#### KUA footprint-preview implementation slice

The KUA host adapter now consumes the existing exported footprint factory for the exact pinned KiCad build:

- `KUA_EditorApi::ui_footprint_preview_create(editor_frame, parent)` creates a native child through `FOOTPRINT_PREVIEW_PANEL_BASE::Create(parent, *kiway)`. The host verifies that the parent is a live tracked window belonging to the supplied editor frame and that the request is made on the GUI thread.
- The host keeps `FOOTPRINT_PREVIEW_PANEL_BASE*` in a private map associated with the tracked child-window handle. No KiCad C++ object or pointer appears in the C ABI.
- `ui_footprint_preview_display(preview, library_nickname, footprint_name)` loads a configured `LIB_ID` through the native preview's own project library adapter and fits it to the preview's separate GAL view.
- `ui_footprint_preview_refresh(preview)` requests a native repaint. Wheel zoom and drag panning remain owned by the native PCB preview panel; the extension can position, size, lay out, observe and destroy the child through existing KUA window methods.

The panel is parent-owned and its internal FPHOLDER board/view are separate from the active PCB Editor board. KUA invalidates the association on child-window destruction, parent/frame teardown and host shutdown. The implementation is intentionally limited to one footprint at a time; it does not accept a live active-board pointer or display a full board snapshot.

The C++ `editor_client` wrapper and a buildable C11 extension example exercise the opaque handle flow. Portable CI checks the public ABI/table layout and C++ wrapper contract. The exact-source Linux job is the required compile/runtime gate for the call into KiCad's exported base interface. Passing the source-level contract tests alone is not evidence that the packaged KiCad export is usable.

The remaining native preview requirement is unchanged: Eeschema needs an exported symbol/schematic factory, and PCBNew needs a separate full-board/design-block snapshot factory. Until those renderer contexts exist behind safe host-owned adapters, Blocks must not substitute a single footprint preview for a complete block.

<a id="native-library-browser-integration-point"></a>

## Native library-browser integration point

**Status:** source audit and upstream API proposal; no KUA browser/provider API is implemented by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400) (the same pinned source used by the repository's exact-source validation workflow).  
**Scope:** #31, section 7 — native library-browser integration.

### Decision

KiCad has reusable library-tree, search, chooser and preview implementations, but the inspected source does **not** expose a complete, safe provider extension point for a separately loaded KUA native extension.

Do not directly bind KUA to `LIB_TREE`, `LIB_TREE_MODEL_ADAPTER`, `PANEL_SYMBOL_CHOOSER`, `PANEL_FOOTPRINT_CHOOSER`, `PANEL_DESIGN_BLOCK_CHOOSER`, the editor-specific tree adapters, or `SYMBOL_PREVIEW_WIDGET`. Their declarations are visible in source headers, but the classes are not marked with an export annotation and their out-of-line implementation is built into KiCad's hidden-visibility `common` or editor KIFACE targets. A public header is not proof that the corresponding constructor, vtable or methods are dynamically linkable.

There are two useful, narrower source-level building blocks:

- `LIB_TREE_ITEM` is marked `APIEXPORT` and defines a generic library-item metadata interface. It does not register a provider, own a browser model, or solve item identity and lifetime across an extension boundary. Its virtual interface uses KiCad/wxWidgets C++ types and therefore is not a version-independent binary contract.
- `FOOTPRINT_PREVIEW_PANEL_BASE` is marked `APIEXPORT` and has a Kiway-backed factory. It is a footprint-renderer interface, not a generic library provider; its virtual interface exposes native C++ objects such as `BOARD` and `FOOTPRINT`. The higher-level `FOOTPRINT_PREVIEW_WIDGET` itself is not marked for export.

The appropriate next step is an **upstream KiCad-owned provider interface** for library-browser records, query/search, previews and item actions. KUA should bind that interface only after KiCad exposes and documents it. KUA should not create a parallel library model or a KUA-owned shared provider registry.

### 1. Source audit

#### Visibility and build boundary

The audited KiCad top-level CMake configuration sets `CMAKE_CXX_VISIBILITY_PRESET` to `hidden` and hides inline visibility. The `kicommon` target also explicitly sets hidden visibility. Exported classes/functions must therefore opt in through an export macro such as `APIEXPORT` or `KICOMMON_API`.

The generic `lib_tree_model_adapter.cpp` and `design_block_tree_model_adapter.cpp` implementations are listed in KiCad's `common` sources. Symbol chooser and symbol preview implementations are in `EESCHEMA_WIDGETS`, which is compiled into the Eeschema KIFACE object/module. These are native application implementation units, not an installed plug-in SDK.

| Component | Source observation | Reuse decision |
|---|---|---|
| `LIB_TREE_ITEM` | `APIEXPORT` abstract mix-in for library-item name, description, `LIB_ID`, fields and search terms. | Useful design precedent for item metadata only. Not sufficient for provider registration or a stable KUA-facing ABI. |
| `LIB_TREE_MODEL_ADAPTER` | No export annotation. Implements the `wxDataViewModel` search/model behavior; its public methods use `LIB_TREE_NODE`, `LIB_TREE_ITEM*`, `std::function` and other KiCad C++ types. | Do not call or subclass across the KUA module boundary. |
| `LIB_TREE` | No export annotation; a concrete `wxPanel` with an out-of-line constructor/destructor and direct dependencies on the adapter and internal tree nodes. | Do not construct or bind directly. Reuse its behavior only through a future upstream host-owned facade. |
| `PANEL_SYMBOL_CHOOSER`, `SYMBOL_TREE_MODEL_ADAPTER` | No export annotation; tied to `SCH_BASE_FRAME`, `SYMBOL_LIBRARY_ADAPTER`, symbol history, field editing and Eeschema-specific callbacks. | Eeschema implementation, not a general provider API. |
| `SYMBOL_PREVIEW_WIDGET` | No export annotation; compiled with the Eeschema KIFACE sources and takes `KIWAY`, `LIB_ID` and `LIB_SYMBOL` inputs. | Do not instantiate or link directly from KUA. |
| `PANEL_FOOTPRINT_CHOOSER`, `FP_TREE_MODEL_ADAPTER` | PCB-editor-specific chooser and tree adapter; no generic provider registration surface. | PCB Editor implementation, not a shared provider API. |
| `FOOTPRINT_PREVIEW_WIDGET` | The widget class is not marked for export. Its lower-level `FOOTPRINT_PREVIEW_PANEL_BASE` is marked `APIEXPORT` and can create a native footprint preview through Kiway. | A possible future footprint-preview backend after exact binary/export and lifecycle validation; not a provider API. |
| `PANEL_DESIGN_BLOCK_CHOOSER`, `DESIGN_BLOCK_TREE_MODEL_ADAPTER` | Reuse the same library tree, but bind it to the native design-block library adapter, design-block pane, tool context menu and KiCad's own design-block records. | Useful upstream implementation example, not a plug-in-supplied generic provider. |

#### Why the exported item interface is not enough

`LIB_TREE_ITEM` is the strongest candidate in the current code: its interface already describes a library-browser row, including a library identity, display metadata, chooser fields and search terms. However, the browser model around it is not exported. `LIB_TREE_MODEL_ADAPTER::DoAddLibrary()` accepts vectors of native `LIB_TREE_ITEM*`, but the adapter/model/node lifetime and the concrete view remain internal. The data interface also exposes `LIB_ID`, `wxString`, `std::vector<SEARCH_TERM>` and virtual C++ methods; those are not an ABI-neutral contract for independently built extensions.

Likewise, exported `LIBRARY_MANAGER_ADAPTER` is a library-table/IO loading abstraction. The symbol and footprint adapters derive from it inside their respective editor implementations. It does not provide browser-provider registration or a way to insert arbitrary plugin-owned result records into the native chooser.

The source-level annotations above identify candidates, not a promise that a symbol is exported by every packaged KiCad binary. Any future attempt to reuse an exported C++ surface still requires a package-specific dynamic-symbol check and exact-version compile/runtime validation.

#### Existing KIAPI library data commands are not a browser-provider extension point

The library API is a useful complement to the metadata interfaces above, but it solves a different problem from native browser provider registration. KiCad's common `API_HANDLER_LIBRARIES` registers `GetLibraryItems`, `GetLibraryStatuses`, `ReloadLibrary` and `GetItemsFromLibrary`. The latter returns serialized library item values using `google.protobuf.Any`; symbol and footprint variants are supplied by editor-KIFACE-specific adapter handlers, while the common design-block instance coordinates broader library loading.

These commands query and load entries from KiCad's existing library adapters. They do **not** accept arbitrary provider-owned records, expose `LIB_TREE_MODEL_ADAPTER::DoAddLibrary()` as a stable extension interface, register a plug-in with the native chooser, or provide provider-scoped lifecycle/unregistration. The C++ `LIBRARY_MANAGER_ADAPTER` and its editor-specific subclasses are not a version-independent C ABI.

KUA can reuse these data requests after a KiCad-owned in-process handler dispatcher exists, translating the returned `Any` values into a bounded C DTO set. That is separate from the proposed provider service below, which requires unique provider/item identities, provider-owned search results, previews/actions and automatic cleanup when a provider or editor unloads.

#### A generic extension-service registry is not the native browser-provider API

The generic extension-service registry proposed separately in [PR #103](https://github.com/Uhrendoktor/kicad-unstable-api/pull/103) solves extension-to-extension API discovery: a provider extension publishes a versioned callback table under a service ID, consumers find or observe availability, and the registry scopes registrations and borrowed API-table lifetime to extension owners. That mechanism can help two extensions discover one another's services, but it does not connect a provider to KiCad's native library browser.

These are three different layers:

| Mechanism | What it provides | What it does not provide |
|---|---|---|
| Existing native library KIAPI | Query/status/reload and serialized content for items in KiCad's configured library tables. | Arbitrary extension-owned records, provider registration or browser UI integration. |
| Generic KUA extension-service registry (PR #103) | Versioned in-process callback-table discovery and availability notifications between loaded KUA extensions. | A KiCad-owned consumer in LIB_TREE, native chooser rows, common search presentation, native preview contexts or provider context actions. |
| Required native library-browser provider service | KiCad-owned registration and lifecycle for provider records; search, result snapshots, native preview integration and context actions in the actual chooser/tree. | It should not define product-specific business policy or turn each extension into a native KiCad C++ object provider. |

Even if the generic service registry is merged, it must not be used as evidence that the #31 native browser-provider bullet is implemented. A future design could use a generic service table as an internal transport between extension modules, but KiCad still needs an explicit, owned bridge from that table to the native browser's query/presentation/preview/action lifecycle. The native browser contract remains KiCad-owned; do not make LIB_TREE_MODEL_ADAPTER consume arbitrary service registrations directly or expose its model pointers.

Pinned references: [common library handler registration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_libraries.cpp#L46-L65), [library names/status/reload/content queries](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_libraries.cpp#L81-L525), [symbol adapter handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch_libraries.cpp), and [footprint adapter handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_fp_libraries.cpp).

### 2. Proposed upstream provider API

KiCad should own the provider registry and the browser UI integration. The proposed contract is deliberately generic and should support symbol, footprint, design-block and future item kinds without embedding a Blocks/JLCPCB/Clippy data model.

#### Provider registration and identity

A provider registers a descriptor and a versioned callback table with the host's library-browser service. Registration returns an opaque token. The token scopes all requests, results, previews and actions to that provider.

Each record has a namespaced identity:

`(provider_id, item_id)`

`item_id` is an opaque, provider-stable string, not a pointer, row index, display name or `LIB_ID`. A record may optionally include a native KiCad `LIB_ID` when it really represents a normal KiCad library item; external/plugin-owned records must not be forced into that namespace.

The descriptor should declare provider ID, display name, API version, supported item kinds, capabilities and optional priority/category metadata. Provider IDs must be unique within the host registry. Multiple providers may expose the same visible name without colliding.

#### Search and result snapshots

The host sends a query request containing the search string, supported filters, requested page size and an opaque request ID. The provider returns a result snapshot containing:

- namespaced item IDs and item kind;
- group/category, display name and description;
- searchable terms and a bounded set of named display fields;
- optional native-library identity and a typed preview descriptor;
- an opaque next-page token when more results are available.

Queries should support cancellation and pagination. A result must be tied to the request/snapshot that produced it so a late response from a cancelled query cannot replace newer search results. The host owns global sorting, grouping and presentation policy; providers supply content and may expose optional ranking hints without taking over the shared search UI.

Provider callbacks that may perform IO or remote work must not block the GUI thread. The host must marshal result application and all wxWidgets/GAL mutations onto the owning editor GUI thread.

#### Preview content

The provider returns a typed preview descriptor rather than a native widget or renderer pointer. The first supported descriptor kinds should be:

1. a native-library reference that KiCad can resolve using its own library manager; or
2. a versioned, bounded native-content payload that KiCad's own symbol/footprint/design-block preview service can parse and render in an isolated preview context.

The host creates and owns the preview context, renderer, theme/render settings and cleanup. Preview rendering must not mutate the active project, document, editor view, selection or undo stack. Unsupported or malformed preview payloads produce a bounded placeholder/error state rather than a crash.

This separates provider-owned content from KiCad-owned rendering. It also leaves room for a later generic preview representation without making provider implementations depend on `SYMBOL_PREVIEW_WIDGET`, `FOOTPRINT_PREVIEW_WIDGET` or their internal child panels.

#### Context actions

A provider may return action descriptors for an item: provider-local action ID, label, enabled/disabled state and optional presentation metadata. The host builds the native context menu and passes the namespaced item ID plus an editor/document context snapshot to the provider when the action is invoked.

No `wxMenu*`, `LIB_TREE_NODE*`, `LIB_SYMBOL*`, `FOOTPRINT*` or editor C++ pointer crosses the provider ABI. A provider can request a supported host operation through a separate typed capability; the browser action callback is not a back door to mutate KiCad objects.

#### Lifetime, coexistence and shutdown

- Registration and unregistration are explicit and idempotent.
- Unregister cancels outstanding queries, prevents new callbacks, invalidates provider item/preview/action tokens and waits for in-flight callbacks to finish before the extension module can unload.
- Closing an editor, switching project or disabling an extension revokes the relevant editor/project-scoped provider state.
- Preview widgets and context menus are destroyed or detached before their provider token is revoked.
- Each provider owns its backing data and business rules. The host owns only registration, search orchestration, presentation, native preview contexts and safe callback dispatch.
- The host isolates provider errors and bounds result counts, field sizes, preview payload sizes and callback durations.

#### C-facing bridge for KUA extensions

If the upstream host chooses to support KUA-loaded native modules, the provider contract should be exposed through an append-only, size-checked C callback table, not by sharing KiCad C++ object layouts. The callback table should include provider metadata, query/cancel, item detail, preview payload, action enumeration/invocation and user-data lifetime hooks. Registration returns an opaque provider handle; all strings/bytes use explicit lengths; all results are value snapshots.

KiCad owns the authoritative provider registry. KUA may forward registration, cancellation and callback dispatch through its existing extension ABI once an upstream service exists, but must not build its own parallel registry or expose internal browser C++ pointers.

### 3. Acceptance tests for a future implementation

The upstream provider extension point should not be considered complete until these behaviors are exercised in real Eeschema and PCB Editor processes:

1. Register two independent providers that both return an item with the same display name; search, selection, context actions and preview remain namespaced and deterministic.
2. Return multi-page search results, cancel a query, and prove that late results from the cancelled request are ignored.
3. Render a native symbol and footprint preview and a provider-supplied preview payload; verify that preview interactions do not change the active design, selection, editor view or undo stack.
4. Invoke and dismiss provider actions; unregister while a menu is open and verify no callback reaches an unloaded extension.
5. Switch projects, close one editor while another remains open, disable one provider and shut down KIFACE; verify that only the correct provider scopes are invalidated.
6. Destroy a preview parent while a query or render is pending; verify stale handles are rejected and no callback touches a destroyed window.
7. Exercise provider failures, oversized/malformed results and callback reentrancy without hanging or crashing the editor.
8. Build the public C contract on Windows, macOS and Linux and run exact-source live-editor checks. Any reused exported KiCad C++ helper must be checked against the actual platform binaries, not inferred from a header annotation alone.

### 4. Recommended implementation boundary

| Layer | Responsibility |
|---|---|
| KiCad upstream | Public provider contract, authoritative registry, native search/tree UI, preview rendering and menu integration, provider lifetime and multi-editor/project scope. |
| KUA | Versioned C ABI bridge to an upstream provider service, if/when one exists; opaque handles, callback safety and GUI-thread dispatch. |
| Consuming plugin | Provider data, query policy, metadata, persistence, item-specific actions and product workflows. |

Until the upstream contract exists, the safe KUA deliverable is this source-backed proposal and a documented capability gap. Do not claim that the current native library tree or preview widgets are already available to KUA extensions.

### Source references (pinned KiCad revision)

- [Top-level visibility defaults](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)
- [kicommon hidden-visibility target](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/CMakeLists.txt#L470-L491)
- [common library-tree model source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/CMakeLists.txt#L1008-L1010)
- [Eeschema chooser/preview source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L348-L360)
- [Eeschema KIFACE object and module targets](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L685-L752)
- [APIEXPORT visibility macro](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/import_export.h)
- [LIB_TREE_ITEM](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/lib_tree_item.h)
- [LIB_TREE_MODEL_ADAPTER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/lib_tree_model_adapter.h)
- [LIB_TREE](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/widgets/lib_tree.h)
- [PANEL_SYMBOL_CHOOSER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/panel_symbol_chooser.h)
- [SYMBOL_TREE_MODEL_ADAPTER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_tree_model_adapter.h)
- [SYMBOL_PREVIEW_WIDGET](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/symbol_preview_widget.h)
- [FOOTPRINT_PREVIEW_WIDGET and exported FOOTPRINT_PREVIEW_PANEL_BASE](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/widgets/footprint_preview_widget.h)
- [PANEL_DESIGN_BLOCK_CHOOSER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/widgets/panel_design_block_chooser.h)
- [DESIGN_BLOCK_TREE_MODEL_ADAPTER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/design_block_tree_model_adapter.h)
- [Exported LIBRARY_MANAGER_ADAPTER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_manager.h)


### Candidate-source re-verification (2026-12-25)

The native browser/provider boundary was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

The key export/build facts remain unchanged:

- [`LIB_TREE_ITEM`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/lib_tree_item.h#L36-L60) remains `APIEXPORT`, but its virtual API exposes `LIB_ID`, `wxString`, `std::map`, `std::vector<SEARCH_TERM>` and C++ object lifetime. It is a metadata mix-in, not an ABI-neutral provider callback table.
- [`LIB_TREE_MODEL_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/lib_tree_model_adapter.h#L103-L125), [`LIB_TREE`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/widgets/lib_tree.h#L43-L66), [`PANEL_SYMBOL_CHOOSER`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/panel_symbol_chooser.h#L74-L98), and [`SYMBOL_TREE_MODEL_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_tree_model_adapter.h#L33-L57) remain unannotated implementation classes. The global hidden-visibility build remains enabled.
- [`SYMBOL_PREVIEW_WIDGET`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/symbol_preview_widget.h#L36-L70) remains unannotated, and the exported footprint preview base remains a native C++ API rather than a provider ABI.

#### New native library-table commands (not a provider extension)

The current source adds native library-table operations compared with the earlier `b7066f886375b186ca8fa469de3a6382f6bba400` audit:
- `GetLibraryTable`
- `AddLibraryTableEntry`
- `UpdateLibraryTableEntry`
- `DeleteLibraryTableEntry`
- `CreateLibrary`

They are registered only when `API_HANDLER_LIBRARIES` is constructed for the `DESIGN_BLOCK` dispatcher ([registration and routing rationale](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L47-L72)). The add/update/delete handlers edit a configured global or project `LIBRARY_TABLE` row, save the table and reload the affected table scope ([add](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L378-L455), [update](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L459-L543), [delete](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L546-L627)). `CreateLibrary` creates a backing native library through the library-manager adapter ([handler](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_libraries.cpp#L630-L705)).

This expands configuration-management coverage but does **not** make a plugin an arbitrary browser provider: these commands modify KiCad's configured library-table entries and backing native library files; they do not register extension-owned result records, add custom provider items to `LIB_TREE_MODEL_ADAPTER`, provide provider-scoped search snapshots/actions, or solve preview/provider lifetime. They are also in the broad native handler registry, not routed through the narrow per-KIFACE `HandleInternalApiRequest` allow-list described by the [request-boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary).

Therefore the original upstream requirement remains: KiCad must own the provider registry and native chooser/search/presentation/preview/action lifecycle. KUA can bridge it only after a stable KiCad-owned service exists. This addendum is source audit only; no provider API or root checklist item is marked implemented.


### 8. Latest upstream-master re-verification (2026-12-25)

The accepted production source pin and the newest upstream source are separate evidence sets:

- **Accepted production pin used by KUA exact-source validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest KiCad source mirror audited here:** [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond the accepted production pin.

This is a source-only audit of upstream master. It is not evidence that KUA has built or live-tested that newer KiCad revision; the accepted production pin remains the runtime evidence boundary.

#### 8.1 Native library commands manage configured tables and their contents

The current native `API_HANDLER_LIBRARIES` registers `GetLibraryItems`, `GetLibraryStatuses`, `ReloadLibrary` and `GetItemsFromLibrary`. Its `DESIGN_BLOCK` dispatcher additionally registers `GetLibraryTable`, `AddLibraryTableEntry`, `UpdateLibraryTableEntry`, `DeleteLibraryTableEntry` and `CreateLibrary` ([handler registration and routing rationale](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/api/api_handler_libraries.cpp), [command schemas](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/commands/library_commands.proto)).

These operations query loaded contents and statuses, reload configured libraries, and edit global/project library-table entries. They do not register an extension-owned browser provider or contribute custom result/tree nodes. The same proto file contains a `SearchLibraries` message, but the latest source has no `registerHandler<SearchLibraries>` registration or corresponding `API_HANDLER_LIBRARIES` implementation; the message declaration alone is not an implemented callable command.

The typed `PlaceSymbolFromLibrary` and `PlaceFootprintFromLibrary` requests are also native API-server handlers ([Eeschema handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp), [PCB handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp), [schematic/board command schemas](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto)). They place an item by `LIB_ID` through the configured symbol/footprint library adapters. This is useful native placement capability, but it does not let a third-party plugin supply a virtual library or custom browser provider.

#### 8.2 Distinguish IO-format plugins from browser providers

The exported `LIBRARY_MANAGER_ADAPTER` is documented as the interface used by KiCad classes that load native library IO plugins and return concrete symbol/footprint/design-block objects ([adapter declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/libraries/library_manager.h)). It is a same-build C++ library-loading abstraction; the current source provides no extension-facing provider registration contract for `LIB_TREE_MODEL_ADAPTER`, symbol chooser/tree UI, search result lifecycle or provider-owned actions. The API-server library handlers are also separate from the KIFACE `HandleApiRequest` allow-list ([request-boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary)).

#### 8.3 Updated disposition

The current master adds useful library-table management and configured-`LIB_ID` placement operations, but does not change the provider gap. KiCad still needs to own the authoritative provider registry, chooser/search/tree presentation, preview and action lifecycle, and multi-provider/project/editor cleanup contract. KUA can bridge that service through opaque handles and copied values once a supported native contract exists; it must not pretend that editing a library-table row or implementing an IO plugin is equivalent to registering a third-party browser provider.

No KUA provider API, runtime behavior, source pin or root checklist item changes in this audit.


### 9. Current KiCad master re-verification — d51e9b (2026-12-25)

The previous library-browser source audit ended at **0ddb26684c89ade26b0667bcb0920ddc01bd20d7**. Current KiCad source mirror master is **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**. The accepted production/runtime source pin used by KUA exact-source validation remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from 0ddb266 to d51e9b is **three commits / 33 changed paths**: tuning-pattern generator cleanup in PCB transactions, field URL resolution in UI/property presentation, and the PCB via-stack generator's member requirement. **None of the changed paths touches the native library-browser/provider boundary.** Specifically unchanged are:

- `include/lib_tree_item.h`, `include/lib_tree_model_adapter.h`, `include/widgets/lib_tree.h`, and `common/lib_tree_model_adapter.cpp`;
- `common/api/api_handler_libraries.cpp` and `api/proto/common/commands/library_commands.proto`;
- the Eeschema symbol chooser/tree/preview implementation sources and their CMake source-list entries;
- the common design-block chooser/tree adapter and the PCB footprint chooser/tree source-list entries.

#### 9.1 Library API handler registration remains unchanged

Current `API_HANDLER_LIBRARIES` registration still includes `GetLibraryItems`, `GetLibraryStatuses`, `ReloadLibrary` and `GetItemsFromLibrary`; the `DESIGN_BLOCK` dispatcher additionally registers `LoadAllLibraries`, `GetLibraryTable`, `AddLibraryTableEntry`, `UpdateLibraryTableEntry`, `DeleteLibraryTableEntry` and `CreateLibrary`.

The protobuf file still declares a `SearchLibraries` message, but current `api_handler_libraries.cpp` has **no `registerHandler<SearchLibraries>`** and no corresponding handler implementation. A message declaration alone is not a callable native command.

The table-management operations still modify KiCad's configured global/project library-table rows, save those tables and reload their configured scopes. The existing `GetLibraryItems` / `GetItemsFromLibrary` routes still query/load content through KiCad's configured native library adapters. They do not accept extension-owned result records or register an arbitrary provider with the native tree/chooser.

#### 9.2 Export and provider-lifetime boundary remains unchanged

- `LIB_TREE_ITEM` remains explicitly `APIEXPORT`, but is a native C++ metadata mix-in whose virtual methods expose `LIB_ID`, `wxString`, `std::map` and `std::vector<SEARCH_TERM>`. It does not own registration, model lifetime or provider unregistration.
- `LIB_TREE_MODEL_ADAPTER`, `LIB_TREE`, `PANEL_SYMBOL_CHOOSER`, `SYMBOL_TREE_MODEL_ADAPTER`, `PANEL_FOOTPRINT_CHOOSER` and the design-block tree/chooser remain implementation classes without an extension-facing provider callback table.
- KiCad's hidden C++ visibility and the placement of these implementations in `common` or editor KIFACE targets continue to make a source header insufficient evidence of an independently loadable extension ABI.
- The separate exported footprint preview base remains a native C++ preview seam, not a generic provider registration route. The current delta introduces no additional preview/provider factory.

The earlier recommendation is unchanged: KiCad must own the authoritative provider registry, search/tree presentation, preview and action lifecycle, and multi-provider/project/editor cleanup. KUA may bridge that service through opaque handles and copied values only after a stable KiCad-owned provider contract exists. Do not equate native library-table CRUD, native IO-format plugins or configured-`LIB_ID` placement with plugin-supplied browser-provider registration.

This is source-only re-verification. It does not change the accepted production pin, KUA ABI/runtime, or root #3 / consumer #31 acceptance state. The native library-browser/provider capability remains unimplemented; no claim is made that KUA has built or live-tested KiCad master `d51e9b`.


### 10. Current KiCad master re-verification — `1ed62b5` (2026-12-26)

The previous library-browser audit ended at KiCad source-mirror master
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current upstream master is
[`1ed62b5336bb1915348f6e3bf1c2b564a0921b46`](https://github.com/KiCad/kicad-source-mirror/tree/1ed62b5336bb1915348f6e3bf1c2b564a0921b46).
The accepted KUA production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison from `b720909` to `1ed62b5`](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46)
contains **18 commits / 37 changed paths**. One adjacent Eeschema change,
in `eeschema/eeschema_jobs_handler.cpp`, waits for the configured symbol
library adapter before applying CLI job variants. It corrects library
resolution for export jobs; it does not add a provider callback, native
browser result, search registration, or chooser lifecycle.

**None of the 37 changed paths touches the native library-browser/provider
surface**: `include/lib_tree_item.h`,
`include/lib_tree_model_adapter.h`, `include/widgets/lib_tree.h`,
`common/lib_tree_model_adapter.cpp`,
`common/api/api_handler_libraries.cpp`,
`api/proto/common/commands/library_commands.proto`, the Eeschema symbol
chooser/tree adapter, the PCB footprint chooser/tree adapter, the common
design-block chooser/tree adapter, or their relevant CMake source lists.
The previous finding therefore remains unchanged: native library-table CRUD
and configured-library item queries are not extension-owned provider
registration. A protobuf message declaration without a registered handler
is not a callable search API.

#### 10.1 Disposition unchanged

KiCad still needs to own the authoritative provider registry and define:
provider registration/unregistration; stable provider and item identity;
copied search/result metadata; common chooser/tree/search integration;
provider-scoped previews and actions; and project/editor/plugin shutdown
ordering with multiple providers. KUA can bridge such a service only after
that native contract exists, using opaque handles and copied values.

This is source-only re-verification against KiCad master `1ed62b5`. It adds
no KUA provider API or runtime behavior, changes no accepted source pin,
and changes no root #3 / consumer #31 acceptance status.

---

<a id="native-windows-and-macos-production-proxy-validation"></a>

## Native Windows and macOS production-proxy validation

**Status:** source-backed validation proposal. This document does not claim that a full KUA production proxy has been built or loaded on Windows or macOS. Root issue [#3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3) remains open until the acceptance gates below pass.

**KiCad source inspected:** `984d9ebb915cfca766b15527c391174a8afaab23`, the source revision currently pinned by the active nightly-validation work. The upstream CMake and CI structure cited below is from that exact revision.

### 1. What current CI proves—and what it does not

The KUA workflow has two distinct levels of validation:

| Gate | Platforms | What it proves |
|---|---|---|
| `native-loader` matrix | Ubuntu, Windows, macOS | Production `KIFACE_PROXY` adapter forwarding against the narrow test projection in `tests/native/test_kiface_contract.hpp`; public C ABI layout; unit/CTest suite; Python install/restore transactions; formatter and Sway where applicable. |
| `real-kicad-linux` | Linux only | Full proxy compilation against real pinned KiCad headers/compile flags, real GAL library linking, KIFACE module installation/loading in Eeschema and PCB Editor, live API smoke, diagnostics, graceful shutdown and original-module restoration. |

The workflow itself comments that the adapter matrix uses a narrow KIFACE projection and that the full HostApi implementation is compiled only against pinned real KiCad headers in the exact-source job. Therefore a green Windows/macOS adapter row is **not** evidence that the full `kiface_proxy.cpp` production module compiles, exports the correct loader entry point, resolves its imports or loads in the native editor.

The current Linux build tool is deliberately ELF-specific:
- `tools/build_real_kicad_proxy.py` accepts GNU/Clang-style compiler names, adds `-fPIC`, links with `-shared`, links the Linux `libkigal.so`, and writes an ELF `.kiface` module.
- Its post-link checks invoke `nm` and `readelf`, inspect `DT_NEEDED` and ELF RUNPATH, and compare unresolved mangled GAL symbols against `libkigal.so`.
- `tools/smoke_real_kicad.py` rejects every non-Linux platform and requires an X11 `DISPLAY`. It installs/restores Linux `.kiface` files and runs the editor binaries under the Linux process harness.

These are explicit platform restrictions, not a missing C ABI feature. The loader adapter has platform branches—Windows uses `LoadLibraryExW`, while macOS/Linux use `dlopen`—but the production build and live-smoke harness do not yet exercise those branches with real editor modules.

The original `export_wx_build_config.py` remains the Unix/`wx-config` metadata path; it is not the native MSVC solution. The Windows mismatch identified above has a separate implementation now: merged [PR #161](https://github.com/Uhrendoktor/kicad-unstable-api/pull/161) adds `tools/export_wx_build_config_native_cmake.py` and a small CMake probe that uses KiCad's pinned `cmake/FindwxWidgets.cmake` with the original single-config generator, compiler/toolchain, cache and vcpkg selection. It exports the CMake-selected wx version, port, include directories, definitions and concrete library paths into the same metadata schema consumed by KUA; it also resolves imported-target configuration mappings where applicable and fails closed on unknown/ambiguous triplet or linkage evidence. The CMake probe compares exported include/definition metadata against the matching Eeschema compile-command entry.

This exporter has passed its portable fake-finder/unit tests and the three-platform adapter/ABI/installer plus Sway matrix in exact PR run [#51766682863](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51766682863), and is merged as [`8b31c45`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/8b31c452003921ee47de9e3d6009ce1ae8744ea1). That is **exporter implementation and synthetic validation**, not a real native Windows KiCad build: the probe has not yet been run inside the upstream LTSC2022/MSVC/vcpkg build environment, so actual compiler, wx, import-library, CRT and runtime parity remains unproven. Do not claim native Windows production-proxy support from the portable exporter tests.

### 2. Upstream KiCad provides native build targets for both platforms

The pinned KiCad source already has native CMake module targets for both editor faces:
- `eeschema_kiface` is an `add_library(... MODULE)` target linked to KiCad's common/editor objects and wxWidgets.
- `pcbnew_kiface` is also a `MODULE` target linked to its common/editor libraries.
- The shared GAL implementation is the CMake `gal` target, with output name `kigal`; it is not inherently an ELF-only dependency.
- The upstream top-level CMake configuration enables `CMAKE_EXPORT_COMPILE_COMMANDS`, providing compile-command provenance from native Ninja builds.
- KiCad's KIFACE output suffix is platform-specific: Windows uses `CMAKE_SHARED_MODULE_SUFFIX` (normally `.dll`); non-Windows platforms use `.kiface`. In particular, macOS KIFACE modules are `.kiface`, even though ordinary KUA extension modules use their own platform-specific shared-library suffix.

The upstream CI files also show that the full KiCad build is not currently a generic hosted-runner build:
- Windows uses KiCad's custom LTSC2022/MSVC build image and runner tag, the KiCad builder environment, vcpkg, and Ninja.
- macOS uses the dedicated `kicad-macos` runner and the `kicad-mac-builder` CMake toolchain file.

This is strong evidence that the source and build system support native Windows/macOS KIFACE targets. It is not evidence that the same build can be reproduced by the current KUA Linux shell script or by an arbitrary GitHub-hosted runner without the matching dependencies and toolchain.

### 3. Recommended execution architecture

Use one native build environment per platform and keep the KiCad source, editor executable, runtime libraries and KUA proxy in the same provenance chain.

#### Preferred path: build and validate in the same native job

Run a Windows job with the pinned KiCad source under the same MSVC/vcpkg configuration used by upstream KiCad CI, and a macOS job with the pinned source under the matching AppleClang/toolchain configuration. Configure/build the editor modules and GAL in that environment, then build the KUA proxy using the exact same compiler, build configuration, generated headers and library outputs.

Prefer a CMake `MODULE` target for the KUA proxy over extending the current hand-written Linux linker command. The target should:
1. Consume the selected editor's exact compile definitions, include directories, compiler ABI options and wx configuration from the matching KiCad build.
2. Use the native module naming and linker semantics: `_eeschema.dll` / `_pcbnew.dll` on Windows; `_eeschema.kiface` / `_pcbnew.kiface` on macOS.
3. Link the proxy's direct GAL references to the matching build's `gal`/KIGAL output—using its Windows import library or macOS dynamic library as appropriate.
4. Set the loader search path/install-name behavior to match that build's runtime layout. Do not copy the Linux `$ORIGIN/../common/gal` RUNPATH logic to Windows or macOS.
5. Embed the exact KiCad source SHA and toolchain/build metadata in the output diagnostics.

This avoids building against one KiCad/wx installation and attempting to load into another. It also avoids inventing per-platform link flags from Linux ELF assumptions.

#### Alternative: immutable native developer-kit artifacts

If the native KiCad build is too expensive to repeat in every KUA PR, publish a per-platform developer-kit artifact from a successful full KiCad source build. Key it by the full KiCad source SHA, package/build version, compiler/toolchain identity, architecture, build configuration and wx ABI. It must include the matching:
- KiCad source tree or exact source archive;
- generated headers and `CMakeCache.txt`;
- `compile_commands.json` or exported target metadata;
- editor binaries and original KIFACE modules;
- GAL library plus required import libraries/runtime dependencies;
- build and signing provenance.

The KUA job must reject an artifact with a mismatched source SHA, compiler, architecture, wx version/port, debug/release mode or runtime ABI. Do not treat a nightly package version string alone as proof that the C++ build inputs match.

### 4. Platform-specific build and load checks

| Platform | KIFACE form | Static/load preflight | Runtime and signing checks |
|---|---|---|---|
| Windows | `.dll` | Verify `KIFACE_1` is exported with `dumpbin /EXPORTS` or `llvm-readobj`; inspect `/DEPENDENTS` and `/IMPORTS`; verify the correct wxWidgets and MSVC runtime dependencies. | Load each proxy through the native KiCad process/loader path (`LoadLibraryExW` + `GetProcAddress` semantics); initialize both editors; verify forwarding, diagnostics, graceful close and module restoration. Run an additional build with `KICAD_WIN32_VERIFY_CODESIGN=ON` only if that configuration is part of the target distribution, and sign the proxy with a test/trusted certificate before loading. |
| macOS | `.kiface` | Verify architecture with `lipo -info`; inspect `KIFACE_1` and undefined symbols with `nm`; inspect dependent libraries and install names with `otool -L`; check bundle-relative rpaths. | Place the proxy only in a disposable KiCad.app build/bundle, sign the changed nested code and bundle in dependency order, verify with `codesign --verify --deep --strict`, launch the app and both editors, then verify diagnostics, graceful close and restoration. |
| Linux baseline | `.kiface` | Keep current `nm`/`readelf` checks, source fingerprint and GAL import audit. | Keep Xvfb editor smoke and graceful shutdown. This remains the known-good platform path, not a substitute for the two native gates above. |

#### macOS signing

Replacing a KIFACE inside `KiCad.app/Contents/PlugIns` invalidates the bundle's existing signature. For a disposable CI bundle, ad-hoc signing can test local loadability, but it does not restore Developer ID trust or provide notarization. KiCad's pinned `SignMacOS.cmake` explicitly warns that `codesign --deep` is not a suitable signing shortcut and enumerates nested frameworks, dylibs, plug-ins, executables and app bundles in signing order. Follow that upstream pattern, then run strict signature verification. Do not enable hardened runtime with an ad-hoc identity; KiCad's signing function requires a real identity for hardened runtime.

A CI ad-hoc signature is only a build-tree load test. Gatekeeper/distribution acceptance is a separate release-security gate requiring an appropriate Developer ID identity and notarization credentials; do not put those credentials in ordinary PR logs or artifacts.

#### Windows signing

The pinned KiCad CMake source defines `KICAD_WIN32_VERIFY_CODESIGN` as an optional build flag defaulting OFF. A default upstream build therefore does not prove that a vendor build with signature verification enabled will accept an unsigned KUA proxy. Keep the two cases distinct: test default loading first, then test code-sign verification only for a distribution configuration that enables it.


#### Native MSVC wx metadata exporter — implemented, native-build validation pending

Merged [PR #161](https://github.com/Uhrendoktor/kicad-unstable-api/pull/161) implements the native CMake metadata exporter without changing the existing Linux `wx-config` exporter or the shared build workflow. It runs a CMake probe with the exact pinned KiCad `FindwxWidgets.cmake`, original single-config Ninja generator, compiler/toolchain/vcpkg/search variables and build cache. It exports the same versioned JSON schema consumed by `kua_apply_wx_build_config()`, resolves imported-target configuration mappings where applicable, and validates the selected library/linkage metadata. The Python wrapper compares the probed wx include directories and compile definitions to the matching Eeschema command in `compile_commands.json` and fails closed on a mismatch.

The pinned Windows finder commonly returns concrete `find_library()` paths rather than imported targets; the probe preserves those configured paths instead of synthesizing `-L`/`-l` flags or a fake `wx-config`. Portable fake-finder tests cover imported-target configuration mapping, selected Vcpkg overlay/base-triplet resolution and linkage checks. Shared/static mode comes from explicit `VCPKG_LIBRARY_LINKAGE`, not inferred from `BUILD_SHARED_LIBS` or a triplet name; missing/unknown triplets and contradictory DLL-vs-static evidence fail closed.

The implementation and portable tests passed [exact PR run #51766682863](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51766682863); the change merged as [`8b31c45`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/8b31c452003921ee47de9e3d6009ce1ae8744ea1). **Still outstanding:** run the exporter inside the upstream native Windows LTSC2022/MSVC/vcpkg KiCad build environment and compare exact CMake-selected settings, library linkage, runtime/CRT mode and compile-command metadata before using the JSON for a production KUA module build.

### 5. Minimum live-editor acceptance

For each native platform, the full exact-head gate should fail closed unless all of the following pass:

1. **Provenance:** record the full KiCad source SHA, exact package/build version, compiler ID/version, target architecture, wx version/port, build configuration and C++ ABI settings.
2. **Build:** compile both complete KUA production KIFACE proxy modules and the native smoke extension against that same source/build environment. Adapter-projection tests do not satisfy this step.
3. **Binary audit:** prove the expected KIFACE entry point is exported; direct imports resolve; wx and GAL dependencies match the target runtime; no stale Linux ELF flags or wrong-platform libraries are present.
4. **Load:** launch Eeschema and PCB Editor from the matching native build/bundle with the KUA proxy temporarily installed. Require the extension initialization and `native-ui-ready` diagnostics in both editors.
5. **Behavior:** run the existing value-based window, document, selection, menu, AUI and PropertyGrid smoke cases that are supported by that build. Keep pixel-level GAL rendering, visible/topmost hit-testing and full input pass-through as separate acceptance gates.
6. **Lifecycle:** close both editors through KiCad's normal shutdown path; require `OnKifaceEnd`, stale-handle rejection, cleanup of extension-owned resources and byte/hash-verified restoration of both original KIFACE modules.
7. **Security:** apply the appropriate platform signature checks; report ad-hoc macOS loadability separately from Developer ID/Gatekeeper/notarization acceptance.
8. **Terminal state:** all required checks on the final PR head must be terminal and green. Skipped, cancelled, permission-blocked or adapter-only checks are not production-proxy passes.

A headless test runner may use platform-specific UI automation to trigger startup/shutdown; it must not claim GUI behavior it has not exercised. If a hosted runner cannot supply a compatible GUI/session, use a dedicated native runner or a validated build-tree app harness rather than substituting Linux smoke evidence.

### 6. Current blockers and ownership boundary

- The full native Windows/macOS production-proxy compile/load/runtime-smoke path is not implemented in the KUA build and smoke tools. Root issue #3 remains unchecked for this requirement.
- The native MSVC wx metadata exporter is implemented and merged in PR #161, with portable synthetic finder tests and an adapter/ABI matrix. It has **not** yet been run against the full native KiCad Windows build; treat actual compiler, wx, vcpkg, include, import-library and CRT parity as open until a native Windows job proves it against Eeschema's compile database.
- macOS ad-hoc bundle signing and Windows signature-verification-enabled loading are documented risks, not completed tests.
- The pinned Linux production path is now accepted: PR #149 merged the KiCad `984d9ebb...` / wxWidgets 3.4 repair and KIFACE virtual-forwarding change; exact paired Eeschema/PCB run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) passed production proxy builds, live smoke, diagnostics and graceful shutdown. This Linux result does not substitute for the still-open native Windows/MSVC and macOS/AppleClang full production-proxy gates.

**Completion boundary:** this proposal records a falsifiable implementation and acceptance path. It does not mark Windows or macOS production support as implemented.

### 7. Latest upstream master re-verification — `c00f0ef`

**Current KiCad source-mirror master:** `c00f0efac3309830e4c27f9150dc68a0b7f4dbe6` (2026-12-25). This audit does not change the accepted KUA production source pin `984d9ebb915cfca766b15527c391174a8afaab23`. Compared with the preceding source-audit revision `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`, the upstream delta is **five commits / 14 changed paths**. These changes add PCB API collision-check messages/handlers and supporting geometry/tests. They do not change `.gitlab/Windows-CI.yml`, `.gitlab/macOS-CI.yml`, `cmake/FindwxWidgets.cmake`, `cmake/InstallSteps/SignMacOS.cmake`, `common/kiway.cpp`, `eeschema/CMakeLists.txt`, or `common/gal/CMakeLists.txt`.

One target-source change is relevant when using newer upstream source: `pcbnew/CMakeLists.txt` adds `pcbnew/api/api_handler_board_collisions.cpp` to `PCBNEW_CLASS_SRCS`. This expands the PCB editor's compiled source set; it does not change the KIFACE module form, output suffix, or native runner/toolchain contract. A build against current master must compile that source in the selected native environment. The audit is not a build result.

There is also a specific MSVC source-history caveat within the larger post-pin delta. KiCad commit [`d25fdca`](https://github.com/KiCad/kicad-source-mirror/commit/d25fdca5c4fb20501475e7c2564c1023f33c1771), titled *Attempt to fix MSVC build*, adds an explicit `#include <footprint.h>` to `pcbnew/api/footprint_context.cpp`. That commit is **after** the accepted KUA production pin `984d9ebb915cfca766b15527c391174a8afaab23`. Its narrow patch is evidence of an MSVC-specific include-visibility issue in the newer source history, not proof that every build at the older pin fails. A native Windows build at the accepted pin must compile this translation unit and establish the result. Do not silently apply the later source change while claiming that the built editor corresponds to `984d9e`; any source-pin update or compatibility backport must be reflected in the editor binary, KUA proxy build, compile database, and provenance record together.

**Platform conclusion:** the five commits since `d51e9b` do not alter the documented Windows/MSVC/vcpkg or macOS/AppleClang runner/toolchain/signing boundaries. The full native Windows/macOS production-proxy build, binary audit, editor load, live smoke and lifecycle checks remain outstanding. Neither this source comparison nor the post-pin MSVC include change is native platform acceptance evidence.

Reproducible references: [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...c00f0efac3309830e4c27f9150dc68a0b7f4dbe6), [current PCB source list](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/CMakeLists.txt), [MSVC include change](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/api/footprint_context.cpp), [Windows CI](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/.gitlab/Windows-CI.yml), [macOS CI](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/.gitlab/macOS-CI.yml), [native wxWidgets finder](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/cmake/FindwxWidgets.cmake), and [macOS signing implementation](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/cmake/InstallSteps/SignMacOS.cmake).



### 8. Latest upstream master delta since c00f0ef — b720909 (2026-12-26)

The previous platform/build-structure re-verification ended at KiCad source-mirror
master `c00f0efac3309830e4c27f9150dc68a0b7f4dbe6`. Current upstream master is
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`; the accepted KUA production
source/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6...b720909b6cf1e733af35e37b4d6fc0b513bb8731)
contains **five commits / eight changed paths**:

- `6215791` skips 3D viewer plugs where no machining exists.
- `e50cb19` adjusts lighting in the Windows 3D model shell-preview handler.
- `2fd7535` changes the PCB Calculator through-hole sizing panel's minimum height
  and generated layout proportions.
- `21e3c0d` removes Barcode from the default PCB editor right toolbar.
- `b720909` preserves every associated item UUID when restoring a DRC exclusion.

The eight changed paths are exactly `3d-viewer/3d_rendering/opengl/create_scene.cpp`,
`pcb_calculator/calculator_panels/panel_pth_size.cpp`,
`pcb_calculator/calculator_panels/panel_pth_size.fbp`,
`pcb_calculator/calculator_panels/panel_pth_size_base.cpp`,
`pcbnew/pcb_marker.cpp`, `pcbnew/toolbars_pcb_editor.cpp`,
`qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp`, and
`utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp`.
The last file is the Windows 3D model shell-preview handler; its change adds
OpenCascade directional/ambient lighting and does not alter KIFACE loading.

**None of the eight changed paths touches the native Windows/macOS production
proxy build or validation boundary**, including `.gitlab/Windows-CI.yml`,
`.gitlab/macOS-CI.yml`, `eeschema/CMakeLists.txt`, `pcbnew/CMakeLists.txt`,
`common/gal/CMakeLists.txt`, `cmake/FindwxWidgets.cmake`,
`cmake/InstallSteps/SignMacOS.cmake`, `common/kiway.cpp`,
`include/kiway.h`, `include/kiface_base.h`, or KUA's production proxy
builder / native smoke runner. There is no new KIFACE target, module suffix,
Windows runner/toolchain/vcpkg setting, macOS toolchain/signing setting,
wxWidgets exporter contract, compiler/CRT setting, or native editor load path.

The accepted production pin remains `984d9e`; this comparison is not a request
to silently move that pin to `b720909`. The separate post-pin **MSVC include caveat** for `pcbnew/api/footprint_context.cpp`
recorded in section 7 is also outside this eight-path delta. It remains a
separate translation-unit compile check at the accepted pin; this latest
comparison does not supersede that check.

**Disposition:** the five-commit delta does not change the proposed Windows or
macOS production-proxy implementation/acceptance architecture. Full native
Windows/MSVC/vcpkg and macOS/AppleClang proxy compilation, binary audit, editor
load, live smoke and lifecycle acceptance remain outstanding. This is
source-only re-verification; it does not mark either platform as supported and
does not change root issue #3's acceptance state.

### 9. Source evidence

The primary references are pinned so the claims above can be reproduced:

- [KiCad Windows CI](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/.gitlab/Windows-CI.yml) and [KiCad macOS CI](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/.gitlab/macOS-CI.yml): native runners, MSVC/vcpkg, Ninja and macOS toolchain configuration.
- [KiCad top-level CMake](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/CMakeLists.txt): compile database export and platform-specific KIFACE suffix.
- [Eeschema KIFACE target](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/CMakeLists.txt), [PCB KIFACE target](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/CMakeLists.txt), and [shared GAL target](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/gal/CMakeLists.txt).
- [KiCad macOS signing implementation](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/cmake/InstallSteps/SignMacOS.cmake) and [KIFACE code-sign verification gate](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/kiway.cpp).
- [KiCad native Windows wxWidgets finder](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/cmake/FindwxWidgets.cmake): the MSVC/vcpkg path uses CMake path/library discovery; the Unix branch queries `wx-config`.
- [KiCad Windows custom vcpkg triplet](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/tools/custom_vcpkg_triplets/x64-windows.cmake): the pinned overlay triplet includes the upstream standard `x64-windows` triplet. The experimental exporter resolves the selected overlay triplet and any included base triplet, then requires an explicit `VCPKG_LIBRARY_LINKAGE` value of `dynamic` or `static`; unresolved/custom triplets fail closed.
- KUA [native MSVC wx metadata probe](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/tools/wx_build_config_probe/CMakeLists.txt), [native MSVC exporter](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/tools/export_wx_build_config_native_cmake.py), and [portable probe tests](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/tests/test_wx_build_config_native_cmake.py), merged in PR #161; portable tests passed, while a real native MSVC/vcpkg editor build remains outstanding.
- KUA [cross-platform workflow](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/.github/workflows/native-loader.yml), [Linux-only proxy builder](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/tools/build_real_kicad_proxy.py), [Linux-only smoke runner](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/tools/smoke_real_kicad.py), [wx metadata exporter](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/tools/export_wx_build_config.py), and [wx CMake consumer](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/cmake/KuaExtension.cmake).

### Current upstream-master re-verification — `1ed62b5` (2026-12-26)
The previous platform/build-boundary re-audit ended at KiCad source mirror master `b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current master is `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46) contains **18 commits / 37 changed paths**. It changes schematic group editing/move behavior, local history, PADS import, board connectivity and related QA data. It does not change the platform build, toolchain, package, wxWidgets discovery or module-signing files relevant to the Windows/macOS proxy boundary.

None of the changed paths includes `.gitlab/Windows-CI.yml`, `.gitlab/macOS-CI.yml`, the KiCad top-level `CMakeLists.txt`, `cmake/FindwxWidgets.cmake`, `eeschema/CMakeLists.txt`, `pcbnew/CMakeLists.txt`, `common/gal/CMakeLists.txt`, `cmake/InstallSteps/SignMacOS.cmake`, or `common/kiway.cpp`. The new `resources/msw/qa_kiplatform.rc` is a QA resource, not a production KIFACE target or a proxy module-loader/signing change.

The negative source-boundary finding therefore remains unchanged: this upstream interval creates no newly available native Windows/macOS production build route and does not supply production-header compilation, module-load, signing or paired live-editor evidence for KUA. The hosted cross-platform adapter/ABI checks still do not substitute for full native proxy validation on those platforms.

This is source-only re-verification at `1ed62b5`. It does not mark Windows or macOS supported, change the accepted production pin, or close root #3's production-validation gate.

---



## 10. Native preview factories through a KUA CMake source overlay (2026-12-27)

**Status:** bridge implementation added on the KUA feature branch; exact-source KIFACE build and live interaction validation are pending. No file in `KiCad/kicad-source-mirror` is modified.

### Decision

Use KiCad's existing native preview controls and rendering stacks, but compile a KUA-owned bridge translation unit into each owning KIFACE object library at configure/build time. Do not link the KUA proxy directly against the private C++ widget implementations.

The overlay is passed to the KiCad source build through CMake's `CMAKE_PROJECT_INCLUDE` hook:

```sh
cmake -S /path/to/kicad-source -B /path/to/kicad-build \
  -DCMAKE_PROJECT_INCLUDE=/path/to/kicad-unstable-api/cmake/kicad-native-preview-inject.cmake
```

The overlay defers target attachment until the top-level KiCad project has declared its object libraries, then adds:
- `src/native_preview_bridge_eeschema.cpp` to `eeschema_kiface_objects`;
- `src/native_preview_bridge_pcbnew.cpp` to `pcbnew_kiface_objects`.

It adds only KUA source/include paths to those existing targets. The KiCad source files and tracked build scripts are unchanged. The overlay checks that both expected targets exist and fails closed if the build graph differs. CMake documents `CMAKE_PROJECT_INCLUDE` as a project-inclusion hook (available since 3.15) and `cmake_language(DEFER)` as the delayed directory callback facility (available since 3.19).

A stock prebuilt KIFACE does not contain these bridge exports. Such a module returns no bridge and KUA reports the renderer as unsupported. To use the four factories, both KIFACEs must be built from the matching KiCad source with this overlay enabled.

### In-module bridge and ownership

Each injected translation unit exports the same versioned C getter, `KUA_GetNativePreviewBridgeV1`, from its own KIFACE module. The getter returns a fixed-layout function table. The table contains only fixed-width fields, function pointers and opaque `void*` state/window arguments; it does not export a KiCad C++ class, model pointer or GAL pointer.

The KUA proxy asks the relevant KIWAY face for its KIFACE and retrieves a reserved private service identifier through the proxy's `IfaceOrAddress` override. The adapter locates the original KIFACE module from the preserved original `KIFACE*` using `wxDynamicLibrary::GetModuleFromAddress`, opens that same module, and resolves `KUA_GetNativePreviewBridgeV1`. The original module stays loaded under KIWAY ownership for the editor lifetime. This avoids unresolved private C++ imports in the proxy, which is loaded before the native KIFACE it wraps.

KUA stores the returned table pointer and opaque preview state in a host-owned token record. The public Preview ABI still exposes only an opaque preview handle, a tracked child-window handle, fixed-width input arguments and copied viewport values. Native wx windows are owned by their wx parent; preview state is destroyed explicitly on handle disposal and KIFACE shutdown. Parent/editor window destruction invalidates the corresponding KUA handles.

### Renderer mapping

| KUA renderer kind | In-module implementation | Model/loading path | Native interaction |
|---|---|---|---|
| Symbol | Eeschema `SYMBOL_PREVIEW_WIDGET` | `PROJECT_SCH::SymbolLibAdapter` via the widget's `DisplaySymbol(LIB_ID, unit, bodyStyle)` | Existing `SCH_PREVIEW_PANEL`, `SCH_VIEW`, `SCH_PAINTER`, GAL and `WX_VIEW_CONTROLS` |
| Hierarchical schematic | KUA subclass of Eeschema `SCH_DESIGN_BLOCK_PREVIEW_WIDGET` | `EESCHEMA_HELPERS::LoadSchematic` with a resolved project; `BuildSheetListSortedByPageNumbers` supplies the sheet paths and a native choice control selects the active sheet | Existing `SCH_PREVIEW_PANEL` / `SCH_VIEW` renderer and native pan/zoom controller |
| Footprint | PCBNew `FOOTPRINT_PREVIEW_PANEL::New` | `DisplayFootprint(LIB_ID)` using the project footprint-library adapter | Existing `PCB_DRAW_PANEL_GAL`, `PCB_VIEW`, `PCB_PAINTER` and `WX_VIEW_CONTROLS` |
| PCB layout | KUA wrapper around PCBNew's `FOOTPRINT_PREVIEW_PANEL` canvas | Independent `BOARD_LOADER::Load` snapshot, then native `SyncLayersVisibility` and `DisplayBoard` | The same real PCB GAL canvas, view, painter, layer stack and pan/zoom controller |

The schematic bridge draws one selected sheet of the loaded hierarchy at a time; it does not flatten the hierarchy into a bitmap. The PCB layout bridge owns an independent `BOARD` and clears the native view before releasing or replacing that board. It never attaches the active editor board to a preview canvas. Project lookup is deliberately limited to projects already loaded by KiCad (or the matching KIWAY project); preview loading does not open or switch the active project as a side effect.

### Validation boundary

The source overlay and bridge code are present on the feature branch, but this is not yet evidence that both injected translation units compile or that the panels survive runtime interaction on Windows, macOS and Linux. The next acceptance gates are:
1. Build both `eeschema_kiface` and `pcbnew_kiface` from the exact pinned KiCad source with the overlay.
2. Verify both exported bridge getters and private service lookups at runtime.
3. Exercise symbol selection, each hierarchical sheet, footprint loading, full board loading, native pan/zoom, viewport copy/set, parent destruction and graceful KIFACE shutdown.
4. Repeat on the production platform matrix.

This provides a route that requires **no upstream source modification**, but it is a source-build integration, not a way to retrofit unmodified stock binaries. It does not mark root #3 / consumer #31 preview acceptance complete until those build and live-editor gates pass.

### Pinned source references

- [Eeschema symbol preview widget](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/symbol_preview_widget.cpp) and [symbol preview declaration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/symbol_preview_widget.h).
- [Eeschema schematic design-block preview](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/sch_design_block_preview_widget.cpp), [schematic preview panel](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_preview_panel.cpp), [SCH_VIEW](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_view.cpp), and [Eeschema helpers](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/eeschema_helpers.cpp).
- [Footprint preview panel](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/footprint_preview_panel.cpp), [PCB GAL canvas](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/pcb_draw_panel_gal.cpp), [board loader](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/board_loader.cpp), and [PCB KIFACE source list](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/CMakeLists.txt).
- [Eeschema KIFACE source list](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/CMakeLists.txt), [CMake CMAKE_PROJECT_INCLUDE reference](https://cmake.org/cmake/help/latest/variable/CMAKE_PROJECT_INCLUDE.html), [CMake DEFER reference](https://cmake.org/cmake/help/latest/command/cmake_language.html#defer), and [wxDynamicLibrary reference](https://docs.wxwidgets.org/3.2/classwx_dynamic_library.html).

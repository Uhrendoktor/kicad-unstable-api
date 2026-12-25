function content(value) {
    const iterate =
      typeof value === "string" ? undefined : value?.[iteratorKey];
    if (typeof iterate !== "function") {
      return emitBlock(value);
    }

    // Reuse the method from a potentially stateful getter, with its original
    // receiver. The for-of loop closes the iterator if the host rejects a block.
    const blocks = { [iteratorKey]: () => apply(iterate, value, []) };
    for (const block of blocks) {
      emitBlock(block);
    }
  }

## 7. Additional upstream-master re-verification (2026-12-25)

The accepted production source pin and the newest upstream source are different evidence sets:

- **Accepted production pin:** `984d9ebb915cfca766b15527c391174a8afaab23`, used by the KUA exact-source build/runtime evidence described above.
- **Latest upstream source checked for this addendum:** [KiCad source mirror `0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits after the accepted pin (163 files changed in the comparison).

This is a **source-only re-verification of upstream master**, not a claim that KUA has built or live-tested that newer KiCad revision. The accepted production pin remains the runtime evidence boundary until KUA deliberately updates its source pin and reruns the exact-source gate.

### 7.1 The newer typed editor handlers do not widen the KIFACE hook

The newer source has substantially more typed KIAPI handlers registered by editor handlers. For example, the Eeschema handler registers commands for document save/revert, item lookup, selection, hierarchy, ERC tasks, cross-probe, highlighting and variants ([Eeschema handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L132-L213)). PCB's handler registers document, board, selection, net, design-rule, export and related commands ([PCB handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp#L128-L250)); its base board handler also registers `RunAction` and `InteractiveMoveItems` ([board handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L65-L100)).

Those registrations belong to the separate `KICAD_API_SERVER` handler registry. They do **not** make those commands callable through `KIFACE::HandleApiRequest`:

- `KIWAY::ProcessApiRequest` still synchronously selects the KIFACE for a face and calls its `HandleApiRequest` virtual ([KIWAY route](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/kiway.cpp#L860-L870)); the virtual remains default-false ([KIFACE declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/kiway.h#L320-L324)).
- Eeschema and PCB still forward that call to their primary editor frame, or a headless document handler ([Eeschema KIFACE](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/eeschema.cpp#L1545-L1558), [PCB KIFACE](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/pcbnew.cpp#L1097-L1110)). The frame methods forward only to `m_apiHandler->HandleInternalApiRequest` ([Eeschema frame](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_edit_frame.cpp#L1455-L1462), [PCB frame](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/pcb_edit_frame.cpp#L2482-L2489)).
- The Eeschema internal handler still unpacks only `GenerateNetlistRequest` ([internal handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L214-L273)). Its constructor's broader registrations are not consulted by this method.
- PCB's internal handler still has the explicit “only two requests” implementation: `GenerateNetlistRequest` and `RelinkFootprintsRequest` ([internal handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp#L252-L350)). Its broader editor/board registrations are separate.

The socket API path remains different: the API event is queued to the wx event loop, and `handleApiRequestString` processes the request using the server's handler registry ([API-server event and registry path](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/api/api_server.cpp#L254-L365)). `KIWAY::ProcessApiRequest` does not call that registry or inherit its queue-to-main-thread behavior. Thus the newer commands are evidence that native operations exist, not evidence that KUA can reach them in-process through the current KIFACE hook.

### 7.2 Symbol Editor routing remains absent from this hook

The current Eeschema `IFACE::HandleApiRequest` still selects the primary `FRAME_SCH` player and otherwise falls back to `m_openHandler`; it does not select `m_openSymbolHandler` ([current Eeschema route and distinct handler members](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/eeschema.cpp#L1545-L1558)). Therefore the additional typed registrations do not make Symbol Editor open/save/revert reachable through this KIFACE request hook.

### 7.3 New hierarchy and sheet-file helpers do not provide exact-instance navigation

The upstream changes add `SCH_HIERARCHY::PathKey`, `SheetRefs` and `Scan` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/kicad/schematic_hierarchy.cpp#L64-L118), [declarations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/kicad/schematic_hierarchy.h#L28-L48)). This is a filesystem/text scan of referenced schematic filenames into a set of normalized file paths; it is useful for project-tree discovery but does not identify a live `SCH_SHEET_PATH` instance.

The native `MAIL_SCH_NAVIGATE_TO_SHEET` receiver is unchanged in the relevant respect: it interprets the payload as a filename, scans the live hierarchy and navigates to the first path whose last screen has that filename ([receiver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/cross-probing.cpp#L730-L755)). Repeated instances that share one screen therefore remain ambiguous. The newer extraction of `ChangeSheetFile` from the GUI ([helper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sheet.cpp#L329-L400), [frame wrapper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sheet.cpp#L635-L646)) supports a reusable sheet-file-change operation; it is not a full-`KIID_PATH` navigation entry point.

### 7.4 Updated disposition

The upstream-master recheck does not change the KUA capability or acceptance status:

- There are now broader, typed native editor operations on the socket API handler path, including hierarchy, selection, highlight/cross-probe and interactive action handlers. They remain inaccessible through the current `KIWAY::ProcessApiRequest` → `KIFACE::HandleApiRequest` → `HandleInternalApiRequest` path except for the narrow allow-lists stated above.
- A KiCad-owned in-process frame/document service is still required to expose those handlers safely to KUA. It must specify target-frame identity, GUI-thread scheduling, busy/reentrancy and shutdown behavior, typed request/response values, and Symbol Editor routing.
- Exact sheet-instance navigation still needs a native route that accepts the complete `KIID_PATH`; a filename-based mail event or filesystem sheet-reference scan is insufficient.
- This addendum is source audit only. It adds no KUA operation, does not alter the accepted production source pin, and does not change any root checklist item.

# Selection observer lifecycle: close-begin, veto and shutdown

**Status:** source-backed integration proposal; no KUA API or runtime capability is added here.  
**KUA source baseline:** `956855d0efb434eba7a5c603f00bcdbfd5976357`.  
**Accepted KiCad production source pin:** `984d9ebb915cfca766b15527c391174a8afaab23`.  
**Current KiCad source-mirror master:** `1ed62b5336bb1915348f6e3bf1c2b564a0921b46` (identical to the source audit already recorded in PR #395).  
**wxWidgets production CI version:** 3.4.0.  
**Scope:** consumer issue #31, selection notifications and lifecycle; SDK issue #117, callback/unsubscription/shutdown semantics; owner-controlled PR #223.

## Executive summary

The KUA host deliberately invalidates selection-observer registrations at the beginning of a primary editor frame's `wxEVT_CLOSE_WINDOW` event, before KiCad decides whether that close can proceed. This is safe against callbacks running while native document teardown starts, but it creates a real recovery hole when KiCad vetoes the close:

1. KUA's later-bound `Bind(wxEVT_CLOSE_WINDOW, ...)` handler runs before the earlier `EDA_BASE_FRAME::windowClosing()` handler.
2. KUA erases the frame's selection-observer entries and releases the native selection timer, then calls `event.Skip()` so KiCad's earlier `Connect()` handler can decide the close.
3. KiCad can veto the event and leave the frame alive. The KUA observer token has already been removed.
4. The public window-observer API exposes only `SHOWN`, `HIDDEN` and `DESTROYING`. A vetoed close need not produce any of those notifications, so a C extension using the published callback surface cannot reliably know when to re-subscribe. A C++ extension can obtain a borrowed frame window; however, a direct wxWidgets workaround is not yet a supported or validated close-outcome mechanism, as detailed below.

The current public selection contract says the observer is revoked when close begins even if the close is later vetoed, and a still-open frame must re-subscribe. The public C ABI/window-observer callback surface does not provide the close-cancelled signal needed to do that. C++ extensions can obtain a borrowed `wxWindow*` and could investigate a direct wxWidgets event binding, but that is not currently a documented or validated close-outcome contract; see §2.1. This is a contract/API seam, not merely an omitted branch in the #223 sample.

There is a second, related but distinct case at KIFACE shutdown: the host disables callbacks and clears the observer map before calling extension shutdown. A still-owned C++ RAII wrapper then holds a stale token; `reset()` correctly receives `-1`, even though the host has already revoked the native observer. The sample must not report this as an ordinary unsubscription failure.

## 1. Exact KUA close-event order

The source path is in `src/kiface_proxy.cpp`:

- `notify_editor_window_created()` installs a dynamic `window->Bind(wxEVT_CLOSE_WINDOW, ...)` handler after the KiCad frame has been created.
- That handler calls `clear_selection_observers_for_frame(window)`, clears canvas subscriptions and destroys overlays, then calls `event.Skip()`.
- `clear_selection_observers_for_frame()` erases every `g_selection_observers` entry for the frame and calls `release_native_selection_observer()` for the affected editor-frame handles.

Pinned source links:
- [KUA close handler](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/src/kiface_proxy.cpp#L2449-L2464)
- [KUA per-frame selection-observer erasure](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/src/kiface_proxy.cpp#L1109-L1127)

### Why KUA's handler runs before KiCad's close decision

KiCad's `EDA_BASE_FRAME` constructor calls legacy `Connect(wxEVT_CLOSE_WINDOW, ...)` for `EDA_BASE_FRAME::windowClosing()` at [common/eda_base_frame.cpp:182](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/common/eda_base_frame.cpp#L182). KUA binds its lambda later, after frame creation.

This order is not inferred from the source line order alone. The production wxWidgets 3.4.0 implementation shows that:
- `Connect()` and `Bind()` both register dynamic event-table entries through `DoBind()` ([wx/event.h:4000-4030](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/include/wx/event.h#L4000-L4030)).
- `DoBind()` appends entries to the dynamic table ([event.cpp:1800-1820](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/common/event.cpp#L1800-L1820)).
- The dynamic table is traversed in LIFO / reverse registration order ([event.cpp:1882-1905](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/common/event.cpp#L1882-L1905), [event.cpp:1934-1948](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/common/event.cpp#L1934-L1948)).
- `wxEvent::Skip()` continues event processing to the next matching handler; without it, processing stops. See the [wxWidgets event-processing contract](https://www.ibaku.net/stable/overview_events.html) and [wxEvent::Skip() reference](https://www.ibaku.net/stable/classwx_event.html).

Therefore KUA's later-bound close lambda runs first. It clears the observer registry before `event.Skip()` advances to KiCad's previously connected close handler.

## 2. KiCad can veto after KUA has revoked the observer

The pinned `EDA_BASE_FRAME::windowClosing()` implementation has several early-veto paths:
- `m_closeInProgress` re-entry;
- a quasi-modal or modal dialog / nested event-loop close block;
- an editor-specific `canCloseWindow()` refusal, including unsaved or busy editor state.

For vetoable events these paths call `event.Veto()` and return. Only the accepted path sets `m_isClosing`, saves frame settings, calls `doCloseWindow()`, and schedules `Destroy()` for a non-modal frame. See [KiCad EDA_BASE_FRAME::windowClosing() at the audited source pin](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/common/eda_base_frame.cpp#L348-L455).

Because KUA clears observers before KiCad's handler decides, a veto leaves:
- the editor frame and document alive;
- the former KUA selection observer token absent from `g_selection_observers`;
- the native selection timer released when it was the last observer;
- no public callback that tells the extension the close was cancelled.

The comment in the KUA handler says a vetoed close requires a fresh subscription, and the public `ui_selection_observe` Doxygen contract says the same. However, the only public `KUA_UiWindowEventKind` values are:
- `KUA_UI_WINDOW_SHOWN`;
- `KUA_UI_WINDOW_HIDDEN`;
- `KUA_UI_WINDOW_DESTROYING`.

See the [public event enum](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/include/kicad_unstable_api/extension_api.h#L174-L182), [selection observer contract](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/include/kicad_unstable_api/extension_api.h#L796-L824), and [window observer API](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/include/kicad_unstable_api/extension_api.h#L1352-L1372). A vetoed close does not have to hide, show or destroy the frame. Those events cannot be used as a reliable close-cancelled signal.


### 2.1 C++ extensions can access the borrowed wx window, but the recovery hook is unproven

The C++ SDK exposes `kua::borrowed_wx_window::get()`, which returns a borrowed pointer to the editor-owned wx window. ADR 0001 allows direct wxWidgets use from C++ extensions for plugin-owned UI, including event binding; it does not expose KiCad C++ internals through the SDK. It also explicitly says not to use an extension-facing KiCad binding as a workaround for missing host integration seams.

The borrowed-window wrapper is deliberately narrow: it resolves the KUA handle on each call, does not own or extend the native window's lifetime, and says the pointer may become unavailable after its native owner starts destruction. The API does not define the relative ordering of an extension-installed close handler against KUA's existing handler, how an extension can observe KiCad's final veto decision, or a safe post-dispatch point to inspect the frame without racing deferred destruction.

Accordingly, do not claim that a C++ extension is technically unable to attach a wxWidgets handler. The precise current gap is that the public C ABI/window-observer callbacks have no close-outcome signal, while a direct borrowed-wx handler has not been proven to detect veto reliably or to re-subscribe without a lifetime race. Treat that route as an experiment requiring exact-build evidence, not as the supported fix and not as justification to bypass the host integration boundary.

Before relying on a direct wx hook, a real KiCad / wxWidgets 3.4.0 test would need to prove:
- actual event-handler ordering with KiCad's earlier `Connect()`, KUA's later `Bind()`, and the extension's binding;
- detection of a close veto versus an accepted close, including nested modal loops and repeated attempts;
- that any deferred/idle callback checks the borrowed frame safely and never dereferences it after native destruction begins;
- correct re-subscription after veto, with no duplicate native timers or callbacks after accepted close.

See the [C++ SDK interop contract](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/include/kicad_unstable_api/kua.hpp#L7-L80) and [ADR 0001](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/adr/0001-c11-capability-abi-native-cpp-sdk.md#2-allow-direct-wxwidgets-use-from-c-extensions).


## 3. Host shutdown is a separate revocation path

At KIFACE shutdown, `shutdown_extensions()` calls `disable_gui_callbacks_for_shutdown()` before invoking any extension's `shutdown` callback. The host sets the callbacks-enabled flag false, clears `g_selection_observers`, releases native selection observers, and only then calls extension shutdown:

- [shutdown_extensions() order](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/src/extension_runtime.cpp#L182-L201)
- [host callback and observer revocation](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/src/kiface_proxy.cpp#L2424-L2444)

If an extension-owned `selection_subscription` still holds the old token, calling `reset()` during `shutdown()` reaches `ui_selection_unobserve()` with a stale token and correctly receives `-1`. That is distinct from a live token removal failing. Do not weaken the public stale-token contract or report that a failed unobserve removed a token.

The C++ sample needs distinct diagnostics for:
- explicit `ui_selection_unobserve()` success;
- host-side revocation before shutdown;
- a genuine unobserve failure while the token is still expected to be registered.

This does not make the close-veto case disappear: host shutdown has a definite one-way outcome, while a close veto leaves the same frame alive.

## 4. Required design boundary

A correct fix must preserve both sides of the safety requirement:
- no KUA selection callback may run against a frame/document after close has been accepted and teardown starts;
- if close is vetoed and the frame remains alive, the observer must either be restored automatically by the host or the extension must receive a reliable close-cancelled outcome before it is expected to re-subscribe.

Viable directions for the API owner to evaluate:

1. **KiCad-owned close-outcome hook.** Add a frame-scoped host hook that reports the result after `EDA_BASE_FRAME::windowClosing()` has completed its `canCloseWindow()` decision. The KUA host can keep the token/callback state suspended during the close attempt, resume it only on a veto, and permanently revoke it before native document teardown on acceptance.
2. **Explicit frame close-begin / close-cancelled notification.** A KiCad-owned hook can deliver a cancellable/outcome-aware notification after the native decision. A new KUA enum value by itself is insufficient: KUA's current early `Bind` handler cannot know whether the later KiCad handler will veto.
3. **Revise the observer contract.** If the host cannot offer a safe outcome hook, do not promise extension-driven re-subscription after veto. Define what happens to the token and callback state for a still-live frame and what externally observable event permits a consumer to create a replacement subscription. Without such a signal, permanent silent revocation is honest but not recoverable for an extension.

Do not use `SHOWN`, `HIDDEN`, `DESTROYING`, a timer delay, or a guessed `IsBeingDeleted()` check as a substitute for the native close outcome without proving the ordering for accepted and vetoed closes (including nested modal loops, repeated close attempts, forced session end and GTK deferred destruction). Do not implement a KUA-owned close state machine that competes with `EDA_BASE_FRAME::windowClosing()`.

## 5. Acceptance proof required before #223 can claim complete lifecycle support

A deterministic real-editor test must cover both primary editors and distinguish these cases:

| Scenario | Required evidence |
|---|---|
| Normal live observer | Register a nonzero token; receive a selection callback with the matching frame/token; explicitly unsubscribe; no later callbacks. |
| Close veto | With an observer active, force a real KiCad close veto; verify callbacks are suppressed while the close decision is active, then prove the same live frame resumes observation (host restoration) or receives an explicit close-cancelled notification and re-subscribes. |
| Accepted close | Verify callback delivery is stopped before document teardown; outstanding tokens are invalidated exactly once; no callbacks arrive after acceptance. |
| Repeated veto then accepted close | Verify no duplicate native timers, stale token resurrection, leaked callbacks or duplicate close-outcome events. |
| KIFACE shutdown with a still-live wrapper | Host revocation occurs before extension shutdown; the sample records host-revoked state separately from successful explicit unobserve; no selection callback runs after revocation. |
| Stale and foreign token | `ui_selection_unobserve()` continues to return `-1`; failed stale-token removal is never reported as success. |

The tests must use the exact matched KiCad / wxWidgets build and preserve the existing shared-loader owner boundary. PR #195 owns the shared native-loader/live-runner workflow; #223's owner must coordinate any new module/manifest or runner fixture through that owner.

## 6. Status and non-claims

- This is a source-backed proposal, not a KUA implementation or live-editor test.
- It adds no public C ABI member, event value, runtime behavior, C++ SDK wrapper or accepted capability.
- It does not close root issue #3, consumer issue #31, or SDK issue #117 acceptance.
- PR #223 remains owner-controlled. Its C++ SDK declaration inventory must be extended only when its new `selection_subscription` surface is integrated with #391's merged borrowed-window audit.
- PR #195 remains owner of the shared runner. No owner branch or shared workflow is changed by this proposal.

Related evidence: [integration-gates index](native-integration-gates.md), [#223 close-veto review finding](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8091168115), [#223 shutdown-revocation review finding](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8090880828).

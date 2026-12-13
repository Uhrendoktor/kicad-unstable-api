"""Guard the boundary between the UI proxy and extension runtime."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"


def extract_function_body(source: str, signature: str) -> str:
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 0

    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening : index + 1]

    raise AssertionError(f"Unterminated function: {signature}")


class ProxyRuntimeStructureTests(unittest.TestCase):
    def test_extension_lifecycle_state_lives_outside_the_ui_proxy(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        runtime = (SRC / "extension_runtime.cpp").read_text(encoding="utf-8")

        for symbol in (
            "g_extensions",
            "g_host_api",
            "g_original_module_handle",
            "g_original_kiface",
            "g_extensions_initialized",
            "g_extensions_shutdown",
        ):
            with self.subTest(symbol=symbol):
                self.assertNotIn(symbol, proxy)
                self.assertIn(symbol, runtime)

    def test_extension_lifecycle_definitions_live_in_runtime_translation_unit(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        runtime = (SRC / "extension_runtime.cpp").read_text(encoding="utf-8")

        for signature in (
            "KIFACE* load_original_kiface(",
            "void initialize_extensions(",
            "void notify_extensions_window_created(",
            "void notify_extensions_reset(",
            "void shutdown_extensions(",
        ):
            with self.subTest(signature=signature):
                self.assertNotIn(signature, proxy)
                self.assertIn(signature, runtime)

        # The KIFACE proxy remains responsible for editor-frame registration and
        # resolving borrowed UI handles; extension callbacks are only dispatched.
        self.assertIn("void notify_editor_window_created(", proxy)
        self.assertIn("notify_extensions_window_created(live_context)", proxy)

    def test_aui_mutation_operations_live_in_the_aui_api_module(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        api = (SRC / "aui_api.cpp").read_text(encoding="utf-8")
        header = (SRC / "aui_api.h").read_text(encoding="utf-8")

        for signature in (
            "int32_t ui_aui_add_pane(",
            "int32_t ui_aui_detach_pane(",
            "int32_t ui_aui_insert_pane(",
            "int32_t ui_aui_pane_show(",
        ):
            with self.subTest(signature=signature):
                self.assertNotIn(signature, proxy)
                self.assertIn(signature, api)
                self.assertIn(signature, header)

        # The proxy retains handle/lifetime state. The API module receives only
        # borrowed native pointers from typed resolvers, which own GUI-thread and
        # editor-frame validation.
        self.assertIn("resolve_aui_window_access", proxy)
        self.assertIn("resolve_aui_window_pair_access", proxy)
        self.assertIn("resolve_aui_pane_access", api)
        self.assertNotIn("on_gui_thread()", api)

        for private_symbol in ("UiHandleEntry", "find_ui_handle(", "find_ui_window("):
            with self.subTest(private_symbol=private_symbol):
                self.assertNotIn(private_symbol, api)

        expected_resolvers = {
            "int32_t ui_aui_add_pane(": "resolve_aui_window_access(",
            "int32_t ui_aui_detach_pane(": "resolve_aui_window_access(",
            "int32_t ui_aui_insert_pane(": "resolve_aui_window_pair_access(",
            "int32_t ui_aui_pane_show(": "resolve_aui_pane_access(",
        }
        for signature, resolver in expected_resolvers.items():
            body = extract_function_body(api, signature)
            with self.subTest(signature=signature):
                self.assertIn(resolver, body)


    def test_native_window_construction_and_notebook_mutations_live_in_window_module(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        api = (SRC / "window_api.cpp").read_text(encoding="utf-8")
        header = (SRC / "window_api.h").read_text(encoding="utf-8")

        create = extract_function_body(proxy, "uint64_t ui_window_create(")
        self.assertIn("create_native_window(", create)
        self.assertIn("register_ui_window(", create)
        self.assertIn("parent_entry->frame", create)
        self.assertNotIn("new wx", create)
        self.assertNotIn("switch (kind)", create)
        native_create = extract_function_body(api, "wxWindow* create_native_window(")
        for constructor in (
            "new wxPanel(", "new wxDialog(", "new wxFrame(", "new wxNotebook(",
            "new wxStaticText(", "new wxButton(", "new wxTextCtrl(", "new wxCheckBox(", "new wxChoice(",
        ):
            with self.subTest(constructor=constructor):
                self.assertIn(constructor, native_create)
        self.assertIn("create_native_window(", header)

        operations = {
            "ui_notebook_add_page": ("native_notebook_add_page(", "AddPage("),
            "ui_notebook_insert_page": ("native_notebook_insert_page(", "InsertPage("),
            "ui_notebook_remove_page": ("native_notebook_remove_page(", "RemovePage("),
            "ui_notebook_delete_page": ("native_notebook_delete_page(", "DeletePage("),
        }
        for name, (helper, native_method) in operations.items():
            with self.subTest(operation=name):
                proxy_body = extract_function_body(proxy, f"int32_t {name}(")
                self.assertIn(helper, proxy_body)
                self.assertNotIn(native_method, proxy_body)
                native_body = extract_function_body(api, f"int32_t {helper.rstrip('(')}(")
                self.assertIn(native_method, native_body)
                self.assertIn(helper, header)

    def test_notebook_handle_resolution_keeps_editor_scope_and_page_lifetime_in_proxy(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        api = (SRC / "window_api.cpp").read_text(encoding="utf-8")
        resolver = extract_function_body(proxy, "bool resolve_notebook_page_access(")
        self.assertIn("on_gui_thread()", resolver)
        self.assertIn("find_ui_handle(notebook_handle", resolver)
        self.assertIn("find_ui_handle(page_handle", resolver)
        self.assertIn("notebook_entry->frame != page_entry->frame", resolver)

        for name in ("ui_notebook_add_page", "ui_notebook_insert_page"):
            body = extract_function_body(proxy, f"int32_t {name}(")
            self.assertIn("resolve_notebook_page_access(", body)

        native_add = extract_function_body(api, "int32_t native_notebook_add_page(")
        native_insert = extract_function_body(api, "int32_t native_notebook_insert_page(")
        self.assertIn("valid_notebook_page(notebook, page, label)", native_add)
        self.assertIn("valid_notebook_page(notebook, page, label)", native_insert)
        page_validation = extract_function_body(api, "bool valid_notebook_page(")
        self.assertIn("page->GetParent() == notebook", page_validation)
        self.assertIn("index > notebook->GetPageCount()", native_insert)
        native_remove = extract_function_body(api, "int32_t native_notebook_remove_page(")
        native_delete = extract_function_body(api, "int32_t native_notebook_delete_page(")
        self.assertIn("index >= notebook->GetPageCount()", native_remove)
        self.assertIn("index >= notebook->GetPageCount()", native_delete)

        # Remove detaches the page and retains the handle; Delete triggers the
        # normal wxEVT_DESTROY cleanup path. Neither lifetime registry moves.
        self.assertIn("RemovePage(index)", native_remove)
        self.assertIn("DeletePage(index)", native_delete)
        self.assertIn("install_ui_window_destroy_hook", proxy)
        self.assertNotIn("g_ui_handles", api)


    def test_native_menu_bar_and_submenu_mutations_live_in_menu_module(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        api = (SRC / "menu_api.cpp").read_text(encoding="utf-8")
        header = (SRC / "menu_api.h").read_text(encoding="utf-8")

        operations = {
            "ui_menu_append_submenu": ("int32_t", "native_menu_append_submenu", "Append("),
            "ui_menu_insert_submenu": ("int32_t", "native_menu_insert_submenu", "Insert("),
            "ui_menu_bar_append": ("int32_t", "native_menu_bar_append", "Append("),
            "ui_menu_bar_insert": ("int32_t", "native_menu_bar_insert", "Insert("),
            "ui_menu_bar_remove": ("int32_t", "native_menu_bar_remove", "Remove("),
            "ui_menu_bar_get_menu": ("uint64_t", "native_menu_bar_get_menu", "GetMenu("),
            "ui_menu_bar_replace": ("int32_t", "native_menu_bar_replace", "Replace("),
        }
        for name, (proxy_return, helper, native_method) in operations.items():
            proxy_body = extract_function_body(proxy, f"{proxy_return} {name}(")
            helper_return = "wxMenu*" if name in ("ui_menu_bar_remove", "ui_menu_bar_get_menu") else "int32_t"
            native_body = extract_function_body(api, f"{helper_return} {helper}(")
            with self.subTest(operation=name):
                self.assertIn(f"{helper}(", proxy_body)
                self.assertNotIn(native_method, proxy_body)
                self.assertIn(native_method, native_body)
                self.assertIn(f"{helper}(", header)

        for signature in (
            "bool native_menu_can_attach_submenu(",
            "bool native_menu_can_attach_to_bar(",
        ):
            self.assertIn(signature, api)
            self.assertIn(signature, header)

        # The menu module receives borrowed typed pointers only. Menu handles,
        # submenu-parent links and attachment flags remain in the proxy registry.
        self.assertIn("wxMenu* resolve_menu_handle(", header)
        self.assertIn("wxMenuBar* resolve_menu_bar_handle(", header)
        self.assertIn("submenu_entry->menu_parent = parent_menu_handle", proxy)
        self.assertIn("submenu_entry->menu_attached = true", proxy)
        self.assertIn("menu_entry->menu_attached = true", proxy)
        self.assertIn("register_ui_handle(displaced_menu", proxy)
        self.assertNotIn("UiHandleEntry", api)
        self.assertNotIn("g_ui_handles", api)
        self.assertNotIn("find_ui_handle(", api)

    def test_sizer_native_operations_live_behind_typed_proxy_resolvers(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        api = (SRC / "sizer_api.cpp").read_text(encoding="utf-8")
        header = (SRC / "sizer_api.h").read_text(encoding="utf-8")
        build_tool = (ROOT / "tools" / "build_real_kicad_proxy.py").read_text(encoding="utf-8")

        for signature in (
            "int32_t ui_sizer_add(",
            "int32_t ui_window_set_sizer(",
        ):
            with self.subTest(signature=signature):
                self.assertNotIn(signature, proxy)
                self.assertIn(signature, api)
                self.assertIn(signature, header)

        self.assertIn("create_native_sizer(", api)
        create_sizer = extract_function_body(api, "wxSizer* create_native_sizer(")
        self.assertIn("orientation != wxHORIZONTAL", create_sizer)
        self.assertIn("orientation != wxVERTICAL", create_sizer)
        self.assertIn("(rows > 0 || cols > 0)", create_sizer)
        add_sizer = extract_function_body(api, "int32_t ui_sizer_add(")
        self.assertIn("proportion < 0 || border < 0", add_sizer)
        self.assertIn("create_native_sizer(", proxy)
        self.assertIn('repository_src / "sizer_api.cpp"', build_tool)

        for private_symbol in ("UiHandleEntry", "g_ui_handles", "find_ui_handle("):
            with self.subTest(private_symbol=private_symbol):
                self.assertNotIn(private_symbol, api)

        for helper in (
            "resolve_sizer_add_access(",
            "resolve_sizer_window_access(",
            "record_sizer_parent(",
            "set_sizer_tree_owner(",
            "forget_sizer_tree_handles(",
            "window_belongs_to_editor_access(",
        ):
            with self.subTest(helper=helper):
                self.assertIn(helper, header)
                self.assertIn(helper, proxy)
                self.assertIn(helper, api)

        self.assertNotIn("on_gui_thread()", api)
        self.assertIn("void set_sizer_owner_recursive(", proxy)
        self.assertIn("void forget_ui_sizer_tree_handles(", proxy)

    def test_sizer_registry_metadata_and_recursive_teardown_stay_in_proxy(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        api = (SRC / "sizer_api.cpp").read_text(encoding="utf-8")

        for signature in (
            "void set_sizer_owner_recursive(",
            "void forget_ui_sizer_tree_handles(",
            "int32_t resolve_sizer_add_access(",
            "int32_t resolve_sizer_window_access(",
        ):
            with self.subTest(signature=signature):
                self.assertIn(signature, proxy)

        self.assertNotIn("g_ui_handles", api)
        self.assertNotIn("parent_sizer =", api)
        self.assertIn("record_sizer_parent(child_handle, sizer)", api)
        self.assertIn("set_sizer_tree_owner(", api)
        self.assertIn("forget_sizer_tree_handles(", api)

        create = extract_function_body(proxy, "uint64_t ui_sizer_create(")
        self.assertIn("register_ui_handle(", create)
        self.assertIn("UiHandleKind::Sizer", create)

        self.assertLessEqual(len(api.splitlines()), 220)

    def test_all_extension_callback_entry_points_use_the_no_throw_guard(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        runtime = (SRC / "extension_runtime.cpp").read_text(encoding="utf-8")
        property_events = (SRC / "property_grid_event_api.cpp").read_text(encoding="utf-8")

        for source, direct_calls in (
            (proxy, ("callback(user_data)", "observer.callback(", "deferred->callback(")),
            (runtime, ("get_api(KUA_EXTENSION_ABI_V1)", "api->initialize(", "extension.api->on_editor_window_created(",
                       "extension.api->on_editor_reset(", "it->api->shutdown(")),
            (property_events, ("callback(grid_handle,", "changing_callback(")),
        ):
            for direct_call in direct_calls:
                with self.subTest(direct_call=direct_call):
                    self.assertNotIn(direct_call, source)

        for source in (proxy, runtime, property_events):
            with self.subTest(source=source[:60]):
                self.assertIn("invoke_extension_callback(", source)

    def test_ui_handle_and_callback_tokens_share_one_collision_safe_allocator(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        allocator = extract_function_body(proxy, "uint64_t allocate_ui_token(")

        for registry in (
            "g_ui_handles",
            "g_menu_bindings",
            "g_property_grid_bindings",
            "g_window_observers",
            "g_selection_observers",
        ):
            with self.subTest(registry=registry):
                self.assertIn(f"{registry}.find(candidate)", allocator)

        self.assertIn("candidate == 0", allocator)
        self.assertEqual(proxy.count("g_next_ui_handle++"), 1)
        self.assertEqual(proxy.count("allocate_ui_token()"), 7)  # definition plus six call sites


    def test_native_selection_observer_uses_exported_wx_timer_and_coalesced_snapshots(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        api = (SRC / "selection_observer_api.cpp").read_text(encoding="utf-8")
        header = (SRC / "selection_observer_api.h").read_text(encoding="utf-8")

        self.assertIn("g_selection_observers", proxy)
        self.assertIn("release_native_selection_observer", extract_function_body(
            proxy, "void clear_selection_observers_for_frame(wxWindow* frame)\n{"
        ))
        self.assertIn("release_native_selection_observer", extract_function_body(
            proxy, "int32_t ui_selection_unobserve("
        ))
        self.assertIn("release_native_selection_observer", extract_function_body(
            proxy, "void disable_gui_callbacks_for_shutdown("
        ))
        self.assertIn("g_selection_observers.find(candidate)", extract_function_body(
            proxy, "uint64_t allocate_ui_token("
        ))
        self.assertIn("std::vector<CallbackSnapshot>", extract_function_body(
            proxy, "void dispatch_selection_observers("
        ))
        self.assertIn("current->second.callback != snapshot.callback", extract_function_body(
            proxy, "void dispatch_selection_observers("
        ))

        self.assertIn("ensure_native_selection_observer(", header)
        self.assertIn("void release_native_selection_observer", header)
        self.assertIn("class KuaSelectionObserverTimer final : public wxTimer", api)
        self.assertIn("kSelectionObserverPollIntervalMs = 100", api)
        self.assertIn("Start(kSelectionObserverPollIntervalMs)", api)
        self.assertIn("void Notify() override", api)
        self.assertIn("GetCurrentSelection()", api)
        self.assertIn("selection.Items()", api)
        self.assertIn("selection.GetLastAddedItem()", api)
        self.assertIn("primaryAddress", api)
        self.assertIn("m_Uuid.AsStdString()", api)
        self.assertIn("KUA_UI_SELECTION_CHANGED", api)
        self.assertIn("wxWeakRef<wxWindow>", api)
        self.assertIn("std::weak_ptr<KuaSelectionObserverTimer>", api)

        close_path = extract_function_body(proxy, "void notify_editor_window_created(")
        # Symbol Editor now has its own earlier close hook. Selection observers
        # belong only to the primary document editor close hook below.
        primary_close = close_path[close_path.index("if (window && is_primary_editor_frame(class_id))"):]
        close_hook = primary_close[primary_close.index("window->Bind(wxEVT_CLOSE_WINDOW"):]
        self.assertLess(
            close_hook.index("clear_selection_observers_for_frame(window);"),
            close_hook.index("event.Skip();"),
        )
        for hidden_symbol in ("TOOL_MANAGER", "TOOL_BASE", "TOOL_EVENT", "RegisterTool", "FindTool(", "MakeToolId"):
            with self.subTest(hidden_symbol=hidden_symbol):
                self.assertNotIn(hidden_symbol, api)

    def test_selection_observer_dispatch_uses_live_native_count_and_rechecks_tokens(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        dispatch = extract_function_body(proxy, "void dispatch_selection_observers(")

        self.assertIn("resolve_editor_frame_access(", dispatch)
        self.assertIn("GetCurrentSelection().GetSize()", dispatch)
        self.assertIn("std::numeric_limits<int32_t>::max()", dispatch)
        self.assertIn("std::vector<CallbackSnapshot>", dispatch)
        self.assertIn("g_selection_observers.find(snapshot.token)", dispatch)
        self.assertIn("current->second.callback != snapshot.callback", dispatch)
        self.assertIn("current->second.user_data != snapshot.user_data", dispatch)
        self.assertIn("invoke_extension_callback(", dispatch)

    def test_runtime_translation_unit_stays_below_the_size_budget(self) -> None:
        runtime = (SRC / "extension_runtime.cpp").read_text(encoding="utf-8")
        self.assertLessEqual(len(runtime.splitlines()), 400)

    def test_exact_source_build_compiles_the_runtime_translation_unit(self) -> None:
        build_tool = (ROOT / "tools" / "build_real_kicad_proxy.py").read_text(encoding="utf-8")
        self.assertIn('repository_src / "extension_runtime.cpp"', build_tool)


    def test_selection_observer_smoke_covers_reentrant_unobserve_and_callback_counts(self) -> None:
        support = (ROOT / "tests" / "native" / "real_smoke_test_support.cpp").read_text(encoding="utf-8")
        support_header = (ROOT / "tests" / "native" / "real_smoke_test_support.h").read_text(encoding="utf-8")
        fixture = (ROOT / "tests" / "native" / "real_smoke_document_view.cpp").read_text(encoding="utf-8")
        diagnostics = (ROOT / "tools" / "validate_real_kicad_diagnostics.py").read_text(encoding="utf-8")

        self.assertIn("reentrant_unobserve_token", support_header)
        callback = extract_function_body(support, "void on_native_selection_event(")
        self.assertIn("event_kind == KUA_UI_SELECTION_CHANGED", callback)
        self.assertIn("ui_selection_unobserve(token)", callback)
        self.assertIn("reentrant_unobserve_result", callback)

        self.assertIn("wait_for_selection_observer_counts", fixture)
        self.assertIn("selection_add_notified", fixture)
        self.assertIn("selection_remove_notified", fixture)
        self.assertIn("observer_stats.changed == 1", fixture)
        self.assertIn("cleanup_stats.changed == 2", fixture)
        self.assertIn("final_unobserve_result == 1", fixture)
        self.assertIn("shutdown_cleanup_observer", fixture)
        self.assertIn("shutdown_observer_armed", fixture)
        self.assertIn("state.selection_observer_cleanup_token = shutdown_cleanup_observer", fixture)
        self.assertIn("primary_stale_unobserve_result == -1", fixture)
        self.assertIn("pump_selection_events_for(150)", fixture)

        for required_diagnostic in (
            "primary_changed=1",
            "primary_reentrant_unbind=1",
            "primary_count=1",
            "secondary_changed_after_unbind=1",
            "secondary_count_after_remove=1",
        ):
            with self.subTest(required_diagnostic=required_diagnostic):
                self.assertIn(required_diagnostic, diagnostics)


    def test_symbol_editor_player_is_project_scoped_and_returns_a_reused_root_handle(self) -> None:
        proxy = (SRC / "kiface_proxy.cpp").read_text(encoding="utf-8")
        header = (ROOT / "include" / "kicad_unstable_api" / "extension_api.h").read_text(encoding="utf-8")
        runtime = (SRC / "extension_runtime.cpp").read_text(encoding="utf-8")

        open_symbol = extract_function_body(proxy, "uint64_t ui_symbol_editor_open(")
        self.assertIn("owner_state->second.editor_kind != KUA_EDITOR_SCHEMATIC", open_symbol)
        self.assertIn("owner_state->second.class_id != FRAME_SCH", open_symbol)
        self.assertIn("KIWAY* owning_kiway = owner_state->second.kiway", open_symbol)
        self.assertIn("Player(FRAME_SCH_SYMBOL_EDITOR, true)", open_symbol)
        self.assertIn("symbol_window->Show(true)", open_symbol)
        self.assertIn("symbol_window->Raise()", open_symbol)
        self.assertIn("symbol_window->SetFocus()", open_symbol)
        self.assertIn("symbol_state->second.window_handle", open_symbol)

        registration = extract_function_body(proxy, "void notify_editor_window_created(")
        self.assertIn("class_id == FRAME_SCH_SYMBOL_EDITOR", registration)
        self.assertIn("editor_kind = KUA_EDITOR_SYMBOL_EDITOR", registration)
        self.assertIn("register_ui_window(window, window)", registration)
        self.assertIn("notify_extensions_symbol_editor_window_created(live_context)", registration)

        destroy = extract_function_body(proxy, "void install_ui_window_destroy_hook(")
        self.assertIn("notify_extensions_symbol_editor_window_closed(editor_handle)", destroy)
        self.assertLess(destroy.index("invalidate_ui_window(window, true)"),
                        destroy.index("notify_extensions_symbol_editor_window_closed(editor_handle)"))
        resolver = extract_function_body(proxy, "bool resolve_editor_frame_access(")
        self.assertIn("frame_state->second.editor_kind != kEditorKind", resolver)
        self.assertIn("is_primary_editor_frame(frame_state->second.class_id)", resolver)

        self.assertIn("ui_symbol_editor_open", header)
        self.assertIn("KUA_EDITOR_SYMBOL_EDITOR", header)
        self.assertIn("extension_api_has_field", runtime)
        self.assertIn("kMinimumExtensionApiSize", runtime)
        self.assertIn("notify_extensions_symbol_editor_window_created", runtime)
        self.assertIn("notify_extensions_symbol_editor_window_closed", runtime)

    def test_symbol_editor_lifecycle_callbacks_are_optional_append_only_descriptor_fields(self) -> None:
        header = (ROOT / "include" / "kicad_unstable_api" / "extension_api.h").read_text(encoding="utf-8")
        runtime = (SRC / "extension_runtime.cpp").read_text(encoding="utf-8")

        extension = header.split("typedef struct KUA_ExtensionApi", 1)[1].split(
            "} KUA_ExtensionApi;", 1
        )[0]
        self.assertLess(extension.index("void (*shutdown)(void);"),
                        extension.index("void (*on_symbol_editor_window_created)"))
        self.assertLess(extension.index("void (*on_symbol_editor_window_created)"),
                        extension.index("void (*on_symbol_editor_window_closed)"))
        self.assertIn("offsetof(KUA_ExtensionApi, shutdown)", runtime)
        self.assertIn("field_end", runtime)
        self.assertIn("extension_api_has_field(extension.api, field_end)", runtime)

if __name__ == "__main__":
    unittest.main()

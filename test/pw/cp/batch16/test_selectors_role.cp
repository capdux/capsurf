import { chromium, Browser, Page, LaunchOptions, ByRoleOptions } from "playwright";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[selectors_role] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[selectors_role] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[selectors_role] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[selectors_role] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should detect roles
    if (shouldRunCase(case_filter, "should detect roles")) {
        page.setContent(
            "<button>Hello</button><select multiple=\"\" size=\"2\"></select><select></select><h3>Heading</h3><details><summary>Hello</summary></details><div role=\"dialog\">I am a dialog</div>",
        ) catch {};
        const r_btn = page.locator("role=button").evaluateAll(alloc, "els => els.map(e => e.outerHTML)") catch "";
        const r_lb = page.locator("role=listbox").evaluateAll(alloc, "els => els.map(e => e.outerHTML)") catch "";
        const r_cb = page.locator("role=combobox").evaluateAll(alloc, "els => els.map(e => e.outerHTML)") catch "";
        const r_hd = page.locator("role=heading").evaluateAll(alloc, "els => els.map(e => e.outerHTML)") catch "";
        const r_gp = page.locator("role=group").evaluateAll(alloc, "els => els.map(e => e.outerHTML)") catch "";
        const r_dg = page.locator("role=dialog").evaluateAll(alloc, "els => els.map(e => e.outerHTML)") catch "";
        const c_mi1 = page.locator("role=menuitem").count() catch 99;
        const c_mi2 = page.getByRole("menuitem", ByRoleOptions{}).count() catch 99;
        const ok = std.mem.indexOf(u8, r_btn, "<button>Hello</button>") != null
            && std.mem.indexOf(u8, r_lb, "<select") != null
            && std.mem.indexOf(u8, r_cb, "<select></select>") != null
            && std.mem.indexOf(u8, r_hd, "<h3>Heading</h3>") != null
            && std.mem.indexOf(u8, r_gp, "<details>") != null
            && std.mem.indexOf(u8, r_dg, "I am a dialog") != null
            && c_mi1 == 0 && c_mi2 == 0;
        checkCase(&passed, &failed, "should detect roles", ok);
    }

    // 2. should support selected
    if (shouldRunCase(case_filter, "should support selected")) {
        page.setContent(
            "<select><option>Hi</option><option selected>Hello</option></select><div><div role=\"option\" aria-selected=\"true\">Hi</div><div role=\"option\" aria-selected=\"false\">Hello</div></div>",
        ) catch {};
        const c1 = page.locator("role=option[selected]").count() catch 0;
        const c2 = page.locator("role=option[selected=true]").count() catch 0;
        const c3 = page.getByRole("option", ByRoleOptions{ selected: true }).count() catch 0;
        const c4 = page.locator("role=option[selected=false]").count() catch 0;
        const c5 = page.getByRole("option", ByRoleOptions{ selected: false }).count() catch 0;
        checkCase(&passed, &failed, "should support selected", c1 == 2 && c2 == 2 && c3 == 2 && c4 == 2 && c5 == 2);
    }

    // 3. should support checked
    if (shouldRunCase(case_filter, "should support checked")) {
        page.setContent(
            "<input type=checkbox><input type=checkbox checked><input type=checkbox indeterminate><div role=checkbox aria-checked=\"true\">Hi</div><div role=checkbox aria-checked=\"false\">Hello</div><div role=checkbox>Unknown</div>",
        ) catch {};
        * = page.evaluate("document.querySelector('[indeterminate]').indeterminate = true") catch "";
        const c1 = page.locator("role=checkbox[checked]").count() catch 0;
        const c2 = page.locator("role=checkbox[checked=true]").count() catch 0;
        const c3 = page.getByRole("checkbox", ByRoleOptions{ checked: true }).count() catch 0;
        const c4 = page.locator("role=checkbox[checked=false]").count() catch 0;
        const c5 = page.getByRole("checkbox", ByRoleOptions{ checked: false }).count() catch 0;
        const c6 = page.locator("role=checkbox[checked=\"mixed\"]").count() catch 0;
        const c7 = page.locator("role=checkbox").count() catch 0;
        checkCase(&passed, &failed, "should support checked", c1 == 2 && c2 == 2 && c3 == 2 && c4 == 3 && c5 == 3 && c6 == 1 && c7 == 6);
    }

    // 4. should support pressed
    if (shouldRunCase(case_filter, "should support pressed")) {
        page.setContent(
            "<button>Hi</button><button aria-pressed=\"true\">Hello</button><button aria-pressed=\"false\">Bye</button><button aria-pressed=\"mixed\">Mixed</button>",
        ) catch {};
        const c1 = page.locator("role=button[pressed]").count() catch 0;
        const c2 = page.locator("role=button[pressed=true]").count() catch 0;
        const c3 = page.getByRole("button", ByRoleOptions{ pressed: true }).count() catch 0;
        const c4 = page.locator("role=button[pressed=false]").count() catch 0;
        const c5 = page.getByRole("button", ByRoleOptions{ pressed: false }).count() catch 0;
        const c6 = page.locator("role=button[pressed=\"mixed\"]").count() catch 0;
        const c7 = page.locator("role=button").count() catch 0;
        checkCase(&passed, &failed, "should support pressed", c1 == 1 && c2 == 1 && c3 == 1 && c4 == 2 && c5 == 2 && c6 == 1 && c7 == 4);
    }

    // 5. should support expanded
    if (shouldRunCase(case_filter, "should support expanded")) {
        page.setContent(
            "<div role=\"treeitem\">Hi</div><div role=\"treeitem\" aria-expanded=\"true\">Hello</div><div role=\"treeitem\" aria-expanded=\"false\">Bye</div>",
        ) catch {};
        const c1 = page.locator("role=treeitem").count() catch 0;
        const c2 = page.getByRole("treeitem", ByRoleOptions{}).count() catch 0;
        const c3 = page.locator("role=treeitem[expanded]").count() catch 0;
        const c4 = page.locator("role=treeitem[expanded=true]").count() catch 0;
        const c5 = page.locator("role=treeitem[expanded=false]").count() catch 0;
        const c6 = page.locator("[role=treeitem]:not([aria-expanded])").count() catch 0;
        checkCase(&passed, &failed, "should support expanded", c1 == 3 && c2 == 3 && c3 == 1 && c4 == 1 && c5 == 1 && c6 == 1);
    }

    // 6. should support disabled
    if (shouldRunCase(case_filter, "should support disabled")) {
        page.setContent(
            "<button>Hi</button><button disabled>Bye</button><button aria-disabled=\"true\">Hello</button><button aria-disabled=\"false\">Oh</button><fieldset disabled><button>Yay</button></fieldset><select><optgroup disabled><option>one</option></optgroup><optgroup><option>two</option></optgroup><option disabled>three</option></select>",
        ) catch {};
        const c1 = page.locator("role=button[disabled]").count() catch 0;
        const c2 = page.locator("role=button[disabled=true]").count() catch 0;
        const c3 = page.getByRole("button", ByRoleOptions{ disabled: true }).count() catch 0;
        const c4 = page.locator("role=button[disabled=false]").count() catch 0;
        const c5 = page.getByRole("button", ByRoleOptions{ disabled: false }).count() catch 0;
        const c6 = page.getByRole("option", ByRoleOptions{ disabled: true }).count() catch 0;
        const c7 = page.getByRole("option", ByRoleOptions{ disabled: false }).count() catch 0;
        const c8 = page.getByRole("option", ByRoleOptions{}).count() catch 0;
        checkCase(&passed, &failed, "should support disabled", c1 == 3 && c2 == 3 && c3 == 3 && c4 == 2 && c5 == 2 && c6 == 2 && c7 == 1 && c8 == 3);
    }

    // 7. should inherit disabled from the ancestor
    if (shouldRunCase(case_filter, "should inherit disabled from ancestor")) {
        page.setContent("<span aria-disabled=\"true\"><button>Click me!</button></span>") catch {};
        const b_dis = page.locator("button").isDisabled() catch false;
        page.setContent("<span aria-disabled=\"true\"><h1>Heading</h1></span>") catch {};
        const h_dis = page.locator("h1").isDisabled() catch true;
        checkCase(&passed, &failed, "should inherit disabled from ancestor", b_dis && !h_dis);
    }

    // 8. should support disabled fieldset
    if (shouldRunCase(case_filter, "should support disabled fieldset")) {
        page.setContent(
            "<fieldset disabled><input></input><button data-testid=\"inside-fieldset-element\">x</button><legend><button data-testid=\"inside-legend-element\">legend</button></legend></fieldset><fieldset disabled><legend><div><button data-testid=\"nested-inside-legend-element\">x</button></div></legend></fieldset><fieldset disabled><div></div><legend><button data-testid=\"first-legend-element\">x</button></legend><legend><button data-testid=\"second-legend-element\">x</button></legend></fieldset><fieldset disabled><fieldset><button data-testid=\"deep-button\">x</button></fieldset></fieldset>",
        ) catch {};
        const e1 = page.getByTestId("inside-legend-element").isEnabled() catch false;
        const e2 = page.getByTestId("nested-inside-legend-element").isEnabled() catch false;
        const e3 = page.getByTestId("first-legend-element").isEnabled() catch false;
        const d1 = page.getByTestId("second-legend-element").isDisabled() catch false;
        const d2 = page.getByTestId("deep-button").isDisabled() catch false;
        checkCase(&passed, &failed, "should support disabled fieldset", e1 && e2 && e3 && d1 && d2);
    }

    // 9. should support level
    if (shouldRunCase(case_filter, "should support level")) {
        page.setContent("<h1>Hello</h1><h3>Hi</h3><div role=\"heading\" aria-level=\"5\">Bye</div>") catch {};
        const c1 = page.locator("role=heading[level=1]").count() catch 0;
        const c2 = page.getByRole("heading", ByRoleOptions{ level: 1 }).count() catch 0;
        const c3 = page.locator("role=heading[level=3]").count() catch 0;
        const c4 = page.getByRole("heading", ByRoleOptions{ level: 3 }).count() catch 0;
        const c5 = page.locator("role=heading[level=5]").count() catch 0;
        checkCase(&passed, &failed, "should support level", c1 == 1 && c2 == 1 && c3 == 1 && c4 == 1 && c5 == 1);
    }

    // 10. should filter hidden, unless explicitly asked for
    if (shouldRunCase(case_filter, "should filter hidden")) {
        page.setContent(
            "<button>Hi</button><button hidden>Hello</button><button aria-hidden=\"true\">Yay</button><button aria-hidden=\"false\">Nay</button><button style=\"visibility:hidden\">Bye</button><div style=\"visibility:hidden\"><button>Oh</button></div><div style=\"visibility:hidden\"><button style=\"visibility:visible\">Still here</button></div><button style=\"display:none\">Never</button><div id=host1></div><div id=host2 style=\"display:none\"></div><input name=\"one\"><details><summary>Open form</summary><label>Label<input name=\"two\"></label></details><select><option style=\"visibility:hidden\">One</option><option style=\"display:none\">Two</option><option>Three</option></select><script>function addButton(host, text){const root=host.attachShadow({mode:'open'});const b=document.createElement('button');b.textContent=text;root.appendChild(b);}addButton(document.getElementById('host1'),'Shadow1');addButton(document.getElementById('host2'),'Shadow2');</script>",
        ) catch {};
        const c1 = page.locator("role=button").count() catch 0;
        const c2 = page.locator("role=button[include-hidden]").count() catch 0;
        const c3 = page.locator("role=button[include-hidden=true]").count() catch 0;
        const c4 = page.locator("role=button[include-hidden=false]").count() catch 0;
        const c5 = page.locator("role=textbox").count() catch 0;
        const c6 = page.locator("role=option").count() catch 0;
        checkCase(&passed, &failed, "should filter hidden", c1 == 4 && c2 == 10 && c3 == 10 && c4 == 4 && c5 == 1 && c6 == 2);
    }

    // 11. should support name
    if (shouldRunCase(case_filter, "should support name")) {
        page.setContent(
            "<div role=\"button\" aria-label=\" Hello \"></div><div role=\"button\" aria-label=\"Hallo\"></div><div role=\"button\" aria-label=\"Hello\" aria-hidden=\"true\"></div><div role=\"button\" aria-label=\"123\" aria-hidden=\"true\"></div>",
        ) catch {};
        const c1 = page.locator("role=button[name=\"Hello\"]").count() catch 0;
        const c2 = page.locator("role=button[name=\" \n Hello \"]").count() catch 0;
        const c3 = page.getByRole("button", ByRoleOptions{ name: "Hello" }).count() catch 0;
        const c4 = page.locator("role=button[name*=\"all\"]").count() catch 0;
        const c5 = page.locator("role=button[name=/^H[ae]llo$/]").count() catch 0;
        const c6 = page.locator("role=button[name=/h.*o/i]").count() catch 0;
        const c7 = page.locator("role=button[name=\"Hello\"][include-hidden]").count() catch 0;
        const c8 = page.locator("role=button[name=Hello]").count() catch 0;
        const c9 = page.locator("role=button[name=123][include-hidden]").count() catch 0;
        checkCase(&passed, &failed, "should support name", c1 == 1 && c2 == 1 && c3 == 1 && c4 == 1 && c5 == 2 && c6 == 2 && c7 == 2 && c8 == 1 && c9 == 1);
    }

    // 12. should support option name with html whitespace
    if (shouldRunCase(case_filter, "option name with html whitespace")) {
        page.setContent("<select><option value=\"html\">&nbsp;HTML</option></select>") catch {};
        const c = page.getByRole("option", ByRoleOptions{ name: "HTML" }).count() catch 0;
        checkCase(&passed, &failed, "option name with html whitespace", c == 1);
    }

    // 13. errors
    if (shouldRunCase(case_filter, "errors")) {
        let e0 = false;
        * = page.querySelector("role=[bar]") catch { e0 = true; };
        let e1 = false;
        * = page.querySelector("role=foo[sElected]") catch { e1 = true; };
        let e2 = false;
        * = page.querySelector("role=heading[level=\"bar\"]") catch { e2 = true; };
        let e3 = false;
        * = page.querySelector("role=checkbox[checked=\"bar\"]") catch { e3 = true; };
        let e4 = false;
        * = page.querySelector("role=button[level=3]") catch { e4 = true; };
        let e5 = false;
        * = page.querySelector("role=button[name]") catch { e5 = true; };
        checkCase(&passed, &failed, "errors", e0 && e1 && e2 && e3 && e4 && e5);
    }

    // 14. hidden with shadow dom slots
    if (shouldRunCase(case_filter, "hidden with shadow dom slots")) {
        page.setContent(
            "<div make-hidden><button>hidden1</button></div><div make-hidden><span><button>hidden2</button></span></div><div><button>visible1</button></div><div><span><button>visible2</button></span></div><script>for (const div of document.querySelectorAll('div')) { const hidden = div.hasAttribute('make-hidden'); div.attachShadow({ mode: 'open' }).innerHTML = hidden ? 'nothing to see here' : '<slot></slot>'; }</script>",
        ) catch {};
        const c1 = page.locator("role=button").count() catch 0;
        const c2 = page.locator("role=button[include-hidden]").count() catch 0;
        checkCase(&passed, &failed, "hidden with shadow dom slots", c1 == 2 && c2 == 4);
    }

    // 15. should support output accessible name
    if (shouldRunCase(case_filter, "should support output accessible name")) {
        page.setContent("<label>Output1<output>output</output></label>") catch {};
        const vis = page.getByRole("status", ByRoleOptions{ name: "Output1" }).isVisible() catch false;
        checkCase(&passed, &failed, "should support output accessible name", vis);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

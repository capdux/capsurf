import { chromium, Browser, Page, LaunchOptions, Locator, ByRoleOptions, Frame } from "playwright";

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
        std.debug.print("[selectors_get_by] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[selectors_get_by] FAIL: {s}\n", .{name});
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
        std.debug.print("[selectors_get_by] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[selectors_get_by] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. getByTestId should work
    if (shouldRunCase(case_filter, "getByTestId should work")) {
        page.setContent("<div><div data-testid=\"Hello\">Hello world</div></div>") catch {};
        const t1 = page.getByTestId("Hello").textContent(alloc) catch "";
        let ok = std.mem.eql(u8, t1, "Hello world");
        if (mf := page.mainFrame() catch null) {
            const t2 = mf.getByTestId("Hello").textContent(alloc) catch "";
            if (!std.mem.eql(u8, t2, "Hello world")) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "getByTestId should work", ok);
    }

    // 2. getByTestId should escape id
    if (shouldRunCase(case_filter, "getByTestId should escape id")) {
        page.setContent("<div><div data-testid='He\"llo'>Hello world</div></div>") catch {};
        const t = page.getByTestId("He\"llo").textContent(alloc) catch "";
        checkCase(&passed, &failed, "getByTestId should escape id", std.mem.eql(u8, t, "Hello world"));
    }

    // 3. getByText should work
    if (shouldRunCase(case_filter, "getByText should work")) {
        page.setContent("<div>yo</div><div>ya</div><div>\nye  </div>") catch {};
        const h1 = page.getByText("ye", false).evaluate(alloc, "e => e.outerHTML") catch "";
        let ok = std.mem.indexOf(u8, h1, ">\nye  </div>") != null;

        page.setContent("<div> ye </div><div>ye</div>") catch {};
        const h2 = page.getByText("ye", true).first().evaluate(alloc, "e => e.outerHTML") catch "";
        if (std.mem.indexOf(u8, h2, "> ye </div>") == null) ok = false;

        page.setContent("<div>Hello world</div><div>Hello</div>") catch {};
        const h3 = page.getByText("Hello", true).evaluate(alloc, "e => e.outerHTML") catch "";
        if (std.mem.indexOf(u8, h3, ">Hello</div>") == null) ok = false;

        checkCase(&passed, &failed, "getByText should work", ok);
    }

    // 4. getByLabel should work
    if (shouldRunCase(case_filter, "getByLabel should work")) {
        page.setContent("<div><label for=target>Name</label><input id=target type=text></div>") catch {};
        const n1 = page.getByText("Name", false).evaluate(alloc, "e => e.nodeName") catch "";
        const n2 = page.getByLabel("Name", false).evaluate(alloc, "e => e.nodeName") catch "";
        let ok = std.mem.eql(u8, n1, "LABEL") && std.mem.eql(u8, n2, "INPUT");
        if (mf := page.mainFrame() catch null) {
            const n3 = mf.getByLabel("Name", false).evaluate(alloc, "e => e.nodeName") catch "";
            if (!std.mem.eql(u8, n3, "INPUT")) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "getByLabel should work", ok);
    }

    // 5. getByLabel should work with nested elements
    if (shouldRunCase(case_filter, "getByLabel nested elements")) {
        page.setContent("<label for=target>Last <span>Name</span></label><input id=target type=text>") catch {};
        const id1 = page.getByLabel("last name", false).getAttribute(alloc, "id") catch null;
        const id2 = page.getByLabel("st na", false).getAttribute(alloc, "id") catch null;
        const id3 = page.getByLabel("Name", false).getAttribute(alloc, "id") catch null;
        const id4 = page.getByLabel("Last Name", true).getAttribute(alloc, "id") catch null;
        const c_neg1 = page.getByLabel("Last", true).count() catch 99;
        const c_neg2 = page.getByLabel("last name", true).count() catch 99;
        const c_neg3 = page.getByLabel("Name", true).count() catch 99;
        const c_neg4 = page.getByLabel("what?", false).count() catch 99;
        const ok = (id1 != null && std.mem.eql(u8, id1.?, "target"))
            && (id2 != null && std.mem.eql(u8, id2.?, "target"))
            && (id3 != null && std.mem.eql(u8, id3.?, "target"))
            && (id4 != null && std.mem.eql(u8, id4.?, "target"))
            && c_neg1 == 0 && c_neg2 == 0 && c_neg3 == 0 && c_neg4 == 0;
        checkCase(&passed, &failed, "getByLabel nested elements", ok);
    }

    // 6. getByLabel multiply-labelled input
    if (shouldRunCase(case_filter, "getByLabel multiply-labelled input")) {
        page.setContent("<label for=target>Name</label><input id=target type=text><label for=target>First or Last</label>") catch {};
        const id1 = page.getByLabel("Name", false).evaluate(alloc, "e => e.id") catch "";
        const id2 = page.getByLabel("First or Last", false).evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "getByLabel multiply-labelled input", std.mem.eql(u8, id1, "target") && std.mem.eql(u8, id2, "target"));
    }

    // 7. getByLabel ancestor label and multiple controls
    if (shouldRunCase(case_filter, "getByLabel ancestor label")) {
        page.setContent("<label>Name<button id=target>Click me</button><input type=text></label>") catch {};
        const id1 = page.getByLabel("Name", false).evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "getByLabel ancestor label", std.mem.eql(u8, id1, "target"));
    }

    // 8. getByLabel ancestor label and for
    if (shouldRunCase(case_filter, "getByLabel ancestor label and for")) {
        page.setContent("<label for=target>Name<input type=text id=nontarget></label><input type=text id=target>") catch {};
        const id1 = page.getByLabel("Name", false).evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "getByLabel ancestor label and for", std.mem.eql(u8, id1, "target"));
    }

    // 9. getByLabel aria-labelledby
    if (shouldRunCase(case_filter, "getByLabel aria-labelledby")) {
        page.setContent("<label id=name-label>Name</label><button aria-labelledby=name-label>Click me</button>") catch {};
        const tc = page.getByLabel("Name", false).evaluate(alloc, "e => e.textContent") catch "";
        checkCase(&passed, &failed, "getByLabel aria-labelledby", std.mem.eql(u8, tc, "Click me"));
    }

    // 10. getByLabel prioritize aria-labelledby over native label
    if (shouldRunCase(case_filter, "getByLabel prioritize aria-labelledby")) {
        page.setContent("<label id=name-label>Name</label><label>Wrong<button aria-labelledby=name-label>Click me</button></label>") catch {};
        const tc = page.getByLabel("Name", false).evaluate(alloc, "e => e.textContent") catch "";
        checkCase(&passed, &failed, "getByLabel prioritize aria-labelledby", std.mem.eql(u8, tc, "Click me"));
    }

    // 11. getByLabel aria-label
    if (shouldRunCase(case_filter, "getByLabel aria-label")) {
        page.setContent("<input id=target aria-label=\"Name\">") catch {};
        const id1 = page.getByLabel("Name", false).evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "getByLabel aria-label", std.mem.eql(u8, id1, "target"));
    }

    // 12. getByLabel ignore empty aria-label
    if (shouldRunCase(case_filter, "getByLabel ignore empty aria-label")) {
        page.setContent("<label for=target>Last Name</label><input id=target type=text aria-label>") catch {};
        const id1 = page.getByLabel("Last Name", false).evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "getByLabel ignore empty aria-label", std.mem.eql(u8, id1, "target"));
    }

    // 13. getByLabel prioritize aria-labelledby over aria-label
    if (shouldRunCase(case_filter, "getByLabel aria-labelledby over aria-label")) {
        page.setContent("<label id=other-label>Other</label><input id=target aria-label=\"Name\" aria-labelledby=other-label>") catch {};
        const id1 = page.getByLabel("Other", false).evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "getByLabel aria-labelledby over aria-label", std.mem.eql(u8, id1, "target"));
    }

    // 14. getByPlaceholder should work
    if (shouldRunCase(case_filter, "getByPlaceholder should work")) {
        page.setContent("<div><input placeholder='Hello'><input placeholder='Hello World'></div>") catch {};
        const c1 = page.getByPlaceholder("hello", false).count() catch 0;
        const c2 = page.getByPlaceholder("Hello", true).count() catch 0;
        let ok = c1 == 2 && c2 == 1;
        if (mf := page.mainFrame() catch null) {
            const c3 = mf.getByPlaceholder("hello", false).count() catch 0;
            if (c3 != 2) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "getByPlaceholder should work", ok);
    }

    // 15. getBy escaping
    if (shouldRunCase(case_filter, "getBy escaping")) {
        page.setContent("<label id=label for=control>Hello my\nwo\"rld</label><input id=control />") catch {};
        * = page.evaluate("(() => { const i = document.querySelector('input'); i.setAttribute('placeholder', 'hello my\\nwo\"rld'); })()") catch "";
        const id1 = page.getByText("hello my\nwo\"rld", false).getAttribute(alloc, "id") catch null;
        const id2 = page.getByText("hello       my     wo\"rld", false).getAttribute(alloc, "id") catch null;
        const id3 = page.getByLabel("hello my\nwo\"rld", false).getAttribute(alloc, "id") catch null;
        const id4 = page.getByPlaceholder("hello my\nwo\"rld", false).getAttribute(alloc, "id") catch null;

        page.setContent("<label for=target>foo &gt;&gt; bar</label><input id=target>") catch {};
        * = page.evaluate("document.querySelector('input').setAttribute('placeholder', 'foo >> bar')") catch "";
        const tc1 = page.getByText("foo >> bar", false).textContent(alloc) catch "";
        const id5 = page.getByLabel("foo >> bar", false).getAttribute(alloc, "id") catch null;
        const id6 = page.getByPlaceholder("foo >> bar", false).getAttribute(alloc, "id") catch null;

        const ok = (id1 != null && std.mem.eql(u8, id1.?, "label"))
            && (id2 != null && std.mem.eql(u8, id2.?, "label"))
            && (id3 != null && std.mem.eql(u8, id3.?, "control"))
            && (id4 != null && std.mem.eql(u8, id4.?, "control"))
            && std.mem.eql(u8, tc1, "foo >> bar")
            && (id5 != null && std.mem.eql(u8, id5.?, "target"))
            && (id6 != null && std.mem.eql(u8, id6.?, "target"));
        checkCase(&passed, &failed, "getBy escaping", ok);
    }

    // 16. getByRole escaping
    if (shouldRunCase(case_filter, "getByRole escaping")) {
        page.setContent("<a href=\"https://playwright.dev\">issues 123</a><a href=\"https://playwright.dev\">he llo 56</a><button>Click me</button>") catch {};
        const c_btn = page.getByRole("button", ByRoleOptions{}).count() catch 0;
        const c_lnk = page.getByRole("link", ByRoleOptions{}).count() catch 0;
        const c_iss = page.getByRole("link", ByRoleOptions{ name: "issues 123" }).count() catch 0;
        const c_sues = page.getByRole("link", ByRoleOptions{ name: "sues" }).count() catch 0;
        const c_ws = page.getByRole("link", ByRoleOptions{ name: "  he    \n  llo " }).count() catch 0;
        const c_btn_iss = page.getByRole("button", ByRoleOptions{ name: "issues" }).count() catch 99;
        const c_sues_exact = page.getByRole("link", ByRoleOptions{ name: "sues", exact: true }).count() catch 99;
        const c_ws_exact = page.getByRole("link", ByRoleOptions{ name: "   he \n llo 56 ", exact: true }).count() catch 0;
        const c_click_exact = page.getByRole("button", ByRoleOptions{ name: "Click me", exact: true }).count() catch 0;

        const ok = c_btn == 1 && c_lnk == 2 && c_iss == 1 && c_sues == 1
            && c_ws == 1 && c_btn_iss == 0 && c_sues_exact == 0
            && c_ws_exact == 1 && c_click_exact == 1;
        checkCase(&passed, &failed, "getByRole escaping", ok);
    }

    // 17. getByAltText should work
    if (shouldRunCase(case_filter, "getByAltText should work")) {
        page.setContent("<div><input alt='Hello'><input alt='Hello World'></div>") catch {};
        const c1 = page.getByAltText("hello", false).count() catch 0;
        const c2 = page.getByAltText("Hello", true).count() catch 0;
        const c3 = page.locator("div").getByAltText("hello", false).count() catch 0;
        checkCase(&passed, &failed, "getByAltText should work", c1 == 2 && c2 == 1 && c3 == 2);
    }

    // 18. getByTitle should work
    if (shouldRunCase(case_filter, "getByTitle should work")) {
        page.setContent("<div><input title='Hello'><input title='Hello World'></div>") catch {};
        const c1 = page.getByTitle("hello", false).count() catch 0;
        const c2 = page.getByTitle("Hello", true).count() catch 0;
        const c3 = page.locator("div").getByTitle("hello", false).count() catch 0;
        checkCase(&passed, &failed, "getByTitle should work", c1 == 2 && c2 == 1 && c3 == 2);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

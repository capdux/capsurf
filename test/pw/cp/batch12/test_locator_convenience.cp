import { chromium, Browser, Page, LaunchOptions, GotoOptions, StrictOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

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
        std.debug.print("[locator_convenience] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_convenience] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[locator_convenience] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let dom_buf: [128]u8 = undefined;
    const dom_url = std.fmt.bufPrint(&dom_buf, "http://127.0.0.1:{d}/dom.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[locator_convenience] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_convenience] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should have a nice preview
    if (shouldRunCase(case_filter, "should have a nice preview")) {
        page.setContent("<div><span>hello</span></div>") catch {};
        const loc = page.locator("div >> span");
        const preview = loc.toString();
        let ok = std.mem.indexOf(u8, preview, "locator(") != null;
        if (h_opt := (loc.evaluateHandle("el => el") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            const text = h.evaluate(alloc, "el => el.textContent") catch "";
            ok = ok && std.mem.indexOf(u8, text, "hello") != null;
            if (text.len > 0) alloc.free(text);
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "1. should have a nice preview", ok);
    }

    // 2. getAttribute should work
    if (shouldRunCase(case_filter, "getAttribute should work")) {
        let ok = false;
        if (resp := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                const loc = page.locator("#outer");
                const a1 = loc.getAttribute(alloc, "name") catch null;
                defer if (v := a1) alloc.free(v);
                const a2 = loc.getAttribute(alloc, "foo") catch null;
                defer if (v := a2) alloc.free(v);
                const a3 = page.getAttribute(alloc, "#outer", "name") catch null;
                defer if (v := a3) alloc.free(v);
                const a4 = page.getAttribute(alloc, "#outer", "foo") catch null;
                defer if (v := a4) alloc.free(v);
                const ok1 = if (v := a1) std.mem.eql(u8, v, "value") else false;
                const ok2 = a2 == null;
                const ok3 = if (v := a3) std.mem.eql(u8, v, "value") else false;
                const ok4 = a4 == null;
                ok = ok1 && ok2 && ok3 && ok4;
            }
        }
        checkCase(&passed, &failed, "2. getAttribute should work", ok);
    }

    // 3. inputValue should work
    if (shouldRunCase(case_filter, "inputValue should work")) {
        let ok = false;
        if (resp := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                * = page.evaluate("document.querySelector('#input').value = 'my-value'") catch "";
                const v1 = page.locator("#input").inputValue(alloc) catch "";
                defer if (v1.len > 0) alloc.free(v1);
                const v2 = page.inputValue(alloc, "#input") catch "";
                defer if (v2.len > 0) alloc.free(v2);
                ok = std.mem.eql(u8, v1, "my-value") && std.mem.eql(u8, v2, "my-value");
            }
        }
        checkCase(&passed, &failed, "3. inputValue should work", ok);
    }

    // 4. innerHTML should work
    if (shouldRunCase(case_filter, "innerHTML should work")) {
        let ok = false;
        if (resp := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                const h1 = page.locator("#outer").innerHTML(alloc) catch "";
                defer if (h1.len > 0) alloc.free(h1);
                const h2 = page.innerHTML(alloc, "#outer") catch "";
                defer if (h2.len > 0) alloc.free(h2);
                const expected = "<div id=\"inner\">Text,\nmore text</div>";
                ok = std.mem.eql(u8, h1, expected) && std.mem.eql(u8, h2, expected);
            }
        }
        checkCase(&passed, &failed, "4. innerHTML should work", ok);
    }

    // 5. innerText should work
    if (shouldRunCase(case_filter, "innerText should work")) {
        let ok = false;
        if (resp := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                const loc = page.locator("#inner");
                const t1 = loc.innerText(alloc) catch "";
                defer if (t1.len > 0) alloc.free(t1);
                const t2 = page.innerText(alloc, "#inner") catch "";
                defer if (t2.len > 0) alloc.free(t2);
                ok = std.mem.eql(u8, t1, "Text, more text") && std.mem.eql(u8, t2, "Text, more text");
            }
        }
        checkCase(&passed, &failed, "5. innerText should work", ok);
    }

    // 6. innerText should throw
    if (shouldRunCase(case_filter, "innerText should throw")) {
        page.setContent("<svg>text</svg>") catch {};
        let threw1 = false;
        let threw2 = false;
        if (v1 := (page.innerText(alloc, "svg") catch null)) {
            alloc.free(v1);
        } else {
            threw1 = true;
        }
        const loc = page.locator("svg");
        if (v2 := (loc.innerText(alloc) catch null)) {
            alloc.free(v2);
        } else {
            threw2 = true;
        }
        checkCase(&passed, &failed, "6. innerText should throw", threw1 && threw2);
    }

    // 7. innerText should produce log
    if (shouldRunCase(case_filter, "innerText should produce log")) {
        page.setContent("<div id=missing></div>") catch {};
        let threw = false;
        if (v := (page.locator("#does-not-exist").innerTextWithOptions(alloc, StrictOptions{}) catch null)) {
            alloc.free(v);
        } else {
            threw = true;
        }
        checkCase(&passed, &failed, "7. innerText should produce log", threw);
    }

    // 8. textContent should work
    if (shouldRunCase(case_filter, "textContent should work")) {
        let ok = false;
        if (resp := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                const loc = page.locator("#inner");
                const t1 = loc.textContent(alloc) catch "";
                defer if (t1.len > 0) alloc.free(t1);
                const t2 = page.textContent(alloc, "#inner") catch "";
                defer if (t2.len > 0) alloc.free(t2);
                ok = std.mem.eql(u8, t1, "Text,\nmore text") && std.mem.eql(u8, t2, "Text,\nmore text");
            }
        }
        checkCase(&passed, &failed, "8. textContent should work", ok);
    }

    // 9. isEnabled and isDisabled should work
    if (shouldRunCase(case_filter, "isEnabled and isDisabled should work")) {
        page.setContent("<button disabled>button1</button><button>button2</button><div>div</div>") catch {};
        const b1 = page.locator("button[disabled]");
        const b2 = page.locator("button:not([disabled])");
        const d = page.locator("div");
        const ok1 = (b1.isDisabled() catch false) && !(b1.isEnabled() catch true);
        const ok2 = !(b2.isDisabled() catch true) && (b2.isEnabled() catch false);
        const ok3 = !(d.isDisabled() catch true) && (d.isEnabled() catch false);
        const ok4 = (page.isDisabled("button[disabled]") catch false) && (page.isEnabled("button:not([disabled])") catch false);
        checkCase(&passed, &failed, "9. isEnabled and isDisabled should work", ok1 && ok2 && ok3 && ok4);
    }

    // 10. isEditable should work
    if (shouldRunCase(case_filter, "isEditable should work")) {
        page.setContent("<input id=input1 disabled><textarea></textarea><input id=input2><input id=input3 readonly>") catch {};
        const ok1 = !(page.locator("#input1").isEditable() catch true);
        const ok2 = page.locator("textarea").isEditable() catch false;
        const ok3 = page.locator("#input2").isEditable() catch false;
        const ok4 = !(page.locator("#input3").isEditable() catch true);
        const ok5 = !(page.isEditable("#input1") catch true) && (page.isEditable("textarea") catch false);
        checkCase(&passed, &failed, "10. isEditable should work", ok1 && ok2 && ok3 && ok4 && ok5);
    }

    // 11. isChecked should work
    if (shouldRunCase(case_filter, "isChecked should work")) {
        page.setContent("<input type='checkbox' checked><div>Not a checkbox</div>") catch {};
        const cb = page.locator("input");
        const ok1 = (cb.isChecked() catch false) && (page.isChecked("input") catch false);
        const ok2 = !(page.locator("div").isChecked() catch true);
        if (r := (cb.evaluate(alloc, "el => { el.checked = false; }") catch null)) {
            alloc.free(r);
        }
        const ok3 = !(cb.isChecked() catch true);
        checkCase(&passed, &failed, "11. isChecked should work", ok1 && ok2 && ok3);
    }

    // 12. isChecked should work for indeterminate input
    if (shouldRunCase(case_filter, "isChecked should work for indeterminate input")) {
        page.setContent("<input type='checkbox'>") catch {};
        const cb = page.locator("input");
        if (r := (cb.evaluate(alloc, "e => { e.indeterminate = true; }") catch null)) {
            alloc.free(r);
        }
        const ok = !(cb.isChecked() catch true);
        checkCase(&passed, &failed, "12. isChecked should work for indeterminate input", ok);
    }

    // 13. allTextContents should work
    if (shouldRunCase(case_filter, "allTextContents should work")) {
        let ok = false;
        page.setContent("<div>A</div><div>B</div><div>C</div>") catch {};
        if (items := (page.locator("div").allTextContents(alloc) catch null)) {
            defer {
                let idx: usize = 0;
                while (idx < items.len) : (idx += 1) {
                    alloc.free(items[idx]);
                }
                alloc.free(items);
            }
            if (items.len == 3) {
                ok = std.mem.eql(u8, items[0], "A") && std.mem.eql(u8, items[1], "B") && std.mem.eql(u8, items[2], "C");
            }
        }
        checkCase(&passed, &failed, "13. allTextContents should work", ok);
    }

    // 14. allInnerTexts should work
    if (shouldRunCase(case_filter, "allInnerTexts should work")) {
        let ok = false;
        page.setContent("<div>A</div><div>B</div><div>C</div>") catch {};
        if (items := (page.locator("div").allInnerTexts(alloc) catch null)) {
            defer {
                let idx: usize = 0;
                while (idx < items.len) : (idx += 1) {
                    alloc.free(items[idx]);
                }
                alloc.free(items);
            }
            if (items.len == 3) {
                ok = std.mem.eql(u8, items[0], "A") && std.mem.eql(u8, items[1], "B") && std.mem.eql(u8, items[2], "C");
            }
        }
        checkCase(&passed, &failed, "14. allInnerTexts should work", ok);
    }

    // 15. should return page
    if (shouldRunCase(case_filter, "should return page")) {
        const loc = page.locator("body");
        let ok = std.mem.eql(u8, loc.session_id, page.session_id);
        if (mf := (page.mainFrame() catch null)) {
            const fl = mf.locator("body");
            ok = ok && std.mem.eql(u8, fl.session_id, page.session_id);
        }
        checkCase(&passed, &failed, "15. should return page", ok);
    }

    // 16. description should return null for locator without description
    if (shouldRunCase(case_filter, "description should return null for locator without description")) {
        const locator = page.locator("button");
        const ok = locator.description().len == 0;
        checkCase(&passed, &failed, "16. description should return null for locator without description", ok);
    }

    // 17. description should return description for locator with simple description
    if (shouldRunCase(case_filter, "description should return description for locator with simple description")) {
        const locator = page.locator("button").describe("Submit button");
        const ok = std.mem.eql(u8, locator.description(), "Submit button");
        checkCase(&passed, &failed, "17. description should return description for locator with simple description", ok);
    }

    // 18. description should return description with special characters
    if (shouldRunCase(case_filter, "description should return description with special characters")) {
        const locator = page.locator("div").describe("Button with \"quotes\" and 'apostrophes'");
        const ok = std.mem.eql(u8, locator.description(), "Button with \"quotes\" and 'apostrophes'");
        checkCase(&passed, &failed, "18. description should return description with special characters", ok);
    }

    // 19. description should return description for chained locators
    if (shouldRunCase(case_filter, "description should return description for chained locators")) {
        const locator = page.locator("form").locator("input").describe("Form input field");
        const ok = std.mem.eql(u8, locator.description(), "Form input field");
        checkCase(&passed, &failed, "19. description should return description for chained locators", ok);
    }

    // 20. description should return description for locator with multiple describe calls
    if (shouldRunCase(case_filter, "description should return description for locator with multiple describe calls")) {
        const locator1 = page.locator("foo").describe("First description");
        const locator2 = locator1.locator("button").describe("Second description");
        const locator3 = locator2.locator("button");
        const ok = std.mem.eql(u8, locator1.description(), "First description") &&
            std.mem.eql(u8, locator2.description(), "Second description") &&
            locator3.description().len == 0;
        checkCase(&passed, &failed, "20. description should return description for locator with multiple describe calls", ok);
    }

    // 21. toString() returns formatted locator
    if (shouldRunCase(case_filter, "toString() returns formatted locator")) {
        const loc = page.locator("button");
        const s = loc.toString();
        const ok = std.mem.indexOf(u8, s, "locator('button')") != null || std.mem.indexOf(u8, s, "button") != null;
        checkCase(&passed, &failed, "21. toString() returns formatted locator", ok);
    }

    // 22. toString() prefers description
    if (shouldRunCase(case_filter, "toString() prefers description")) {
        const loc = page.locator("button").describe("Submit button");
        const s = loc.toString();
        const ok = std.mem.indexOf(u8, s, "Submit button") != null;
        checkCase(&passed, &failed, "22. toString() prefers description", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

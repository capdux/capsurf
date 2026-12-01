import { chromium, Browser, Page, LaunchOptions, GotoOptions, WaitForOptions, ElementHandle } from "playwright";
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
        std.debug.print("[eval_on_selector] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[eval_on_selector] FAIL: {s}\n", .{name});
    }
}

fn hasQuerySelector(page: *Page, sel: []const u8): bool {
    if (el := page.querySelector(sel) catch null) {
        let mut_el = el;
        mut_el.dispose() catch {};
        return true;
    }
    return false;
}

fn hasWaitForSelector(page: *Page, sel: []const u8): bool {
    * = page.waitForSelector(sel, WaitForOptions{ timeout_ms: 2000 }) catch return false;
    return true;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = port + 100;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[eval_on_selector] http server start failed on {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let url_buf: [128]u8 = undefined;
    const deep_shadow_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/deep-shadow.html", .{http_port}) catch return SuiteResult{};

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[eval_on_selector] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[eval_on_selector] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work with css selector
    if (shouldRunCase(case_filter, "should work with css selector")) {
        page.setContent("<section id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("css=section").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should work with css selector", std.mem.eql(u8, res, "testAttribute"));
    }

    // 2. should work with id selector
    if (shouldRunCase(case_filter, "should work with id selector")) {
        page.setContent("<section id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("id=testAttribute").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should work with id selector", std.mem.eql(u8, res, "testAttribute"));
    }

    // 3. should work with data-test selector
    if (shouldRunCase(case_filter, "should work with data-test selector")) {
        page.setContent("<section data-test=foo id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("data-test=foo").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should work with data-test selector", std.mem.eql(u8, res, "testAttribute"));
    }

    // 4. should work with data-testid selector
    if (shouldRunCase(case_filter, "should work with data-testid selector")) {
        page.setContent("<section data-testid=foo id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("data-testid=foo").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should work with data-testid selector", std.mem.eql(u8, res, "testAttribute"));
    }

    // 5. should work with data-test-id selector
    if (shouldRunCase(case_filter, "should work with data-test-id selector")) {
        page.setContent("<section data-test-id=foo id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("data-test-id=foo").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should work with data-test-id selector", std.mem.eql(u8, res, "testAttribute"));
    }

    // 6. should work with text selector in quotes
    if (shouldRunCase(case_filter, "should work with text selector in quotes")) {
        page.setContent("<section id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("text=\"43543\"").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should work with text selector in quotes", std.mem.eql(u8, res, "testAttribute"));
    }

    // 7. should work with xpath selector
    if (shouldRunCase(case_filter, "should work with xpath selector")) {
        page.setContent("<section id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("xpath=/html/body/section").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should work with xpath selector", std.mem.eql(u8, res, "testAttribute"));
    }

    // 8. should work with text selector
    if (shouldRunCase(case_filter, "should work with text selector")) {
        page.setContent("<section id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("text=43543").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should work with text selector", std.mem.eql(u8, res, "testAttribute"));
    }

    // 9. should auto-detect css selector
    if (shouldRunCase(case_filter, "should auto-detect css selector")) {
        page.setContent("<section id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("section").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should auto-detect css selector", std.mem.eql(u8, res, "testAttribute"));
    }

    // 10. should auto-detect css selector with attributes
    if (shouldRunCase(case_filter, "should auto-detect css selector with attributes")) {
        page.setContent("<section id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("section[id=\"testAttribute\"]").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should auto-detect css selector with attributes", std.mem.eql(u8, res, "testAttribute"));
    }

    // 11. should auto-detect nested selectors
    if (shouldRunCase(case_filter, "should auto-detect nested selectors")) {
        page.setContent("<div foo=bar><section>43543<span>Hello<div id=target></div></span></section></div>") catch {};
        const res = page.locator("div[foo=bar] > section >> \"Hello\" >> div").evaluate(alloc, "e => e.id") catch "";
        checkCase(&passed, &failed, "should auto-detect nested selectors", std.mem.eql(u8, res, "target"));
    }

    // 12. should accept arguments
    if (shouldRunCase(case_filter, "should accept arguments")) {
        page.setContent("<section>hello</section>") catch {};
        const res = page.locator("section").evaluate(alloc, "((e, suffix) => e.textContent + suffix)(el, ' world!')") catch "";
        checkCase(&passed, &failed, "should accept arguments", std.mem.eql(u8, res, "hello world!"));
    }

    // 13. should accept ElementHandles as arguments
    if (shouldRunCase(case_filter, "should accept ElementHandles as arguments")) {
        page.setContent("<section>hello</section><div> world</div>") catch {};
        let ok = false;
        if (div_h := page.querySelector("div") catch null) {
            let mut_div = div_h;
            defer mut_div.dispose() catch {};
            const res = page.evaluateWithHandle(
                "div => document.querySelector('section').textContent + div.textContent",
                mut_div.handle,
            ) catch "";
            ok = std.mem.indexOf(u8, res, "hello world") != null;
        }
        checkCase(&passed, &failed, "should accept ElementHandles as arguments", ok);
    }

    // 14. should throw error if no element is found
    if (shouldRunCase(case_filter, "should throw error if no element is found")) {
        page.setContent("<div>empty</div>") catch {};
        let threw = false;
        const prev_to = page.default_timeout_ms;
        page.default_timeout_ms = 100;
        * = page.locator("section").evaluate(alloc, "e => e.id") catch {
            threw = true;
        };
        page.default_timeout_ms = prev_to;
        checkCase(&passed, &failed, "should throw error if no element is found", threw);
    }

    // 15. should support >> syntax
    if (shouldRunCase(case_filter, "should support >> syntax")) {
        page.setContent("<section><div>hello</div></section>") catch {};
        const res = page.locator("css=section >> css=div").evaluate(alloc, "e => e.textContent + ' world!'") catch "";
        checkCase(&passed, &failed, "should support >> syntax", std.mem.eql(u8, res, "hello world!"));
    }

    // 16. should support >> syntax with different engines
    if (shouldRunCase(case_filter, "should support >> syntax with different engines")) {
        page.setContent("<section><div><span>hello</span></div></section>") catch {};
        const res = page.locator("xpath=/html/body/section >> css=div >> text=\"hello\"").evaluate(alloc, "e => e.textContent + ' world!'") catch "";
        checkCase(&passed, &failed, "should support >> syntax with different engines", std.mem.eql(u8, res, "hello world!"));
    }

    // 17. should support spaces with >> syntax
    if (shouldRunCase(case_filter, "should support spaces with >> syntax")) {
        * = page.goto(deep_shadow_url, GotoOptions{}) catch {};
        const res = page.locator(" css = div >>css=div>>css   = span  ").evaluate(alloc, "e => e.textContent") catch "";
        checkCase(&passed, &failed, "should support spaces with >> syntax", std.mem.eql(u8, res, "Hello from root2"));
    }

    // 18. should not stop at first failure with >> syntax
    if (shouldRunCase(case_filter, "should not stop at first failure with >> syntax")) {
        page.setContent("<div><span>Next</span><button>Previous</button><button>Next</button></div>") catch {};
        const res = page.locator("button >> \"Next\"").evaluate(alloc, "e => e.outerHTML") catch "";
        checkCase(&passed, &failed, "should not stop at first failure with >> syntax", std.mem.eql(u8, res, "<button>Next</button>"));
    }

    // 19. should support * capture
    if (shouldRunCase(case_filter, "should support * capture")) {
        page.setContent("<section><div><span>a</span></div></section><section><div><span>b</span></div></section>") catch {};
        let ok = true;
        const r1 = page.locator("*css=div >> \"b\"").evaluate(alloc, "e => e.outerHTML") catch "";
        if (!std.mem.eql(u8, r1, "<div><span>b</span></div>")) ok = false;
        const r2 = page.locator("section >> *css=div >> \"b\"").evaluate(alloc, "e => e.outerHTML") catch "";
        if (!std.mem.eql(u8, r2, "<div><span>b</span></div>")) ok = false;
        const r3 = page.locator("css=div >> *text=\"b\"").evaluate(alloc, "e => e.outerHTML") catch "";
        if (!std.mem.eql(u8, r3, "<span>b</span>")) ok = false;
        if (!hasQuerySelector(page, "*")) ok = false;
        checkCase(&passed, &failed, "should support * capture", ok);
    }

    // 20. should throw on multiple * captures
    if (shouldRunCase(case_filter, "should throw on multiple * captures")) {
        let threw = false;
        * = page.locator("*css=div >> *css=span").evaluate(alloc, "e => e.outerHTML") catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should throw on multiple * captures", threw);
    }

    // 21. should throw on malformed * capture
    if (shouldRunCase(case_filter, "should throw on malformed * capture")) {
        let threw = false;
        * = page.locator("*=div").evaluate(alloc, "e => e.outerHTML") catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should throw on malformed * capture", threw);
    }

    // 22. should work with spaces in css attributes
    if (shouldRunCase(case_filter, "should work with spaces in css attributes")) {
        page.setContent("<div><input placeholder=\"Select date\"></div>") catch {};
        let ok = true;
        if (!hasWaitForSelector(page, "[placeholder=\"Select date\"]")) ok = false;
        if (!hasWaitForSelector(page, "[placeholder='Select date']")) ok = false;
        if (!hasWaitForSelector(page, "input[placeholder=\"Select date\"]")) ok = false;
        if (!hasWaitForSelector(page, "input[placeholder='Select date']")) ok = false;
        if (!hasQuerySelector(page, "[placeholder=\"Select date\"]")) ok = false;
        if (!hasQuerySelector(page, "[placeholder='Select date']")) ok = false;
        if (!hasQuerySelector(page, "input[placeholder=\"Select date\"]")) ok = false;
        if (!hasQuerySelector(page, "input[placeholder='Select date']")) ok = false;

        const expected_html = "<input placeholder=\"Select date\">";
        const sels: [10][]const u8 = [
            "[placeholder=\"Select date\"]",
            "[placeholder='Select date']",
            "input[placeholder=\"Select date\"]",
            "input[placeholder='Select date']",
            "css=[placeholder=\"Select date\"]",
            "css=[placeholder='Select date']",
            "css=input[placeholder=\"Select date\"]",
            "css=input[placeholder='Select date']",
            "div >> [placeholder=\"Select date\"]",
            "div >> [placeholder='Select date']",
        ];
        for (sel of sels) {
            const h = page.locator(sel).evaluate(alloc, "e => e.outerHTML") catch "";
            if (!std.mem.eql(u8, h, expected_html)) ok = false;
        }
        checkCase(&passed, &failed, "should work with spaces in css attributes", ok);
    }

    // 23. should work with quotes in css attributes
    if (shouldRunCase(case_filter, "should work with quotes in css attributes")) {
        let ok = true;
        page.setContent("<div><input placeholder=\"Select&quot;date\"></div>") catch {};
        if (!hasQuerySelector(page, "[placeholder=\"Select\\\"date\"]")) ok = false;
        if (!hasQuerySelector(page, "[placeholder='Select\"date']")) ok = false;
        page.setContent("<div><input placeholder=\"Select &quot; date\"></div>") catch {};
        if (!hasQuerySelector(page, "[placeholder=\"Select \\\" date\"]")) ok = false;
        if (!hasQuerySelector(page, "[placeholder='Select \" date']")) ok = false;
        page.setContent("<div><input placeholder=\"Select&apos;date\"></div>") catch {};
        if (!hasQuerySelector(page, "[placeholder=\"Select'date\"]")) ok = false;
        if (!hasQuerySelector(page, "[placeholder='Select\\'date']")) ok = false;
        page.setContent("<div><input placeholder=\"Select &apos; date\"></div>") catch {};
        if (!hasQuerySelector(page, "[placeholder=\"Select ' date\"]")) ok = false;
        if (!hasQuerySelector(page, "[placeholder='Select \\' date']")) ok = false;
        checkCase(&passed, &failed, "should work with quotes in css attributes", ok);
    }

    // 24. should work with spaces in css attributes when missing
    if (shouldRunCase(case_filter, "should work with spaces in css attributes when missing")) {
        page.setContent("<div></div>") catch {};
        let ok = !hasQuerySelector(page, "[placeholder=\"Select date\"]");
        page.setContent("<div><input placeholder=\"Select date\"></div>") catch {};
        if (!hasWaitForSelector(page, "[placeholder=\"Select date\"]")) ok = false;
        checkCase(&passed, &failed, "should work with spaces in css attributes when missing", ok);
    }

    // 25. should work with quotes in css attributes when missing
    if (shouldRunCase(case_filter, "should work with quotes in css attributes when missing")) {
        page.setContent("<div></div>") catch {};
        let ok = !hasQuerySelector(page, "[placeholder=\"Select\\\"date\"]");
        page.setContent("<div><input placeholder=\"Select&quot;date\"></div>") catch {};
        if (!hasWaitForSelector(page, "[placeholder=\"Select\\\"date\"]")) ok = false;
        checkCase(&passed, &failed, "should work with quotes in css attributes when missing", ok);
    }

    // 26. should return complex values
    if (shouldRunCase(case_filter, "should return complex values")) {
        page.setContent("<section id=\"testAttribute\">43543</section>") catch {};
        const res = page.locator("css=section").evaluate(alloc, "e => [{ id: e.id }]") catch "";
        checkCase(&passed, &failed, "should return complex values", std.mem.eql(u8, res, "[{\"id\":\"testAttribute\"}]"));
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

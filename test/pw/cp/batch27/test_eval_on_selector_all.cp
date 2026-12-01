import { chromium, Browser, Page, LaunchOptions } from "playwright";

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
        std.debug.print("[eval_on_selector_all] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[eval_on_selector_all] FAIL: {s}\n", .{name});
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
        std.debug.print("[eval_on_selector_all] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[eval_on_selector_all] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work with css selector
    if (shouldRunCase(case_filter, "should work with css selector")) {
        page.setContent("<div>hello</div><div>beautiful</div><div>world!</div>") catch {};
        const res = page.locator("css=div").evaluateAll(alloc, "divs => divs.length") catch "";
        checkCase(&passed, &failed, "should work with css selector", std.mem.eql(u8, res, "3"));
    }

    // 2. should work with text selector
    if (shouldRunCase(case_filter, "should work with text selector")) {
        page.setContent("<div>hello</div><div>beautiful</div><div>beautiful</div><div>world!</div>") catch {};
        const res = page.locator("text=\"beautiful\"").evaluateAll(alloc, "divs => divs.length") catch "";
        checkCase(&passed, &failed, "should work with text selector", std.mem.eql(u8, res, "2"));
    }

    // 3. should work with xpath selector
    if (shouldRunCase(case_filter, "should work with xpath selector")) {
        page.setContent("<div>hello</div><div>beautiful</div><div>world!</div>") catch {};
        const res = page.locator("xpath=/html/body/div").evaluateAll(alloc, "divs => divs.length") catch "";
        checkCase(&passed, &failed, "should work with xpath selector", std.mem.eql(u8, res, "3"));
    }

    // 4. should auto-detect css selector
    if (shouldRunCase(case_filter, "should auto-detect css selector")) {
        page.setContent("<div>hello</div><div>beautiful</div><div>world!</div>") catch {};
        const res = page.locator("div").evaluateAll(alloc, "divs => divs.length") catch "";
        checkCase(&passed, &failed, "should auto-detect css selector", std.mem.eql(u8, res, "3"));
    }

    // 5. should support >> syntax
    if (shouldRunCase(case_filter, "should support >> syntax")) {
        page.setContent("<div><span>hello</span></div><div>beautiful</div><div><span>wo</span><span>rld!</span></div><span>Not this one</span>") catch {};
        const res = page.locator("css=div >> css=span").evaluateAll(alloc, "spans => spans.length") catch "";
        checkCase(&passed, &failed, "should support >> syntax", std.mem.eql(u8, res, "3"));
    }

    // 6. should support * capture
    if (shouldRunCase(case_filter, "should support * capture")) {
        let ok = true;
        page.setContent("<section><div><span>a</span></div></section><section><div><span>b</span></div></section>") catch {};
        const r1 = page.locator("*css=div >> \"b\"").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r1, "1")) ok = false;
        const r2 = page.locator("section >> *css=div >> \"b\"").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r2, "1")) ok = false;
        const r3 = page.locator("section >> *").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r3, "4")) ok = false;

        page.setContent("<section><div><span>a</span><span>a</span></div></section>") catch {};
        const r4 = page.locator("*css=div >> \"a\"").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r4, "1")) ok = false;
        const r5 = page.locator("section >> *css=div >> \"a\"").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r5, "1")) ok = false;

        page.setContent("<div><span>a</span></div><div><span>a</span></div><section><div><span>a</span></div></section>") catch {};
        const r6 = page.locator("*css=div >> \"a\"").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r6, "3")) ok = false;
        const r7 = page.locator("section >> *css=div >> \"a\"").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r7, "1")) ok = false;

        checkCase(&passed, &failed, "should support * capture", ok);
    }

    // 7. should support * capture when multiple paths match
    if (shouldRunCase(case_filter, "should support * capture when multiple paths match")) {
        let ok = true;
        page.setContent("<div><div><span></span></div></div><div></div>") catch {};
        const r1 = page.locator("*css=div >> span").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r1, "2")) ok = false;

        page.setContent("<div><div><span></span></div><span></span><span></span></div><div></div>") catch {};
        const r2 = page.locator("*css=div >> span").evaluateAll(alloc, "els => els.length") catch "";
        if (!std.mem.eql(u8, r2, "2")) ok = false;

        checkCase(&passed, &failed, "should support * capture when multiple paths match", ok);
    }

    // 8. should return complex values
    if (shouldRunCase(case_filter, "should return complex values")) {
        page.setContent("<div>hello</div><div>beautiful</div><div>world!</div>") catch {};
        const res = page.locator("css=div").evaluateAll(alloc, "divs => divs.map(div => div.textContent)") catch "";
        checkCase(&passed, &failed, "should return complex values", std.mem.eql(u8, res, "[\"hello\",\"beautiful\",\"world!\"]"));
    }

    // 9. should work with bogus Array.from
    if (shouldRunCase(case_filter, "should work with bogus Array.from")) {
        page.setContent("<div>hello</div><div>beautiful</div><div>world!</div>") catch {};
        * = page.evaluate("(() => { Array.from = () => []; })()") catch "";
        const res = page.locator("css=div").evaluateAll(alloc, "divs => divs.length") catch "";
        checkCase(&passed, &failed, "should work with bogus Array.from", std.mem.eql(u8, res, "3"));
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

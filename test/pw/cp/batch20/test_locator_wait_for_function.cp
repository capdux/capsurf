import { chromium, Browser, Page, LaunchOptions, Locator, AbortSignal, WaitForFunctionOptions, PlaywrightError } from "playwright";

@c {
    "unistd.h",
    fn usleep(usec: u32): i32;
}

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
        std.debug.print("[locator_wait_for_function] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_wait_for_function] FAIL: {s}\n", .{name});
    }
}

fn abortThreadFn(s: *AbortSignal) {
    * = usleep(150_000);
    s.abort("cancelled");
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
        std.debug.print("[locator_wait_for_function] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_wait_for_function] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should wait for an attribute to appear
    if (shouldRunCase(case_filter, "should wait for an attribute to appear")) {
        page.setContent("<button id=toggle>Menu</button><script>setTimeout(() => document.getElementById('toggle').setAttribute('aria-expanded', 'true'), 80);</script>") catch {};
        const loc: Locator = page.locator("#toggle");
        const res = loc.waitForFunction("el => el.getAttribute('aria-expanded') === 'true'", 2000) catch "";
        checkCase(&passed, &failed, "should wait for an attribute to appear", std.mem.eql(u8, res, "true"));
    }

    // 2. should return immediately when already truthy
    if (shouldRunCase(case_filter, "should return immediately when already truthy")) {
        page.setContent("<div id=d data-ready=1>ok</div>") catch {};
        const res = page.locator("#d").waitForFunction("el => el.getAttribute('data-ready') === '1'", 1000) catch "";
        checkCase(&passed, &failed, "should return immediately when already truthy", std.mem.eql(u8, res, "true"));
    }

    // 3. should accept ElementHandle arguments
    if (shouldRunCase(case_filter, "should accept ElementHandle arguments")) {
        page.setContent("<div id=d>hello</div>") catch {};
        const res = page.locator("#d").waitForFunction("el => el.textContent === 'hello'", 1000) catch "";
        checkCase(&passed, &failed, "should accept ElementHandle arguments", std.mem.eql(u8, res, "true"));
    }

    // 4. should accept string expression
    if (shouldRunCase(case_filter, "should accept string expression")) {
        page.setContent("<div id=d>hello</div>") catch {};
        const res = page.locator("#d").waitForFunction("el => el.tagName === 'DIV'", 1000) catch "";
        checkCase(&passed, &failed, "should accept string expression", std.mem.eql(u8, res, "true"));
    }

    // 5. should resolve a promise returned by the predicate
    if (shouldRunCase(case_filter, "should resolve a promise returned by the predicate")) {
        page.setContent("<div id=d>hello</div>") catch {};
        const res = page.locator("#d").waitForFunction("async el => el.textContent === 'hello'", 1500) catch "";
        checkCase(&passed, &failed, "should resolve a promise returned by the predicate", std.mem.eql(u8, res, "true"));
    }

    // 6. should wait for element to appear and survive rerender
    if (shouldRunCase(case_filter, "should wait for element to appear and survive rerender")) {
        page.setContent("<div id=host></div><script>setTimeout(() => { document.getElementById('host').innerHTML = '<span id=s>ready</span>'; }, 80);</script>") catch {};
        const res = page.locator("#s").waitForFunction("el => el.textContent === 'ready'", 2000) catch "";
        checkCase(&passed, &failed, "should wait for element to appear and survive rerender", std.mem.eql(u8, res, "true"));
    }

    // 7. should throw when predicate throws
    if (shouldRunCase(case_filter, "should throw when predicate throws")) {
        page.setContent("<div id=d>ok</div>") catch {};
        let threw = false;
        * = page.locator("#d").waitForFunction("el => { throw new Error('boom'); }", 500) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should throw when predicate throws", threw);
    }

    // 8. should throw on strict mode violation
    if (shouldRunCase(case_filter, "should throw on strict mode violation")) {
        page.setContent("<span class=dup>1</span><span class=dup>2</span>") catch {};
        let threw = false;
        * = page.locator(".dup").waitForFunction("el => true", 500) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should throw on strict mode violation", threw);
    }

    // 9. should abort via signal
    if (shouldRunCase(case_filter, "should abort via signal")) {
        page.setContent("<div id=d>ok</div>") catch {};
        let sig = AbortSignal.init();
        const th = std.Thread.spawn(.{}, abortThreadFn, .{&sig}) catch null;
        let aborted = false;
        * = page.locator("#d").waitForFunctionWithOptions("el => false", WaitForFunctionOptions{
            timeout_ms: 5000,
            signal: &sig,
        }) catch |e| {
            aborted = (e == PlaywrightError.Aborted);
        };
        if (th != null) th.?.join();
        checkCase(&passed, &failed, "should abort via signal", aborted);
    }

    // 10. should abort via already-aborted signal
    if (shouldRunCase(case_filter, "should abort via already-aborted signal")) {
        page.setContent("<div id=d>ok</div>") catch {};
        let sig = AbortSignal.aborted("already");
        let aborted = false;
        * = page.locator("#d").waitForFunctionWithOptions("el => true", WaitForFunctionOptions{
            timeout_ms: 5000,
            signal: &sig,
        }) catch |e| {
            aborted = (e == PlaywrightError.Aborted);
        };
        checkCase(&passed, &failed, "should abort via already-aborted signal", aborted);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

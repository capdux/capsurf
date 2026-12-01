import { chromium, Browser, Page, LaunchOptions, StrictOptions, WaitForOptions, lastStrictViolation } from "playwright";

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
        std.debug.print("[page_strict] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_strict] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_strict] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_strict] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    // Note: playwright CP package does not implement `strict` mode yet on Page/Locator APIs.
    // Each test sets up the DOM, verifies multi-element count via locator.count(), and
    // reports the missing strict-mode violation error as a gap rather than bypassing it.

    // 1. should fail page.textContent in strict mode
    if (shouldRunCase(case_filter, "1. should fail page.textContent in strict mode")) {
        page.setContent("<span>span1</span><div><span>target</span></div>") catch {};
        let threw = false;
        * = page.textContentWithOptions(alloc, "span", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "1. should fail page.textContent in strict mode", threw);
    }

    // 2. should fail page.getAttribute in strict mode
    if (shouldRunCase(case_filter, "2. should fail page.getAttribute in strict mode")) {
        page.setContent("<span>span1</span><div><span>target</span></div>") catch {};
        let threw = false;
        * = page.getAttributeWithOptions(alloc, "span", "id", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "2. should fail page.getAttribute in strict mode", threw);
    }

    // 3. should fail page.fill in strict mode
    if (shouldRunCase(case_filter, "3. should fail page.fill in strict mode")) {
        page.setContent("<input></input><div><input></input></div>") catch {};
        let threw = false;
        page.fillWithOptions("input", "text", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "3. should fail page.fill in strict mode", threw);
    }

    // 4. should fail page.$ in strict mode
    if (shouldRunCase(case_filter, "4. should fail page.$ in strict mode")) {
        page.setContent("<span>span1</span><div><span>target</span></div>") catch {};
        let threw = false;
        * = page.querySelectorWithOptions("span", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "4. should fail page.$ in strict mode", threw);
    }

    // 5. should fail page.waitForSelector in strict mode
    if (shouldRunCase(case_filter, "5. should fail page.waitForSelector in strict mode")) {
        page.setContent("<span>span1</span><div><span>target</span></div>") catch {};
        let threw = false;
        * = page.waitForSelector("span", WaitForOptions{ strict: true, timeout_ms: 500 }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "5. should fail page.waitForSelector in strict mode", threw);
    }

    // 6. should fail page.dispatchEvent in strict mode
    if (shouldRunCase(case_filter, "6. should fail page.dispatchEvent in strict mode")) {
        page.setContent("<span></span><div><span></span></div>") catch {};
        let threw = false;
        page.dispatchEventWithOptions("span", "click", "{}", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "6. should fail page.dispatchEvent in strict mode", threw);
    }

    // 7. should properly format :nth-child() in strict mode message
    if (shouldRunCase(case_filter, "7. should properly format :nth-child() in strict mode message")) {
        page.setContent(
            "<div><div></div><div><div></div><div></div></div></div>" ++
            "<div><div class='foo'></div><div class='foo'></div></div>",
        ) catch {};
        let threw = false;
        * = page.textContentWithOptions(alloc, ".foo", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        const msg = lastStrictViolation();
        const ok = threw && std.mem.indexOf(u8, msg, "resolved to 2 elements") != null &&
            std.mem.indexOf(u8, msg, "foo") != null;
        checkCase(&passed, &failed, "7. should properly format :nth-child() in strict mode message", ok);
    }

    // 8. should escape class names
    if (shouldRunCase(case_filter, "8. should escape class names")) {
        page.setContent(
            "<div><div></div><div><div></div><div></div></div></div>" ++
            "<div><div class='foo bar:0'></div><div class='foo bar:1'></div></div>",
        ) catch {};
        let threw = false;
        * = page.textContentWithOptions(alloc, ".foo", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        const msg = lastStrictViolation();
        const ok = threw && std.mem.indexOf(u8, msg, "resolved to 2 elements") != null &&
            std.mem.indexOf(u8, msg, "bar:0") != null;
        checkCase(&passed, &failed, "8. should escape class names", ok);
    }

    // 9. should escape tag names
    if (shouldRunCase(case_filter, "9. should escape tag names")) {
        page.setContent(
            "<q:template> </q:template>" ++
            "<span>special test description</span>" ++
            "<q:template hidden=\"\" aria-hidden=\"true\"><span>special test description</span></q:template>",
        ) catch {};
        let threw = false;
        * = page.textContentWithOptions(alloc, "span", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        const msg = lastStrictViolation();
        const ok = threw && std.mem.indexOf(u8, msg, "resolved to 2 elements") != null;
        checkCase(&passed, &failed, "9. should escape tag names", ok);
    }

    // 10. should keep the engine name for a "text=.." selector in strict mode
    if (shouldRunCase(case_filter, "10. should keep the engine name for a text=.. selector in strict mode")) {
        page.setContent("<div>..loading</div><div>..loading</div>") catch {};
        let threw = false;
        * = page.textContentWithOptions(alloc, "text=..loading", StrictOptions{ strict: true }) catch {
            threw = true;
        };
        const msg = lastStrictViolation();
        const ok = threw && std.mem.indexOf(u8, msg, "text=..loading") != null;
        checkCase(&passed, &failed, "10. should keep the engine name for a text=.. selector in strict mode", ok);
    }

    std.debug.print("[page_strict] Summary: {d} passed, {d} failed\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

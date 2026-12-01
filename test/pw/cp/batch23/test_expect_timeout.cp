import { chromium, Browser, Page, LaunchOptions, Locator, WaitForOptions, expect, PlaywrightError } from "playwright";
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
        std.debug.print("[expect_timeout] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_timeout] FAIL: {s}\n", .{name});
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

    let srv = MiniHttpServer.init(19866);
    if (!srv.start()) {
        std.debug.print("[expect_timeout] mini_http start failed on 19866\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[expect_timeout] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_timeout] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should timeout on element not found
    if (shouldRunCase(case_filter, "element not found timeout")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        let timed_out = false;
        expect(page.locator("no-such-thing")).withTimeout(200).toHaveText("hey") catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "element not found timeout", timed_out);
    }

    // 2. should timeout when value does not match
    if (shouldRunCase(case_filter, "value mismatch timeout")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        let timed_out = false;
        expect(page.locator("div")).withTimeout(200).toHaveText("hey") catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "value mismatch timeout", timed_out);
    }

    // 3. impossible timeout (1ms) on missing element
    if (shouldRunCase(case_filter, "impossible timeout missing")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        let timed_out = false;
        expect(page.locator("no-such-thing")).withTimeout(1).toHaveText("hey") catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "impossible timeout missing", timed_out);
    }

    // 4. impossible timeout (1ms) on mismatch
    if (shouldRunCase(case_filter, "impossible timeout mismatch")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        let timed_out = false;
        expect(page.locator("div")).withTimeout(1).toHaveText("hey") catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "impossible timeout mismatch", timed_out);
    }

    // 5. waitForSelector timeout error
    if (shouldRunCase(case_filter, "waitForSelector timeout")) {
        let timed_out = false;
        * = page.waitForSelector("#not-found", WaitForOptions{ timeout_ms: 1 }) catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "waitForSelector timeout", timed_out);
    }

    // 6. navigation during check
    if (shouldRunCase(case_filter, "navigation during check")) {
        page.setContent("<div>hello</div>") catch {};
        * = page.goto("http://127.0.0.1:19866/empty.html", .{}) catch null;
        page.setContent("<div>bye</div>") catch {};
        let ok = true;
        expect(page.locator("div")).toHaveText("bye") catch { ok = false; };
        checkCase(&passed, &failed, "navigation during check", ok);
    }

    // 7. should not miss element that appears between retries before deadline
    if (shouldRunCase(case_filter, "element appears before deadline")) {
        page.setContent("<div id=\"target\" style=\"display:none\">content</div>") catch {};
        * = page.evaluate("setTimeout(() => { const el = document.getElementById('target'); if (el) el.style.display = 'block'; }, 250)") catch "";
        let ok = true;
        expect(page.locator("#target")).withTimeout(1800).toBeVisible() catch { ok = false; };
        checkCase(&passed, &failed, "element appears before deadline", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

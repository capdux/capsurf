import { chromium, Browser, Page, LaunchOptions, Locator, expect, PlaywrightError } from "playwright";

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
        std.debug.print("[expect_matcher_result] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_matcher_result] FAIL: {s}\n", .{name});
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
        std.debug.print("[expect_matcher_result] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_matcher_result] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. toMatchText-based assertions should timeout on mismatch
    if (shouldRunCase(case_filter, "toMatchText-based assertions")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        const loc: Locator = page.locator("#node");
        let timed_out_pos = false;
        expect(loc).withTimeout(1).toHaveText("Text2") catch |e| {
            timed_out_pos = (e == PlaywrightError.Timeout);
        };
        let timed_out_neg = false;
        expect(loc).not().withTimeout(1).toHaveText("Text content") catch |e| {
            timed_out_neg = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "toMatchText-based assertions", timed_out_pos && timed_out_neg);
    }

    // 2. toBeTruthy-based assertions should timeout on mismatch
    if (shouldRunCase(case_filter, "toBeTruthy-based assertions")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        let timed_out_pos = false;
        expect(page.locator("#node2")).withTimeout(1).toBeVisible() catch |e| {
            timed_out_pos = (e == PlaywrightError.Timeout);
        };
        let timed_out_neg = false;
        expect(page.locator("#node")).not().withTimeout(1).toBeVisible() catch |e| {
            timed_out_neg = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "toBeTruthy-based assertions", timed_out_pos && timed_out_neg);
    }

    // 3. toEqual-based assertions should timeout on mismatch
    if (shouldRunCase(case_filter, "toEqual-based assertions")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        let timed_out_pos = false;
        expect(page.locator("#node2")).withTimeout(1).toHaveCount(1) catch |e| {
            timed_out_pos = (e == PlaywrightError.Timeout);
        };
        let timed_out_neg = false;
        expect(page.locator("#node")).not().withTimeout(1).toHaveCount(1) catch |e| {
            timed_out_neg = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "toEqual-based assertions", timed_out_pos && timed_out_neg);
    }

    // 4. toBeChecked assertions should timeout on mismatch
    if (shouldRunCase(case_filter, "toBeChecked assertions")) {
        page.setContent("<input id=checked type=checkbox checked></input><input id=unchecked type=checkbox></input>") catch {};
        let timed_out_pos = false;
        expect(page.locator("#unchecked")).withTimeout(1).toBeChecked() catch |e| {
            timed_out_pos = (e == PlaywrightError.Timeout);
        };
        let timed_out_neg = false;
        expect(page.locator("#checked")).not().withTimeout(1).toBeChecked() catch |e| {
            timed_out_neg = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "toBeChecked assertions", timed_out_pos && timed_out_neg);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/page-evaluate-handle.spec.ts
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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, reason: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_evaluate_handle] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_evaluate_handle] FAIL: {s} ({s})\n", .{ name, reason });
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
        std.debug.print("[page_evaluate_handle] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_evaluate_handle] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("window") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            ok = h.objectId().len > 0;
            if (!ok) reason = "empty objectId";
        }
        checkCase(&passed, &failed, "should work", ok, reason);
    }

    // 2. should accept object handle as an argument
    if (shouldRunCase(case_filter, "should accept object handle as an argument")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("navigator") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (page.evaluateWithHandle("e => e.userAgent", h) catch null)) {
                ok = std.mem.indexOf(u8, res, "Mozilla") != null;
                if (!ok) reason = res;
            } else {
                reason = "page.evaluateWithHandle failed";
            }
        }
        checkCase(&passed, &failed, "should accept object handle as an argument", ok, reason);
    }

    // 3. should accept object handle to primitive types
    if (shouldRunCase(case_filter, "should accept object handle to primitive types")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("5") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (h.evaluate(alloc, "e => Object.is(e, 5)") catch null)) {
                defer alloc.free(res);
                const res2 = page.evaluateWithHandle("e => Object.is(e, 5)", h) catch "";
                ok = std.mem.eql(u8, res, "true") && std.mem.indexOf(u8, res2, "true") != null;
                if (!ok) reason = res;
            } else {
                reason = "JSHandle.evaluate failed on primitive handle";
            }
        }
        checkCase(&passed, &failed, "should accept object handle to primitive types", ok, reason);
    }

    // 4-8, 10: require Page.evaluate(fn, arg) with JSHandle / nested object serialization
    const eval_arg_gap = "GAP: Page.evaluate(fn, arg) with JSHandle/object argument serialization missing in packages/playwright";
    const arg_cases: [6][]const u8 = [
        "should accept nested handle",
        "should accept nested window handle",
        "should accept multiple nested handles",
        "should accept same handle multiple times",
        "should accept same nested object multiple times",
        "should pass configurable args",
    ];
    for (name of arg_cases) {
        if (shouldRunCase(case_filter, name)) {
            checkCase(&passed, &failed, name, false, eval_arg_gap);
        }
    }

    // 9. should accept object handle to unserializable value
    if (shouldRunCase(case_filter, "should accept object handle to unserializable value")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("Infinity") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (h.evaluate(alloc, "e => Object.is(e, Infinity)") catch null)) {
                defer alloc.free(res);
                const res2 = page.evaluateWithHandle("e => Object.is(e, Infinity)", h) catch "";
                ok = std.mem.eql(u8, res, "true") && std.mem.indexOf(u8, res2, "true") != null;
                if (!ok) reason = res;
            } else {
                reason = "JSHandle.evaluate failed on unserializable handle";
            }
        }
        checkCase(&passed, &failed, "should accept object handle to unserializable value", ok, reason);
    }

    // 11. should work with primitives
    if (shouldRunCase(case_filter, "should work with primitives")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("(() => { window['FOO'] = 123; return window; })()") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (h.evaluate(alloc, "e => e['FOO']") catch null)) {
                defer alloc.free(res);
                ok = std.mem.eql(u8, res, "123");
                if (!ok) reason = res;
            } else {
                reason = "h.evaluate failed";
            }
        }
        checkCase(&passed, &failed, "should work with primitives", ok, reason);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

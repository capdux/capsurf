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
        std.debug.print("[jshandle_evaluate] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[jshandle_evaluate] FAIL: {s} ({s})\n", .{ name, reason });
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
        std.debug.print("[jshandle_evaluate] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[jshandle_evaluate] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work with function @smoke
    if (shouldRunCase(case_filter, "should work with function @smoke")) {
        let ok = false;
        let reason: []const u8 = "evaluate failed";
        if (h_opt := (page.evaluateHandle("({ a: 1, b: 2 })") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (h.evaluate(alloc, "o => o.a + o.b") catch null)) {
                defer alloc.free(res);
                ok = std.mem.eql(u8, res, "3");
                if (!ok) reason = "unexpected result";
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work with function @smoke", ok, reason);
    }

    // 2. should work with expression
    if (shouldRunCase(case_filter, "should work with expression")) {
        let ok = false;
        let reason: []const u8 = "evaluate expression failed";
        if (h_opt := (page.evaluateHandle("window") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (h.evaluate(alloc, "42") catch null)) {
                defer alloc.free(res);
                ok = std.mem.eql(u8, res, "42");
                if (!ok) reason = "unexpected result";
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work with expression", ok, reason);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

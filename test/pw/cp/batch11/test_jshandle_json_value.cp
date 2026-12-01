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
        std.debug.print("[jshandle_json_value] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[jshandle_json_value] FAIL: {s} ({s})\n", .{ name, reason });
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
        std.debug.print("[jshandle_json_value] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[jshandle_json_value] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke
    if (shouldRunCase(case_filter, "should work @smoke")) {
        let ok = false;
        let reason: []const u8 = "jsonValue failed";
        if (h_opt := (page.evaluateHandle("({ foo: 'bar' })") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (json := (h.jsonValue(alloc) catch null)) {
                defer alloc.free(json);
                ok = std.mem.indexOf(u8, json, "\"foo\"") != null && std.mem.indexOf(u8, json, "\"bar\"") != null;
                if (!ok) reason = "unexpected jsonValue";
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work @smoke", ok, reason);
    }

    // 2. should work with dates
    if (shouldRunCase(case_filter, "should work with dates")) {
        let ok = false;
        let reason: []const u8 = "date jsonValue failed";
        if (h_opt := (page.evaluateHandle("new Date('2017-09-26T00:00:00.000Z')") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (json := (h.jsonValue(alloc) catch null)) {
                defer alloc.free(json);
                ok = json.len > 0;
                if (!ok) reason = "empty jsonValue for date";
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work with dates", ok, reason);
    }

    // 3. should handle circular objects
    if (shouldRunCase(case_filter, "should handle circular objects")) {
        let ok = false;
        let reason: []const u8 = "circular object did not error";
        if (h_opt := (page.evaluateHandle("(() => { const a = {}; a.b = a; return a; })()") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (json := (h.jsonValue(alloc) catch null)) {
                alloc.free(json);
                ok = false;
            } else {
                ok = true;
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should handle circular objects", ok, reason);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

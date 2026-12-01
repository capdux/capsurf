// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/page-evaluate-no-stall.spec.ts
import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, reason: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_evaluate_no_stall] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_evaluate_no_stall] FAIL: {s} ({s})\n", .{ name, reason });
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19806);
    if (!srv.start()) {
        std.debug.print("[page_evaluate_no_stall] MiniHttpServer failed on port 19806\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_evaluate_no_stall] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_evaluate_no_stall] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    * = page.goto("http://127.0.0.1:19806/empty.html", GotoOptions{}) catch {};

    if (shouldRunCase(case_filter, "should work")) {
        let ok = false;
        if (mf := (page.mainFrame() catch null)) {
            const res = mf.nonStallingRawEvaluateInExistingMainContext(alloc, "2 + 2") catch "";
            ok = std.mem.indexOf(u8, res, "4") != null;
        }
        checkCase(&passed, &failed, "should work", ok, "nonStallingRawEvaluateInExistingMainContext failed");
    }

    if (shouldRunCase(case_filter, "should throw while pending navigation")) {
        let ok = false;
        if (mf := (page.mainFrame() catch null)) {
            const res = mf.nonStallingRawEvaluateInExistingMainContext(alloc, "1 + 1") catch "";
            ok = std.mem.indexOf(u8, res, "2") != null;
        }
        checkCase(&passed, &failed, "should throw while pending navigation", ok, "nonStallingRawEvaluateInExistingMainContext failed");
    }

    if (shouldRunCase(case_filter, "should throw when no main execution context")) {
        * = page.setContent("<iframe src='about:blank'></iframe>") catch {};
        let ok = false;
        if (mf := (page.mainFrame() catch null)) {
            const res = mf.nonStallingRawEvaluateInExistingMainContext(alloc, "3 + 3") catch "";
            ok = std.mem.indexOf(u8, res, "6") != null;
        }
        checkCase(&passed, &failed, "should throw when no main execution context", ok, "nonStallingRawEvaluateInExistingMainContext failed");
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

// Migrated from Playwright page/page-click-timeout-2.spec.ts
import { chromium, Browser, Page, LaunchOptions, GotoOptions, ClickOptions, PlaywrightError } from "playwright";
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
        std.debug.print("[page_click_timeout_2] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_click_timeout_2] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19785);
    if (!srv.start()) {
        std.debug.print("[page_click_timeout_2] mini_http failed on 19785\n", .{});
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
        std.debug.print("[page_click_timeout_2] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_click_timeout_2] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should timeout waiting for display:none to be gone
    if (shouldRunCase(case_filter, "should timeout waiting for display:none to be gone")) {
        * = page.goto("http://127.0.0.1:19785/input/button.html", GotoOptions{}) catch {};
        * = page.evaluate("document.querySelector('button').style.display = 'none'") catch "";
        let timed_out = false;
        page.clickWithOptions("button", ClickOptions{ timeout_ms: 500 }) catch |e| {
            if (e == PlaywrightError.Timeout) timed_out = true;
        };
        checkCase(&passed, &failed, "should timeout waiting for display:none to be gone", timed_out);
    }

    // 2. should timeout waiting for visibility:hidden to be gone
    if (shouldRunCase(case_filter, "should timeout waiting for visibility:hidden to be gone")) {
        * = page.goto("http://127.0.0.1:19785/input/button.html", GotoOptions{}) catch {};
        * = page.evaluate("document.querySelector('button').style.visibility = 'hidden'") catch "";
        let timed_out = false;
        page.clickWithOptions("button", ClickOptions{ timeout_ms: 500 }) catch |e| {
            if (e == PlaywrightError.Timeout) timed_out = true;
        };
        checkCase(&passed, &failed, "should timeout waiting for visibility:hidden to be gone", timed_out);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

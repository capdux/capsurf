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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_click_during_navigation] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_click_during_navigation] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(20501);
    if (!srv.start()) {
        std.debug.print("[page_click_during_navigation] http server failed to start\n", .{});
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
        std.debug.print("[page_click_during_navigation] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_click_during_navigation] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    const button_url = "http://127.0.0.1:20501/input/button.html";

    // 1. should not fail with internal error upon navigation
    if (shouldRunCase(case_filter, "should not fail with internal error upon navigation")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { window.location.href = '/input/button.html'; }, 0)") catch "";
        let ok = true;
        page.click("button") catch {
            ok = false;
        };
        checkCase(&passed, &failed, "should not fail with internal error upon navigation", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

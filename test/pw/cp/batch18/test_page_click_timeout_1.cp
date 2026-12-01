import { chromium, Browser, Page, LaunchOptions, ClickOptions } from "playwright";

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
        std.debug.print("[page_click_timeout_1] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_click_timeout_1] FAIL: {s}\n", .{name});
    }
}

fn onBeforePointerHook(ctx: usize) {
    const called: *bool = unsafe { @ptrFromInt(ctx) };
    called.* = true;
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
        std.debug.print("[page_click_timeout_1] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_click_timeout_1] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should avoid side effects after timeout
    if (shouldRunCase(case_filter, "should avoid side effects after timeout")) {
        page.setContent("<button onclick=\"window.__CLICKED=true;\" style=\"display:none\">Click</button>") catch {};
        let hook_called = false;
        let timed_out = false;
        page.clickWithOptions("button", ClickOptions{
            timeout_ms: 200,
            before_pointer_action_hook: onBeforePointerHook,
            hook_ctx: unsafe { @intFromPtr(&hook_called) },
        }) catch {
            timed_out = true;
        };
        const clicked_res = page.evaluate("!!window.__CLICKED") catch "";
        const not_clicked = std.mem.indexOf(u8, clicked_res, "false") != null;
        checkCase(&passed, &failed, "should avoid side effects after timeout", timed_out && hook_called && not_clicked);
    }

    // 2. should timeout waiting for button to be enabled
    if (shouldRunCase(case_filter, "should timeout waiting for button to be enabled")) {
        page.setContent("<button onclick=\"javascript:window.__CLICKED=true;\" disabled><span>Click target</span></button>") catch {};
        let timed_out = false;
        page.clickWithOptions("text=Click target", ClickOptions{ timeout_ms: 1500 }) catch {
            timed_out = true;
        };
        const clicked_res = page.evaluate("!!window.__CLICKED") catch "";
        const not_clicked = std.mem.indexOf(u8, clicked_res, "false") != null;
        checkCase(&passed, &failed, "should timeout waiting for button to be enabled", timed_out && not_clicked);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

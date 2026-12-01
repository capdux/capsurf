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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[elementhandle_press] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_press] FAIL: {s}\n", .{name});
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
        std.debug.print("[elementhandle_press] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_press] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        page.setContent("<input type='text' />") catch {};
        page.press("input", "h") catch {};
        let ok = false;
        if (el := page.querySelector("input") catch null) {
            const val = el.inputValue(alloc) catch "";
            ok = std.mem.eql(u8, val, "h");
        }
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should not select existing value
    if (shouldRunCase(case_filter, "should not select existing value")) {
        page.setContent("<input type='text' value='hello' />") catch {};
        page.press("input", "w") catch {};
        let ok = false;
        if (el := page.querySelector("input") catch null) {
            const val = el.inputValue(alloc) catch "";
            ok = std.mem.eql(u8, val, "whello");
        }
        checkCase(&passed, &failed, "should not select existing value", ok);
    }

    // 3. should reset selection when not focused
    if (shouldRunCase(case_filter, "should reset selection when not focused")) {
        page.setContent("<input type='text' value='hello' /><div tabIndex=2>text</div>") catch {};
        * = page.evaluate("(() => { const input = document.querySelector('input'); input.selectionStart = 2; input.selectionEnd = 4; document.querySelector('div').focus(); })()") catch "";
        page.press("input", "w") catch {};
        let ok = false;
        if (el := page.querySelector("input") catch null) {
            const val = el.inputValue(alloc) catch "";
            ok = std.mem.eql(u8, val, "whello");
        }
        checkCase(&passed, &failed, "should reset selection when not focused", ok);
    }

    // 4. should not modify selection when focused
    if (shouldRunCase(case_filter, "should not modify selection when focused")) {
        page.setContent("<input type='text' value='hello' />") catch {};
        * = page.evaluate("(() => { const input = document.querySelector('input'); input.focus(); input.selectionStart = 2; input.selectionEnd = 4; })()") catch "";
        page.press("input", "w") catch {};
        let ok = false;
        if (el := page.querySelector("input") catch null) {
            const val = el.inputValue(alloc) catch "";
            ok = std.mem.eql(u8, val, "hewo");
        }
        checkCase(&passed, &failed, "should not modify selection when focused", ok);
    }

    // 5. should work with number input
    if (shouldRunCase(case_filter, "should work with number input")) {
        page.setContent("<input type='number' value=2 />") catch {};
        page.press("input", "1") catch {};
        let ok = false;
        if (el := page.querySelector("input") catch null) {
            const val = el.inputValue(alloc) catch "";
            ok = std.mem.eql(u8, val, "12");
        }
        checkCase(&passed, &failed, "should work with number input", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

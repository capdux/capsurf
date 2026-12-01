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
        std.debug.print("[elementhandle_type] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_type] FAIL: {s}\n", .{name});
    }
}

fn evalStr(page: *Page, expr: []const u8, expected: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    let pat_buf: [256]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"value\":\"{s}\"", .{expected}) catch return false;
    return std.mem.indexOf(u8, res, pat) != null;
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
        std.debug.print("[elementhandle_type] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_type] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        let ok = true;
        page.setContent("<input type='text' />") catch { ok = false; };
        page.typeText("input", "hello") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('input').value", "hello");
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should not select existing value
    if (shouldRunCase(case_filter, "should not select existing value")) {
        let ok = true;
        page.setContent("<input type='text' value='hello' />") catch { ok = false; };
        page.locator("input").focus() catch { ok = false; };
        page.keyboard().typeText("world") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('input').value", "worldhello");
        checkCase(&passed, &failed, "should not select existing value", ok);
    }

    // 3. should reset selection when not focused
    if (shouldRunCase(case_filter, "should reset selection when not focused")) {
        let ok = true;
        page.setContent("<input type='text' value='hello' /><div tabIndex=2>text</div>") catch { ok = false; };
        * = page.evaluate("(() => { const input = document.querySelector('input'); input.selectionStart = 2; input.selectionEnd = 4; document.querySelector('div').focus(); })()") catch { ok = false; };
        page.locator("input").focus() catch { ok = false; };
        page.keyboard().typeText("world") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('input').value", "worldhello");
        checkCase(&passed, &failed, "should reset selection when not focused", ok);
    }

    // 4. should not modify selection when focused
    if (shouldRunCase(case_filter, "should not modify selection when focused")) {
        let ok = true;
        page.setContent("<input type='text' value='hello' />") catch { ok = false; };
        * = page.evaluate("(() => { const input = document.querySelector('input'); input.focus(); input.selectionStart = 2; input.selectionEnd = 4; })()") catch { ok = false; };
        page.keyboard().typeText("world") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('input').value", "heworldo");
        checkCase(&passed, &failed, "should not modify selection when focused", ok);
    }

    // 5. should work with number input
    if (shouldRunCase(case_filter, "should work with number input")) {
        let ok = true;
        page.setContent("<input type='number' value=2 />") catch { ok = false; };
        page.locator("input").focus() catch { ok = false; };
        page.keyboard().typeText("13") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('input').value", "132");
        checkCase(&passed, &failed, "should work with number input", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

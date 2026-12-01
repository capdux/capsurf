import { chromium, Browser, Page, LaunchOptions, PlaywrightError } from "playwright";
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
        std.debug.print("[elementhandle_select_text] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_select_text] FAIL: {s}\n", .{name});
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

    let srv = MiniHttpServer.init(19495);
    if (!srv.start()) {
        std.debug.print("[elementhandle_select_text] mini_http start failed on 19495\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[elementhandle_select_text] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_select_text] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should select textarea
    if (shouldRunCase(case_filter, "should select textarea")) {
        let ok = true;
        * = page.goto("http://127.0.0.1:19495/input/textarea.html", .{}) catch { ok = false; };
        * = page.evaluate("document.querySelector('textarea').value = 'some value'") catch { ok = false; };
        page.locator("textarea").selectText() catch { ok = false; };
        if (ok) ok = evalStr(page, "window.getSelection().toString()", "some value");
        checkCase(&passed, &failed, "should select textarea", ok);
    }

    // 2. should select input
    if (shouldRunCase(case_filter, "should select input")) {
        let ok = true;
        * = page.goto("http://127.0.0.1:19495/input/textarea.html", .{}) catch { ok = false; };
        * = page.evaluate("document.querySelector('input').value = 'some value'") catch { ok = false; };
        page.locator("input").selectText() catch { ok = false; };
        if (ok) ok = evalStr(page, "window.getSelection().toString()", "some value");
        checkCase(&passed, &failed, "should select input", ok);
    }

    // 3. should select plain div
    if (shouldRunCase(case_filter, "should select plain div")) {
        let ok = true;
        * = page.goto("http://127.0.0.1:19495/input/textarea.html", .{}) catch { ok = false; };
        page.locator("div.plain").selectText() catch { ok = false; };
        if (ok) ok = evalStr(page, "window.getSelection().toString()", "Plain div");
        checkCase(&passed, &failed, "should select plain div", ok);
    }

    // 4. should timeout waiting for invisible element
    if (shouldRunCase(case_filter, "should timeout waiting for invisible element")) {
        * = page.goto("http://127.0.0.1:19495/input/textarea.html", .{}) catch {};
        * = page.evaluate("document.querySelector('textarea').style.display = 'none'") catch {};
        page.setDefaultTimeout(500);
        let timed_out = false;
        page.locator("textarea").selectText() catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        page.setDefaultTimeout(30000);
        checkCase(&passed, &failed, "should timeout waiting for invisible element", timed_out);
    }

    // 5. should wait for visible
    if (shouldRunCase(case_filter, "should wait for visible")) {
        let ok = true;
        * = page.goto("http://127.0.0.1:19495/input/textarea.html", .{}) catch { ok = false; };
        * = page.evaluate("(() => { const t = document.querySelector('textarea'); t.value = 'some value'; t.style.display = 'none'; setTimeout(() => { t.style.display = 'block'; }, 200); })()") catch { ok = false; };
        page.setDefaultTimeout(3000);
        page.locator("textarea").selectText() catch { ok = false; };
        page.setDefaultTimeout(30000);
        checkCase(&passed, &failed, "should wait for visible", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

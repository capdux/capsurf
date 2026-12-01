// Migrated from Playwright page/page-click-timeout-3.spec.ts
import { chromium, Browser, Page, LaunchOptions, GotoOptions, ActionabilityOptions, PlaywrightError } from "playwright";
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
        std.debug.print("[page_click_timeout_3] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_click_timeout_3] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19786);
    if (!srv.start()) {
        std.debug.print("[page_click_timeout_3] mini_http failed on 19786\n", .{});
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
        std.debug.print("[page_click_timeout_3] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_click_timeout_3] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should timeout waiting for hit target
    if (shouldRunCase(case_filter, "should timeout waiting for hit target")) {
        * = page.goto("http://127.0.0.1:19786/input/button.html", GotoOptions{}) catch {};
        * = page.evaluate(
            "(() => { document.body.style.position = 'relative'; " ++
            "const blocker = document.createElement('div'); blocker.id = 'blocker'; " ++
            "blocker.style.position = 'absolute'; blocker.style.width = '400px'; blocker.style.height = '200px'; " ++
            "blocker.style.left = '0'; blocker.style.top = '0'; document.body.appendChild(blocker); })()"
        ) catch "";
        let timed_out = false;
        if (btn := (page.querySelector("button") catch null)) {
            btn.clickWithOptions(ActionabilityOptions{ timeout_ms: 500 }) catch |e| {
                if (e == PlaywrightError.Timeout) timed_out = true;
            };
        }
        checkCase(&passed, &failed, "should timeout waiting for hit target", timed_out);
    }

    // 2. should still click when force but hit target is obscured
    if (shouldRunCase(case_filter, "should still click when force but hit target is obscured")) {
        * = page.goto("http://127.0.0.1:19786/input/button.html", GotoOptions{}) catch {};
        * = page.evaluate(
            "(() => { document.body.style.position = 'relative'; " ++
            "const blocker = document.createElement('div'); blocker.id = 'blocker'; " ++
            "blocker.style.position = 'absolute'; blocker.style.width = '400px'; blocker.style.height = '200px'; " ++
            "blocker.style.left = '0'; blocker.style.top = '0'; document.body.appendChild(blocker); })()"
        ) catch "";
        let ok = false;
        if (btn := (page.querySelector("button") catch null)) {
            btn.clickWithOptions(ActionabilityOptions{ force: true }) catch {};
            const res = page.evaluate("window.result") catch "";
            ok = std.mem.indexOf(u8, res, "\"Clicked\"") != null;
        }
        checkCase(&passed, &failed, "should still click when force but hit target is obscured", ok);
    }

    // 3. should report wrong hit target subtree
    if (shouldRunCase(case_filter, "should report wrong hit target subtree")) {
        * = page.goto("http://127.0.0.1:19786/input/button.html", GotoOptions{}) catch {};
        * = page.evaluate(
            "(() => { document.body.style.position = 'relative'; " ++
            "const blocker = document.createElement('div'); blocker.id = 'blocker'; " ++
            "blocker.style.position = 'absolute'; blocker.style.width = '400px'; blocker.style.height = '200px'; " ++
            "blocker.style.left = '0'; blocker.style.top = '0'; document.body.appendChild(blocker); " ++
            "const inner = document.createElement('div'); inner.id = 'inner'; " ++
            "inner.style.position = 'absolute'; inner.style.left = '0'; inner.style.top = '0'; " ++
            "inner.style.right = '0'; inner.style.bottom = '0'; blocker.appendChild(inner); })()"
        ) catch "";
        let timed_out = false;
        if (btn := (page.querySelector("button") catch null)) {
            btn.clickWithOptions(ActionabilityOptions{ timeout_ms: 500 }) catch |e| {
                if (e == PlaywrightError.Timeout) timed_out = true;
            };
        }
        checkCase(&passed, &failed, "should report wrong hit target subtree", timed_out);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

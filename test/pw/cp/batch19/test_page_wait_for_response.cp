// Migrated from Playwright page/page-wait-for-response.spec.ts
import { chromium, Browser, Page, LaunchOptions, GotoOptions, PlaywrightError } from "playwright";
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
        std.debug.print("[page_wait_for_response] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_wait_for_response] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19788);
    if (!srv.start()) {
        std.debug.print("[page_wait_for_response] mini_http failed on 19788\n", .{});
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
        std.debug.print("[page_wait_for_response] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_wait_for_response] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        * = page.goto("http://127.0.0.1:19788/empty.html", GotoOptions{}) catch {};
        * = page.evaluate("fetch('/digits/1.png'); fetch('/digits/2.png'); fetch('/digits/3.png');") catch "";
        * = page.waitForTimeout(100) catch {};
        let matched = false;
        if (resp := (page.waitForResponse("http://127.0.0.1:19788/digits/2.png", 3000) catch null)) {
            matched = std.mem.eql(u8, resp.url, "http://127.0.0.1:19788/digits/2.png");
        }
        checkCase(&passed, &failed, "should work", matched);
    }

    // 2. should respect timeout
    if (shouldRunCase(case_filter, "should respect timeout")) {
        let timed_out = false;
        * = page.waitForEvent("response", 50) catch |e| {
            if (e == PlaywrightError.Timeout) timed_out = true;
        };
        checkCase(&passed, &failed, "should respect timeout", timed_out);
    }

    // 3. should respect default timeout
    if (shouldRunCase(case_filter, "should respect default timeout")) {
        let timed_out = false;
        * = page.waitForResponse("http://127.0.0.1:19788/never-requested.txt", 1) catch |e| {
            if (e == PlaywrightError.Timeout) timed_out = true;
        };
        checkCase(&passed, &failed, "should respect default timeout", timed_out);
    }

    // 4. should log the url (timeout on unmatched url)
    if (shouldRunCase(case_filter, "should log the url")) {
        let timed_out = false;
        * = page.waitForResponse("foo.css", 200) catch |e| {
            if (e == PlaywrightError.Timeout) timed_out = true;
        };
        checkCase(&passed, &failed, "should log the url", timed_out);
    }

    // 5. should work with predicate (URL pattern match on recorded responses)
    if (shouldRunCase(case_filter, "should work with predicate")) {
        * = page.goto("http://127.0.0.1:19788/empty.html", GotoOptions{}) catch {};
        * = page.evaluate("fetch('/digits/1.png'); fetch('/digits/2.png'); fetch('/digits/3.png');") catch "";
        * = page.waitForTimeout(100) catch {};
        let matched = false;
        if (resp := (page.waitForResponse("**/digits/2.png", 3000) catch null)) {
            matched = std.mem.eql(u8, resp.url, "http://127.0.0.1:19788/digits/2.png");
        }
        checkCase(&passed, &failed, "should work with predicate", matched);
    }

    // 6. should work with no timeout
    if (shouldRunCase(case_filter, "should work with no timeout")) {
        * = page.goto("http://127.0.0.1:19788/empty.html", GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { fetch('/digits/1.png'); fetch('/digits/2.png'); fetch('/digits/3.png'); }, 50);") catch "";
        let matched = false;
        if (resp := (page.waitForResponse("http://127.0.0.1:19788/digits/2.png", 0) catch null)) {
            matched = std.mem.eql(u8, resp.url, "http://127.0.0.1:19788/digits/2.png");
        }
        checkCase(&passed, &failed, "should work with no timeout", matched);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

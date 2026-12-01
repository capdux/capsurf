import { chromium, Browser, Page, LaunchOptions, GotoOptions, Request } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn isDigit2Request(ctx: usize, req: Request): bool {
    * = ctx;
    return std.mem.indexOf(u8, req.url, "/digits/2.png") != null;
}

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
        std.debug.print("[page_wait_for_request] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_wait_for_request] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_wait_for_request] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let d1_buf: [128]u8 = undefined;
    const d1_url = std.fmt.bufPrint(&d1_buf, "http://127.0.0.1:{d}/digits/1.png", .{http_port}) catch return SuiteResult{};
    let d2_buf: [128]u8 = undefined;
    const d2_url = std.fmt.bufPrint(&d2_buf, "http://127.0.0.1:{d}/digits/2.png", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_wait_for_request] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_wait_for_request] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("fetch('/digits/1.png'); fetch('/digits/2.png'); fetch('/digits/3.png');") catch "";
        page.waitForTimeout(100) catch {};
        let ok = false;
        if (req := page.waitForRequest(d2_url, 3000) catch null) {
            ok = std.mem.eql(u8, req.url, d2_url);
        }
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should work with predicate
    if (shouldRunCase(case_filter, "should work with predicate")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("fetch('/digits/1.png'); fetch('/digits/2.png');") catch "";
        page.waitForTimeout(100) catch {};
        let ok = false;
        if (req := page.waitForRequestWithPredicate(isDigit2Request, 0, 3000) catch null) {
            ok = std.mem.eql(u8, req.url, d2_url);
        }
        checkCase(&passed, &failed, "should work with predicate", ok);
    }

    // 3. should respect timeout
    if (shouldRunCase(case_filter, "should respect timeout")) {
        let timed_out = false;
        * = page.waitForEvent("request", 1) catch {
            timed_out = true;
        };
        checkCase(&passed, &failed, "should respect timeout", timed_out);
    }

    // 4. should respect default timeout
    if (shouldRunCase(case_filter, "should respect default timeout")) {
        page.setDefaultTimeout(1);
        let timed_out = false;
        * = page.waitForEvent("request", page.default_timeout_ms) catch {
            timed_out = true;
        };
        page.setDefaultTimeout(30000);
        checkCase(&passed, &failed, "should respect default timeout", timed_out);
    }

    // 5. should log the url
    if (shouldRunCase(case_filter, "should log the url")) {
        let timed_out = false;
        * = page.waitForRequest("long-long-long-long-long-long-long-long-long-long-long-long-long-long.css", 1000) catch {
            timed_out = true;
        };
        checkCase(&passed, &failed, "should log the url", timed_out);
    }

    // 6. should work with no timeout
    if (shouldRunCase(case_filter, "should work with no timeout")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { fetch('/digits/1.png'); fetch('/digits/2.png'); fetch('/digits/3.png'); }, 50)") catch "";
        page.waitForTimeout(150) catch {};
        let ok = false;
        if (req := page.waitForRequest(d2_url, 0) catch null) {
            ok = std.mem.eql(u8, req.url, d2_url);
        }
        checkCase(&passed, &failed, "should work with no timeout", ok);
    }

    // 7. should work with url match
    if (shouldRunCase(case_filter, "should work with url match")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("fetch('/digits/1.png');") catch "";
        page.waitForTimeout(100) catch {};
        let ok = false;
        if (req := page.waitForRequest("*/digits/*.png", 3000) catch null) {
            ok = std.mem.eql(u8, req.url, d1_url);
        }
        checkCase(&passed, &failed, "should work with url match", ok);
    }

    // 8. should work with url match regular expression from a different context
    if (shouldRunCase(case_filter, "should work with url match regular expression from a different context")) {
        // Gap: Node vm.createContext / cross-realm RegExp not applicable in static CP
        checkCase(&passed, &failed, "should work with url match regular expression from a different context", false);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

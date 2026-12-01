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
        std.debug.print("[page_navigation] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_navigation] FAIL: {s}\n", .{name});
    }
}

fn waitForUrlContains(page: *Page, needle: []const u8, max_ms: u32): bool {
    let elapsed: u32 = 0;
    while (elapsed < max_ms) : (elapsed += 50) {
        const href = page.evaluate("window.location.href") catch "";
        if (std.mem.indexOf(u8, href, needle) != null) return true;
        page.waitForTimeout(50) catch break;
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_navigation] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let blank_buf: [128]u8 = undefined;
    const blank_url = std.fmt.bufPrint(&blank_buf, "http://127.0.0.1:{d}/link-blank.html", .{http_port}) catch return SuiteResult{};
    let cross_buf: [128]u8 = undefined;
    const cross_blank_url = std.fmt.bufPrint(&cross_buf, "http://127.0.0.1:{d}/link-blank-cross.html", .{http_port}) catch return SuiteResult{};
    let redirect_buf: [128]u8 = undefined;
    const redirect_url = std.fmt.bufPrint(&redirect_buf, "http://127.0.0.1:{d}/redirect", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_navigation] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_navigation] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    // 1. should work with _blank target
    if (shouldRunCase(case_filter, "1. should work with _blank target")) {
        let ok = true;
        * = page.goto(blank_url, GotoOptions{}) catch { ok = false; };
        page.click("a") catch { ok = false; };
        checkCase(&passed, &failed, "1. should work with _blank target", ok);
    }

    // 2. should work with cross-process _blank target
    if (shouldRunCase(case_filter, "2. should work with cross-process _blank target")) {
        let ok = true;
        * = page.goto(cross_blank_url, GotoOptions{}) catch { ok = false; };
        page.click("a") catch { ok = false; };
        checkCase(&passed, &failed, "2. should work with cross-process _blank target", ok);
    }

    // 3. should work with _blank target in form
    if (shouldRunCase(case_filter, "3. should work with _blank target in form")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        page.setContent("<form target=\"_blank\" action=\"done.html\"><input type=\"submit\" value=\"Click me\"></form>") catch { ok = false; };
        page.click("input[type=submit]") catch { ok = false; };
        page.setContent("<form target=\"_blank\" action=\"done.html\" method=\"post\"><input type=\"submit\" value=\"Click me\"></form>") catch { ok = false; };
        page.click("input[type=submit]") catch { ok = false; };
        checkCase(&passed, &failed, "3. should work with _blank target in form", ok);
    }

    // 4. should not throw TargetClosedException on cross-origin redirect after click
    if (shouldRunCase(case_filter, "4. should not throw TargetClosedException on cross-origin redirect after click")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(
            &html_buf,
            "<form action=\"{s}\" method=\"POST\"><button type=\"submit\">Submit</button></form>",
            .{redirect_url},
        ) catch "";
        page.setContent(html) catch { ok = false; };
        page.click("button") catch { ok = false; };
        ok = ok && waitForUrlContains(page, "/target.html", 2000);
        const title = page.evaluate("document.title") catch "";
        ok = ok && std.mem.indexOf(u8, title, "final page") != null;
        checkCase(&passed, &failed, "4. should not throw TargetClosedException on cross-origin redirect after click", ok);
    }

    std.debug.print("[page_navigation] Summary: {d} passed, {d} failed\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

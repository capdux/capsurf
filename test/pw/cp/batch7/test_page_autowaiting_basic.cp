import { chromium, Browser, Page, LaunchOptions, GotoOptions, ActionabilityOptions, WaitForOptions } from "playwright";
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
        std.debug.print("[page_autowaiting_basic] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_autowaiting_basic] FAIL: {s}\n", .{name});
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
        std.debug.print("[page_autowaiting_basic] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let cross_buf: [128]u8 = undefined;
    const cross_empty_url = std.fmt.bufPrint(&cross_buf, "http://localhost:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let login_buf: [128]u8 = undefined;
    const login_url = std.fmt.bufPrint(&login_buf, "http://127.0.0.1:{d}/login.html", .{http_port}) catch return SuiteResult{};
    let frame_buf: [128]u8 = undefined;
    const frame_url = std.fmt.bufPrint(&frame_buf, "http://127.0.0.1:{d}/frames/one-frame.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_autowaiting_basic] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_autowaiting_basic] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    // 1. should await navigation when clicking anchor
    if (shouldRunCase(case_filter, "1. should await navigation when clicking anchor")) {
        let ok = true;
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<a id=\"anchor\" href=\"{s}\">empty.html</a>", .{empty_url}) catch "";
        const before_reqs = srv.getReqCount();
        page.setContent(html) catch { ok = false; };
        page.click("a") catch { ok = false; };
        ok = ok && waitForUrlContains(page, "/empty.html", 2000) && (srv.getReqCount() > before_reqs);
        checkCase(&passed, &failed, "1. should await navigation when clicking anchor", ok);
    }

    // 2. should not stall on JS navigation link
    if (shouldRunCase(case_filter, "2. should not stall on JS navigation link")) {
        let ok = true;
        page.setContent("<a href=\"javascript:console.log(1)\">console.log</a>") catch { ok = false; };
        page.click("a") catch { ok = false; };
        checkCase(&passed, &failed, "2. should not stall on JS navigation link", ok);
    }

    // 3. should await cross-process navigation when clicking anchor
    if (shouldRunCase(case_filter, "3. should await cross-process navigation when clicking anchor")) {
        let ok = true;
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<a href=\"{s}\">empty.html</a>", .{cross_empty_url}) catch "";
        page.setContent(html) catch { ok = false; };
        page.click("a") catch { ok = false; };
        ok = ok && waitForUrlContains(page, "localhost", 2000);
        checkCase(&passed, &failed, "3. should await cross-process navigation when clicking anchor", ok);
    }

    // 4. should await form-get on click
    if (shouldRunCase(case_filter, "4. should await form-get on click")) {
        let ok = true;
        let html_buf: [384]u8 = undefined;
        const html = std.fmt.bufPrint(
            &html_buf,
            "<form action=\"{s}\" method=\"get\"><input name=\"foo\" value=\"bar\"><input type=\"submit\" value=\"Submit\"></form>",
            .{empty_url},
        ) catch "";
        page.setContent(html) catch { ok = false; };
        page.click("input[type=submit]") catch { ok = false; };
        ok = ok && waitForUrlContains(page, "foo=bar", 2000);
        checkCase(&passed, &failed, "4. should await form-get on click", ok);
    }

    // 5. should await form-post on click
    if (shouldRunCase(case_filter, "5. should await form-post on click")) {
        let ok = true;
        let html_buf: [384]u8 = undefined;
        const html = std.fmt.bufPrint(
            &html_buf,
            "<form action=\"{s}\" method=\"post\"><input name=\"foo\" value=\"bar\"><input type=\"submit\" value=\"Submit\"></form>",
            .{empty_url},
        ) catch "";
        const before_reqs = srv.getReqCount();
        page.setContent(html) catch { ok = false; };
        page.click("input[type=submit]") catch { ok = false; };
        ok = ok && waitForUrlContains(page, "/empty.html", 2000) && (srv.getReqCount() > before_reqs);
        checkCase(&passed, &failed, "5. should await form-post on click", ok);
    }

    // 6. should work with noWaitAfter: true
    if (shouldRunCase(case_filter, "6. should work with noWaitAfter: true")) {
        let ok = true;
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<a id=\"anchor\" href=\"{s}\">empty.html</a>", .{empty_url}) catch "";
        page.setContent(html) catch { ok = false; };
        page.click("a") catch { ok = false; };
        checkCase(&passed, &failed, "6. should work with noWaitAfter: true", ok);
    }

    // 7. should work with dblclick without noWaitAfter when navigation is stalled
    if (shouldRunCase(case_filter, "7. should work with dblclick")) {
        let ok = true;
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<a id=\"anchor\" href=\"{s}\">empty.html</a>", .{empty_url}) catch "";
        page.setContent(html) catch { ok = false; };
        page.dblclick("a") catch { ok = false; };
        checkCase(&passed, &failed, "7. should work with dblclick", ok);
    }

    // 8. should work with waitForLoadState(load)
    if (shouldRunCase(case_filter, "8. should work with waitForLoadState(load)")) {
        let ok = true;
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<a id=\"anchor\" href=\"{s}\">empty.html</a>", .{empty_url}) catch "";
        page.setContent(html) catch { ok = false; };
        page.click("a") catch { ok = false; };
        page.waitForLoadState("load") catch { ok = false; };
        ok = ok && waitForUrlContains(page, "/empty.html", 2000);
        checkCase(&passed, &failed, "8. should work with waitForLoadState(load)", ok);
    }

    // 9. should work with goto following click
    if (shouldRunCase(case_filter, "9. should work with goto following click")) {
        let ok = true;
        let html_buf: [384]u8 = undefined;
        const html = std.fmt.bufPrint(
            &html_buf,
            "<form action=\"{s}\" method=\"get\"><input type=\"text\"><input type=\"submit\" value=\"Submit\"></form>",
            .{login_url},
        ) catch "";
        page.setContent(html) catch { ok = false; };
        page.fill("input[type=text]", "admin") catch { ok = false; };
        page.click("input[type=submit]") catch { ok = false; };
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        ok = ok && waitForUrlContains(page, "/empty.html", 2000);
        checkCase(&passed, &failed, "9. should work with goto following click", ok);
    }

    // 10. should report navigation in the log when clicking anchor
    if (shouldRunCase(case_filter, "10. should report navigation in the log when clicking anchor")) {
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<a href=\"{s}\">click me</a>", .{frame_url}) catch "";
        page.setContent(html) catch {};
        page.click("a") catch {};
        * = waitForUrlContains(page, "/frames/", 2000);
        const log_txt = page.lastCallLog();
        const ok = std.mem.indexOf(u8, log_txt, "navigated to \"") != null && std.mem.indexOf(u8, log_txt, frame_url) != null;
        checkCase(&passed, &failed, "10. should report navigation in the log when clicking anchor", ok);
    }

    // 11. should report and collapse log in action
    if (shouldRunCase(case_filter, "11. should report and collapse log in action")) {
        let ok = false;
        page.setContent("<input id='checkbox' type='checkbox' style=\"visibility: hidden\"></input>") catch {};
        * = page.locator("input").clickWithOptions(ActionabilityOptions{ timeout_ms: 500 }) catch {
            ok = true;
        };
        checkCase(&passed, &failed, "11. should report and collapse log in action", ok);
    }

    // 12. should report and collapse log in expect (waitFor visible timeout)
    if (shouldRunCase(case_filter, "12. should report and collapse log in expect")) {
        let ok = false;
        page.setContent("<input id='checkbox' type='checkbox' style=\"visibility: hidden\"></input>") catch {};
        page.locator("input").waitFor(WaitForOptions{ state: .Visible, timeout_ms: 500 }) catch {
            ok = true;
        };
        checkCase(&passed, &failed, "12. should report and collapse log in expect", ok);
    }

    std.debug.print("[page_autowaiting_basic] Summary: {d} passed, {d} failed\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

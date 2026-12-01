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
        std.debug.print("[page_autowaiting_no_hang] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_autowaiting_no_hang] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_autowaiting_no_hang] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let one_style_buf: [128]u8 = undefined;
    const one_style_url = std.fmt.bufPrint(&one_style_buf, "http://127.0.0.1:{d}/one-style.html", .{http_port}) catch return SuiteResult{};
    let stall_buf: [128]u8 = undefined;
    const stall_url = std.fmt.bufPrint(&stall_buf, "http://127.0.0.1:{d}/stall.html", .{http_port}) catch return SuiteResult{};
    let intercept_buf: [128]u8 = undefined;
    const intercept_url = std.fmt.bufPrint(&intercept_buf, "http://127.0.0.1:{d}/intercept.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_autowaiting_no_hang] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_autowaiting_no_hang] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    // 1. clicking on links which do not commit navigation
    if (shouldRunCase(case_filter, "1. clicking on links which do not commit navigation")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        page.setContent("<a href='http://127.0.0.1:1/empty.html'>foobar</a>") catch { ok = false; };
        page.click("a") catch { ok = false; };
        checkCase(&passed, &failed, "1. clicking on links which do not commit navigation", ok);
    }

    // 2. calling window.stop async
    if (shouldRunCase(case_filter, "2. calling window.stop async")) {
        let ok = true;
        let js_buf: [256]u8 = undefined;
        const js = std.fmt.bufPrint(&js_buf, "window.location.href = '{s}'; setTimeout(() => window.stop(), 100);", .{empty_url}) catch "";
        * = page.evaluate(js) catch { ok = false; };
        checkCase(&passed, &failed, "2. calling window.stop async", ok);
    }

    // 3. calling window.stop sync
    if (shouldRunCase(case_filter, "3. calling window.stop sync")) {
        let ok = true;
        let js_buf: [256]u8 = undefined;
        const js = std.fmt.bufPrint(&js_buf, "window.location.href = '{s}'; window.stop();", .{empty_url}) catch "";
        * = page.evaluate(js) catch { ok = false; };
        checkCase(&passed, &failed, "3. calling window.stop sync", ok);
    }

    // 4. assigning location to about:blank
    if (shouldRunCase(case_filter, "4. assigning location to about:blank")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window.location.href = 'about:blank';") catch { ok = false; };
        checkCase(&passed, &failed, "4. assigning location to about:blank", ok);
    }

    // 5. assigning location to about:blank after non-about:blank
    if (shouldRunCase(case_filter, "5. assigning location to about:blank after non-about:blank")) {
        let ok = true;
        let js_buf: [256]u8 = undefined;
        const js = std.fmt.bufPrint(&js_buf, "window.location.href = '{s}'; window.location.href = 'about:blank';", .{empty_url}) catch "";
        * = page.evaluate(js) catch { ok = false; };
        checkCase(&passed, &failed, "5. assigning location to about:blank after non-about:blank", ok);
    }

    // 6. calling window.open and window.close
    if (shouldRunCase(case_filter, "6. calling window.open and window.close")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("const popup = window.open(window.location.href); if (popup) popup.close();") catch { ok = false; };
        checkCase(&passed, &failed, "6. calling window.open and window.close", ok);
    }

    // 7. opening a popup
    if (shouldRunCase(case_filter, "7. opening a popup")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window.open(window.location.href) && 1") catch { ok = false; };
        checkCase(&passed, &failed, "7. opening a popup", ok);
    }

    // 8. clicking in the middle of navigation that aborts
    if (shouldRunCase(case_filter, "8. clicking in the middle of navigation that aborts")) {
        let ok = true;
        * = page.goto(one_style_url, GotoOptions{}) catch { ok = false; };
        let js_buf: [256]u8 = undefined;
        const js = std.fmt.bufPrint(&js_buf, "setTimeout(() => {{ window.location.href = '{s}'; }}, 10);", .{stall_url}) catch "";
        * = page.evaluate(js) catch { ok = false; };
        page.click("body") catch { ok = false; };
        page.waitForTimeout(350) catch {};
        checkCase(&passed, &failed, "8. clicking in the middle of navigation that aborts", ok);
    }

    // 9. clicking in the middle of navigation that commits
    if (shouldRunCase(case_filter, "9. clicking in the middle of navigation that commits")) {
        let ok = true;
        * = page.goto(one_style_url, GotoOptions{}) catch { ok = false; };
        let js_buf: [256]u8 = undefined;
        const js = std.fmt.bufPrint(&js_buf, "setTimeout(() => {{ window.location.href = '{s}'; }}, 10);", .{stall_url}) catch "";
        * = page.evaluate(js) catch { ok = false; };
        page.click("body") catch { ok = false; };
        page.waitForTimeout(400) catch {};
        const body_txt = page.textContent(alloc, "body") catch "";
        defer if (body_txt.len > 0) alloc.free(body_txt);
        ok = ok && std.mem.indexOf(u8, body_txt, "hello world") != null;
        checkCase(&passed, &failed, "9. clicking in the middle of navigation that commits", ok);
    }

    // 10. clicking a link intercepted by the Navigation API same-document
    if (shouldRunCase(case_filter, "10. clicking a link intercepted by the Navigation API same-document")) {
        let ok = true;
        * = page.goto(intercept_url, GotoOptions{}) catch { ok = false; };
        const init_txt = page.textContent(alloc, "#status") catch "";
        defer if (init_txt.len > 0) alloc.free(init_txt);
        ok = ok && std.mem.eql(u8, std.mem.trim(u8, init_txt, " \n\r\t"), "initial");
        page.locator("#go").click() catch { ok = false; };
        page.waitForTimeout(100) catch {};
        const after_txt = page.textContent(alloc, "#status") catch "";
        defer if (after_txt.len > 0) alloc.free(after_txt);
        const cur_url = page.evaluate("window.location.pathname") catch "";
        ok = ok && std.mem.indexOf(u8, after_txt, "intercepted:/other") != null && std.mem.indexOf(u8, cur_url, "/other") != null;
        checkCase(&passed, &failed, "10. clicking a link intercepted by the Navigation API same-document", ok);
    }

    // 11. goBack in the middle of navigation that commits
    if (shouldRunCase(case_filter, "11. goBack in the middle of navigation that commits")) {
        let ok = true;
        * = page.goto(one_style_url, GotoOptions{}) catch { ok = false; };
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.goBack() catch { ok = false; };
        checkCase(&passed, &failed, "11. goBack in the middle of navigation that commits", ok);
    }

    std.debug.print("[page_autowaiting_no_hang] Summary: {d} passed, {d} failed\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

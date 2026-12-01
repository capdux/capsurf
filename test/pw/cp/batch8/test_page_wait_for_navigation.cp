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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, note: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_wait_for_navigation] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        if (note.len > 0) {
            std.debug.print("[page_wait_for_navigation] FAIL: {s} ({s})\n", .{ name, note });
        } else {
            std.debug.print("[page_wait_for_navigation] FAIL: {s}\n", .{name});
        }
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_wait_for_navigation] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let grid_buf: [128]u8 = undefined;
    const grid_url = std.fmt.bufPrint(&grid_buf, "http://127.0.0.1:{d}/grid.html", .{http_port}) catch return SuiteResult{};
    let frame_buf: [128]u8 = undefined;
    const one_frame_url = std.fmt.bufPrint(&frame_buf, "http://127.0.0.1:{d}/frames/one-frame.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_wait_for_navigation] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_wait_for_navigation] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    // 1. should work (Page.waitForNavigation missing in playwright CP package)
    if (shouldRunCase(case_filter, "1. should work")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let js_buf: [256]u8 = undefined;
        const js = std.fmt.bufPrint(&js_buf, "window.location.href = '{s}'", .{grid_url}) catch "";
        * = page.evaluate(js) catch {};
        checkCase(&passed, &failed, "1. should work", false, "missing Page.waitForNavigation in playwright CP");
    }

    // 2. should respect timeout (Page.waitForNavigation missing)
    if (shouldRunCase(case_filter, "2. should respect timeout")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        checkCase(&passed, &failed, "2. should respect timeout", false, "missing Page.waitForNavigation in playwright CP");
    }

    // 3. should work with clicking on anchor links (Page.waitForNavigation missing)
    if (shouldRunCase(case_filter, "3. should work with clicking on anchor links")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        page.setContent("<a href='#foobar'>foobar</a>") catch {};
        page.click("a") catch {};
        checkCase(&passed, &failed, "3. should work with clicking on anchor links", false, "missing Page.waitForNavigation in playwright CP");
    }

    // 4. should work with history.pushState() (Page.waitForNavigation missing)
    if (shouldRunCase(case_filter, "4. should work with history.pushState()")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        page.setContent("<a onclick='pushState()'>SPA</a><script>function pushState() { history.pushState({}, '', 'wow.html'); }</script>") catch {};
        page.click("a") catch {};
        checkCase(&passed, &failed, "4. should work with history.pushState()", false, "missing Page.waitForNavigation in playwright CP");
    }

    // 5. should work with history.replaceState() (Page.waitForNavigation missing)
    if (shouldRunCase(case_filter, "5. should work with history.replaceState()")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        page.setContent("<a onclick='replaceState()'>SPA</a><script>function replaceState() { history.replaceState({}, '', '/replaced.html'); }</script>") catch {};
        page.click("a") catch {};
        checkCase(&passed, &failed, "5. should work with history.replaceState()", false, "missing Page.waitForNavigation in playwright CP");
    }

    // 6. should work with DOM history.back()/history.forward() (Page.waitForNavigation missing)
    if (shouldRunCase(case_filter, "6. should work with DOM history.back()/history.forward()")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        page.setContent("<a id=back onclick='goBack()'>back</a><a id=forward onclick='goForward()'>forward</a><script>function goBack(){history.back();}function goForward(){history.forward();}history.pushState({}, '', '/first.html');history.pushState({}, '', '/second.html');</script>") catch {};
        page.click("a#back") catch {};
        page.click("a#forward") catch {};
        checkCase(&passed, &failed, "6. should work with DOM history.back()/history.forward()", false, "missing Page.waitForNavigation in playwright CP");
    }

    // 7. should work when subframe issues window.stop()
    if (shouldRunCase(case_filter, "7. should work when subframe issues window.stop()")) {
        let ok = true;
        * = page.goto(one_frame_url, GotoOptions{}) catch { ok = false; };
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "7. should work when subframe issues window.stop()", false, "frames() failed");
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer alloc.free(frames);
        if (frames.len >= 2) {
            * = frames[1].evaluate("window.stop()") catch { ok = false; };
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "7. should work when subframe issues window.stop()", ok, "");
    }

    // 8. should work on frame (Frame.waitForNavigation missing)
    if (shouldRunCase(case_filter, "8. should work on frame")) {
        * = page.goto(one_frame_url, GotoOptions{}) catch {};
        checkCase(&passed, &failed, "8. should work on frame", false, "missing Frame.waitForNavigation in playwright CP");
    }

    std.debug.print("[page_wait_for_navigation] Summary: {d} passed, {d} failed\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

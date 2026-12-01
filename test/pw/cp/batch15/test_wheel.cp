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
        std.debug.print("[wheel] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[wheel] FAIL: {s}\n", .{name});
    }
}

fn listenForWheelEvents(page: *Page, selector: []const u8) {
    let buf: [512]u8 = undefined;
    const js = std.fmt.bufPrint(
        &buf,
        "(() => {{ window.lastEvent = null; const el = document.querySelector('{s}'); if (el) el.addEventListener('wheel', e => {{ window.lastEvent = {{ deltaX: e.deltaX, deltaY: e.deltaY, clientX: e.clientX, clientY: e.clientY, deltaMode: e.deltaMode, ctrlKey: e.ctrlKey, shiftKey: e.shiftKey, altKey: e.altKey, metaKey: e.metaKey }}; }}, {{ passive: false }}); }})()",
        .{selector},
    ) catch return;
    * = page.evaluate(js) catch "";
}

fn checkLastEvent(page: *Page, dx: i32, dy: i32, cx: i32, cy: i32, shift: bool): bool {
    * = page.waitForFunction("!!window.lastEvent", 3000) catch "";
    let buf: [512]u8 = undefined;
    const shift_str: []const u8 = if (shift) "true" else "false";
    const expr = std.fmt.bufPrint(
        &buf,
        "(() => {{ const e = window.lastEvent; if (!e) return false; return e.deltaX === {d} && e.deltaY === {d} && e.clientX === {d} && e.clientY === {d} && e.deltaMode === 0 && e.ctrlKey === false && e.shiftKey === {s} && e.altKey === false && e.metaKey === false; }})()",
        .{ dx, dy, cx, cy, shift_str },
    ) catch return false;
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, "true") != null;
}

fn checkScrollY(page: *Page, expected: i32): bool {
    let buf: [128]u8 = undefined;
    const expr = std.fmt.bufPrint(&buf, "window.scrollY === {d}", .{expected}) catch return false;
    const wf = page.waitForFunction(expr, 3000) catch "";
    if (std.mem.indexOf(u8, wf, "true") != null) return true;
    const ev = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, ev, "true") != null;
}

fn checkScrollX(page: *Page, expected: i32): bool {
    let buf: [128]u8 = undefined;
    const expr = std.fmt.bufPrint(&buf, "window.scrollX === {d}", .{expected}) catch return false;
    const wf = page.waitForFunction(expr, 3000) catch "";
    if (std.mem.indexOf(u8, wf, "true") != null) return true;
    const ev = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, ev, "true") != null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[wheel] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let scroll_buf: [128]u8 = undefined;
    const scroll_url = std.fmt.bufPrint(&scroll_buf, "http://127.0.0.1:{d}/input/scrollable.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[wheel] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[wheel] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should dispatch wheel events @smoke
    if (shouldRunCase(case_filter, "should dispatch wheel events @smoke")) {
        page.setContent("<div style=\"width: 5000px; height: 5000px;\"></div>") catch {};
        let m = page.mouse();
        m.move(50.0, 60.0) catch {};
        listenForWheelEvents(page, "div");
        m.wheel(0.0, 100.0) catch {};
        const ok_scroll = checkScrollY(page, 100);
        const ok_ev = checkLastEvent(page, 0, 100, 50, 60, false);
        checkCase(&passed, &failed, "should dispatch wheel events @smoke", ok_scroll && ok_ev);
    }

    // 2. should dispatch wheel events after popup was opened @smoke
    if (shouldRunCase(case_filter, "should dispatch wheel events after popup was opened @smoke")) {
        page.setContent("<div style=\"width: 5000px; height: 5000px;\"></div>") catch {};
        let m = page.mouse();
        m.move(50.0, 60.0) catch {};
        listenForWheelEvents(page, "div");
        * = page.evaluate("window.open('')") catch "";
        m.wheel(0.0, 100.0) catch {};
        const ok_scroll = checkScrollY(page, 100);
        const ok_ev = checkLastEvent(page, 0, 100, 50, 60, false);
        checkCase(&passed, &failed, "should dispatch wheel events after popup was opened @smoke", ok_scroll && ok_ev);
    }

    // 3. should dispatch wheel event on svg element
    if (shouldRunCase(case_filter, "should dispatch wheel event on svg element")) {
        page.setContent("<body><svg class=\"scroll-box\"></svg></body><style>.scroll-box { position: absolute; top: 0px; left: 0px; background-color: brown; width: 200px; height: 200px; }</style>") catch {};
        listenForWheelEvents(page, "svg");
        let m = page.mouse();
        m.move(100.0, 100.0) catch {};
        m.wheel(0.0, 100.0) catch {};
        const ok_ev = checkLastEvent(page, 0, 100, 100, 100, false);
        checkCase(&passed, &failed, "should dispatch wheel event on svg element", ok_ev);
    }

    // 4. should scroll when nobody is listening
    if (shouldRunCase(case_filter, "should scroll when nobody is listening")) {
        * = page.goto(scroll_url, GotoOptions{}) catch {};
        let m = page.mouse();
        m.move(50.0, 60.0) catch {};
        m.wheel(0.0, 100.0) catch {};
        const ok_scroll = checkScrollY(page, 100);
        checkCase(&passed, &failed, "should scroll when nobody is listening", ok_scroll);
    }

    // 5. should set the modifiers
    if (shouldRunCase(case_filter, "should set the modifiers")) {
        page.setContent("<div style=\"width: 5000px; height: 5000px;\"></div>") catch {};
        let m = page.mouse();
        m.move(50.0, 60.0) catch {};
        listenForWheelEvents(page, "div");
        let kb = page.keyboard();
        kb.down("Shift") catch {};
        m.wheel(0.0, 100.0) catch {};
        const ok_ev = checkLastEvent(page, 0, 100, 50, 60, true);
        kb.up("Shift") catch {};
        checkCase(&passed, &failed, "should set the modifiers", ok_ev);
    }

    // 6. should scroll horizontally
    if (shouldRunCase(case_filter, "should scroll horizontally")) {
        page.setContent("<div style=\"width: 5000px; height: 5000px;\"></div>") catch {};
        let m = page.mouse();
        m.move(50.0, 60.0) catch {};
        listenForWheelEvents(page, "div");
        m.wheel(100.0, 0.0) catch {};
        const ok_ev = checkLastEvent(page, 100, 0, 50, 60, false);
        const ok_scroll = checkScrollX(page, 100);
        checkCase(&passed, &failed, "should scroll horizontally", ok_ev && ok_scroll);
    }

    // 7. should work when the event is canceled
    if (shouldRunCase(case_filter, "should work when the event is canceled")) {
        page.setContent("<div style=\"width: 5000px; height: 5000px;\"></div>") catch {};
        let m = page.mouse();
        m.move(50.0, 60.0) catch {};
        listenForWheelEvents(page, "div");
        * = page.evaluate("document.querySelector('div').addEventListener('wheel', e => e.preventDefault())") catch "";
        m.wheel(0.0, 100.0) catch {};
        const ok_ev = checkLastEvent(page, 0, 100, 50, 60, false);
        const ok_scroll = checkScrollY(page, 0);
        checkCase(&passed, &failed, "should work when the event is canceled", ok_ev && ok_scroll);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

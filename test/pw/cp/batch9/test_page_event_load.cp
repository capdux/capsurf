import { CdpEvent, CdpFrameScanner } from "cap:cdp";
import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

struct LoadCapture {
    count: u32 = 0,
}

fn onLoadEventFired(ctx: usize, ev: CdpEvent) {
    * = ev;
    if (ctx == 0) return;
    const cap: *LoadCapture = unsafe { @ptrFromInt(ctx) };
    cap.count += 1;
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_event_load] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_event_load] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_event_load] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let style_buf: [128]u8 = undefined;
    const one_style_url = std.fmt.bufPrint(&style_buf, "http://127.0.0.1:{d}/one-style.html", .{http_port}) catch return SuiteResult{};
    let home_buf: [128]u8 = undefined;
    const home_url = std.fmt.bufPrint(&home_buf, "http://127.0.0.1:{d}/home", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_event_load] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_event_load] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    let cap = LoadCapture{};
    page.endpoint.onEvent("Page.loadEventFired", page.session_id, onLoadEventFired, unsafe { @intFromPtr(&cap) }) catch {};
    let fbuf: [256]u8 = undefined;
    const cid = page.endpoint.sendCommand(page.session_id, "Page.enable", "{}", &fbuf) catch 0;
    if (cid != 0) * = page.endpoint.takeResponse(cid);

    // 1. should fire once
    if (shouldRunCase(case_filter, "1. should fire once")) {
        let ok = true;
        cap.count = 0;
        * = page.goto(one_style_url, GotoOptions{}) catch { ok = false; };
        page.waitForTimeout(200) catch {};
        ok = ok && (cap.count == 1);
        checkCase(&passed, &failed, "1. should fire once", ok);
    }

    // 2. should fire once with iframe navigation
    if (shouldRunCase(case_filter, "2. should fire once with iframe navigation")) {
        let ok = true;
        cap.count = 0;
        * = page.goto(home_url, GotoOptions{}) catch { ok = false; };
        page.waitForTimeout(100) catch {};
        const count_after_goto = cap.count;
        page.click("input[type=submit]") catch { ok = false; };
        page.waitForTimeout(200) catch {};
        const ev_log = page.evaluate("JSON.stringify(window.eventLog || [])") catch "";
        ok = ok && (count_after_goto == 1) && (cap.count == 1) && (std.mem.indexOf(u8, ev_log, "load") != null);
        checkCase(&passed, &failed, "2. should fire once with iframe navigation", ok);
    }

    std.debug.print("[page_event_load] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

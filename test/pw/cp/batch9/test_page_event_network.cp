import { CdpEvent, CdpFrameScanner } from "cap:cdp";
import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

struct NetworkCapture {
    req_count: u32 = 0,
    resp_count: u32 = 0,
    finished_count: u32 = 0,
    failed_count: u32 = 0,
    order_pos: u32 = 0,
    order_buf: [64]u8 = undefined,
    saw_redirect_302: bool = false,
    saw_empty_200: bool = false,
}

fn onReqWillBeSent(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    const cap: *NetworkCapture = unsafe { @ptrFromInt(ctx) };
    cap.req_count += 1;
    if (cap.order_pos < cap.order_buf.len) {
        cap.order_buf[cap.order_pos] = 'Q';
        cap.order_pos += 1;
    }
    if (std.mem.indexOf(u8, ev.params_json, "302") != null) cap.saw_redirect_302 = true;
}

fn onRespReceived(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    const cap: *NetworkCapture = unsafe { @ptrFromInt(ctx) };
    cap.resp_count += 1;
    if (cap.order_pos < cap.order_buf.len) {
        cap.order_buf[cap.order_pos] = 'S';
        cap.order_pos += 1;
    }
    if (std.mem.indexOf(u8, ev.params_json, "302") != null) cap.saw_redirect_302 = true;
    if (std.mem.indexOf(u8, ev.params_json, "empty.html") != null && std.mem.indexOf(u8, ev.params_json, "200") != null) {
        cap.saw_empty_200 = true;
    }
}

fn onLoadingFinished(ctx: usize, ev: CdpEvent) {
    * = ev;
    if (ctx == 0) return;
    const cap: *NetworkCapture = unsafe { @ptrFromInt(ctx) };
    cap.finished_count += 1;
    if (cap.order_pos < cap.order_buf.len) {
        cap.order_buf[cap.order_pos] = 'F';
        cap.order_pos += 1;
    }
}

fn onLoadingFailed(ctx: usize, ev: CdpEvent) {
    * = ev;
    if (ctx == 0) return;
    const cap: *NetworkCapture = unsafe { @ptrFromInt(ctx) };
    cap.failed_count += 1;
    if (cap.order_pos < cap.order_buf.len) {
        cap.order_buf[cap.order_pos] = 'X';
        cap.order_pos += 1;
    }
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_event_network] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_event_network] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_event_network] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let fail_buf: [128]u8 = undefined;
    const fail_url = std.fmt.bufPrint(&fail_buf, "http://127.0.0.1:{d}/fail-style.html", .{http_port}) catch return SuiteResult{};
    let redir_buf: [128]u8 = undefined;
    const redir_url = std.fmt.bufPrint(&redir_buf, "http://127.0.0.1:{d}/redirect.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_event_network] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_event_network] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    let cap = NetworkCapture{};
    page.enableNetworkRecording();
    page.endpoint.onEvent("Network.requestWillBeSent", page.session_id, onReqWillBeSent, unsafe { @intFromPtr(&cap) }) catch {};
    page.endpoint.onEvent("Network.responseReceived", page.session_id, onRespReceived, unsafe { @intFromPtr(&cap) }) catch {};
    page.endpoint.onEvent("Network.loadingFinished", page.session_id, onLoadingFinished, unsafe { @intFromPtr(&cap) }) catch {};
    page.endpoint.onEvent("Network.loadingFailed", page.session_id, onLoadingFailed, unsafe { @intFromPtr(&cap) }) catch {};

    // 1. Page.Events.Request & Response
    if (shouldRunCase(case_filter, "1. Page.Events.Request and Response")) {
        let ok = true;
        cap.req_count = 0;
        cap.resp_count = 0;
        const resp = page.goto(empty_url, GotoOptions{}) catch {
            checkCase(&passed, &failed, "1. Page.Events.Request and Response", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        const req = page.waitForRequest(empty_url, 1000) catch {
            ok = false;
            checkCase(&passed, &failed, "1. Page.Events.Request and Response", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        ok = ok && std.mem.eql(u8, req.url, empty_url) && std.mem.eql(u8, req.method, "GET");
        ok = ok && (resp.status == 200) && resp.ok && (cap.req_count >= 1) && (cap.resp_count >= 1);
        checkCase(&passed, &failed, "1. Page.Events.Request and Response", ok);
    }

    // 2. Page.Events.RequestFailed
    if (shouldRunCase(case_filter, "2. Page.Events.RequestFailed")) {
        let ok = true;
        cap.failed_count = 0;
        * = page.goto(fail_url, GotoOptions{}) catch { ok = false; };
        page.waitForTimeout(100) catch {};
        ok = ok && (cap.failed_count >= 1);
        checkCase(&passed, &failed, "2. Page.Events.RequestFailed", ok);
    }

    // 3. Page.Events.RequestFinished & proper order
    if (shouldRunCase(case_filter, "3. should fire events in proper order")) {
        let ok = true;
        cap.order_pos = 0;
        cap.finished_count = 0;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        page.waitForTimeout(100) catch {};
        const seq = cap.order_buf[0..cap.order_pos];
        ok = ok && (cap.finished_count >= 1) && (std.mem.indexOf(u8, seq, "QSF") != null);
        checkCase(&passed, &failed, "3. should fire events in proper order", ok);
    }

    // 4. should support redirects
    if (shouldRunCase(case_filter, "4. should support redirects")) {
        let ok = true;
        cap.saw_redirect_302 = false;
        cap.saw_empty_200 = false;
        const resp = page.goto(redir_url, GotoOptions{}) catch {
            checkCase(&passed, &failed, "4. should support redirects", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        page.waitForTimeout(100) catch {};
        ok = ok && (resp.status == 200) && std.mem.indexOf(u8, page.url(), "/empty.html") != null;
        ok = ok && cap.saw_redirect_302 && cap.saw_empty_200;
        checkCase(&passed, &failed, "4. should support redirects", ok);
    }

    std.debug.print("[page_event_network] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

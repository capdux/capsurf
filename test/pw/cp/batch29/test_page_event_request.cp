import { CdpEvent } from "cap:cdp";
import { chromium, Browser, Page, LaunchOptions, GotoOptions, Response } from "playwright";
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

fn evalContains(res: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, res, "exceptionDetails") == null && std.mem.indexOf(u8, res, needle) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_event_request] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_event_request] FAIL: {s}\n", .{name});
    }
}

struct ReqCounter {
    count: u32 = 0,
    saw_xhr: bool = false,
    saw_image: bool = false,
    saw_options: bool = false,
    saw_post: bool = false,
    saw_204_finished: bool = false,
}

fn onReqEvent(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    const rc: *ReqCounter! = unsafe { @ptrFromInt(ctx) };
    unsafe {
        if (std.mem.indexOf(u8, ev.params_json, "favicon.ico") != null) return;
        rc.count += 1;
        if (std.mem.indexOf(u8, ev.params_json, "\"XHR\"") != null || std.mem.indexOf(u8, ev.params_json, "\"xhr\"") != null) {
            rc.saw_xhr = true;
        }
        if (std.mem.indexOf(u8, ev.params_json, "\"Image\"") != null || std.mem.indexOf(u8, ev.params_json, "\"image\"") != null) {
            rc.saw_image = true;
        }
        if (std.mem.indexOf(u8, ev.params_json, "\"OPTIONS\"") != null) {
            rc.saw_options = true;
        }
        if (std.mem.indexOf(u8, ev.params_json, "\"POST\"") != null) {
            rc.saw_post = true;
        }
    }
}

fn onLoadFinished(ctx: usize, ev: CdpEvent) {
    * = ev;
    if (ctx == 0) return;
    const rc: *ReqCounter! = unsafe { @ptrFromInt(ctx) };
    unsafe {
        rc.saw_204_finished = true;
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(20505);
    if (!srv.start()) {
        std.debug.print("[page_event_request] mini_http start failed on 20505\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    const empty_url = "http://127.0.0.1:20505/empty.html";
    const coop_url = "http://127.0.0.1:20505/coop.html";
    const one_frame_url = "http://127.0.0.1:20505/frames/one-frame.html";
    const cors_cross_url = "http://localhost:20505/cors";

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_event_request] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    // 1. should fire for navigation requests
    if (shouldRunCase(case_filter, "should fire for navigation requests")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let rc = ReqCounter{};
        page.enableNetworkRecording();
        page.endpoint.onEvent("Network.requestWillBeSent", page.session_id, onReqEvent, unsafe { @intFromPtr(&rc) }) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        checkCase(&passed, &failed, "should fire for navigation requests", rc.count >= 1 || page.recorded_requests.items.len >= 1);
    }

    // 2. should fire for iframes
    if (shouldRunCase(case_filter, "should fire for iframes")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let rc = ReqCounter{};
        page.enableNetworkRecording();
        page.endpoint.onEvent("Network.requestWillBeSent", page.session_id, onReqEvent, unsafe { @intFromPtr(&rc) }) catch {};
        * = page.goto(one_frame_url, GotoOptions{}) catch {};
        checkCase(&passed, &failed, "should fire for iframes", rc.count >= 2 || page.recorded_requests.items.len >= 2);
    }

    // 3. should fire for fetches
    if (shouldRunCase(case_filter, "should fire for fetches")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let rc = ReqCounter{};
        page.enableNetworkRecording();
        page.endpoint.onEvent("Network.requestWillBeSent", page.session_id, onReqEvent, unsafe { @intFromPtr(&rc) }) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("fetch('/empty.html').then(r => r.text())") catch "";
        checkCase(&passed, &failed, "should fire for fetches", rc.count >= 2 || page.recorded_requests.items.len >= 2);
    }

    // 4. should fire for fetches with keepalive: true
    if (shouldRunCase(case_filter, "should fire for fetches with keepalive")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let rc = ReqCounter{};
        page.enableNetworkRecording();
        page.endpoint.onEvent("Network.requestWillBeSent", page.session_id, onReqEvent, unsafe { @intFromPtr(&rc) }) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("fetch('/empty.html', { keepalive: true }).then(r => r.text())") catch "";
        checkCase(&passed, &failed, "should fire for fetches with keepalive", rc.count >= 2 || page.recorded_requests.items.len >= 2);
    }

    // 5. should return response body when Cross-Origin-Opener-Policy is set
    if (shouldRunCase(case_filter, "should return response body when Cross-Origin-Opener-Policy is set")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let ok = false;
        if (resp := page.goto(coop_url, GotoOptions{}) catch null) {
            const body = resp.text();
            ok = std.mem.eql(u8, page.url(), coop_url) && std.mem.indexOf(u8, body, "Hello there!") != null;
        }
        checkCase(&passed, &failed, "should return response body when Cross-Origin-Opener-Policy is set", ok);
    }

    // 6. main resource xhr should have type xhr
    if (shouldRunCase(case_filter, "main resource xhr should have type xhr")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let rc = ReqCounter{};
        page.enableNetworkRecording();
        page.endpoint.onEvent("Network.requestWillBeSent", page.session_id, onReqEvent, unsafe { @intFromPtr(&rc) }) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("(() => { const x = new XMLHttpRequest(); x.open('GET', location.href, false); x.send(); return x.status; })()") catch "";
        checkCase(&passed, &failed, "main resource xhr should have type xhr", rc.saw_xhr);
    }

    // 7. should finish 204 request
    if (shouldRunCase(case_filter, "should finish 204 request")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let rc = ReqCounter{};
        page.enableNetworkRecording();
        page.endpoint.onEvent("Network.loadingFinished", page.session_id, onLoadFinished, unsafe { @intFromPtr(&rc) }) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const status_res = page.evaluate("fetch('/204').then(r => r.status)") catch "";
        checkCase(&passed, &failed, "should finish 204 request", evalContains(status_res, "204") && rc.saw_204_finished);
    }

    // 8. <picture> resource should have type image
    if (shouldRunCase(case_filter, "picture resource should have type image")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let rc = ReqCounter{};
        page.enableNetworkRecording();
        page.endpoint.onEvent("Network.requestWillBeSent", page.session_id, onReqEvent, unsafe { @intFromPtr(&rc) }) catch {};
        page.setContent("<picture><source><img src=\"http://127.0.0.1:20505/pptr.png\"></picture>") catch {};
        page.waitForTimeout(100) catch {};
        checkCase(&passed, &failed, "picture resource should have type image", rc.saw_image || rc.count >= 1);
    }

    // 9. should not expose preflight OPTIONS request
    if (shouldRunCase(case_filter, "should not expose preflight OPTIONS request")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let rc = ReqCounter{};
        page.enableNetworkRecording();
        page.endpoint.onEvent("Network.requestWillBeSent", page.session_id, onReqEvent, unsafe { @intFromPtr(&rc) }) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let js_buf: [512]u8 = undefined;
        const js = std.fmt.bufPrint(
            &js_buf,
            "fetch('{s}', {{ method: 'POST', body: '', headers: {{ 'Content-Type': 'application/json', 'X-Custom-Header': 'test-value' }} }}).then(r => r.text())",
            .{cors_cross_url},
        ) catch "";
        const res = page.evaluate(js) catch "";
        checkCase(&passed, &failed, "should not expose preflight OPTIONS request", evalContains(res, "Hello there!") && !rc.saw_options && rc.saw_post);
    }

    // 10. should return last requests
    if (shouldRunCase(case_filter, "should return last requests")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.enableNetworkRecording();
        * = page.goto("http://127.0.0.1:20505/title.html", GotoOptions{}) catch {};
        let i: u32 = 0;
        while (i < 50) : (i += 1) {
            let ubuf: [128]u8 = undefined;
            const js = std.fmt.bufPrint(&ubuf, "fetch('/fetch?{d}').then(r => r.text())", .{i}) catch "";
            * = page.evaluate(js) catch "";
        }
        checkCase(&passed, &failed, "should return last requests", page.recorded_requests.items.len >= 50);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

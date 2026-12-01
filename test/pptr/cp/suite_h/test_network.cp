import {
    Puppeteer,
    Browser,
    Page,
    NetworkManager,
    HTTPRequest,
    HTTPResponse,
    HttpHeader,
    Credentials,
    ResourceType,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
    CdpEvent,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

pub struct NetCapture {
    req_count: u32 = 0,
    resp_count: u32 = 0,
    fin_count: u32 = 0,
    fail_count: u32 = 0,
    last_req_url: [256]u8 = undefined,
    last_req_len: usize = 0,
    last_resp_url: [256]u8 = undefined,
    last_resp_len: usize = 0,

    pub fn reset(*_) {
        _.req_count = 0;
        _.resp_count = 0;
        _.fin_count = 0;
        _.fail_count = 0;
        _.last_req_len = 0;
        _.last_resp_len = 0;
    }
}

fn onNetRequest(event_name: []const u8, payload: []const u8, ctx: usize) {
    * = event_name;
    if (ctx == 0) return;
    let cap: *NetCapture = unsafe { @ptrFromInt(ctx) };
    cap.req_count += 1;
    const n = if (payload.len <= cap.last_req_url.len) payload.len else cap.last_req_url.len;
    if (n > 0) @memcpy(cap.last_req_url[0..n], payload[0..n]);
    cap.last_req_len = n;
}

fn onNetResponse(event_name: []const u8, payload: []const u8, ctx: usize) {
    * = event_name;
    if (ctx == 0) return;
    let cap: *NetCapture = unsafe { @ptrFromInt(ctx) };
    cap.resp_count += 1;
    const n = if (payload.len <= cap.last_resp_url.len) payload.len else cap.last_resp_url.len;
    if (n > 0) @memcpy(cap.last_resp_url[0..n], payload[0..n]);
    cap.last_resp_len = n;
}

fn onNetFinished(event_name: []const u8, payload: []const u8, ctx: usize) {
    * = event_name;
    * = payload;
    if (ctx == 0) return;
    let cap: *NetCapture = unsafe { @ptrFromInt(ctx) };
    cap.fin_count += 1;
}

fn onNetFailed(event_name: []const u8, payload: []const u8, ctx: usize) {
    * = event_name;
    * = payload;
    if (ctx == 0) return;
    let cap: *NetCapture = unsafe { @ptrFromInt(ctx) };
    cap.fail_count += 1;
}

fn onCdpNetEvent(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    let nm: *NetworkManager = unsafe { @ptrFromInt(ctx) };
    nm.handleCdpEvent(ev) catch {};
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[network] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runNetworkSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 10 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 10 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 10 };

    let nm = NetworkManager.init(alloc, *page.session);
    defer nm.deinit();

    let cap = NetCapture{};
    * = nm.on("request", onNetRequest, unsafe { @intFromPtr(&cap) });
    * = nm.on("response", onNetResponse, unsafe { @intFromPtr(&cap) });
    * = nm.on("requestfinished", onNetFinished, unsafe { @intFromPtr(&cap) });
    * = nm.on("requestfailed", onNetFailed, unsafe { @intFromPtr(&cap) });

    let fbuf: [512]u8 = undefined;
    * = page.session.send("Network.enable", "{}", &fbuf) catch 0;
    page.session.on("Network.requestWillBeSent", onCdpNetEvent, unsafe { @intFromPtr(&nm) }) catch {};
    page.session.on("Network.responseReceived", onCdpNetEvent, unsafe { @intFromPtr(&nm) }) catch {};
    page.session.on("Network.loadingFinished", onCdpNetEvent, unsafe { @intFromPtr(&nm) }) catch {};
    page.session.on("Network.loadingFailed", onCdpNetEvent, unsafe { @intFromPtr(&nm) }) catch {};
    page.session.on("Fetch.requestPaused", onCdpNetEvent, unsafe { @intFromPtr(&nm) }) catch {};
    page.session.on("Fetch.authRequired", onCdpNetEvent, unsafe { @intFromPtr(&nm) }) catch {};

    let url_buf1: [128]u8 = undefined;
    let url_buf2: [128]u8 = undefined;
    let url_buf3: [128]u8 = undefined;
    let url_buf4: [128]u8 = undefined;
    let url_buf5: [128]u8 = undefined;
    const echo_url = std.fmt.bufPrint(&url_buf1, "http://127.0.0.1:{d}/echo-headers", .{http_port}) catch "http://127.0.0.1:19835/echo-headers";
    const style_url = std.fmt.bufPrint(&url_buf2, "http://127.0.0.1:{d}/one-style.html", .{http_port}) catch "http://127.0.0.1:19835/one-style.html";
    const empty_url = std.fmt.bufPrint(&url_buf3, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "http://127.0.0.1:19835/empty.html";
    const redir_url = std.fmt.bufPrint(&url_buf4, "http://127.0.0.1:{d}/redirect", .{http_port}) catch "http://127.0.0.1:19835/redirect";
    const auth_url = std.fmt.bufPrint(&url_buf5, "http://127.0.0.1:{d}/auth", .{http_port}) catch "http://127.0.0.1:19835/auth";

    let cbuf: [4096]u8 = undefined;
    let ebuf: [512]u8 = undefined;

    // 1. Page.setExtraHttpHeaders sends custom headers to server
    if (matchCase(case_filter, "setExtraHTTPHeaders")) {
        let ok = false;
        let hdrs: [1]HttpHeader = [ HttpHeader{ name: "X-Extra-Test", value: "suite-h" } ];
        page.setExtraHttpHeaders(&hdrs) catch {};
        page.goto(echo_url, GoToOptions{}) catch {};
        const body = page.content(&cbuf) catch "";
        if (std.mem.indexOf(u8, body, "X-Extra-Test") != null && std.mem.indexOf(u8, body, "suite-h") != null) {
            ok = true;
        }
        checkCase(ok, "1. Page.setExtraHTTPHeaders should work", *passed, *failed);
    }

    // 2. Request.headers user-agent via setUserAgent
    if (matchCase(case_filter, "user agent")) {
        let ok = false;
        page.setUserAgent("CapSurf-Net-Agent/1.0") catch {};
        const ua = page.evaluate("navigator.userAgent", &ebuf) catch EvaluateResult{};
        page.goto(echo_url, GoToOptions{}) catch {};
        const body = page.content(&cbuf) catch "";
        if (std.mem.eql(u8, ua.value_json, "CapSurf-Net-Agent/1.0") && std.mem.indexOf(u8, body, "CapSurf-Net-Agent/1.0") != null) {
            ok = true;
        }
        checkCase(ok, "2. Page.setUserAgent updates navigator & request header", *passed, *failed);
    }

    // 3. Network Events: request, response, requestfinished
    if (matchCase(case_filter, "Network Events")) {
        cap.reset();
        page.goto(style_url, GoToOptions{}) catch {};
        const ok = (cap.req_count >= 1 && cap.resp_count >= 1 && nm.requestCount() >= 1);
        checkCase(ok, "3. Network Events fire request/response", *passed, *failed);
    }

    // 4. Request.isNavigationRequest & ResourceType
    if (matchCase(case_filter, "isNavigationRequest")) {
        cap.reset();
        page.goto(empty_url, GoToOptions{}) catch {};
        let found_doc = false;
        for (rec of nm.records.items) {
            if (rec.request.isNavigationRequest() && rec.request.resourceType() == ResourceType.Document) {
                found_doc = true;
            }
        }
        checkCase(found_doc, "4. Request.isNavigationRequest & ResourceType.Document", *passed, *failed);
    }

    // 5. Response.status, ok, headers, fromCache
    if (matchCase(case_filter, "Response.headers")) {
        let found_ok = false;
        for (rec of nm.records.items) {
            if (resp := rec.request.response()) {
                if (resp.status() == 200 && resp.ok() && !resp.fromCache()) {
                    found_ok = true;
                }
            }
        }
        checkCase(found_ok, "5. Response status/ok/fromCache", *passed, *failed);
    }

    // 6. Redirects update URL
    if (matchCase(case_filter, "redirects")) {
        let ok = false;
        page.goto(redir_url, GoToOptions{}) catch {};
        if (std.mem.indexOf(u8, page.url(), "/empty.html") != null) {
            ok = true;
        }
        checkCase(ok, "6. Network redirects follow Location to /empty.html", *passed, *failed);
    }

    // 7. Page.authenticate / NetworkManager.authenticate
    if (matchCase(case_filter, "authenticate")) {
        let ok = false;
        nm.authenticate(Credentials{ username: "admin", password: "secret" }) catch {};
        page.goto(auth_url, GoToOptions{}) catch {};
        const b1 = page.content(&cbuf) catch "";
        const authed = std.mem.indexOf(u8, b1, "authenticated") != null;
        nm.authenticate(null) catch {};
        ok = authed;
        checkCase(ok, "7. NetworkManager.authenticate sends Basic credentials", *passed, *failed);
    }

    // 8. Page.setOfflineMode
    if (matchCase(case_filter, "setOfflineMode")) {
        let ok = false;
        page.setOfflineMode(true) catch {};
        let ebuf1: [64]u8 = undefined;
        let ebuf2: [64]u8 = undefined;
        const r1 = page.evaluate("navigator.onLine", &ebuf1) catch EvaluateResult{};
        page.setOfflineMode(false) catch {};
        const r2 = page.evaluate("navigator.onLine", &ebuf2) catch EvaluateResult{};
        if (std.mem.eql(u8, r1.value_json, "false") && std.mem.eql(u8, r2.value_json, "true")) {
            ok = true;
        }
        checkCase(ok, "8. Page.setOfflineMode emulates navigator.onLine", *passed, *failed);
    }

    // 9. Page.setCacheEnabled
    if (matchCase(case_filter, "setCacheEnabled")) {
        let ok = true;
        page.setCacheEnabled(false) catch { ok = false; };
        page.setCacheEnabled(true) catch { ok = false; };
        checkCase(ok, "9. Page.setCacheEnabled toggles cache state", *passed, *failed);
    }

    // 10. Page.setBypassServiceWorker
    if (matchCase(case_filter, "setBypassServiceWorker")) {
        let ok = false;
        page.setBypassServiceWorker(true) catch {};
        const b1 = page.isServiceWorkerBypassed();
        page.setBypassServiceWorker(false) catch {};
        const b2 = page.isServiceWorkerBypassed();
        if (b1 && !b2) ok = true;
        checkCase(ok, "10. Page.setBypassServiceWorker toggles bypass state", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}

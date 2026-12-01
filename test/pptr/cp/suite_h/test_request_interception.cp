import {
    Puppeteer,
    Browser,
    Page,
    NetworkManager,
    HTTPRequest,
    HttpHeader,
    ResourceType,
    InterceptDecision,
    ContinueRequestOverrides,
    LaunchOptions,
    GoToOptions,
    CdpEvent,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

pub struct InterceptCtx {
    mode: u32 = 0,
    count: u32 = 0,
    saw_doc: bool = false,
    saw_css: bool = false,
    redirect_target: [128]u8 = undefined,
    redirect_len: usize = 0,
    extra_hdr: [1]HttpHeader = [ HttpHeader{ name: "X-Intercepted", value: "yes" } ],

    pub fn reset(*_, mode: u32) {
        _.mode = mode;
        _.count = 0;
        _.saw_doc = false;
        _.saw_css = false;
    }
}

fn myInterceptor(req: *HTTPRequest, ctx: usize): InterceptDecision {
    if (ctx == 0) return InterceptDecision.none();
    let ic: *InterceptCtx = unsafe { @ptrFromInt(ctx) };
    ic.count += 1;
    if (req.resourceType() == ResourceType.Document) ic.saw_doc = true;
    if (req.resourceType() == ResourceType.Stylesheet) ic.saw_css = true;

    if (ic.mode == 1) {
        // Mock response (base64 for "<h1>Mocked</h1>" is "PGgxPk1vY2tlZDwvaDE+")
        return InterceptDecision.respond(200, "text/html", "PGgxPk1vY2tlZDwvaDE+", 0);
    } else if (ic.mode == 2) {
        return InterceptDecision.respond(422, "text/plain", "dW5wcm9jZXNzYWJsZQ==", 0);
    } else if (ic.mode == 3) {
        return InterceptDecision.abort("Failed", 0);
    } else if (ic.mode == 4) {
        return InterceptDecision.continueWith(ContinueRequestOverrides{
            headers: &ic.extra_hdr,
        }, 0);
    } else if (ic.mode == 5) {
        if (std.mem.indexOf(u8, req.url(), "/empty.html") != null && ic.redirect_len > 0) {
            return InterceptDecision.continueWith(ContinueRequestOverrides{
                url: ic.redirect_target[0..ic.redirect_len],
            }, 0);
        }
    }
    return InterceptDecision.none();
}

fn lowPriorityInterceptor(req: *HTTPRequest, ctx: usize): InterceptDecision {
    * = req;
    * = ctx;
    return InterceptDecision.abort("Failed", 1);
}

fn highPriorityInterceptor(req: *HTTPRequest, ctx: usize): InterceptDecision {
    * = req;
    * = ctx;
    return InterceptDecision.respond(200, "text/html", "PGgxPlByaW9yaXR5V2luPC9oMT4=", 10);
}

fn onCdpFetchEvent(ctx: usize, ev: CdpEvent) {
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
        std.debug.print("[requestinterception] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runRequestInterceptionSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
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

    let ic = InterceptCtx{};
    const title_url_tmp = std.fmt.bufPrint(&ic.redirect_target, "http://127.0.0.1:{d}/title.html", .{http_port}) catch "";
    ic.redirect_len = title_url_tmp.len;

    * = nm.addInterceptor(myInterceptor, 0, unsafe { @intFromPtr(&ic) });
    page.session.on("Fetch.requestPaused", onCdpFetchEvent, unsafe { @intFromPtr(&nm) }) catch {};

    let url_buf1: [128]u8 = undefined;
    let url_buf2: [128]u8 = undefined;
    let url_buf3: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&url_buf1, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "http://127.0.0.1:19837/empty.html";
    const echo_url = std.fmt.bufPrint(&url_buf2, "http://127.0.0.1:{d}/echo-headers", .{http_port}) catch "http://127.0.0.1:19837/echo-headers";
    const style_url = std.fmt.bufPrint(&url_buf3, "http://127.0.0.1:{d}/one-style.html", .{http_port}) catch "http://127.0.0.1:19837/one-style.html";

    let cbuf: [4096]u8 = undefined;

    // 1. Page.setRequestInterception should intercept & continue
    if (matchCase(case_filter, "should intercept")) {
        ic.reset(0);
        nm.setRequestInterception(true) catch {};
        page.goto(empty_url, GoToOptions{}) catch {};
        const body = page.content(&cbuf) catch "";
        const ok = (ic.count >= 1 && std.mem.indexOf(u8, body, "Empty") != null);
        checkCase(ok, "1. Page.setRequestInterception should intercept & continue", *passed, *failed);
    }

    // 2. Request.respond should mock response
    if (matchCase(case_filter, "Request.respond")) {
        ic.reset(1);
        page.goto(empty_url, GoToOptions{}) catch {};
        const body = page.content(&cbuf) catch "";
        const ok = (ic.count >= 1 && std.mem.indexOf(u8, body, "Mocked") != null);
        checkCase(ok, "2. Request.respond mocks HTML body", *passed, *failed);
    }

    // 3. Request.respond with status 422
    if (matchCase(case_filter, "422")) {
        ic.reset(2);
        let nav_ok = true;
        page.goto(empty_url, GoToOptions{}) catch {
            nav_ok = false;
        };
        const ok = (ic.count >= 1 && nav_ok);
        checkCase(ok, "3. Request.respond with status code 422", *passed, *failed);
    }

    // 4. Request.abort should abort main resource
    if (matchCase(case_filter, "abort")) {
        ic.reset(3);
        let nav_failed = false;
        page.goto(empty_url, GoToOptions{}) catch {
            nav_failed = true;
        };
        const ok = (ic.count >= 1 && nav_failed);
        checkCase(ok, "4. Request.abort fails navigation", *passed, *failed);
    }

    // 5. Request.continueWithOverrides amends headers
    if (matchCase(case_filter, "amend HTTP headers")) {
        ic.reset(4);
        page.goto(echo_url, GoToOptions{}) catch {};
        const body = page.content(&cbuf) catch "";
        const ok = (ic.count >= 1 && std.mem.indexOf(u8, body, "X-Intercepted") != null);
        checkCase(ok, "5. Request.continueWithOverrides amends HTTP headers", *passed, *failed);
    }

    // 6. Request.continueWithOverrides redirects URL
    if (matchCase(case_filter, "redirect")) {
        ic.reset(5);
        page.goto(empty_url, GoToOptions{}) catch {};
        const body = page.content(&cbuf) catch "";
        const ok = (ic.count >= 1 && std.mem.indexOf(u8, body, "Woof-Woof") != null);
        checkCase(ok, "6. Request.continueWithOverrides redirects URL", *passed, *failed);
    }

    // 7. Request.resourceType for document & stylesheet
    if (matchCase(case_filter, "resourceType")) {
        ic.reset(0);
        page.goto(style_url, GoToOptions{}) catch {};
        const ok = (ic.saw_doc && ic.saw_css);
        checkCase(ok, "7. Request.resourceType detects Document and Stylesheet", *passed, *failed);
    }

    // 8. Cooperative priority arbitration
    if (matchCase(case_filter, "priority")) {
        nm.clearInterceptors();
        * = nm.addInterceptor(lowPriorityInterceptor, 1, 0);
        * = nm.addInterceptor(highPriorityInterceptor, 10, 0);
        page.goto(empty_url, GoToOptions{}) catch {};
        const body = page.content(&cbuf) catch "";
        const ok = (std.mem.indexOf(u8, body, "PriorityWin") != null);
        nm.clearInterceptors();
        * = nm.addInterceptor(myInterceptor, 0, unsafe { @intFromPtr(&ic) });
        checkCase(ok, "8. Cooperative interception priority arbitration", *passed, *failed);
    }

    // 9. stop intercepting
    if (matchCase(case_filter, "stop intercepting")) {
        ic.reset(3);
        nm.setRequestInterception(false) catch {};
        page.goto(empty_url, GoToOptions{}) catch {};
        const body = page.content(&cbuf) catch "";
        const ok = (std.mem.indexOf(u8, body, "Empty") != null);
        checkCase(ok, "9. Page.setRequestInterception(false) stops intercepting", *passed, *failed);
    }

    // 10. HTTPRequest.continueRequest throws if interception not enabled
    if (matchCase(case_filter, "not enabled")) {
        let req = HTTPRequest.init(*page.session, "req-1", empty_url, "GET", ResourceType.Document, true, false);
        let threw = false;
        req.continueRequest("", "") catch {
            threw = true;
        };
        checkCase(threw, "10. Request.continue throws if interception not enabled", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}

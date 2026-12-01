import { chromium, Browser, Page, Route, Request, Response, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

const _keep_resp = @sizeOf(Response);

struct ReqCapture {
    calls: u32 = 0,
    saw_empty: bool = false,
    saw_post: bool = false,
    last_method: [16]u8 = undefined,
    last_method_len: usize = 0,
    saw_post_data: bool = false,
    saw_custom_header: bool = false,
    saw_resource_type_fetch: bool = false,
}

fn onCaptureRoute(ctx_ptr: usize, route: *Route) {
    const ctx: *ReqCapture! = unsafe { @ptrFromInt(ctx_ptr) };
    unsafe {
        ctx.calls += 1;
        if (std.mem.indexOf(u8, route.request.url, "/empty.html") != null) {
            ctx.saw_empty = true;
        }
        if (std.mem.indexOf(u8, route.request.url, "/post") != null) {
            ctx.saw_post = true;
            if (pd := route.request.postData()) {
                if (std.mem.indexOf(u8, pd, "foo") != null) {
                    ctx.saw_post_data = true;
                }
            }
            if (hv := route.request.headerValue("x-custom")) {
                if (std.mem.eql(u8, hv, "val123")) {
                    ctx.saw_custom_header = true;
                }
            }
            if (std.ascii.eqlIgnoreCase(route.request.resourceType(), "fetch") ||
                std.ascii.eqlIgnoreCase(route.request.resourceType(), "xhr"))
            {
                ctx.saw_resource_type_fetch = true;
            }
        }
        const mlen = @min(route.request.method.len, ctx.last_method.len);
        std.mem.copyForwards(u8, ctx.last_method[0..mlen], route.request.method[0..mlen]);
        ctx.last_method_len = mlen;
    }
    route.continue_("", "") catch {};
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_network_request] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_network_request] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_network_request] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let redir_buf: [128]u8 = undefined;
    const redir_url = std.fmt.bufPrint(&redir_buf, "http://127.0.0.1:{d}/redirect/1.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_network_request] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_network_request] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. route intercepts main navigation request url & method
    {
        let cap = ReqCapture{};
        const ctx_addr: usize = unsafe { @intFromPtr(&cap) };
        let ok = true;
        page.route("**/*", onCaptureRoute, ctx_addr) catch { ok = false; };
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const m = cap.last_method[0..cap.last_method_len];
        ok = ok && cap.calls >= 1 && cap.saw_empty && std.mem.eql(u8, m, "GET");
        page.unroute("**/*");
        checkCase(&passed, &failed, "1. route intercepts main navigation url & method", ok);
    }

    // 2. route intercepts fetch POST request url & method
    {
        let cap = ReqCapture{};
        const ctx_addr: usize = unsafe { @intFromPtr(&cap) };
        let ok = true;
        page.route("**/post", onCaptureRoute, ctx_addr) catch { ok = false; };
        * = page.evaluate("fetch('/post', { method: 'POST', headers: { 'X-Custom': 'val123' }, body: '{\"foo\":\"bar\"}' })") catch { ok = false; };
        const m = cap.last_method[0..cap.last_method_len];
        ok = ok && cap.calls >= 1 && cap.saw_post && std.mem.eql(u8, m, "POST");
        page.unroute("**/post");
        checkCase(&passed, &failed, "2. route intercepts fetch POST url & method", ok);
    }

    // 3. Request struct headers/postData/resourceType/isNavigationRequest
    {
        const req = Request{
            url: empty_url,
            method: "POST",
            resource_type: "fetch",
            post_data: "{\"foo\":\"bar\"}",
            headers_json: "{\"user-agent\":\"CapSurf/1.0\",\"x-test\":\"abc\"}",
            is_navigation_request: false,
        };
        const ua_ok = if (v := req.headerValue("user-agent")) std.mem.eql(u8, v, "CapSurf/1.0") else false;
        const xt_ok = if (v := req.headerValue("X-Test")) std.mem.eql(u8, v, "abc") else false;
        const pd_ok = if (pd := req.postData()) std.mem.eql(u8, pd, "{\"foo\":\"bar\"}") else false;
        const pj_ok = if (pj := req.postDataJSON()) std.mem.indexOf(u8, pj, "\"foo\"") != null else false;
        const ok = ua_ok && xt_ok && pd_ok && pj_ok &&
            std.mem.eql(u8, req.resourceType(), "fetch") &&
            !req.isNavigationRequest() &&
            std.mem.indexOf(u8, req.allHeaders(), "CapSurf") != null;
        checkCase(&passed, &failed, "3. Request struct headers/postData/resourceType", ok);
    }

    // 4. Request redirectedFrom / redirectedTo chain
    {
        let req1 = Request{ url: redir_url, method: "GET", is_navigation_request: true };
        let req2 = Request{ url: empty_url, method: "GET", is_navigation_request: true };
        req1.redirected_to = *req2;
        req2.redirected_from = *req1;
        const from_ok = if (rf := req2.redirectedFrom()) std.mem.eql(u8, rf.url, redir_url) else false;
        const to_ok = if (rt := req1.redirectedTo()) std.mem.eql(u8, rt.url, empty_url) else false;
        checkCase(&passed, &failed, "4. Request redirectedFrom/redirectedTo chain", from_ok && to_ok);
    }

    // 5. live route.request populates headers/postData/resourceType in Fetch.requestPaused
    {
        let cap = ReqCapture{};
        const ctx_addr: usize = unsafe { @intFromPtr(&cap) };
        page.route("**/post", onCaptureRoute, ctx_addr) catch {};
        * = page.evaluate("fetch('/post', { method: 'POST', headers: { 'X-Custom': 'val123' }, body: '{\"foo\":\"bar\"}' })") catch {};
        page.unroute("**/post");
        const ok = cap.saw_post_data && cap.saw_custom_header && cap.saw_resource_type_fetch;
        checkCase(&passed, &failed, "5. live Fetch.requestPaused populates headers/postData/resourceType", ok);
    }

    // 6. live page.waitForRequest after navigation (Network.requestWillBeSent wiring)
    {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let got_req = false;
        const _req = page.waitForRequest("**/empty.html", 500) catch Request{};
        got_req = std.mem.indexOf(u8, _req.url, "/empty.html") != null;
        checkCase(&passed, &failed, "6. live page.waitForRequest after navigation", got_req);
    }

    // 7. redirect navigation updates page.url() to final location
    {
        * = page.goto(redir_url, GotoOptions{}) catch {};
        const cur = page.url();
        const ok = std.mem.indexOf(u8, cur, "/empty.html") != null;
        checkCase(&passed, &failed, "7. redirect navigation resolves final url", ok);
    }

    std.debug.print("[page_network_request] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}

import { chromium, Browser, Page, LaunchOptions, GotoOptions, Route, FulfillOptions, RouteContinueOverrides } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn extractCdpValue(raw: []const u8): []const u8 {
    const key = "\"value\":";
    const idx = std.mem.indexOf(u8, raw, key) orelse return "";
    const rest = std.mem.trimStart(u8, raw[idx + key.len ..], " \t");
    if (rest.len == 0) return "";
    if (rest[0] == '"') {
        const end_q = std.mem.indexOfScalarPos(u8, rest, 1, '"') orelse return "";
        return rest[1..end_q];
    }
    let end: usize = 0;
    while (end < rest.len && rest[end] != ',' && rest[end] != '}' && rest[end] != ' ' && rest[end] != '\n') : (end += 1) {}
    return rest[0..end];
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_request_intercept] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_request_intercept] FAIL: {s}\n", .{name});
    }
}

struct InterceptCtx {
    fetch_ok: bool = false,
    fetch_status: i32 = 0,
    fetch_url_matches: bool = false,
    override_url: []const u8 = "",
    favicon_aborted: bool = false,
}

fn onInterceptFulfill(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *InterceptCtx = unsafe { @ptrFromInt(ctx) };
        if (resp := (r.fetch(RouteContinueOverrides{}) catch null)) {
            c.fetch_ok = resp.isOk();
            c.fetch_status = resp.status;
        } else {
        }
    }
    r.fulfill(FulfillOptions{
        status: 201,
        headers_json: "{\"foo\":\"bar\"}",
        content_type: "text/plain",
        body: "Yo, page!",
    }) catch {};
}

fn onInterceptEmptyBody(ctx: usize, r: *Route) {
    * = ctx;
    * = r.fetch(RouteContinueOverrides{}) catch null;
    r.fulfill(FulfillOptions{
        status: 201,
        headers_json: "{\"content-length\":\"0\"}",
        content_type: "text/plain",
        body: "",
    }) catch {};
}

fn onInterceptAccessResponse(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *InterceptCtx = unsafe { @ptrFromInt(ctx) };
        if (resp := (r.fetch(RouteContinueOverrides{}) catch null)) {
            c.fetch_ok = resp.isOk();
            c.fetch_status = resp.status;
            c.fetch_url_matches = std.mem.endsWith(u8, resp.url, "/title.html");
        } else {
        }
    }
    r.fulfill(FulfillOptions{
        status: 200,
        content_type: "text/html",
        body: "<html><title>Woof-Woof</title></html>",
    }) catch {};
}

fn onInterceptUrlOverride(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *InterceptCtx = unsafe { @ptrFromInt(ctx) };
        if (resp := (r.fetch(RouteContinueOverrides{ url: c.override_url }) catch null)) {
            c.fetch_ok = resp.isOk();
            c.fetch_status = resp.status;
            c.fetch_url_matches = std.mem.eql(u8, resp.url, c.override_url);
        } else {
        }
    }
    r.fulfill(FulfillOptions{ status: 200, content_type: "text/html", body: "overridden" }) catch {};
}

fn onInterceptPostOverride(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *InterceptCtx = unsafe { @ptrFromInt(ctx) };
        if (resp := (r.fetch(RouteContinueOverrides{ method: "POST", post_data: "override-post" }) catch null)) {
            c.fetch_ok = resp.isOk();
            c.fetch_status = resp.status;
        } else {
        }
    }
    r.fulfill(FulfillOptions{ status: 200, content_type: "text/plain", body: "ok" }) catch {};
}

fn onAbortFavicon(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *InterceptCtx = unsafe { @ptrFromInt(ctx) };
        c.favicon_aborted = true;
    }
    r.abort("failed") catch {};
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_request_intercept] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let title_buf: [128]u8 = undefined;
    const title_url = std.fmt.bufPrint(&title_buf, "http://127.0.0.1:{d}/title.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_request_intercept] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_request_intercept] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should fulfill intercepted response
    if (shouldRunCase(case_filter, "should fulfill intercepted response")) {
        let ctx = InterceptCtx{};
        page.route("**/*", onInterceptFulfill, unsafe { @intFromPtr(&ctx) }) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            const txt = page.evaluate("document.body ? document.body.textContent : ''") catch "";
            const hv = resp.headerValue("foo") ?? "";
            ok = ctx.fetch_ok && resp.status == 201 && std.mem.eql(u8, hv, "bar") && std.mem.indexOf(u8, txt, "Yo, page!") != null;
        } else {
        }
        page.unroute("**/*");
        checkCase(&passed, &failed, "should fulfill intercepted response", ok);
    }

    // 2. should fulfill response with empty body
    if (shouldRunCase(case_filter, "should fulfill response with empty body")) {
        page.route("**/*", onInterceptEmptyBody, 0) catch {};
        let ok = false;
        if (resp := (page.goto(title_url, GotoOptions{}) catch null)) {
            const txt = page.evaluate("document.body ? document.body.textContent : ''") catch "";
            ok = resp.status == 201 && extractCdpValue(txt).len == 0;
        } else {
        }
        page.unroute("**/*");
        checkCase(&passed, &failed, "should fulfill response with empty body", ok);
    }

    // 3. should give access to the intercepted response
    if (shouldRunCase(case_filter, "should give access to the intercepted response")) {
        let ctx = InterceptCtx{};
        page.route("**/title.html", onInterceptAccessResponse, unsafe { @intFromPtr(&ctx) }) catch {};
        let ok = false;
        if (resp := (page.goto(title_url, GotoOptions{}) catch null)) {
            * = resp;
            ok = ctx.fetch_ok && ctx.fetch_status == 200 && ctx.fetch_url_matches;
        } else {
        }
        page.unroute("**/title.html");
        checkCase(&passed, &failed, "should give access to the intercepted response", ok);
    }

    // 4. should intercept with url override
    if (shouldRunCase(case_filter, "should intercept with url override")) {
        let ctx = InterceptCtx{ override_url: title_url };
        page.route("**/empty.html", onInterceptUrlOverride, unsafe { @intFromPtr(&ctx) }) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            * = resp;
            ok = ctx.fetch_ok && ctx.fetch_url_matches;
        } else {
        }
        page.unroute("**/empty.html");
        checkCase(&passed, &failed, "should intercept with url override", ok);
    }

    // 5. should intercept with post data override
    if (shouldRunCase(case_filter, "should intercept with post data override")) {
        let ctx = InterceptCtx{};
        page.route("**/empty.html", onInterceptPostOverride, unsafe { @intFromPtr(&ctx) }) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            * = resp;
            ok = ctx.fetch_ok && ctx.fetch_status == 200;
        } else {
        }
        page.unroute("**/empty.html");
        checkCase(&passed, &failed, "should intercept with post data override", ok);
    }

    // 6. should abort favicon requests if interception is enabled
    if (shouldRunCase(case_filter, "should abort favicon requests if interception is enabled")) {
        let ctx = InterceptCtx{};
        * = page.goto(empty_url, GotoOptions{}) catch null;
        page.route("**/favicon.ico", onAbortFavicon, unsafe { @intFromPtr(&ctx) }) catch {};
        const res = page.evaluate("fetch('/favicon.ico').then(() => 'ok').catch(() => 'aborted')") catch "";
        page.unroute("**/favicon.ico");
        checkCase(&passed, &failed, "should abort favicon requests if interception is enabled", ctx.favicon_aborted && std.mem.indexOf(u8, res, "aborted") != null);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

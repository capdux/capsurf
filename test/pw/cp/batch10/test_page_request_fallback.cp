import { chromium, Browser, Page, LaunchOptions, GotoOptions, Route, FulfillOptions, RouteContinueOverrides } from "playwright";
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
        std.debug.print("[page_request_fallback] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_request_fallback] FAIL: {s}\n", .{name});
    }
}

struct FallbackCtx {
    order_buf: [16]u8 = undefined,
    order_len: usize = 0,
    lower_called: bool = false,
    override_url: []const u8 = "",
}

fn onFallbackSimple(ctx: usize, r: *Route) {
    * = ctx;
    r.fallback() catch {};
}

fn onFallbackPush1(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *FallbackCtx = unsafe { @ptrFromInt(ctx) };
        if (c.order_len < c.order_buf.len) {
            c.order_buf[c.order_len] = '1';
            c.order_len += 1;
        }
    }
    r.fallback() catch {};
}

fn onFallbackPush2(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *FallbackCtx = unsafe { @ptrFromInt(ctx) };
        if (c.order_len < c.order_buf.len) {
            c.order_buf[c.order_len] = '2';
            c.order_len += 1;
        }
    }
    r.fallback() catch {};
}

fn onFallbackPush3(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *FallbackCtx = unsafe { @ptrFromInt(ctx) };
        if (c.order_len < c.order_buf.len) {
            c.order_buf[c.order_len] = '3';
            c.order_len += 1;
        }
    }
    r.fallback() catch {};
}

fn onMarkLower(ctx: usize, r: *Route) {
    * = r;
    if (ctx != 0) {
        const c: *FallbackCtx = unsafe { @ptrFromInt(ctx) };
        c.lower_called = true;
    }
}

fn onFulfillBody(ctx: usize, r: *Route) {
    * = ctx;
    r.fulfill(FulfillOptions{ status: 200, content_type: "text/plain", body: "fulfilled" }) catch {};
}

fn onAbortRoute(ctx: usize, r: *Route) {
    * = ctx;
    r.abort("failed") catch {};
}

fn onContinuePost(ctx: usize, r: *Route) {
    * = ctx;
    r.continue_("", "POST") catch {};
}

fn onContinueOverrideUrl(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *FallbackCtx = unsafe { @ptrFromInt(ctx) };
        r.continue_(c.override_url, "") catch {};
        return;
    }
    r.continue_("", "") catch {};
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_request_fallback] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let gvar_buf: [128]u8 = undefined;
    const gvar_url = std.fmt.bufPrint(&gvar_buf, "http://127.0.0.1:{d}/global-var.html", .{http_port}) catch return SuiteResult{};
    let foo_buf: [128]u8 = undefined;
    const foo_url = std.fmt.bufPrint(&foo_buf, "http://127.0.0.1:{d}/foo", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_request_fallback] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_request_fallback] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        page.route("**/*", onFallbackSimple, 0) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            ok = resp.status == 200;
        } else {
        }
        page.unroute("**/*");
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should fall back
    if (shouldRunCase(case_filter, "should fall back")) {
        let ctx = FallbackCtx{};
        const cptr = unsafe { @intFromPtr(&ctx) };
        page.route("**/empty.html", onFallbackPush1, cptr) catch {};
        page.route("**/empty.html", onFallbackPush2, cptr) catch {};
        page.route("**/empty.html", onFallbackPush3, cptr) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch null;
        page.unroute("**/empty.html");
        checkCase(&passed, &failed, "should fall back", std.mem.eql(u8, ctx.order_buf[0..ctx.order_len], "321"));
    }

    // 3. should not chain fulfill
    if (shouldRunCase(case_filter, "should not chain fulfill")) {
        let ctx = FallbackCtx{};
        const cptr = unsafe { @intFromPtr(&ctx) };
        page.route("**/empty.html", onMarkLower, cptr) catch {};
        page.route("**/empty.html", onFulfillBody, 0) catch {};
        page.route("**/empty.html", onFallbackSimple, 0) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            const body_txt = page.evaluate("document.body ? document.body.textContent : ''") catch "";
            ok = resp.status == 200 && std.mem.indexOf(u8, body_txt, "fulfilled") != null && !ctx.lower_called;
        } else {
        }
        page.unroute("**/empty.html");
        checkCase(&passed, &failed, "should not chain fulfill", ok);
    }

    // 4. should not chain abort
    if (shouldRunCase(case_filter, "should not chain abort")) {
        let ctx = FallbackCtx{};
        const cptr = unsafe { @intFromPtr(&ctx) };
        page.route("**/empty.html", onMarkLower, cptr) catch {};
        page.route("**/empty.html", onAbortRoute, 0) catch {};
        page.route("**/empty.html", onFallbackSimple, 0) catch {};
        let aborted = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            * = resp;
        } else {
            aborted = true;
        }
        page.unroute("**/empty.html");
        checkCase(&passed, &failed, "should not chain abort", aborted && !ctx.lower_called);
    }

    // 5. should amend method
    if (shouldRunCase(case_filter, "should amend method")) {
        * = page.goto(empty_url, GotoOptions{}) catch null;
        srv.resetLast();
        page.route("**/sleep.zzz", onContinuePost, 0) catch {};
        page.route("**/*", onFallbackSimple, 0) catch {};
        * = page.evaluate("fetch('/sleep.zzz').then(r => r.text())") catch "";
        let mbuf: [32]u8 = undefined;
        const m = srv.copyLastMethod(&mbuf);
        page.unroute("**/*");
        page.unroute("**/sleep.zzz");
        checkCase(&passed, &failed, "should amend method", std.mem.eql(u8, m, "POST"));
    }

    // 6. should override request url
    if (shouldRunCase(case_filter, "should override request url")) {
        let ctx = FallbackCtx{ override_url: gvar_url };
        page.route("**/foo", onContinueOverrideUrl, unsafe { @intFromPtr(&ctx) }) catch {};
        page.route("**/*", onFallbackSimple, 0) catch {};
        let ok = false;
        if (resp := (page.goto(foo_url, GotoOptions{}) catch null)) {
            const gv = page.evaluate("window.globalVar") catch "";
            ok = std.mem.eql(u8, resp.url, gvar_url) && std.mem.indexOf(u8, gv, "123") != null;
        } else {
        }
        page.unroute("**/*");
        page.unroute("**/foo");
        checkCase(&passed, &failed, "should override request url", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

import { chromium, Browser, Page, LaunchOptions, GotoOptions, Route, RouteContinueOverrides } from "playwright";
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
        std.debug.print("[page_request_continue] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_request_continue] FAIL: {s}\n", .{name});
    }
}

struct ContinueCtx {
    called: u32 = 0,
    override_url: []const u8 = "",
    override_method: []const u8 = "",
    override_headers: []const u8 = "",
    override_post: []const u8 = "",
    saw_error: bool = false,
    saw_preload: bool = false,
}

fn onContinueBasic(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *ContinueCtx = unsafe { @ptrFromInt(ctx) };
        c.called += 1;
    }
    r.continue_("", "") catch {};
}

fn onContinueOverrides(ctx: usize, r: *Route) {
    if (ctx == 0) {
        r.continue_("", "") catch {};
        return;
    }
    const c: *ContinueCtx = unsafe { @ptrFromInt(ctx) };
    c.called += 1;
    r.continueWithOverrides(RouteContinueOverrides{
        url: c.override_url,
        method: c.override_method,
        headers_json: c.override_headers,
        post_data: c.override_post,
    }) catch {
        c.saw_error = true;
    };
}

fn onContinuePreload(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const c: *ContinueCtx = unsafe { @ptrFromInt(ctx) };
        c.called += 1;
        if (std.mem.indexOf(u8, r.request.url, "one-style.css") != null) {
            c.saw_preload = true;
        }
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
        std.debug.print("[page_request_continue] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let gvar_buf: [128]u8 = undefined;
    const gvar_url = std.fmt.bufPrint(&gvar_buf, "http://127.0.0.1:{d}/global-var.html", .{http_port}) catch return SuiteResult{};
    let foo_buf: [128]u8 = undefined;
    const foo_url = std.fmt.bufPrint(&foo_buf, "http://127.0.0.1:{d}/foo", .{http_port}) catch return SuiteResult{};
    let style_page_buf: [128]u8 = undefined;
    const style_page_url = std.fmt.bufPrint(&style_page_buf, "http://127.0.0.1:{d}/one-style.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_request_continue] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_request_continue] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        let ctx = ContinueCtx{};
        page.route("**/*", onContinueBasic, unsafe { @intFromPtr(&ctx) }) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            ok = resp.status == 200 && ctx.called > 0;
        } else {
        }
        page.unroute("**/*");
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should amend HTTP headers
    if (shouldRunCase(case_filter, "should amend HTTP headers")) {
        let ctx = ContinueCtx{ override_headers: "{\"FOO\":\"bar\"}" };
        * = page.goto(empty_url, GotoOptions{}) catch null;
        srv.resetLast();
        page.route("**/sleep.zzz", onContinueOverrides, unsafe { @intFromPtr(&ctx) }) catch {};
        * = page.evaluate("fetch('/sleep.zzz').then(r => r.text())") catch "";
        let hbuf: [64]u8 = undefined;
        let ok = false;
        if (hv := srv.copyLastHeader("foo", &hbuf)) {
            ok = std.mem.eql(u8, hv, "bar");
        }
        page.unroute("**/sleep.zzz");
        checkCase(&passed, &failed, "should amend HTTP headers", ok);
    }

    // 3. should amend method
    if (shouldRunCase(case_filter, "should amend method")) {
        let ctx = ContinueCtx{ override_method: "POST" };
        * = page.goto(empty_url, GotoOptions{}) catch null;
        srv.resetLast();
        page.route("**/sleep.zzz", onContinueOverrides, unsafe { @intFromPtr(&ctx) }) catch {};
        * = page.evaluate("fetch('/sleep.zzz').then(r => r.text())") catch "";
        let mbuf: [32]u8 = undefined;
        const m = srv.copyLastMethod(&mbuf);
        page.unroute("**/sleep.zzz");
        checkCase(&passed, &failed, "should amend method", std.mem.eql(u8, m, "POST"));
    }

    // 4. should override request url
    if (shouldRunCase(case_filter, "should override request url")) {
        let ctx = ContinueCtx{ override_url: gvar_url };
        page.route("**/foo", onContinueOverrides, unsafe { @intFromPtr(&ctx) }) catch {};
        let ok = false;
        if (resp := (page.goto(foo_url, GotoOptions{}) catch null)) {
            const gv = page.evaluate("window.globalVar") catch "";
            ok = std.mem.eql(u8, resp.url, gvar_url) && std.mem.indexOf(u8, gv, "123") != null;
        } else {
        }
        page.unroute("**/foo");
        checkCase(&passed, &failed, "should override request url", ok);
    }

    // 5. should not allow changing protocol when overriding url
    if (shouldRunCase(case_filter, "should not allow changing protocol when overriding url")) {
        let ctx = ContinueCtx{ override_url: "file:///tmp/foo" };
        page.route("**/*", onContinueOverrides, unsafe { @intFromPtr(&ctx) }) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch null;
        page.unroute("**/*");
        checkCase(&passed, &failed, "should not allow changing protocol when overriding url", ctx.saw_error);
    }

    // 6. should amend method and post data
    if (shouldRunCase(case_filter, "should amend method and post data")) {
        let ctx = ContinueCtx{ override_method: "POST", override_post: "my-post-data" };
        * = page.goto(empty_url, GotoOptions{}) catch null;
        srv.resetLast();
        page.route("**/sleep.zzz", onContinueOverrides, unsafe { @intFromPtr(&ctx) }) catch {};
        * = page.evaluate("fetch('/sleep.zzz').then(r => r.text())") catch "";
        let mbuf: [32]u8 = undefined;
        let bbuf: [128]u8 = undefined;
        const m = srv.copyLastMethod(&mbuf);
        const b = srv.copyLastBody(&bbuf);
        page.unroute("**/sleep.zzz");
        checkCase(&passed, &failed, "should amend method and post data", std.mem.eql(u8, m, "POST") && std.mem.eql(u8, b, "my-post-data"));
    }

    // 7. should continue preload link requests
    if (shouldRunCase(case_filter, "should continue preload link requests")) {
        let ctx = ContinueCtx{};
        page.route("**/*", onContinuePreload, unsafe { @intFromPtr(&ctx) }) catch {};
        let ok = false;
        if (resp := (page.goto(style_page_url, GotoOptions{}) catch null)) {
            ok = resp.status == 200 && ctx.saw_preload;
        } else {
        }
        page.unroute("**/*");
        checkCase(&passed, &failed, "should continue preload link requests", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

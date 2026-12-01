import { chromium, Browser, Page, Route, Response, LaunchOptions, GotoOptions, FulfillOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

const _keep_response_type = @sizeOf(Response);

struct RouteCtx {
    calls: u32 = 0,
    matched_empty: bool = false,
}

fn onContinueRoute(ctx_ptr: usize, route: *Route) {
    const ctx: *RouteCtx! = unsafe { @ptrFromInt(ctx_ptr) };
    unsafe {
        ctx.calls += 1;
        if (std.mem.indexOf(u8, route.request.url, "empty.html") != null) {
            ctx.matched_empty = true;
        }
    }
    route.continue_("", "") catch {};
}

fn onFulfillRoute(ctx_ptr: usize, route: *Route) {
    const ctx: *RouteCtx! = unsafe { @ptrFromInt(ctx_ptr) };
    unsafe {
        ctx.calls += 1;
    }
    route.fulfill(FulfillOptions{
        status: 200,
        content_type: "text/html",
        body: "<h1>Fulfilled-By-Route</h1>",
        headers_json: "{}",
    }) catch {};
}

fn onAbortRoute(ctx_ptr: usize, route: *Route) {
    const ctx: *RouteCtx! = unsafe { @ptrFromInt(ctx_ptr) };
    unsafe {
        ctx.calls += 1;
    }
    route.abort("failed") catch {};
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_route] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_route] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_route] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_route] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_route] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should intercept and continue @smoke
    {
        let ok = true;
        let rctx = RouteCtx{};
        const ctx_addr = unsafe { @intFromPtr(&rctx) };
        page.route("**/empty.html", onContinueRoute, ctx_addr) catch { ok = false; };
        const resp = page.goto(empty_url, GotoOptions{}) catch {
            ok = false;
            return false;
        };
        if (!resp.ok || rctx.calls == 0 || !rctx.matched_empty) ok = false;
        page.unroute("**/empty.html");
        checkCase(&passed, &failed, "1. should intercept and continue @smoke", ok);
    }

    // 2. should fulfill with custom body
    {
        let ok = true;
        let rctx = RouteCtx{};
        const ctx_addr = unsafe { @intFromPtr(&rctx) };
        page.route("**/empty.html", onFulfillRoute, ctx_addr) catch { ok = false; };
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const body = page.evaluate("document.body ? document.body.innerText : ''") catch "";
        if (rctx.calls == 0 || std.mem.indexOf(u8, body, "Fulfilled-By-Route") == null) ok = false;
        page.unroute("**/empty.html");
        checkCase(&passed, &failed, "2. should fulfill with custom body", ok);
    }

    // 3. should abort request
    {
        let ok = true;
        let rctx = RouteCtx{};
        const ctx_addr = unsafe { @intFromPtr(&rctx) };
        page.route("**/empty.html", onAbortRoute, ctx_addr) catch { ok = false; };
        let aborted = false;
        * = page.goto(empty_url, GotoOptions{}) catch { aborted = true; };
        if (rctx.calls == 0 || !aborted) ok = false;
        page.unroute("**/empty.html");
        checkCase(&passed, &failed, "3. should abort request", ok);
    }

    // 4. should unroute
    {
        let ok = true;
        let rctx = RouteCtx{};
        const ctx_addr = unsafe { @intFromPtr(&rctx) };
        page.route("**/empty.html", onContinueRoute, ctx_addr) catch { ok = false; };
        page.unroute("**/empty.html");
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        if (rctx.calls != 0) ok = false;
        checkCase(&passed, &failed, "4. should unroute", ok);
    }

    // 5. should match glob pattern **/*
    {
        let ok = true;
        let rctx = RouteCtx{};
        const ctx_addr = unsafe { @intFromPtr(&rctx) };
        page.route("**/*", onContinueRoute, ctx_addr) catch { ok = false; };
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        if (rctx.calls == 0) ok = false;
        page.unroute("**/*");
        checkCase(&passed, &failed, "5. should match glob pattern **/*", ok);
    }

    std.debug.print("[page_route] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}

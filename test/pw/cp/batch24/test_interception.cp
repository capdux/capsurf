import { chromium, Browser, Page, LaunchOptions, GotoOptions, Route, FulfillOptions, UrlMatcher, expect } from "playwright";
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
        std.debug.print("[interception] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[interception] FAIL: {s}\n", .{name});
    }
}

struct NavRouteCtx {
    rrredirect_nav: bool = false,
    frame_nav: bool = false,
    script_nav: bool = true,
    style_nav: bool = true,
    saw_rrredirect: bool = false,
    saw_frame: bool = false,
    saw_script: bool = false,
    saw_style: bool = false,
}

fn onNavRoute(ctx_ptr: usize, route: *Route) {
    const ctx: *NavRouteCtx = unsafe { @ptrFromInt(ctx_ptr) };
    const u = route.request.url;
    if (std.mem.endsWith(u8, u, "/rrredirect")) {
        ctx.saw_rrredirect = true;
        ctx.rrredirect_nav = route.request.isNavigationRequest();
    } else if (std.mem.endsWith(u8, u, "/frame.html")) {
        ctx.saw_frame = true;
        ctx.frame_nav = route.request.isNavigationRequest();
    } else if (std.mem.endsWith(u8, u, "/script.js")) {
        ctx.saw_script = true;
        ctx.script_nav = route.request.isNavigationRequest();
    } else if (std.mem.endsWith(u8, u, "/style.css")) {
        ctx.saw_style = true;
        ctx.style_nav = route.request.isNavigationRequest();
    }
    route.continue_("", "") catch {};
}

fn onFulfillIntercepted(ctx_ptr: usize, route: *Route) {
    * = ctx_ptr;
    route.fulfill(FulfillOptions{
        status: 200,
        content_type: "text/plain",
        body: "intercepted",
    }) catch {};
}

struct CountCtx {
    count: u32 = 0,
}

fn onFulfillInterceptedCount(ctx_ptr: usize, route: *Route) {
    const ctx: *CountCtx = unsafe { @ptrFromInt(ctx_ptr) };
    ctx.count += 1;
    route.fulfill(FulfillOptions{
        status: 200,
        content_type: "text/plain",
        body: "intercepted",
    }) catch {};
}

fn onFulfillWorkerJs(ctx_ptr: usize, route: *Route) {
    * = ctx_ptr;
    route.fulfill(FulfillOptions{
        status: 200,
        content_type: "application/javascript",
        body: "console.log(\"intercepted\");",
    }) catch {};
}

struct ReqInspectCtx {
    intercepted: bool = false,
    url_ok: bool = false,
    method_ok: bool = false,
    post_data_ok: bool = false,
    is_nav_ok: bool = false,
    res_type_ok: bool = false,
}

fn onInspectRoute(ctx_ptr: usize, route: *Route) {
    const ctx: *ReqInspectCtx = unsafe { @ptrFromInt(ctx_ptr) };
    ctx.intercepted = true;
    ctx.url_ok = std.mem.indexOf(u8, route.request.url, "empty.html") != null;
    ctx.method_ok = std.mem.eql(u8, route.request.method, "GET");
    ctx.post_data_ok = route.request.postData() == null;
    ctx.is_nav_ok = route.request.isNavigationRequest();
    ctx.res_type_ok = std.mem.eql(u8, route.request.resourceType(), "document");
    route.continue_("", "") catch {};
}

fn onContinueAll(ctx_ptr: usize, route: *Route) {
    * = ctx_ptr;
    route.continue_("", "") catch {};
}

fn onFulfillSuccessCount(ctx_ptr: usize, route: *Route) {
    const ctx: *CountCtx = unsafe { @ptrFromInt(ctx_ptr) };
    ctx.count += 1;
    route.fulfill(FulfillOptions{
        status: 200,
        content_type: "text/html",
        body: "success",
    }) catch {};
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19875);
    if (!srv.start()) {
        std.debug.print("[interception] failed to start MiniHttpServer on 19875\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[interception] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    // 1. should work with navigation
    if (shouldRunCase(case_filter, "should work with navigation")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should work with navigation", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        let ctx = NavRouteCtx{};
        page.route("**/*", onNavRoute, unsafe { @intFromPtr(&ctx) }) catch {};
        * = page.goto("http://127.0.0.1:19875/rrredirect", GotoOptions{}) catch {};
        const ok = ctx.saw_rrredirect && ctx.rrredirect_nav &&
            ctx.saw_frame && ctx.frame_nav &&
            (!ctx.saw_script || !ctx.script_nav) &&
            (!ctx.saw_style || !ctx.style_nav);
        checkCase(&passed, &failed, "should work with navigation", ok);
    }

    // 2. should intercept after a service worker (GAP: ServiceWorker not supported)
    if (shouldRunCase(case_filter, "should intercept after a service worker")) {
        std.debug.print("[interception] GAP: ServiceWorker registration/fetchdummy not supported\n", .{});
        checkCase(&passed, &failed, "should intercept after a service worker", false);
    }

    // 3. should work with glob
    if (shouldRunCase(case_filter, "should work with glob")) {
        const basic_ok = UrlMatcher.matches("**/*.js", "https://localhost:8080/foo.js") &&
            !UrlMatcher.matches("**/*.css", "https://localhost:8080/foo.js") &&
            UrlMatcher.matches("http://localhost:8080/simple/path.js", "http://localhost:8080/simple/path.js") &&
            UrlMatcher.matches("foo*", "foo.js");
        const brace_ok = UrlMatcher.matches("**/{a,b}.js", "https://localhost:8080/a.js") &&
            UrlMatcher.matches("**/{a,b}.js", "https://localhost:8080/b.js") &&
            !UrlMatcher.matches("**/{a,b}.js", "https://localhost:8080/c.js") &&
            UrlMatcher.urlMatches("https://localhost:8080/dir/", "https://localhost:8080/dir/a.js", "a.js");
        checkCase(&passed, &failed, "should work with glob", basic_ok && brace_ok);
    }

    // 4. should throw on unbalanced glob braces
    if (shouldRunCase(case_filter, "should throw on unbalanced glob braces")) {
        const invalid_ok = !UrlMatcher.validatePattern("http://*/foo{") &&
            !UrlMatcher.validatePattern("http://*/foo}") &&
            UrlMatcher.validatePattern("http://*/{a,b}");
        checkCase(&passed, &failed, "should throw on unbalanced glob braces", invalid_ok);
    }

    // 5. should throw on page.route with invalid glob
    if (shouldRunCase(case_filter, "should throw on page.route with invalid glob")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should throw on page.route with invalid glob", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        let threw = false;
        page.route("http://*/foo{", onContinueAll, 0) catch {
            threw = true;
        };
        if (!threw) {
            std.debug.print("[interception] GAP: page.route does not validate unbalanced '{{' in glob\n", .{});
        }
        checkCase(&passed, &failed, "should throw on page.route with invalid glob", threw);
    }

    // 6. should intercept by glob
    if (shouldRunCase(case_filter, "should intercept by glob")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should intercept by glob", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        * = page.goto("http://127.0.0.1:19875/empty.html", GotoOptions{}) catch {};
        page.route("http://127.0.0.1**?*oo", onFulfillIntercepted, 0) catch {};
        const res = page.evaluate("fetch('http://127.0.0.1:19875/?foo').then(r => r.text())") catch "";
        checkCase(&passed, &failed, "should intercept by glob", std.mem.indexOf(u8, res, "intercepted") != null);
    }

    // 7. should intercept network activity from worker
    if (shouldRunCase(case_filter, "should intercept network activity from worker")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should intercept network activity from worker", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        * = page.goto("http://127.0.0.1:19875/empty.html", GotoOptions{}) catch {};
        page.route("http://127.0.0.1:19875/data_for_worker", onFulfillIntercepted, 0) catch {};
        * = page.evaluate("new Worker(URL.createObjectURL(new Blob([`fetch('http://127.0.0.1:19875/data_for_worker').then(r => r.text()).then(console.log);`], { type: 'application/javascript' })))") catch "";
        const msg = page.waitForEvent("console", 2000) catch "";
        checkCase(&passed, &failed, "should intercept network activity from worker", std.mem.indexOf(u8, msg, "intercepted") != null);
    }

    // 8. should intercept worker requests when enabled after worker creation
    if (shouldRunCase(case_filter, "should intercept worker requests when enabled after worker creation")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should intercept worker requests when enabled after worker creation", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        * = page.goto("http://127.0.0.1:19875/empty.html", GotoOptions{}) catch {};
        * = page.evaluate("window.w = new Worker(URL.createObjectURL(new Blob([`onmessage = () => fetch('http://127.0.0.1:19875/data_for_worker').then(r => r.text()).then(console.log);`], { type: 'application/javascript' })))") catch "";
        * = page.waitForEvent("worker", 1500) catch "";
        page.route("http://127.0.0.1:19875/data_for_worker", onFulfillIntercepted, 0) catch {};
        * = page.evaluate("window.w.postMessage('')") catch "";
        const msg = page.waitForEvent("console", 2000) catch "";
        checkCase(&passed, &failed, "should intercept worker requests when enabled after worker creation", std.mem.indexOf(u8, msg, "intercepted") != null);
    }

    // 9. should intercept network activity from worker 2
    if (shouldRunCase(case_filter, "should intercept network activity from worker 2")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should intercept network activity from worker 2", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        page.route("http://127.0.0.1:19875/worker/worker.js", onFulfillWorkerJs, 0) catch {};
        * = page.goto("http://127.0.0.1:19875/worker/worker.html", GotoOptions{}) catch {};
        const msg = page.waitForEvent("console", 2000) catch "";
        checkCase(&passed, &failed, "should intercept network activity from worker 2", std.mem.indexOf(u8, msg, "intercepted") != null);
    }

    // 10. should work with regular expression passed from a different context
    if (shouldRunCase(case_filter, "should work with regular expression")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should work with regular expression", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        let ctx = ReqInspectCtx{};
        page.route("*empty.html*", onInspectRoute, unsafe { @intFromPtr(&ctx) }) catch {};
        const resp = page.goto("http://127.0.0.1:19875/empty.html", GotoOptions{}) catch null;
        let resp_ok = false;
        if (r := resp) resp_ok = r.isOk();
        const ok = resp_ok && ctx.intercepted && ctx.url_ok && ctx.method_ok && ctx.post_data_ok && ctx.is_nav_ok && ctx.res_type_ok;
        checkCase(&passed, &failed, "should work with regular expression", ok);
    }

    // 11. should intercept every request matching a global regexp
    if (shouldRunCase(case_filter, "should intercept every request matching a global regexp")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should intercept every request matching a global regexp", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        * = page.goto("http://127.0.0.1:19875/empty.html", GotoOptions{}) catch {};
        let ctx = CountCtx{};
        page.route("**/intercept-me", onFulfillInterceptedCount, unsafe { @intFromPtr(&ctx) }) catch {};
        let all_ok = true;
        let i: u32 = 0;
        while (i < 3) : (i += 1) {
            const res = page.evaluate("fetch('http://127.0.0.1:19875/intercept-me', { cache: 'no-store' }).then(r => r.text())") catch "";
            if (std.mem.indexOf(u8, res, "intercepted") == null) all_ok = false;
        }
        checkCase(&passed, &failed, "should intercept every request matching a global regexp", all_ok && ctx.count == 3);
    }

    // 12. should not break remote worker importScripts
    if (shouldRunCase(case_filter, "should not break remote worker importScripts")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should not break remote worker importScripts", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        page.route("**", onContinueAll, 0) catch {};
        * = page.goto("http://127.0.0.1:19875/worker/worker-http-import.html", GotoOptions{}) catch {};
        let ok = true;
        expect(page.locator("#status")).withTimeout(2000).toHaveText("finished") catch {
            ok = false;
        };
        checkCase(&passed, &failed, "should not break remote worker importScripts", ok);
    }

    // 13. should disable memory cache when intercepting
    if (shouldRunCase(case_filter, "should disable memory cache when intercepting")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should disable memory cache when intercepting", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        let ctx = CountCtx{};
        page.route("**/page.html", onFulfillSuccessCount, unsafe { @intFromPtr(&ctx) }) catch {};
        * = page.goto("http://127.0.0.1:19875/page.html", GotoOptions{}) catch {};
        const body1 = page.locator("body").textContent(alloc) catch "";
        * = page.goto("http://127.0.0.1:19875/empty.html", GotoOptions{}) catch {};
        const c1 = ctx.count;
        * = page.goBack() catch {};
        const c2 = ctx.count;
        const ok = std.mem.indexOf(u8, body1, "success") != null && c1 == 1 && c2 == 2;
        checkCase(&passed, &failed, "should disable memory cache when intercepting", ok);
    }

    // 14. should intercept blob url requests
    if (shouldRunCase(case_filter, "should intercept blob url requests")) {
        const page: *Page = browser.newPage() catch {
            checkCase(&passed, &failed, "should intercept blob url requests", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer page.close();
        * = page.goto("http://127.0.0.1:19875/empty.html", GotoOptions{}) catch {};
        page.route("**/*", onFulfillIntercepted, 0) catch {};
        const res = page.evaluate("(async () => { const u = URL.createObjectURL(new Blob(['failed to intercept'], { type: 'text/plain' })); return await fetch(u).then(r => r.text()); })()") catch "";
        checkCase(&passed, &failed, "should intercept blob url requests", std.mem.indexOf(u8, res, "intercepted") != null);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

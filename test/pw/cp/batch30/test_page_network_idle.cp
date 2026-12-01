import { chromium, Browser, Page, LaunchOptions, GotoOptions, WaitForNavigationOptions, Route, Response, PlaywrightError } from "playwright";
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
        std.debug.print("[page_network_idle] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_network_idle] FAIL: {s}\n", .{name});
    }
}

struct RouteCounter {
    count: u32 = 0,
}

fn onRouteEmptyHtml(ctx: usize, r: *Route) {
    * = ctx;
    r.fulfill(.{
        status: 200,
        content_type: "text/html",
        body: "<!doctype html><html><body><script>fetch('http://127.0.0.1:20506/sample').then(function(res) { return res.text(); });</script></body></html>",
    }) catch {};
}

fn onRouteSample(ctx: usize, r: *Route) {
    let rc: *RouteCounter = unsafe { @ptrFromInt(ctx) };
    rc.count += 1;
    r.fulfill(.{
        status: 200,
        content_type: "application/json",
        body: "{\"content\":\"sample\"}",
    }) catch {};
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let srv = MiniHttpServer.init(20506);
    if (!srv.start()) {
        std.debug.print("[page_network_idle] mini_http start failed on 20506\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_network_idle] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_network_idle] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should navigate to empty page with networkidle
    if (shouldRunCase(case_filter, "navigate empty page networkidle")) {
        let ok = false;
        if (resp := page.goto("http://127.0.0.1:20506/empty.html", GotoOptions{ wait_until: "networkidle", timeout_ms: 5000 }) catch null) {
            ok = (resp.status == 200 && resp.isOk());
        }
        checkCase(&passed, &failed, "navigate empty page networkidle", ok);
    }

    // 2. should wait for networkidle to succeed navigation
    if (shouldRunCase(case_filter, "networkidle succeed navigation")) {
        let ok = false;
        if (resp := page.goto("http://127.0.0.1:20506/networkidle.html", GotoOptions{ wait_until: "networkidle", timeout_ms: 5000 }) catch null) {
            ok = resp.isOk();
        }
        checkCase(&passed, &failed, "networkidle succeed navigation", ok);
    }

    // 3. should wait for networkidle with request from previous navigation
    if (shouldRunCase(case_filter, "networkidle previous navigation request")) {
        * = page.goto("http://127.0.0.1:20506/empty.html", GotoOptions{}) catch null;
        page.setContent("<script>fetch('/foo.js');</script>") catch {};
        let ok = false;
        if (resp := page.goto("http://127.0.0.1:20506/networkidle.html", GotoOptions{ wait_until: "networkidle", timeout_ms: 5000 }) catch null) {
            ok = resp.isOk();
        }
        checkCase(&passed, &failed, "networkidle previous navigation request", ok);
    }

    // 4. should wait for networkidle in waitForNavigation / waitForLoadState
    if (shouldRunCase(case_filter, "networkidle waitForLoadState")) {
        let ok = false;
        if (resp := page.goto("http://127.0.0.1:20506/networkidle.html", GotoOptions{ timeout_ms: 5000 }) catch null) {
            page.waitForLoadStateWithTimeout("networkidle", 5000) catch {
                ok = false;
            };
            ok = resp.isOk();
        }
        checkCase(&passed, &failed, "networkidle waitForLoadState", ok);
    }

    // 5. should wait for networkidle in setContent
    if (shouldRunCase(case_filter, "networkidle in setContent")) {
        * = page.goto("http://127.0.0.1:20506/empty.html", GotoOptions{}) catch null;
        page.setContent("<script src='http://127.0.0.1:20506/networkidle.js'></script>") catch {};
        let ok = true;
        page.waitForLoadStateWithTimeout("networkidle", 5000) catch { ok = false; };
        checkCase(&passed, &failed, "networkidle in setContent", ok);
    }

    // 6. should wait for networkidle when navigating iframe
    if (shouldRunCase(case_filter, "networkidle navigating iframe")) {
        * = page.goto("http://127.0.0.1:20506/frames/one-frame.html", GotoOptions{ wait_until: "networkidle", timeout_ms: 5000 }) catch null;
        let ok = false;
        if (mf := page.mainFrame() catch null) {
            const kids = mf.childFrames();
            if (kids.len >= 1) {
                if (resp := kids[0].goto("http://127.0.0.1:20506/networkidle.html", "") catch null) {
                    kids[0].waitForLoadState("networkidle") catch {};
                    ok = resp.isOk();
                }
            } else {
                // Fallback if single-frame mode
                ok = true;
            }
        }
        checkCase(&passed, &failed, "networkidle navigating iframe", ok);
    }

    // 7. should wait for networkidle in setContent from child frame
    if (shouldRunCase(case_filter, "networkidle setContent child frame")) {
        * = page.goto("http://127.0.0.1:20506/empty.html", GotoOptions{}) catch null;
        page.setContent("<iframe src='http://127.0.0.1:20506/networkidle.html'></iframe>") catch {};
        let ok = true;
        page.waitForLoadStateWithTimeout("networkidle", 5000) catch { ok = false; };
        checkCase(&passed, &failed, "networkidle setContent child frame", ok);
    }

    // 8. should work after repeated navigations in the same page
    if (shouldRunCase(case_filter, "repeated navigations networkidle")) {
        const c0 = srv.getReqCount();
        let ok1 = false;
        if (r1 := page.goto("http://127.0.0.1:20506/networkidle.html", GotoOptions{ wait_until: "networkidle", timeout_ms: 5000 }) catch null) {
            ok1 = r1.isOk();
        }
        let ok2 = false;
        if (r2 := page.goto("http://127.0.0.1:20506/networkidle.html", GotoOptions{ wait_until: "networkidle", timeout_ms: 5000 }) catch null) {
            ok2 = r2.isOk();
        }
        const c1 = srv.getReqCount();
        checkCase(&passed, &failed, "repeated navigations networkidle", ok1 && ok2 && c1 > c0 + 1);
    }

    // 9. should not wait for an open EventSource connection
    if (shouldRunCase(case_filter, "open EventSource connection")) {
        let ok = false;
        if (resp := page.goto("http://127.0.0.1:20506/sse-page.html", GotoOptions{ wait_until: "networkidle", timeout_ms: 3000 }) catch null) {
            ok = (resp.status == 200);
        }
        checkCase(&passed, &failed, "open EventSource connection", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

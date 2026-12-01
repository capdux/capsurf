import { chromium, Browser, Page, LaunchOptions, GotoOptions, Response } from "playwright";

const _keep_response_type = @sizeOf(Response);
import { MiniHttpServer } from "../batch2/mini_http";

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_history] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_history] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let srv = MiniHttpServer.init(19545);
    if (!srv.start()) {
        std.debug.print("[page_history] http server start failed\n", .{});
        return false;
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
        std.debug.print("[page_history] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_history] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. goBack returns null on initial page
    {
        let ok = true;
        const r = page.goBack() catch null;
        if (r != null) ok = false;
        checkCase(&passed, &failed, "1. goBack returns null on initial page", ok);
    }

    // 2. goBack and goForward with goto
    {
        let ok = true;
        * = page.goto("http://127.0.0.1:19545/empty.html", GotoOptions{}) catch { ok = false; };
        * = page.goto("http://127.0.0.1:19545/grid.html", GotoOptions{}) catch { ok = false; };
        if (ok) {
            const back_res = page.goBack() catch null;
            if (resp := back_res) {
                if (!resp.ok || std.mem.indexOf(u8, resp.url, "/empty.html") == null) ok = false;
            } else {
                ok = false;
            }
        }
        if (ok) {
            const fwd_res = page.goForward() catch null;
            if (resp := fwd_res) {
                if (!resp.ok || std.mem.indexOf(u8, resp.url, "/grid.html") == null) ok = false;
            } else {
                ok = false;
            }
        }
        if (ok) {
            const fwd2 = page.goForward() catch null;
            if (fwd2 != null) ok = false;
        }
        checkCase(&passed, &failed, "2. goBack and goForward with goto", ok);
    }

    // 3. goBack and goForward with HistoryAPI pushState
    {
        let ok = true;
        * = page.goto("http://127.0.0.1:19545/empty.html", GotoOptions{}) catch { ok = false; };
        * = page.evaluate("history.pushState({}, '', '/first.html'); history.pushState({}, '', '/second.html');") catch { ok = false; };
        if (ok) ok = evalContains(page, "location.pathname", "\"value\":\"/second.html\"");
        if (ok) {
            const b1 = page.goBack() catch null;
            if (b1 == null) ok = false;
            if (ok) ok = evalContains(page, "location.pathname", "\"value\":\"/first.html\"");
        }
        if (ok) {
            const b2 = page.goBack() catch null;
            if (b2 == null) ok = false;
            if (ok) ok = evalContains(page, "location.pathname", "\"value\":\"/empty.html\"");
        }
        if (ok) {
            const f1 = page.goForward() catch null;
            if (f1 == null) ok = false;
            if (ok) ok = evalContains(page, "location.pathname", "\"value\":\"/first.html\"");
        }
        checkCase(&passed, &failed, "3. goBack and goForward with pushState", ok);
    }

    // 4. replaceState updates URL without adding entry
    {
        let ok = true;
        * = page.goto("http://127.0.0.1:19545/empty.html", GotoOptions{}) catch { ok = false; };
        * = page.evaluate("history.replaceState({}, '', '/replaced.html');") catch { ok = false; };
        if (ok) ok = evalContains(page, "location.pathname", "\"value\":\"/replaced.html\"");
        checkCase(&passed, &failed, "4. history.replaceState updates pathname", ok);
    }

    // 5. hashchange event & hash navigation
    {
        let ok = true;
        * = page.goto("http://127.0.0.1:19545/empty.html", GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window._hc = 0; window.addEventListener('hashchange', () => window._hc++); location.hash = '#one'; location.hash = '#two';") catch { ok = false; };
        if (ok) ok = evalContains(page, "location.hash", "\"value\":\"#two\"");
        if (ok) {
            const b = page.goBack() catch null;
            if (b == null) ok = false;
            if (ok) ok = evalContains(page, "location.hash", "\"value\":\"#one\"");
        }
        checkCase(&passed, &failed, "5. hashchange & goBack", ok);
    }

    // 6. page.reload clears window state
    {
        let ok = true;
        * = page.goto("http://127.0.0.1:19545/empty.html", GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window._foo = 10;") catch { ok = false; };
        * = page.reload() catch { ok = false; };
        if (ok) ok = evalContains(page, "window._foo === undefined", "\"value\":true");
        checkCase(&passed, &failed, "6. page.reload clears window state", ok);
    }

    std.debug.print("[page_history] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}

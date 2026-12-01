import { test, expect_eq } from "cap:test";
import { chromium, Browser, BrowserContext, Page, Response, LaunchOptions, GotoOptions, BrowserContextOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn testContextHeaders(browser: *Browser, srv: *MiniHttpServer, empty_url: []const u8): bool {
    const ctx = browser.newContext(BrowserContextOptions{}) catch return false;
    defer ctx.close();
    ctx.setExtraHTTPHeaders("{\"foo\":\"bar\"}") catch return false;
    const p2 = ctx.newPage() catch return false;
    const r = p2.goto(empty_url, GotoOptions{}) catch return false;
    if (!r.ok) return false;
    return srv.hasHeader("foo", "bar");
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[extra_headers_pending] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[extra_headers_pending] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[extra_headers_pending] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let foo_buf: [128]u8 = undefined;
    const foo_url = std.fmt.bufPrint(&foo_buf, "http://127.0.0.1:{d}/foo.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9948/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[extra_headers_pending] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[extra_headers_pending] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should work @smoke
    {
        let ok = true;
        srv.resetCapture();
        page.setExtraHTTPHeaders("{\"foo\":\"bar\"}") catch { ok = false; };
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        if (ok) {
            ok = srv.hasHeader("foo", "bar") && srv.countHeader("baz") == 0;
        }
        checkCase(&passed, &failed, "1. should work @smoke", ok);
    }

    // 2. should work with redirects
    {
        let ok = true;
        srv.resetCapture();
        page.setExtraHTTPHeaders("{\"foo\":\"bar\"}") catch { ok = false; };
        * = page.goto(foo_url, GotoOptions{}) catch { ok = false; };
        if (ok) {
            ok = srv.hasHeader("foo", "bar");
        }
        checkCase(&passed, &failed, "2. should work with redirects", ok);
    }

    // 3. should work with extra headers from browser context
    {
        srv.resetCapture();
        const ok = testContextHeaders(*browser, *srv, empty_url);
        checkCase(&passed, &failed, "3. should work with extra headers from browser context", ok);
    }

    // 4. should not duplicate referer header
    {
        let ok = true;
        srv.resetCapture();
        let hdr_buf: [256]u8 = undefined;
        const hdr_json = std.fmt.bufPrint(&hdr_buf, "{{\"referer\":\"{s}\"}}", .{empty_url}) catch "";
        page.setExtraHTTPHeaders(hdr_json) catch { ok = false; };
        const resp = page.goto(empty_url, GotoOptions{}) catch { ok = false; return false; };
        if (ok) {
            const cnt = srv.countHeader("referer");
            const val_ok = srv.hasHeader("referer", empty_url);
            ok = resp.ok && cnt == 1 && val_ok;
            if (!ok) {
                std.debug.print("[extra_headers_pending] referer count={d}, val_ok={any}, resp.ok={any}\n", .{ cnt, val_ok, resp.ok });
            }
        }
        checkCase(&passed, &failed, "4. should not duplicate referer header", ok);
    }

    browser.close();
    std.debug.print("[test_extra_headers_pending] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    test("page-set-extra-http-headers pending (4 cases)", () => {
        const ok = runSuite(19471, "/tmp/pw-cp-19471");
        expect_eq(ok, true);
    });
}

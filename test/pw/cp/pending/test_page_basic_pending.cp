import { test, expect_eq } from "cap:test";
import { chromium, Browser, Page, Response, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn evalTrue(page: *Page, expr: []const u8): bool {
    return evalContains(page, expr, "\"value\":true");
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_basic_pending] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_basic_pending] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_basic_pending] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let base_buf: [64]u8 = undefined;
    const base_url = std.fmt.bufPrint(&base_buf, "http://127.0.0.1:{d}", .{http_port}) catch return false;
    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "{s}/empty.html", .{base_url}) catch return false;
    let title_buf: [128]u8 = undefined;
    const title_url = std.fmt.bufPrint(&title_buf, "{s}/title.html", .{base_url}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9948/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_basic_pending] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_basic_pending] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. page.url should work
    {
        let ok = std.mem.eql(u8, page.url(), "about:blank");
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        if (ok) ok = std.mem.eql(u8, page.url(), empty_url);
        checkCase(&passed, &failed, "1. page.url should work", ok);
    }

    // 2. page.url should include hashes
    {
        let ok = true;
        let hash_buf: [160]u8 = undefined;
        const hash_url = std.fmt.bufPrint(&hash_buf, "{s}#hash", .{empty_url}) catch "";
        * = page.goto(hash_url, GotoOptions{}) catch { ok = false; };
        if (ok) ok = std.mem.eql(u8, page.url(), hash_url);
        * = page.evaluate("window.location.hash = 'dynamic'") catch { ok = false; };
        let dyn_buf: [160]u8 = undefined;
        const dyn_url = std.fmt.bufPrint(&dyn_buf, "{s}#dynamic", .{empty_url}) catch "";
        if (ok) ok = std.mem.eql(u8, page.url(), dyn_url);
        checkCase(&passed, &failed, "2. page.url should include hashes", ok);
    }

    // 3. page.title should return the page title
    {
        let ok = true;
        * = page.goto(title_url, GotoOptions{}) catch { ok = false; };
        const t = page.title();
        if (!std.mem.eql(u8, t, "Woof-Woof")) ok = false;
        checkCase(&passed, &failed, "3. page.title should return the page title", ok);
    }

    // 4. page.frame should respect name
    {
        let ok = true;
        page.setContent("<iframe name=target></iframe>") catch { ok = false; };
        if (page.frameByName("bogus") != null) ok = false;
        if (f := page.frameByName("target")) {
            let frames_list = page.frames(alloc) catch { ok = false; return false; };
            defer alloc.free(frames_list);
            let found_in_list = false;
            for (fr of frames_list) {
                if (fr == f) found_in_list = true;
            }
            if (!found_in_list) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "4. page.frame should respect name", ok);
    }

    // 5. page.frame should respect url
    {
        let ok = true;
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<iframe src=\"{s}\"></iframe>", .{empty_url}) catch "";
        page.setContent(html) catch { ok = false; };
        if (page.frameByUrl("*bogus*") != null) ok = false;
        if (f := page.frameByUrl("*empty*")) {
            if (!std.mem.eql(u8, f.url(), empty_url)) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "5. page.frame should respect url", ok);
    }

    // 6. should have sane user agent (Chrome/ + Safari/ + AppleWebKit/)
    {
        const ua_res = page.evaluate("navigator.userAgent") catch "";
        const has_moz = std.mem.indexOf(u8, ua_res, "Mozilla/5.0") != null;
        const has_wk = std.mem.indexOf(u8, ua_res, "AppleWebKit/") != null;
        const has_khtml = std.mem.indexOf(u8, ua_res, "KHTML, like Gecko") != null;
        const has_chrome = std.mem.indexOf(u8, ua_res, "Chrome/") != null;
        const has_safari = std.mem.indexOf(u8, ua_res, "Safari/") != null;
        const ok = has_moz && has_wk && has_khtml && has_chrome && has_safari;
        if (!ok) {
            std.debug.print("[page_basic_pending] UA={s}\n", .{ua_res});
        }
        checkCase(&passed, &failed, "6. should have sane user agent (Chrome/)", ok);
    }

    // 7. has navigator.webdriver set to true
    {
        const wd_ok = evalTrue(page, "navigator.webdriver");
        if (!wd_ok) {
            const wd_res = page.evaluate("String(navigator.webdriver)") catch "";
            std.debug.print("[page_basic_pending] navigator.webdriver={s}\n", .{wd_res});
        }
        checkCase(&passed, &failed, "7. has navigator.webdriver set to true", wd_ok);
    }

    browser.close();
    std.debug.print("[test_page_basic_pending] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    test("page-basic pending (7 cases)", () => {
        const ok = runSuite(19470, "/tmp/pw-cp-19470");
        expect_eq(ok, true);
    });
}

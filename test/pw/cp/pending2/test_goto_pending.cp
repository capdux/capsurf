import { test, expect_eq } from "cap:test";
import { chromium, Browser, BrowserContext, Page, Response, LaunchOptions, GotoOptions, BrowserContextOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

@c {
    fn usleep(usec: u32): i32;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[goto_pending] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[goto_pending] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[goto_pending] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let redir_buf: [128]u8 = undefined;
    const redir_url = std.fmt.bufPrint(&redir_buf, "http://127.0.0.1:{d}/redirect/1.html", .{http_port}) catch return false;
    let one_frame_buf: [128]u8 = undefined;
    const one_frame_url = std.fmt.bufPrint(&one_frame_buf, "http://127.0.0.1:{d}/frames/one-frame.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[goto_pending] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const ctx = browser.newContext(BrowserContextOptions{}) catch |e| {
        std.debug.print("[goto_pending] newContext error: {any}\n", .{e});
        return false;
    };
    defer ctx.close();

    const page: *Page = ctx.newPage() catch |e| {
        std.debug.print("[goto_pending] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should work @smoke
    {
        let ok = true;
        const resp = page.goto(empty_url, GotoOptions{}) catch { ok = false; return false; };
        if (!resp.ok || !std.mem.eql(u8, page.url(), empty_url)) ok = false;
        checkCase(&passed, &failed, "1. should work @smoke", ok);
    }

    // 2. should work with anchor navigation
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        let h1_buf: [160]u8 = undefined;
        const h1 = std.fmt.bufPrint(&h1_buf, "{s}#foo", .{empty_url}) catch "";
        * = page.goto(h1, GotoOptions{}) catch { ok = false; };
        if (!std.mem.eql(u8, page.url(), h1)) ok = false;
        let h2_buf: [160]u8 = undefined;
        const h2 = std.fmt.bufPrint(&h2_buf, "{s}#bar", .{empty_url}) catch "";
        * = page.goto(h2, GotoOptions{}) catch { ok = false; };
        if (!std.mem.eql(u8, page.url(), h2)) ok = false;
        checkCase(&passed, &failed, "2. should work with anchor navigation", ok);
    }

    // 3. should work with redirects
    {
        let ok = true;
        const resp = page.goto(redir_url, GotoOptions{}) catch { ok = false; return false; };
        if (resp.status != 200) ok = false;
        const cur_href = page.evaluate("window.location.href") catch "";
        if (std.mem.indexOf(u8, cur_href, "/empty.html") == null) ok = false;
        checkCase(&passed, &failed, "3. should work with redirects", ok);
    }

    // 4. should navigate to about:blank and back/forward via CDP NavigationHistory
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.goto("about:blank", GotoOptions{}) catch { ok = false; };
        if (!std.mem.eql(u8, page.url(), "about:blank")) {
            std.debug.print("[goto_pending] case4 about:blank url={s}\n", .{page.url()});
            ok = false;
        }
        let hist_buf: [256]u8 = undefined;
        const h_id = page.endpoint.sendCommand(page.session_id, "Page.getNavigationHistory", "{}", &hist_buf) catch 0;
        let back_entry_id: i64 = -1;
        let fwd_entry_id: i64 = -1;
        if (h_id > 0) {
            if (h_resp := page.endpoint.takeResponse(h_id)) {
                const raw = h_resp.result_json;
                // Find entries array and extract id values
                let pos: usize = 0;
                let ids: [16]i64 = undefined;
                let id_count: usize = 0;
                while (id_count < 16) {
                    const key_pos = std.mem.indexOfPos(u8, raw, pos, "\"id\":") orelse break;
                    let i = key_pos + 5;
                    while (i < raw.len && raw[i] == ' ') : (i += 1) {}
                    const st = i;
                    while (i < raw.len && raw[i] >= '0' && raw[i] <= '9') : (i += 1) {}
                    if (i > st) {
                        ids[id_count] = std.fmt.parseInt(i64, raw[st..i], 10) catch 0;
                        id_count += 1;
                    }
                    pos = i;
                }
                if (id_count >= 2) {
                    back_entry_id = ids[id_count - 2];
                    fwd_entry_id = ids[id_count - 1];
                }
            }
        }
        if (back_entry_id < 0 || fwd_entry_id < 0) {
            std.debug.print("[goto_pending] case4 missing history entries\n", .{});
            ok = false;
        } else {
            let nav_buf: [128]u8 = undefined;
            const p_back = std.fmt.bufPrint(&nav_buf, "{{\"entryId\":{d}}}", .{back_entry_id}) catch "";
            const b_id = page.endpoint.sendCommand(page.session_id, "Page.navigateToHistoryEntry", p_back, &hist_buf) catch 0;
            * = page.endpoint.takeResponse(b_id);
            const href1 = page.evaluate("window.location.href") catch "";
            if (std.mem.indexOf(u8, href1, "/empty.html") == null) {
                std.debug.print("[goto_pending] case4 after back href={s}\n", .{href1});
                ok = false;
            }
            const p_fwd = std.fmt.bufPrint(&nav_buf, "{{\"entryId\":{d}}}", .{fwd_entry_id}) catch "";
            const f_id = page.endpoint.sendCommand(page.session_id, "Page.navigateToHistoryEntry", p_fwd, &hist_buf) catch 0;
            * = page.endpoint.takeResponse(f_id);
            const href2 = page.evaluate("window.location.href") catch "";
            if (std.mem.indexOf(u8, href2, "about:blank") == null) {
                std.debug.print("[goto_pending] case4 after forward href={s}\n", .{href2});
                ok = false;
            }
        }
        checkCase(&passed, &failed, "4. should navigate to about:blank & back/forward", ok);
    }

    // 5. should respect and restore setDefaultTimeout
    {
        let ok = true;
        if (page.default_timeout_ms != 30000) {
            std.debug.print("[goto_pending] case5 init timeout={d}\n", .{page.default_timeout_ms});
            ok = false;
        }
        ctx.setDefaultTimeout(200);
        if (page.default_timeout_ms != 200) {
            std.debug.print("[goto_pending] case5 set200 timeout={d}\n", .{page.default_timeout_ms});
            ok = false;
        }

        let timed_out = false;
        * = page.waitForEvent("nonexistent", page.default_timeout_ms) catch |e| {
            * = e;
            timed_out = true;
        };
        if (!timed_out) {
            std.debug.print("[goto_pending] case5 waitForEvent did not time out\n", .{});
            ok = false;
        }

        // Restore default timeout
        ctx.setDefaultTimeout(30000);
        if (page.default_timeout_ms != 30000) ok = false;
        checkCase(&passed, &failed, "5. should respect and restore setDefaultTimeout", ok);
    }

    // 6. should handle iframe navigation and attach/detach
    {
        let ok = true;
        * = page.goto(one_frame_url, GotoOptions{}) catch { ok = false; };
        * = usleep(60_000);
        if (ok) {
            let ft_buf: [8192]u8 = undefined;
            const cmd_id = page.endpoint.sendCommand(page.session_id, "Page.getFrameTree", "{}", &ft_buf) catch 0;
            if (cmd_id > 0) {
                if (resp := page.endpoint.takeResponse(cmd_id)) {
                    if (std.mem.indexOf(u8, resp.result_json, "childFrames") == null) {
                        std.debug.print("[goto_pending] case6 frameTree={s}\n", .{resp.result_json});
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            let html_buf: [512]u8 = undefined;
            const html = std.fmt.bufPrint(
                &html_buf,
                "<body><script>const f = document.createElement('iframe'); f.src = '{s}'; document.body.appendChild(f); setTimeout(() => f.remove(), 50);</script></body>",
                .{empty_url},
            ) catch "";
            page.setContent(html) catch { ok = false; };
            * = usleep(150_000);
            const has_iframe = page.evaluate("document.querySelector('iframe') === null") catch "";
            if (std.mem.indexOf(u8, has_iframe, "true") == null) {
                std.debug.print("[goto_pending] case6 has_iframe={s}\n", .{has_iframe});
                ok = false;
            }
        }
        checkCase(&passed, &failed, "6. should handle iframe attach and detach", ok);
    }

    browser.close();
    std.debug.print("[test_goto_pending] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    test("page-goto pending (6 cases)", () => {
        const ok = runSuite(19491, "/tmp/pw-cp-19491");
        expect_eq(ok, true);
    });
}

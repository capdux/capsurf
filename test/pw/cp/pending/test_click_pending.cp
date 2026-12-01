import { test, expect_eq } from "cap:test";
import { chromium, Browser, Page, Response, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

@c {
    fn usleep(usec: u32): i32;
}

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn cdpMouseClick(page: *Page, x: f64, y: f64): bool {
    let params_buf: [256]u8 = undefined;
    let frame_buf: [2048]u8 = undefined;
    const evs: [3][]const u8 = [ "mouseMoved", "mousePressed", "mouseReleased" ];
    let idx: usize = 0;
    while (idx < 3) : (idx += 1) {
        const btn: []const u8 = if (idx == 0) "none" else "left";
        const cc: i32 = if (idx == 0) 0 else 1;
        const params = std.fmt.bufPrint(
            &params_buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"clickCount\":{d}}}",
            .{ evs[idx], x, y, btn, cc },
        ) catch return false;
        const cmd_id = page.endpoint.sendCommand(page.session_id, "Input.dispatchMouseEvent", params, &frame_buf) catch return false;
        if (resp := page.endpoint.takeResponse(cmd_id)) {
            if (resp.is_error) return false;
        }
    }
    return true;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[click_pending] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[click_pending] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[click_pending] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let fs_buf: [128]u8 = undefined;
    const frameset_url = std.fmt.bufPrint(&fs_buf, "http://127.0.0.1:{d}/frames/frameset.html", .{http_port}) catch return false;
    let btn_buf: [128]u8 = undefined;
    const button_url = std.fmt.bufPrint(&btn_buf, "http://127.0.0.1:{d}/input/button.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9948/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[click_pending] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[click_pending] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should click button inside frameset
    {
        let ok = true;
        * = page.goto(frameset_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("document.querySelector('frame').src = '/input/button.html'") catch { ok = false; };
        * = usleep(100_000);
        if (f := page.frameByUrl("*button.html*")) {
            f.click("button") catch { ok = false; };
            const r = f.evaluate("window.result") catch "";
            if (std.mem.indexOf(u8, r, "Clicked") == null) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "1. should click button inside frameset", ok);
    }

    // 2. should click a button in scrolling container with offset (1900, 1910)
    {
        let ok = true;
        * = page.goto(button_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate(
            "(() => { document.body.style.margin='0'; const b = document.querySelector('button'); const c = document.createElement('div'); c.id='sc'; c.style.overflow='auto'; c.style.width='200px'; c.style.height='200px'; b.parentElement.insertBefore(c, b); c.appendChild(b); b.style.height='2000px'; b.style.width='2000px'; b.style.borderWidth='0px'; b.style.padding='0'; c.scrollLeft = 1800; c.scrollTop = 1800; })()",
        ) catch { ok = false; };
        // Scroll container so (1900, 1910) inside button is at viewport (100, 110)
        if (ok) {
            if (!cdpMouseClick(page, 100.0, 110.0)) ok = false;
            const clicked = evalContains(page, "window.result", "Clicked");
            const ox_ok = evalContains(page, "window.offsetX === 1900", "true");
            const oy_ok = evalContains(page, "window.offsetY === 1910", "true");
            if (!clicked || !ox_ok || !oy_ok) {
                const dbg = page.evaluate("JSON.stringify({res:window.result,ox:window.offsetX,oy:window.offsetY})") catch "";
                std.debug.print("[click_pending] scroll offset dbg={s}\n", .{dbg});
                ok = false;
            }
        }
        checkCase(&passed, &failed, "2. should click a button in scrolling container with offset", ok);
    }

    // 3. should not hang when frame is detached
    {
        let ok = false;
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<iframe id='f1' name='f1' src=\"{s}\"></iframe>", .{button_url}) catch "";
        page.setContent(html) catch {};
        * = usleep(100_000);
        if (f := page.frameByName("f1")) {
            f.default_timeout_ms = 2000;
            * = f.evaluate("const b = document.querySelector('button'); b.style.transition='margin 5s linear 0s'; b.style.marginLeft='200px';") catch "";
            * = page.evaluate("setTimeout(() => { const el = document.getElementById('f1'); if (el) el.remove(); }, 50)") catch "";
            f.click("button") catch |e| {
                // Expect error rather than hang or silent success
                * = e;
                ok = true;
            };
        }
        checkCase(&passed, &failed, "3. should not hang when frame is detached", ok);
    }

    browser.close();
    std.debug.print("[test_click_pending] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    test("page-click pending (3 cases)", () => {
        const ok = runSuite(19473, "/tmp/pw-cp-19473");
        expect_eq(ok, true);
    });
}

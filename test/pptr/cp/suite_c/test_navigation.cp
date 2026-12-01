import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    WaitUntil,
    EvaluateResult,
} from "puppeteer";

@c {
    fn socket(domain: i32, stype: i32, protocol: i32): i32;
    fn setsockopt(fd: i32, level: i32, optname: i32, optval: *const i32, optlen: u32): i32;
    fn bind(fd: i32, addr: *const u8, addrlen: u32): i32;
    fn listen(fd: i32, backlog: i32): i32;
    fn accept(fd: i32, addr: *!?, addrlen: *!?): i32;
    fn read(fd: i32, buf: *u8!, count: usize): isize;
    fn write(fd: i32, buf: *const u8!, count: usize): isize;
    fn shutdown(fd: i32, how: i32): i32;
    fn close(fd: i32): i32;
}

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

struct HttpServerCtx {
    listen_fd: i32 = -1,
    stop: bool = false,
}

fn startHttpServer(port: u16): i32 {
    const fd = socket(2, 1, 0);
    if (fd < 0) return -1;
    const one: i32 = 1;
    * = setsockopt(fd, 1, 2, &one, 4);
    const hi: u8 = @as(u8, @intCast((port >> 8) & 0xFF));
    const lo: u8 = @as(u8, @intCast(port & 0xFF));
    let addr: [16]u8 = [2, 0, hi, lo, 127, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0];
    if (bind(fd, &addr[0], 16) < 0) {
        * = close(fd);
        return -1;
    }
    if (listen(fd, 16) < 0) {
        * = close(fd);
        return -1;
    }
    return fd;
}

fn httpServerWorker(ctx: *HttpServerCtx) {
    let req_buf: [2048]u8 = undefined;
    while (!ctx.stop) {
        const client_fd = accept(ctx.listen_fd, null, null);
        if (client_fd < 0) break;
        const n = unsafe { read(client_fd, &req_buf[0], req_buf.len) };
        if (n > 0) {
            const req = req_buf[0..@as(usize, @intCast(n))];
            const body: []const u8 = if (std.mem.indexOf(u8, req, "GET /page2.html") != null)
                "<html><head><title>HTTP Page 2</title></head><body><h1 id='h'>Two</h1></body></html>"
            else if (std.mem.indexOf(u8, req, "GET /redir.html") != null)
                "<html><head><title>Redirected</title></head><body><p>Redir</p></body></html>"
            else
                "<html><head><title>HTTP Page 1</title></head><body><h1 id='h'>One</h1><a id='lnk' href='/page2.html'>next</a></body></html>";
            let resp_buf: [1024]u8 = undefined;
            const resp = std.fmt.bufPrint(
                &resp_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
                .{ body.len, body },
            ) catch "";
            if (resp.len > 0) {
                * = unsafe { write(client_fd, &resp[0], resp.len) };
            }
        }
        * = close(client_fd);
    }
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[navigation] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn evalEq(page: *Page, expr: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evaluate(expr, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

pub fn runNavigationSuite(port: u16, http_port: u16, user_data_dir: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let ctx = HttpServerCtx{ listen_fd: startHttpServer(http_port), stop: false };
    let srv_started = false;
    let srv_thread: std.Thread = undefined;
    if (ctx.listen_fd >= 0) {
        if (th := std.Thread.spawn(.{ .stack_size = 4 * 1024 * 1024 }, httpServerWorker, .{*ctx}) catch null) {
            srv_thread = th;
            srv_started = true;
        }
    }
    defer {
        ctx.stop = true;
        if (ctx.listen_fd >= 0) {
            * = shutdown(ctx.listen_fd, 2);
            * = close(ctx.listen_fd);
        }
        if (srv_started) srv_thread.join();
    }

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 10 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 10 };

    // 1. goto about:blank
    let ok1 = false;
    let g1 = true;
    page.goto("about:blank", GoToOptions{}) catch { g1 = false; };
    if (g1) {
        ok1 = std.mem.eql(u8, page.url(), "about:blank");
    }
    checkCase(ok1, "1. page.goto about:blank", *passed, *failed);

    // 2. goto data:text/html
    let ok2 = false;
    let g2 = true;
    page.goto("data:text/html,<title>DataNav</title><h1>Data</h1>", GoToOptions{}) catch { g2 = false; };
    if (g2) {
        let tbuf: [128]u8 = undefined;
        const t = page.title(&tbuf) catch "";
        ok2 = std.mem.eql(u8, t, "DataNav") && evalEq(page, "document.querySelector('h1').textContent", "Data");
    }
    checkCase(ok2, "2. page.goto data:text/html", *passed, *failed);

    // 3. goto HTTP page 1
    let url1_buf: [128]u8 = undefined;
    let url2_buf: [128]u8 = undefined;
    const url1 = std.fmt.bufPrint(&url1_buf, "http://127.0.0.1:{d}/page1.html", .{http_port}) catch "";
    const url2 = std.fmt.bufPrint(&url2_buf, "http://127.0.0.1:{d}/page2.html", .{http_port}) catch "";

    let ok3 = false;
    if (srv_started) {
        let g3 = true;
        page.goto(url1, GoToOptions{}) catch { g3 = false; };
        if (g3) {
            let tbuf: [128]u8 = undefined;
            const t = page.title(&tbuf) catch "";
            ok3 = std.mem.eql(u8, t, "HTTP Page 1") && evalEq(page, "document.getElementById('h').textContent", "One");
        }
    }
    checkCase(ok3, "3. page.goto HTTP page1", *passed, *failed);

    // 4. goto HTTP page 2
    let ok4 = false;
    if (srv_started) {
        let g4 = true;
        page.goto(url2, GoToOptions{}) catch { g4 = false; };
        if (g4) {
            let tbuf: [128]u8 = undefined;
            const t = page.title(&tbuf) catch "";
            ok4 = std.mem.eql(u8, t, "HTTP Page 2") && evalEq(page, "document.getElementById('h').textContent", "Two");
        }
    }
    checkCase(ok4, "4. page.goto HTTP page2", *passed, *failed);

    // 5. goBack
    let ok5 = true;
    page.goBack() catch { ok5 = false; };
    checkCase(ok5, "5. page.goBack", *passed, *failed);

    // 6. goForward
    let ok6 = true;
    page.goForward() catch { ok6 = false; };
    checkCase(ok6, "6. page.goForward", *passed, *failed);

    // 7. reload (normal & ignoreCache=true)
    let ok7 = true;
    page.reload(false) catch { ok7 = false; };
    page.reload(true) catch { ok7 = false; };
    checkCase(ok7, "7. page.reload", *passed, *failed);

    // 8. waitForNavigation
    let ok8 = true;
    page.waitForNavigation(GoToOptions{ timeout_ms: 2000 }) catch { ok8 = false; };
    checkCase(ok8, "8. page.waitForNavigation", *passed, *failed);

    // 9. setContent & content()
    let ok9 = false;
    let g9 = true;
    page.setContent("<html><head><title>SetC</title></head><body><div id='c'>inline-body</div></body></html>") catch { g9 = false; };
    if (g9) {
        let cbuf: [1024]u8 = undefined;
        const html_out = page.content(&cbuf) catch "";
        ok9 = std.mem.indexOf(u8, html_out, "inline-body") != null
            && evalEq(page, "document.getElementById('c').textContent", "inline-body");
    }
    checkCase(ok9, "9. page.setContent & page.content", *passed, *failed);

    // 10. goto with WaitUntil.DomContentLoaded & WaitUntil.NetworkIdle0
    let ok10 = true;
    page.goto("data:text/html,<title>WaitOpt</title><div>ok</div>", GoToOptions{ wait_until: WaitUntil.DomContentLoaded }) catch { ok10 = false; };
    page.goto("data:text/html,<title>WaitOpt2</title><div>ok2</div>", GoToOptions{ wait_until: WaitUntil.NetworkIdle0 }) catch { ok10 = false; };
    checkCase(ok10, "10. page.goto WaitUntil options", *passed, *failed);

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    test("Navigation suite (10 cases)", () => {
        const res = runNavigationSuite(19611, 19615, "/tmp/pptr-cp-19611-solo");
        std.debug.print("[test_navigation] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
        expect_eq(res.failed, @as(u32, 0));
        expect_eq(res.passed, @as(u32, 10));
    });
}

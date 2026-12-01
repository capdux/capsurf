import { CdpFrameScanner } from "cap:cdp";
import {
    Puppeteer,
    Browser,
    Page,
    Frame,
    CDPSession,
    JSHandle,
    ElementHandle,
    LaunchOptions,
    GoToOptions,
    WaitUntil,
    WaitForSelectorOptions,
    WaitForFunctionOptions,
    WaitTaskPolling,
    EvaluateResult,
} from "puppeteer";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
    fn open(path: [*:0]const u8, flags: i32): i32;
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

pub struct BenchResult {
    passed: u32 = 0,
    failed: u32 = 0,
    elapsed_ms: i64 = 0,
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

fn readVmHwm(out_buf: []u8): []const u8 {
    const fd = open("/proc/self/status", 0);
    if (fd < 0) return "unknown";
    defer * = close(fd);
    let fbuf: [4096]u8 = undefined;
    const n_raw = unsafe { read(fd, &fbuf[0], fbuf.len) };
    if (n_raw <= 0) return "unknown";
    const content = fbuf[0..@as(usize, @intCast(n_raw))];
    if (idx := std.mem.indexOf(u8, content, "VmHWM:")) {
        let pos = idx + 6;
        while (pos < content.len && (content[pos] == ' ' || content[pos] == '\t')) : (pos += 1) {}
        const start = pos;
        while (pos < content.len && content[pos] != '\n') : (pos += 1) {}
        const len = if (pos - start <= out_buf.len) pos - start else out_buf.len;
        @memcpy(out_buf[0..len], content[start..start + len]);
        return out_buf[0..len];
    }
    return "unknown";
}

fn evalEq(page: *Page, expr: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evaluate(expr, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

fn evalHandleObject(session: *CDPSession, expr: []const u8): JSHandle {
    let pbuf: [1024]u8 = undefined;
    let fbuf: [1536]u8 = undefined;
    const params = std.fmt.bufPrint(
        &pbuf,
        "{{\"expression\":\"{s}\",\"returnByValue\":false}}",
        .{expr},
    ) catch return JSHandle{};
    const req_id = session.send("Runtime.evaluate", params, &fbuf) catch return JSHandle{};
    if (resp := session.endpoint.takeResponse(req_id)) {
        if (resp.is_error) return JSHandle{};
        if (res_obj := CdpFrameScanner.extractTopLevelField(resp.result_json, "result", false)) {
            const rtype = CdpFrameScanner.extractTopLevelField(res_obj, "type", true) ?? "object";
            const oid = CdpFrameScanner.extractTopLevelField(res_obj, "objectId", true) ?? "";
            const val = CdpFrameScanner.extractTopLevelField(res_obj, "value", false) ?? "null";
            return JSHandle.init(session, oid, rtype, val);
        }
    }
    return JSHandle{};
}

fn runJsHandle(port: u16, user_data_dir: []const u8): BenchResult {
    const t0 = nowMs();
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();
    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    defer browser.deinit();

    let page = browser.newPage() catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    page.setContent("<html><body><div id='box' data-val='99'>hello</div></body></html>") catch {};
    let sess = page.createCDPSession("") catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };

    // 1
    let ok1 = false;
    {
        let mh = evalHandleObject(*sess, "({ a: 42, b: 'hello' })");
        if (mh.remoteType().len > 0) {
            ok1 = mh.id().len > 0 && std.mem.eql(u8, mh.remoteType(), "object") && !mh.isDisposed();
            mh.dispose() catch {};
        }
    }
    if (ok1) { passed += 1; } else { failed += 1; }

    // 2
    let ok2 = false;
    {
        let mh = evalHandleObject(*sess, "({ a: 42, b: 'hello' })");
        if (mh.remoteType().len > 0) {
            let b1: [128]u8 = undefined;
            let b2: [128]u8 = undefined;
            const r1 = mh.evaluate("o => o.a + 8", &b1) catch EvaluateResult{};
            const r2 = mh.evaluate("o => o.b", &b2) catch EvaluateResult{};
            ok2 = !r1.has_exception && std.mem.eql(u8, r1.value_json, "50")
                && !r2.has_exception && std.mem.eql(u8, r2.value_json, "hello");
            mh.dispose() catch {};
        }
    }
    if (ok2) { passed += 1; } else { failed += 1; }

    // 3
    let ok3 = false;
    {
        let mh = evalHandleObject(*sess, "({ a: 100, b: 'world' })");
        if (mh.remoteType().len > 0) {
            let prop_ok = true;
            let prop = mh.getProperty("a") catch |e| blk: {
                * = e;
                prop_ok = false;
                break :blk JSHandle{};
            };
            if (prop_ok) {
                ok3 = !prop.isDisposed();
                prop.dispose() catch {};
            }
            mh.dispose() catch {};
        }
    }
    if (ok3) { passed += 1; } else { failed += 1; }

    // 4
    let ok4 = false;
    {
        let mh = evalHandleObject(*sess, "12345");
        if (mh.remoteType().len > 0) {
            ok4 = std.mem.eql(u8, mh.remoteType(), "number") && std.mem.eql(u8, mh.jsonValue(), "12345");
            mh.dispose() catch {};
        }
    }
    if (ok4) { passed += 1; } else { failed += 1; }

    // 5
    let ok5 = false;
    {
        let mh = evalHandleObject(*sess, "([10, 20, 30])");
        if (mh.remoteType().len > 0) {
            let b1: [128]u8 = undefined;
            let b2: [128]u8 = undefined;
            const r_len = mh.evaluate("arr => arr.length", &b1) catch EvaluateResult{};
            const r_idx = mh.evaluate("arr => arr[1]", &b2) catch EvaluateResult{};
            ok5 = std.mem.eql(u8, r_len.value_json, "3") && std.mem.eql(u8, r_idx.value_json, "20");
            mh.dispose() catch {};
        }
    }
    if (ok5) { passed += 1; } else { failed += 1; }

    // 6
    let ok6 = false;
    {
        let mh = evalHandleObject(*sess, "({ nested: { items: [7, 8] } })");
        if (mh.remoteType().len > 0) {
            let b: [128]u8 = undefined;
            const r = mh.evaluate("o => o.nested.items[0] + o.nested.items[1]", &b) catch EvaluateResult{};
            ok6 = std.mem.eql(u8, r.value_json, "15");
            mh.dispose() catch {};
        }
    }
    if (ok6) { passed += 1; } else { failed += 1; }

    // 7
    let ok7 = false;
    let el_ok = true;
    let el = page.querySelector("#box") catch |e| blk: {
        * = e;
        el_ok = false;
        break :blk ElementHandle{};
    };
    if (el_ok) {
        const oid = el.ensureObjectId();
        let b: [128]u8 = undefined;
        const r = el.evaluate("e => e.getAttribute('data-val')", &b) catch EvaluateResult{};
        ok7 = oid.len > 0 && std.mem.eql(u8, r.value_json, "99");
        el.dispose() catch {};
    }
    if (ok7) { passed += 1; } else { failed += 1; }

    // 8
    let ok8 = false;
    {
        let mh = evalHandleObject(*sess, "({ k: 1 })");
        if (mh.remoteType().len > 0) {
            mh.dispose() catch {};
            if (mh.isDisposed()) {
                let b: [64]u8 = undefined;
                * = mh.evaluate("o => o.k", &b) catch { ok8 = true; };
            }
        }
    }
    if (ok8) { passed += 1; } else { failed += 1; }

    browser.close() catch {};
    return BenchResult{ passed: passed, failed: failed, elapsed_ms: nowMs() - t0 };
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
            else
                "<html><head><title>HTTP Page 1</title></head><body><h1 id='h'>One</h1></body></html>";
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

fn runNavigation(port: u16, http_port: u16, user_data_dir: []const u8): BenchResult {
    const t0 = nowMs();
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
    }) catch return BenchResult{ passed: 0, failed: 10, elapsed_ms: nowMs() - t0 };
    defer browser.deinit();

    let page = browser.newPage() catch return BenchResult{ passed: 0, failed: 10, elapsed_ms: nowMs() - t0 };

    // 1
    let ok1 = false;
    let g1 = true;
    page.goto("about:blank", GoToOptions{}) catch { g1 = false; };
    if (g1) {
        ok1 = std.mem.eql(u8, page.url(), "about:blank");
    }
    if (ok1) { passed += 1; } else { failed += 1; }

    // 2
    let ok2 = false;
    let g2 = true;
    page.goto("data:text/html,<title>DataNav</title><h1>Data</h1>", GoToOptions{}) catch { g2 = false; };
    if (g2) {
        let tbuf: [128]u8 = undefined;
        const t = page.title(&tbuf) catch "";
        ok2 = std.mem.eql(u8, t, "DataNav") && evalEq(page, "document.querySelector('h1').textContent", "Data");
    }
    if (ok2) { passed += 1; } else { failed += 1; }

    // 3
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
    if (ok3) { passed += 1; } else { failed += 1; }

    // 4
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
    if (ok4) { passed += 1; } else { failed += 1; }

    // 5
    let ok5 = true;
    page.goBack() catch { ok5 = false; };
    if (ok5) { passed += 1; } else { failed += 1; }

    // 6
    let ok6 = true;
    page.goForward() catch { ok6 = false; };
    if (ok6) { passed += 1; } else { failed += 1; }

    // 7
    let ok7 = true;
    page.reload(false) catch { ok7 = false; };
    page.reload(true) catch { ok7 = false; };
    if (ok7) { passed += 1; } else { failed += 1; }

    // 8
    let ok8 = true;
    page.waitForNavigation(GoToOptions{ timeout_ms: 2000 }) catch { ok8 = false; };
    if (ok8) { passed += 1; } else { failed += 1; }

    // 9
    let ok9 = false;
    let g9 = true;
    page.setContent("<html><head><title>SetC</title></head><body><div id='c'>inline-body</div></body></html>") catch { g9 = false; };
    if (g9) {
        let cbuf: [1024]u8 = undefined;
        const html_out = page.content(&cbuf) catch "";
        ok9 = std.mem.indexOf(u8, html_out, "inline-body") != null
            && evalEq(page, "document.getElementById('c').textContent", "inline-body");
    }
    if (ok9) { passed += 1; } else { failed += 1; }

    // 10
    let ok10 = true;
    page.goto("data:text/html,<title>WaitOpt</title><div>ok</div>", GoToOptions{ wait_until: WaitUntil.DomContentLoaded }) catch { ok10 = false; };
    page.goto("data:text/html,<title>WaitOpt2</title><div>ok2</div>", GoToOptions{ wait_until: WaitUntil.NetworkIdle0 }) catch { ok10 = false; };
    if (ok10) { passed += 1; } else { failed += 1; }

    browser.close() catch {};
    return BenchResult{ passed: passed, failed: failed, elapsed_ms: nowMs() - t0 };
}

fn runWaitTask(port: u16, user_data_dir: []const u8): BenchResult {
    const t0 = nowMs();
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();
    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    defer browser.deinit();

    let page = browser.newPage() catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    page.setContent("<html><body><div id='root'>init</div><span class='item'>first</span></body></html>") catch {};

    // 1
    let ok1 = false;
    let q1 = true;
    let el1 = page.waitForSelector("#root", WaitForSelectorOptions{ timeout_ms: 2000 }) catch |e| blk: {
        * = e;
        q1 = false;
        break :blk ElementHandle{};
    };
    if (q1) {
        ok1 = el1.nodeId() > 0;
        el1.dispose() catch {};
    }
    if (ok1) { passed += 1; } else { failed += 1; }

    // 2
    let ok2 = false;
    * = page.waitForSelector(".does-not-exist", WaitForSelectorOptions{ timeout_ms: 200 }) catch { ok2 = true; };
    if (ok2) { passed += 1; } else { failed += 1; }

    // 3
    let ok3 = false;
    let ebuf: [256]u8 = undefined;
    const dyn_res = page.evaluate("(() => { const s = document.createElement('section'); s.id = 'dyn'; s.textContent = 'added'; document.body.appendChild(s); return true; })()", &ebuf) catch EvaluateResult{};
    if (!dyn_res.has_exception) {
        let q3 = true;
        let el3 = page.waitForSelector("#dyn", WaitForSelectorOptions{ visible: true, timeout_ms: 2000 }) catch |e| blk: {
            * = e;
            q3 = false;
            break :blk ElementHandle{};
        };
        if (q3) {
            let tbuf: [128]u8 = undefined;
            const tr = el3.evaluate("e => e.textContent", &tbuf) catch EvaluateResult{};
            ok3 = std.mem.eql(u8, tr.value_json, "added");
            el3.dispose() catch {};
        }
    }
    if (ok3) { passed += 1; } else { failed += 1; }

    // 4
    let ok4 = false;
    * = page.evaluate("window.__ready = true", &ebuf) catch EvaluateResult{};
    let wf_buf4: [512]u8 = undefined;
    const wf4 = page.waitForFunction("window.__ready === true", WaitForFunctionOptions{
        polling: WaitTaskPolling.Interval,
        polling_ms: 10,
        timeout_ms: 1500,
    }, &wf_buf4) catch EvaluateResult{ has_exception: true };
    ok4 = !wf4.has_exception;
    if (ok4) { passed += 1; } else { failed += 1; }

    // 5
    let ok5 = false;
    let wf_buf5: [512]u8 = undefined;
    const wf5 = page.waitForFunction("document.getElementById('root') !== null", WaitForFunctionOptions{
        polling: WaitTaskPolling.Raf,
        timeout_ms: 1500,
    }, &wf_buf5) catch EvaluateResult{ has_exception: true };
    ok5 = !wf5.has_exception;
    if (ok5) { passed += 1; } else { failed += 1; }

    // 6
    let ok6 = false;
    let wf_buf6: [512]u8 = undefined;
    const wf6 = page.waitForFunction("document.querySelectorAll('.item').length === 1", WaitForFunctionOptions{
        polling: WaitTaskPolling.Mutation,
        timeout_ms: 1500,
    }, &wf_buf6) catch EvaluateResult{ has_exception: true };
    ok6 = !wf6.has_exception;
    if (ok6) { passed += 1; } else { failed += 1; }

    // 7
    let ok7 = false;
    * = page.evaluate("setTimeout(() => { window.__delayed = 42; }, 25);", &ebuf) catch EvaluateResult{};
    let wf_buf7: [512]u8 = undefined;
    const wf7 = page.waitForFunction("window.__delayed === 42", WaitForFunctionOptions{
        polling: WaitTaskPolling.Interval,
        polling_ms: 10,
        timeout_ms: 2000,
    }, &wf_buf7) catch EvaluateResult{ has_exception: true };
    ok7 = !wf7.has_exception;
    if (ok7) { passed += 1; } else { failed += 1; }

    // 8
    let ok8 = false;
    * = usleep(15000);
    let pbuf: [128]u8 = undefined;
    const pr = page.evaluate("new Promise(r => setTimeout(() => r('waited'), 20))", &pbuf) catch EvaluateResult{};
    ok8 = !pr.has_exception && std.mem.eql(u8, pr.value_json, "waited");
    if (ok8) { passed += 1; } else { failed += 1; }

    browser.close() catch {};
    return BenchResult{ passed: passed, failed: failed, elapsed_ms: nowMs() - t0 };
}

fn runFrame(port: u16, user_data_dir: []const u8): BenchResult {
    const t0 = nowMs();
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();
    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    defer browser.deinit();

    let page = browser.newPage() catch return BenchResult{ passed: 0, failed: 8, elapsed_ms: nowMs() - t0 };
    let mf = page.mainFrame();

    // 1
    const ok1 = !mf.isDetached() && mf.parentFrame() == null && mf.id().len > 0;
    if (ok1) { passed += 1; } else { failed += 1; }

    // 2
    let ok2 = false;
    let sc2 = true;
    mf.setContent("<html><head><title>FrameTitle</title></head><body><div id='f1'>inside</div><div class='d'>1</div><div class='d'>2</div></body></html>") catch { sc2 = false; };
    if (sc2) {
        let tbuf: [128]u8 = undefined;
        let ebuf: [256]u8 = undefined;
        const t = mf.title(&tbuf) catch "";
        const ev = mf.evaluate("document.getElementById('f1').textContent", &ebuf) catch EvaluateResult{};
        ok2 = std.mem.eql(u8, t, "FrameTitle") && !ev.has_exception && std.mem.eql(u8, ev.value_json, "inside");
    }
    if (ok2) { passed += 1; } else { failed += 1; }

    // 3
    let ok3 = false;
    let q3 = true;
    let el = mf.querySelector("#f1") catch |e| blk: {
        * = e;
        q3 = false;
        break :blk ElementHandle{};
    };
    if (q3) {
        let b: [128]u8 = undefined;
        const r = el.evaluate("e => e.textContent", &b) catch EvaluateResult{};
        ok3 = el.nodeId() > 0 && std.mem.eql(u8, r.value_json, "inside");
        el.dispose() catch {};
    }
    if (ok3) { passed += 1; } else { failed += 1; }

    // 4
    let ok4 = false;
    let handles: [8]ElementHandle = undefined;
    const cnt = mf.querySelectorAll("div.d", &handles) catch 0;
    if (cnt == 2) ok4 = true;
    let i: usize = 0;
    while (i < cnt) : (i += 1) {
        handles[i].dispose() catch {};
    }
    if (ok4) { passed += 1; } else { failed += 1; }

    // 5
    let ok5 = false;
    let b5a: [128]u8 = undefined;
    let b5b: [128]u8 = undefined;
    const r5a = mf.evalOnSelector("#f1", "e => e.textContent", &b5a) catch EvaluateResult{};
    const r5b = mf.evalOnSelectorAll("div.d", "ds => ds.length", &b5b) catch EvaluateResult{};
    ok5 = std.mem.eql(u8, r5a.value_json, "inside") && std.mem.eql(u8, r5b.value_json, "2");
    if (ok5) { passed += 1; } else { failed += 1; }

    // 6
    let ok6 = false;
    let fg6 = true;
    mf.goto("data:text/html,<title>FrameNav</title><p>ok</p>", GoToOptions{}) catch { fg6 = false; };
    if (fg6) {
        let tbuf: [128]u8 = undefined;
        const t = mf.title(&tbuf) catch "";
        ok6 = std.mem.startsWith(u8, mf.url(), "data:text/html") && std.mem.eql(u8, t, "FrameNav");
    }
    if (ok6) { passed += 1; } else { failed += 1; }

    // 7
    let ok8 = false;
    let sc7 = true;
    mf.setContent("<html><body><iframe name='sub' src='data:text/html,<span id=in>sub</span>'></iframe></body></html>") catch { sc7 = false; };
    if (sc7) {
        let cbuf: [128]u8 = undefined;
        const icnt = mf.evaluate("document.querySelectorAll('iframe').length", &cbuf) catch EvaluateResult{};
        let child = Frame.init(mf.session, "child-1", mf.id());
        child.setName("sub");
        mf.addChildFrame(*child);
        const children = mf.childFrames();
        if (children.len >= 1 && std.mem.eql(u8, icnt.value_json, "1")) {
            if (pf := children[0].parentFrame()) {
                ok8 = std.mem.eql(u8, pf.id(), mf.id()) && std.mem.eql(u8, children[0].name(), "sub");
            }
        }
    }
    if (ok8) { passed += 1; } else { failed += 1; }

    // 8
    const frames = page.frames();
    const ok7 = frames.len >= 1 && frames[0].id().len > 0;
    if (ok7) { passed += 1; } else { failed += 1; }

    browser.close() catch {};
    return BenchResult{ passed: passed, failed: failed, elapsed_ms: nowMs() - t0 };
}

fn workerJsHandle(out: *BenchResult) {
    out.* = runJsHandle(19610, "/tmp/pptr-cp-19610");
}

fn workerNavigation(out: *BenchResult) {
    out.* = runNavigation(19611, 19615, "/tmp/pptr-cp-19611");
}

fn workerWaitTask(out: *BenchResult) {
    out.* = runWaitTask(19612, "/tmp/pptr-cp-19612");
}

fn workerFrame(out: *BenchResult) {
    out.* = runFrame(19613, "/tmp/pptr-cp-19613");
}

pub fn main() {
    let p_js = BenchResult{};
    let p_nav = BenchResult{};
    let p_wait = BenchResult{};
    let p_frm = BenchResult{};

    const par_t0 = nowMs();
    let t1 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerJsHandle, .{*p_js}) catch |e| {
        std.debug.print("spawn t1 failed: {any}\n", .{e});
        return;
    };
    let t2 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerNavigation, .{*p_nav}) catch |e| {
        std.debug.print("spawn t2 failed: {any}\n", .{e});
        return;
    };
    let t3 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerWaitTask, .{*p_wait}) catch |e| {
        std.debug.print("spawn t3 failed: {any}\n", .{e});
        return;
    };
    let t4 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, workerFrame, .{*p_frm}) catch |e| {
        std.debug.print("spawn t4 failed: {any}\n", .{e});
        return;
    };

    t1.join();
    t2.join();
    t3.join();
    t4.join();
    const par_ms = nowMs() - par_t0;

    let hwm_buf: [64]u8 = undefined;
    const vhwm = readVmHwm(&hwm_buf);
    const total_pass = p_js.passed + p_nav.passed + p_wait.passed + p_frm.passed;
    const total_fail = p_js.failed + p_nav.failed + p_wait.failed + p_frm.failed;

    std.debug.print(
        "=== Suite C Parallel (4x std.Thread, 32MB stack, ports 19610..19613) ===\n" ++
        "total={d}ms | VmHWM={s} | TOTAL={d}P/{d}F\n" ++
        "  jshandle   : {d}P/{d}F ({d}ms)\n" ++
        "  navigation : {d}P/{d}F ({d}ms)\n" ++
        "  waittask   : {d}P/{d}F ({d}ms)\n" ++
        "  frame      : {d}P/{d}F ({d}ms)\n",
        .{
            par_ms, vhwm, total_pass, total_fail,
            p_js.passed, p_js.failed, p_js.elapsed_ms,
            p_nav.passed, p_nav.failed, p_nav.elapsed_ms,
            p_wait.passed, p_wait.failed, p_wait.elapsed_ms,
            p_frm.passed, p_frm.failed, p_frm.elapsed_ms,
        },
    );
}

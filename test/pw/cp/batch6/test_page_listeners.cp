import { CdpEvent, CdpFrameScanner } from "cap:cdp";
import { chromium, Browser, Page, Dialog, Route, FulfillOptions, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

struct ListenerState {
    console_count: u32 = 0,
    last_has_ping: bool = false,
    dialog_count: u32 = 0,
    dialog_second_count: u32 = 0,
    route_count: u32 = 0,
}

fn onConsoleCalled(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    const st: *ListenerState = unsafe { @ptrFromInt(ctx) };
    st.console_count += 1;
    if (std.mem.indexOf(u8, ev.params_json, "ping") != null) {
        st.last_has_ping = true;
    }
    * = CdpFrameScanner.extractTopLevelField(ev.params_json, "type", true);
}

fn onFirstDialog(ctx: usize, dlg: *Dialog) {
    if (ctx != 0) {
        const st: *ListenerState = unsafe { @ptrFromInt(ctx) };
        st.dialog_count += 1;
    }
    dlg.accept("") catch {};
}

fn onSecondDialog(ctx: usize, dlg: *Dialog) {
    if (ctx != 0) {
        const st: *ListenerState = unsafe { @ptrFromInt(ctx) };
        st.dialog_second_count += 1;
    }
    dlg.dismiss() catch {};
}

fn onRouteEmpty(ctx: usize, r: *Route) {
    if (ctx != 0) {
        const st: *ListenerState = unsafe { @ptrFromInt(ctx) };
        st.route_count += 1;
    }
    r.fulfill(FulfillOptions{
        status: 200,
        content_type: "text/html",
        body: "<html><body>routed</body></html>",
    }) catch {};
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_listeners] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_listeners] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_listeners] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let route_buf: [128]u8 = undefined;
    const route_url = std.fmt.bufPrint(&route_buf, "http://127.0.0.1:{d}/route-check.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_listeners] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_listeners] newPage error: {any}\n", .{e});
        return false;
    };

    let st = ListenerState{};
    page.endpoint.onEvent("Runtime.consoleAPICalled", page.session_id, onConsoleCalled, unsafe { @intFromPtr(&st) }) catch {};
    let fbuf: [256]u8 = undefined;
    const cid = page.endpoint.sendCommand(page.session_id, "Runtime.enable", "{}", &fbuf) catch 0;
    if (cid != 0) * = page.endpoint.takeResponse(cid);

    // 1. console listener receives events
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("console.log('ping')") catch { ok = false; };
        ok = ok && st.console_count >= 1 && st.last_has_ping;
        checkCase(&passed, &failed, "1. console listener receives event", ok);
    }

    // 2. multiple console events accumulate cleanly
    {
        const before = st.console_count;
        let ok = true;
        * = page.evaluate("console.log('a'); console.log('b'); console.log('c');") catch { ok = false; };
        ok = ok && (st.console_count >= before + 3);
        checkCase(&passed, &failed, "2. console listener handles multiple events", ok);
    }

    // 3. dialog listener registration & replacement (ignoreErrors / wait semantics)
    {
        let ok = true;
        page.onDialog(onFirstDialog, unsafe { @intFromPtr(&st) });
        * = page.evaluate("alert('first')") catch { ok = false; };
        const first_ok = st.dialog_count == 1 && st.dialog_second_count == 0;
        page.onDialog(onSecondDialog, unsafe { @intFromPtr(&st) });
        * = page.evaluate("confirm('second')") catch { ok = false; };
        const second_ok = st.dialog_count == 1 && st.dialog_second_count == 1;
        ok = ok && first_ok && second_ok;
        checkCase(&passed, &failed, "3. dialog listener replacement stops previous handler", ok);
    }

    // 4. route listener & unroute cleanup
    {
        let ok = true;
        page.route("**/route-check.html", onRouteEmpty, unsafe { @intFromPtr(&st) }) catch { ok = false; };
        * = page.goto(route_url, GotoOptions{}) catch { ok = false; };
        const body1 = page.evaluate("document.body ? document.body.textContent : ''") catch "";
        const routed_ok = st.route_count >= 1 && std.mem.indexOf(u8, body1, "routed") != null;

        const before_unroute = st.route_count;
        page.unroute("**/route-check.html");
        * = page.goto(route_url, GotoOptions{}) catch { ok = false; };
        const body2 = page.evaluate("document.title") catch "";
        ok = ok && routed_ok && (st.route_count == before_unroute) && (std.mem.indexOf(u8, body2, "empty") != null);
        checkCase(&passed, &failed, "4. route and unroute listener lifecycle", ok);
    }

    // 5. error in page event listener does not break subsequent page evaluation
    {
        let ok = true;
        * = page.evaluate(
            "(() => {" ++
            "  window.addEventListener('custom-err', () => { throw new Error('Error in handler'); });" ++
            "  try { window.dispatchEvent(new Event('custom-err')); } catch (_) {}" ++
            "  return true;" ++
            "})()",
        ) catch { ok = false; };
        const res = page.evaluate("1 + 41") catch "";
        ok = ok && std.mem.indexOf(u8, res, "42") != null;
        checkCase(&passed, &failed, "5. page remains responsive after handler error", ok);
    }

    std.debug.print("[page_listeners] SUMMARY: {d} passed, {d} failed\n", .{ passed, failed });
    return failed == 0 && passed > 0;
}

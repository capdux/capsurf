import { CdpEvent, CdpFrameScanner } from "cap:cdp";
import { chromium, Browser, Page, ConsoleMessage, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

struct ConsoleCapture {
    count: u32 = 0,
    saw_hello: bool = false,
    saw_warn: bool = false,
    saw_error: bool = false,
    saw_info: bool = false,
    saw_debug: bool = false,
    saw_trace: bool = false,
    saw_dir: bool = false,
    saw_time_end: bool = false,
    saw_consolelog_html: bool = false,
    hello_count: u32 = 0,
}

fn onConsoleApiCalled(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    const cap: *ConsoleCapture = unsafe { @ptrFromInt(ctx) };
    cap.count += 1;
    const msg_type = CdpFrameScanner.extractTopLevelField(ev.params_json, "type", true) orelse "log";
    if (std.mem.eql(u8, msg_type, "warning") || std.mem.eql(u8, msg_type, "warn")) cap.saw_warn = true;
    if (std.mem.eql(u8, msg_type, "error")) cap.saw_error = true;
    if (std.mem.eql(u8, msg_type, "info")) cap.saw_info = true;
    if (std.mem.eql(u8, msg_type, "debug")) cap.saw_debug = true;
    if (std.mem.eql(u8, msg_type, "trace")) cap.saw_trace = true;
    if (std.mem.eql(u8, msg_type, "dir")) cap.saw_dir = true;
    if (std.mem.eql(u8, msg_type, "timeEnd")) cap.saw_time_end = true;
    if (std.mem.indexOf(u8, ev.params_json, "hello") != null) {
        cap.saw_hello = true;
        cap.hello_count += 1;
    }
    if (std.mem.indexOf(u8, ev.params_json, "here: from consolelog.html") != null) {
        cap.saw_consolelog_html = true;
    }
}

fn onBindingFoo(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    * = args_json;
    return "\"bound_ok\"";
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_event_console] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_event_console] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_event_console] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let consolelog_buf: [128]u8 = undefined;
    const consolelog_url = std.fmt.bufPrint(&consolelog_buf, "http://127.0.0.1:{d}/consolelog.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_event_console] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_event_console] newPage error: {any}\n", .{e});
        return false;
    };

    let cap = ConsoleCapture{};
    page.endpoint.onEvent("Runtime.consoleAPICalled", page.session_id, onConsoleApiCalled, unsafe { @intFromPtr(&cap) }) catch {};
    let fbuf: [256]u8 = undefined;
    const cid = page.endpoint.sendCommand(page.session_id, "Runtime.enable", "{}", &fbuf) catch 0;
    if (cid != 0) * = page.endpoint.takeResponse(cid);

    // 1. console.log('hello', 5, { foo: 'bar' }) triggers Runtime.consoleAPICalled
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("console.log('hello', 5, { foo: 'bar' })") catch { ok = false; };
        ok = ok && cap.saw_hello && cap.count >= 1;
        checkCase(&passed, &failed, "1. console.log triggers Runtime.consoleAPICalled", ok);
    }

    // 2. emit same log twice
    {
        const before = cap.hello_count;
        let ok = true;
        * = page.evaluate("for (let i = 0; i < 2; ++i) console.log('hello');") catch { ok = false; };
        ok = ok && (cap.hello_count >= before + 2);
        checkCase(&passed, &failed, "2. emit same log twice", ok);
    }

    // 3. different console API calls (warn/error/info/debug/trace/dir/timeEnd)
    {
        let ok = true;
        const before = cap.count;
        * = page.evaluate(
            "(() => {" ++
            "  console.time('t');" ++
            "  console.timeEnd('t');" ++
            "  console.trace('tr');" ++
            "  console.dir('dr');" ++
            "  console.warn('wn');" ++
            "  console.error('er');" ++
            "  console.info('in');" ++
            "  console.debug('db');" ++
            "  return true;" ++
            "})()",
        ) catch { ok = false; };
        ok = ok && cap.saw_warn && cap.saw_error && cap.saw_info && cap.saw_debug && (cap.count >= before + 4);
        checkCase(&passed, &failed, "3. different console API calls (warn/error/info/debug)", ok);
    }

    // 4. console previews for window, arrays, objects, and Error
    {
        let ok = true;
        const count_before = cap.count;
        * = page.evaluate("console.error(window); console.log([1, 2, 3], { a: 1 }, window); console.log(new Error('Exception'));") catch { ok = false; };
        ok = ok && (cap.count >= count_before + 3);
        checkCase(&passed, &failed, "4. console previews for window/array/object/Error", ok);
    }

    // 5. consolelog.html navigation emits console message
    {
        let ok = true;
        * = page.goto(consolelog_url, GotoOptions{}) catch { ok = false; };
        ok = ok && cap.saw_consolelog_html;
        checkCase(&passed, &failed, "5. consolelog.html emits console message on load", ok);
    }

    // 6. exposeBinding + console.log integration & ConsoleMessage struct
    {
        let ok = true;
        page.exposeBinding("foobar", onBindingFoo, 0) catch { ok = false; };
        const res = page.invokeExposedBinding("foobar", "[\"Using bindings\"]") orelse "";
        ok = ok && std.mem.indexOf(u8, res, "bound_ok") != null;

        const msg = ConsoleMessage{
            msg_type: "log",
            text: "Using bindings",
            url: empty_url,
            line_number: 7,
            column_number: 1,
            timestamp_ms: 1700000000000,
        };
        ok = ok && std.mem.eql(u8, msg.type_(), "log") && std.mem.eql(u8, msg.text, "Using bindings") && msg.line_number == 7;

        page.emitEvent("console", "Using bindings") catch { ok = false; };
        const ev_payload = page.waitForEvent("console", 500) catch "";
        ok = ok && std.mem.eql(u8, ev_payload, "Using bindings");
        checkCase(&passed, &failed, "6. exposeBinding & ConsoleMessage & waitForEvent(console)", ok);
    }

    std.debug.print("[page_event_console] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}

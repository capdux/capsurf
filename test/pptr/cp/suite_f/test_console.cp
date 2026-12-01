import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    ConsoleMessage,
    ConsoleMessageType,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

pub struct ConsoleCapture {
    count: u32 = 0,
    last_payload: [512]u8 = undefined,
    last_len: usize = 0,

    pub fn reset(*_) {
        _.count = 0;
        _.last_len = 0;
    }

    pub fn lastText(): []const u8 {
        return _.last_payload[0.._.last_len];
    }
}

fn onConsoleEvent(event_name: []const u8, payload: []const u8, ctx: usize) {
    * = event_name;
    if (ctx == 0) return;
    let cap: *ConsoleCapture = unsafe { @ptrFromInt(ctx) };
    cap.count += 1;
    const copy_len = if (payload.len <= cap.last_payload.len) payload.len else cap.last_payload.len;
    @memcpy(cap.last_payload[0..copy_len], payload[0..copy_len]);
    cap.last_len = copy_len;
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[console] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runConsoleSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 6 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 6 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 6 };
    let cap = ConsoleCapture{};
    * = page.on("console", onConsoleEvent, unsafe { @intFromPtr(&cap) });

    let url_buf: [128]u8 = undefined;
    const console_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/console.html", .{http_port}) catch "http://127.0.0.1:19817/console.html";

    // 1. should work for console.log
    if (matchCase(case_filter, "should work")) {
        cap.reset();
        let ebuf: [256]u8 = undefined;
        * = page.evaluate("console.log('hello', 5, {foo: 'bar'})", &ebuf) catch {};
        const msg = ConsoleMessage.fromCdpPayload(cap.lastText());
        const ok = (cap.count >= 1 && msg.kind() == ConsoleMessageType.Log && std.mem.indexOf(u8, cap.lastText(), "hello") != null);
        checkCase(ok, "1. console.log should fire console event", *passed, *failed);
    }

    // 2. should work on script call right after navigation
    if (matchCase(case_filter, "right after navigation")) {
        cap.reset();
        page.goto(console_url, GoToOptions{}) catch {};
        const ok = (cap.count >= 1 && std.mem.indexOf(u8, cap.lastText(), "SOME_LOG_MESSAGE") != null);
        checkCase(ok, "2. console.log right after navigation", *passed, *failed);
    }

    // 3. should work for console.warn
    if (matchCase(case_filter, "console.warn")) {
        cap.reset();
        let ebuf: [256]u8 = undefined;
        * = page.evaluate("console.warn('calling console.warn')", &ebuf) catch {};
        const msg = ConsoleMessage.fromCdpPayload(cap.lastText());
        const ok = (cap.count >= 1 && msg.kind() == ConsoleMessageType.Warn && std.mem.indexOf(u8, cap.lastText(), "calling console.warn") != null);
        checkCase(ok, "3. console.warn should fire warn event", *passed, *failed);
    }

    // 4. should work for console.error
    if (matchCase(case_filter, "console.error")) {
        cap.reset();
        let ebuf: [256]u8 = undefined;
        * = page.evaluate("console.error('calling console.error')", &ebuf) catch {};
        const msg = ConsoleMessage.fromCdpPayload(cap.lastText());
        const ok = (cap.count >= 1 && msg.kind() == ConsoleMessageType.Error && std.mem.indexOf(u8, cap.lastText(), "calling console.error") != null);
        checkCase(ok, "4. console.error should fire error event", *passed, *failed);
    }

    // 5. should work for console.trace
    if (matchCase(case_filter, "console.trace")) {
        cap.reset();
        let ebuf: [256]u8 = undefined;
        * = page.evaluate("console.trace('calling console.trace')", &ebuf) catch {};
        const msg = ConsoleMessage.fromCdpPayload(cap.lastText());
        const ok = (cap.count >= 1 && msg.kind() == ConsoleMessageType.Trace);
        checkCase(ok, "5. console.trace should fire trace event", *passed, *failed);
    }

    // 6. ConsoleMessage.fromCdpPayload unit check (type, text, location)
    if (matchCase(case_filter, "fromCdpPayload")) {
        const msg_warn = ConsoleMessage.fromCdpPayload("{\"type\":\"warning\",\"text\":\"warn text\",\"url\":\"http://127.0.0.1/test.js\"}");
        const msg_err = ConsoleMessage.fromCdpPayload("{\"type\":\"error\",\"text\":\"err text\",\"url\":\"http://127.0.0.1/err.js\"}");
        const ok = (
            msg_warn.kind() == ConsoleMessageType.Warn &&
            std.mem.eql(u8, msg_warn.text(), "warn text") &&
            std.mem.eql(u8, msg_warn.location().url, "http://127.0.0.1/test.js") &&
            msg_err.kind() == ConsoleMessageType.Error &&
            std.mem.eql(u8, msg_err.text(), "err text")
        );
        checkCase(ok, "6. ConsoleMessage.fromCdpPayload parses type/text/url", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}

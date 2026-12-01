import { CdpEvent, CdpFrameScanner } from "cap:cdp";
import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

struct PageErrorCapture {
    count: u32 = 0,
    console_count: u32 = 0,
    saw_fancy: bool = false,
    saw_myscript: bool = false,
    saw_my_name: bool = false,
    saw_sad: bool = false,
    saw_illegal: bool = false,
    last_text: [512]u8 = undefined,
    last_text_len: usize = 0,
}

fn onExceptionThrown(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    const cap: *PageErrorCapture = unsafe { @ptrFromInt(ctx) };
    cap.count += 1;
    const n = if (ev.params_json.len <= 512) ev.params_json.len else 512;
    @memcpy(cap.last_text[0..n], ev.params_json[0..n]);
    cap.last_text_len = n;
    if (std.mem.indexOf(u8, ev.params_json, "Fancy error!") != null) cap.saw_fancy = true;
    if (std.mem.indexOf(u8, ev.params_json, "myscript.js") != null) cap.saw_myscript = true;
    if (std.mem.indexOf(u8, ev.params_json, "my-name") != null || std.mem.indexOf(u8, ev.params_json, "my-message") != null) cap.saw_my_name = true;
    if (std.mem.indexOf(u8, ev.params_json, "sad :(") != null) cap.saw_sad = true;
    if (std.mem.indexOf(u8, ev.params_json, "Unexpected") != null || std.mem.indexOf(u8, ev.params_json, "Invalid") != null || std.mem.indexOf(u8, ev.params_json, "token") != null || std.mem.indexOf(u8, ev.params_json, "SyntaxError") != null) {
        cap.saw_illegal = true;
    }
}

fn onConsoleCalled(ctx: usize, ev: CdpEvent) {
    * = ev;
    if (ctx == 0) return;
    const cap: *PageErrorCapture = unsafe { @ptrFromInt(ctx) };
    cap.console_count += 1;
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_event_pageerror] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_event_pageerror] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_event_pageerror] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let err_buf: [128]u8 = undefined;
    const error_url = std.fmt.bufPrint(&err_buf, "http://127.0.0.1:{d}/error.html", .{http_port}) catch return SuiteResult{};
    let ill_buf: [128]u8 = undefined;
    const illegal_url = std.fmt.bufPrint(&ill_buf, "http://127.0.0.1:{d}/illegal-char.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_event_pageerror] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_event_pageerror] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    let cap = PageErrorCapture{};
    page.endpoint.onEvent("Runtime.exceptionThrown", page.session_id, onExceptionThrown, unsafe { @intFromPtr(&cap) }) catch {};
    page.endpoint.onEvent("Runtime.consoleAPICalled", page.session_id, onConsoleCalled, unsafe { @intFromPtr(&cap) }) catch {};
    let fbuf: [256]u8 = undefined;
    const cid = page.endpoint.sendCommand(page.session_id, "Runtime.enable", "{}", &fbuf) catch 0;
    if (cid != 0) * = page.endpoint.takeResponse(cid);

    // 1. should fire & contain sourceURL
    if (shouldRunCase(case_filter, "1. should fire and contain sourceURL")) {
        let ok = true;
        cap.count = 0;
        cap.saw_fancy = false;
        cap.saw_myscript = false;
        * = page.goto(error_url, GotoOptions{}) catch { ok = false; };
        page.waitForTimeout(100) catch {};
        ok = ok && (cap.count >= 1) && cap.saw_fancy && cap.saw_myscript;
        checkCase(&passed, &failed, "1. should fire and contain sourceURL", ok);
    }

    // 2. should not receive console message for pageError
    if (shouldRunCase(case_filter, "2. should not receive console message for pageError")) {
        let ok = true;
        cap.console_count = 0;
        cap.count = 0;
        * = page.goto(error_url, GotoOptions{}) catch { ok = false; };
        page.waitForTimeout(100) catch {};
        ok = ok && (cap.count >= 1) && (cap.console_count == 0);
        checkCase(&passed, &failed, "2. should not receive console message for pageError", ok);
    }

    // 3. should contain Error.name and empty Error.name
    if (shouldRunCase(case_filter, "3. should contain Error.name")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        cap.count = 0;
        cap.saw_my_name = false;
        * = page.evaluate("setTimeout(() => { const e = new Error('my-message'); e.name = 'my-name'; throw e; }, 0)") catch { ok = false; };
        page.waitForTimeout(100) catch {};
        ok = ok && (cap.count >= 1) && cap.saw_my_name;

        const before = cap.count;
        * = page.evaluate("setTimeout(() => { const e = new Error('my-message'); e.name = ''; throw e; }, 0)") catch { ok = false; };
        page.waitForTimeout(100) catch {};
        ok = ok && (cap.count >= before + 1);
        checkCase(&passed, &failed, "3. should contain Error.name", ok);
    }

    // 4. should handle odd values, object, window
    if (shouldRunCase(case_filter, "4. should handle odd values")) {
        let ok = true;
        const before = cap.count;
        * = page.evaluate("setTimeout(() => { throw null; }, 0)") catch { ok = false; };
        * = page.evaluate("setTimeout(() => { throw undefined; }, 0)") catch { ok = false; };
        * = page.evaluate("setTimeout(() => { throw 0; }, 0)") catch { ok = false; };
        * = page.evaluate("setTimeout(() => { throw {}; }, 0)") catch { ok = false; };
        * = page.evaluate("setTimeout(() => { throw window; }, 0)") catch { ok = false; };
        page.waitForTimeout(150) catch {};
        ok = ok && (cap.count >= before + 5);
        checkCase(&passed, &failed, "4. should handle odd values", ok);
    }

    // 5. should emit error from unhandled rejects
    if (shouldRunCase(case_filter, "5. should emit error from unhandled rejects")) {
        let ok = true;
        cap.saw_sad = false;
        const before = cap.count;
        page.setContent("<script>Promise.reject(new Error('sad :('));</script>") catch { ok = false; };
        page.waitForTimeout(100) catch {};
        ok = ok && (cap.count >= before + 1) && cap.saw_sad;
        checkCase(&passed, &failed, "5. should emit error from unhandled rejects", ok);
    }

    // 6. should fire illegal character error
    if (shouldRunCase(case_filter, "6. should fire illegal character error")) {
        let ok = true;
        cap.saw_illegal = false;
        const before = cap.count;
        * = page.goto(illegal_url, GotoOptions{}) catch { ok = false; };
        page.waitForTimeout(100) catch {};
        ok = ok && (cap.count >= before + 1) && cap.saw_illegal;
        checkCase(&passed, &failed, "6. should fire illegal character error", ok);
    }

    // 7. pageerror event queue (emitEvent / waitForEvent)
    if (shouldRunCase(case_filter, "7. pageerror waitForEvent")) {
        let ok = true;
        page.emitEvent("pageerror", "Fancy error!") catch { ok = false; };
        const ev_payload = page.waitForEvent("pageerror", 500) catch "";
        ok = ok && std.mem.eql(u8, ev_payload, "Fancy error!");
        checkCase(&passed, &failed, "7. pageerror waitForEvent", ok);
    }

    std.debug.print("[page_event_pageerror] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

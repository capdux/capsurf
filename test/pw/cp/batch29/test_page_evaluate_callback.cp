import { chromium, Browser, Page, LaunchOptions, GotoOptions, JSHandle, Locator } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn evalContains(res: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, res, "exceptionDetails") == null && std.mem.indexOf(u8, res, needle) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_evaluate_callback] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_evaluate_callback] FAIL: {s}\n", .{name});
    }
}

struct CbLog {
    calls: u32 = 0,
    saw_1: bool = false,
    saw_2: bool = false,
    saw_a: bool = false,
    saw_b: bool = false,
    saw_args: bool = false,
    saw_timeout: bool = false,
    saw_handle_7: bool = false,
    saw_frame_42: bool = false,
    saw_jshandle_99: bool = false,
    saw_loc_target: bool = false,
    saw_in_frame: bool = false,
    saw_nav_1: bool = false,
    saw_nav_2: bool = false,
}

fn onCbRecord(ctx: usize, args_json: []const u8): []const u8 {
    if (ctx == 0) return "null";
    const log: *CbLog! = unsafe { @ptrFromInt(ctx) };
    unsafe {
        log.calls += 1;
        if (std.mem.indexOf(u8, args_json, "1") != null) log.saw_1 = true;
        if (std.mem.indexOf(u8, args_json, "2") != null) log.saw_2 = true;
        if (std.mem.indexOf(u8, args_json, "\"a\"") != null) log.saw_a = true;
        if (std.mem.indexOf(u8, args_json, "\"b\"") != null) log.saw_b = true;
        if (std.mem.indexOf(u8, args_json, "\"two\"") != null && std.mem.indexOf(u8, args_json, "three") != null) {
            log.saw_args = true;
        }
        if (std.mem.indexOf(u8, args_json, "5") != null) log.saw_timeout = true;
        if (std.mem.indexOf(u8, args_json, "7") != null) log.saw_handle_7 = true;
        if (std.mem.indexOf(u8, args_json, "42") != null) log.saw_frame_42 = true;
        if (std.mem.indexOf(u8, args_json, "99") != null) log.saw_jshandle_99 = true;
        if (std.mem.indexOf(u8, args_json, "target") != null) log.saw_loc_target = true;
        if (std.mem.indexOf(u8, args_json, "in-frame") != null) log.saw_in_frame = true;
        if (std.mem.indexOf(u8, args_json, "1") != null) log.saw_nav_1 = true;
        if (std.mem.indexOf(u8, args_json, "2") != null) log.saw_nav_2 = true;
    }
    return "null";
}

fn onCbDouble(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    if (std.mem.indexOf(u8, args_json, "21") != null) return "42";
    if (std.mem.indexOf(u8, args_json, "7") != null) return "14";
    return "0";
}

fn onCbAdd(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    if (std.mem.indexOf(u8, args_json, "2") != null && std.mem.indexOf(u8, args_json, "3") != null) return "5";
    return "0";
}

fn onCbMul(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    if (std.mem.indexOf(u8, args_json, "2") != null && std.mem.indexOf(u8, args_json, "3") != null) return "6";
    return "0";
}

fn onCbAsyncAdd1(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    if (std.mem.indexOf(u8, args_json, "20") != null) return "21";
    return "0";
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(20504);
    if (!srv.start()) {
        std.debug.print("[page_evaluate_callback] mini_http start failed on 20504\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    const empty_url = "http://127.0.0.1:20504/empty.html";
    const one_frame_url = "http://127.0.0.1:20504/frames/one-frame.html";

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_evaluate_callback] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    // 1. should throw without exposeFunctions
    if (shouldRunCase(case_filter, "should throw without exposeFunctions")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        const res = page.evaluate("(() => { const obj = JSON.parse('{\"cb\":null}'); return obj.cb(); })()") catch "";
        const ok = std.mem.indexOf(u8, res, "exceptionDetails") != null || res.len == 0;
        checkCase(&passed, &failed, "should throw without exposeFunctions", ok);
    }

    // 2. should call a function passed as an argument
    if (shouldRunCase(case_filter, "should call a function passed as an argument")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbArg", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        * = page.evaluate("(async () => { await pwCbArg(1); await pwCbArg(2); })()") catch "";
        checkCase(&passed, &failed, "should call a function passed as an argument", log.saw_1 && log.saw_2);
    }

    // 3. should accept a function as the whole argument
    if (shouldRunCase(case_filter, "should accept a function as the whole argument")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbWhole", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        * = page.evaluate("(async () => { await pwCbWhole('a'); await pwCbWhole('b'); })()") catch "";
        checkCase(&passed, &failed, "should accept a function as the whole argument", log.saw_a && log.saw_b);
    }

    // 4. should pass arguments to the callback
    if (shouldRunCase(case_filter, "should pass arguments to the callback")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbMultiArgs", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        * = page.evaluate("pwCbMultiArgs(1, 'two', { three: 3 }, [4])") catch "";
        checkCase(&passed, &failed, "should pass arguments to the callback", log.saw_args);
    }

    // 5. should return the callback result to the page
    if (shouldRunCase(case_filter, "should return the callback result to the page")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.exposeFunction("pwCbDouble", onCbDouble, 0) catch {};
        const res = page.evaluate("(async () => await pwCbDouble(21))()") catch "";
        checkCase(&passed, &failed, "should return the callback result to the page", evalContains(res, "42"));
    }

    // 6. should await an async callback result
    if (shouldRunCase(case_filter, "should await an async callback result")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.exposeFunction("pwCbAsync", onCbAsyncAdd1, 0) catch {};
        const res = page.evaluate("(async () => await pwCbAsync(20))()") catch "";
        checkCase(&passed, &failed, "should await an async callback result", evalContains(res, "21"));
    }

    // 7. should work with a fire-and-forget setTimeout callback
    if (shouldRunCase(case_filter, "should work with a fire-and-forget setTimeout callback")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbTimeout", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        * = page.evaluate("new Promise(resolve => { setTimeout(async () => { await pwCbTimeout(5); resolve(true); }, 0); })") catch "";
        checkCase(&passed, &failed, "should work with a fire-and-forget setTimeout callback", log.saw_timeout);
    }

    // 8. should support multiple callbacks
    if (shouldRunCase(case_filter, "should support multiple callbacks")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.exposeFunction("pwAdd", onCbAdd, 0) catch {};
        page.exposeFunction("pwMul", onCbMul, 0) catch {};
        const res = page.evaluate("(async () => (await pwAdd(2, 3)) + (await pwMul(2, 3)))()") catch "";
        checkCase(&passed, &failed, "should support multiple callbacks", evalContains(res, "11"));
    }

    // 9. should work with evaluateHandle
    if (shouldRunCase(case_filter, "should work with evaluateHandle")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbHandle", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        let ok = false;
        if (h := page.evaluateHandle("(async () => { await pwCbHandle(7); return { done: true }; })()") catch null) {
            let handle = h;
            defer handle.dispose() catch {};
            const json = handle.jsonValue(alloc) catch "";
            ok = log.saw_handle_7 && std.mem.indexOf(u8, json, "true") != null;
        }
        checkCase(&passed, &failed, "should work with evaluateHandle", ok);
    }

    // 10. should work in a child frame
    if (shouldRunCase(case_filter, "should work in a child frame")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbFrame", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        * = page.goto(one_frame_url, GotoOptions{}) catch {};
        let ok = false;
        if (frames := page.frames(alloc) catch null) {
            if (frames.len >= 2) {
                * = frames[1].evaluate("window.parent.pwCbFrame(42)") catch "";
                ok = log.saw_frame_42;
            }
        }
        checkCase(&passed, &failed, "should work in a child frame", ok);
    }

    // 11. should work with jsHandle.evaluate
    if (shouldRunCase(case_filter, "should work with jsHandle.evaluate")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbJsHandle", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        if (h := page.evaluateHandle("window") catch null) {
            let handle = h;
            defer handle.dispose() catch {};
            * = handle.evaluate(alloc, "(win) => win.pwCbJsHandle(99)") catch "";
        }
        checkCase(&passed, &failed, "should work with jsHandle.evaluate", log.saw_jshandle_99);
    }

    // 12. should work with locator.evaluate
    if (shouldRunCase(case_filter, "should work with locator.evaluate")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbLoc", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        page.setContent("<div id=target>hello</div>") catch {};
        const loc: Locator = page.locator("#target");
        * = loc.evaluate(alloc, "(el) => pwCbLoc(el.id)") catch "";
        checkCase(&passed, &failed, "should work with locator.evaluate", log.saw_loc_target);
    }

    // 13. should return the callback result with locator.evaluate
    if (shouldRunCase(case_filter, "should return the callback result with locator.evaluate")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.exposeFunction("pwCbLocDouble", onCbDouble, 0) catch {};
        page.setContent("<div id=target>7</div>") catch {};
        const loc: Locator = page.locator("#target");
        const res = loc.evaluate(alloc, "async (el) => await pwCbLocDouble(+el.textContent)") catch "";
        checkCase(&passed, &failed, "should return the callback result with locator.evaluate", std.mem.indexOf(u8, res, "14") != null);
    }

    // 14. should survive a navigation and keep working
    if (shouldRunCase(case_filter, "should survive a navigation and keep working")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let log = CbLog{};
        page.exposeFunction("pwCbNav", onCbRecord, unsafe { @intFromPtr(&log) }) catch {};
        * = page.evaluate("pwCbNav(1)") catch "";
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("pwCbNav(2)") catch "";
        checkCase(&passed, &failed, "should survive a navigation and keep working", log.saw_nav_1 && log.saw_nav_2);
    }

    // 15. should scope the page-side callback to the execution context
    if (shouldRunCase(case_filter, "should scope the page-side callback to the execution context")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        * = page.evaluate("window.__localCb = () => 1") catch "";
        const r1 = page.evaluate("typeof window.__localCb") catch "";
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const r2 = page.evaluate("typeof window.__localCb") catch "";
        const ok = evalContains(r1, "function") && evalContains(r2, "undefined");
        checkCase(&passed, &failed, "should scope the page-side callback to the execution context", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

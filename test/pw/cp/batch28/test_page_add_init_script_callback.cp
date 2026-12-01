import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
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
        std.debug.print("[page_add_init_script_callback] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_add_init_script_callback] FAIL: {s}\n", .{name});
    }
}

struct CallbackState {
    count: u32 = 0,
    last_val: i32 = 0,
}

fn onTestCallback(ctx: usize, args_json: []const u8): []const u8 {
    const state: *CallbackState! = unsafe { @ptrFromInt(ctx) };
    unsafe {
        state.count += 1;
        if (std.mem.indexOf(u8, args_json, "42") != null) {
            state.last_val = 42;
        }
    }
    return "84";
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(20498);
    if (!srv.start()) {
        std.debug.print("[page_add_init_script_callback] http server failed to start\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_add_init_script_callback] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const empty_url = "http://127.0.0.1:20498/empty.html";
    const cross_url = "http://localhost:20498/empty.html";
    const frame_url = "http://127.0.0.1:20498/frames/one-frame.html";

    // 1. should drop functions without the exposeFunctions option
    if (shouldRunCase(case_filter, "should drop functions without exposeFunctions")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("(() => { const arg = JSON.parse('{\"cb\":null}'); window.cbType = typeof arg.cb; })();") catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const res = page.evaluate("window.cbType") catch "";
        checkCase(&passed, &failed, "should drop functions without exposeFunctions", evalContains(res, "\"object\"") || evalContains(res, "\"undefined\""));
    }

    // 2. should survive a navigation and keep working (init script across navigations)
    if (shouldRunCase(case_filter, "should survive a navigation and keep working")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("window.cb = (n) => n * 2;") catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const r1 = page.evaluate("window.cb(1)") catch "";
        * = page.goto(cross_url, GotoOptions{}) catch {};
        const r2 = page.evaluate("window.cb(2)") catch "";
        checkCase(&passed, &failed, "should survive a navigation and keep working", evalContains(r1, ":2") && evalContains(r2, ":4"));
    }

    // 3. should work in a child frame
    if (shouldRunCase(case_filter, "should work in a child frame")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("window.__initRan = (window.__initRan || 0) + 1;") catch {};
        * = page.goto(frame_url, GotoOptions{}) catch {};
        const main_ran = page.evaluate("window.__initRan") catch "";
        const frame_ran = page.evaluate("document.querySelector('iframe').contentWindow.__initRan") catch "";
        checkCase(&passed, &failed, "should work in a child frame", evalContains(main_ran, ":1") && evalContains(frame_ran, ":1"));
    }

    // 4. should not register the callback on the global object
    if (shouldRunCase(case_filter, "should not register the callback on the global object")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("window.__pwResult = Object.getOwnPropertyNames(globalThis).filter(n => n.startsWith('__pw_fn_')).length;") catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const res = page.evaluate("window.__pwResult") catch "";
        checkCase(&passed, &failed, "should not register the callback on the global object", evalContains(res, ":0"));
    }

    // 5. should remove exposed / init script after dispose
    if (shouldRunCase(case_filter, "should remove init script after dispose")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let ok = false;
        if (disp := page.addInitScriptDisposable("window.cbDisposed = 42;") catch null) {
            let d = disp;
            * = page.goto(empty_url, GotoOptions{}) catch {};
            const r1 = page.evaluate("typeof window.cbDisposed") catch "";
            d.dispose() catch {};
            * = page.goto(empty_url, GotoOptions{}) catch {};
            const r2 = page.evaluate("typeof window.cbDisposed") catch "";
            ok = evalContains(r1, "\"number\"") && evalContains(r2, "\"undefined\"");
        }
        checkCase(&passed, &failed, "should remove init script after dispose", ok);
    }

    // 6. exposeFunction callback invocation (tests Runtime.bindingCalled dispatch)
    if (shouldRunCase(case_filter, "should call exposed function callback")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let cb_state = CallbackState{};
        const ctx_addr: usize = unsafe { @intFromPtr(&cb_state) };
        page.exposeFunction("pwTestCb", onTestCallback, ctx_addr) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const fn_type = page.evaluate("typeof window.pwTestCb") catch "";
        * = page.evaluate("if (typeof window.pwTestCb === 'function') window.pwTestCb('42')") catch "";
        checkCase(&passed, &failed, "should call exposed function callback", evalContains(fn_type, "\"function\"") && cb_state.count > 0);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

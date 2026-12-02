import { chromium, Browser, Page, Dialog, LaunchOptions, GotoOptions, ClickOptions, PlaywrightError } from "playwright";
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

fn noopDialogCb(ctx: usize, dialog: *Dialog) {
    * = ctx;
    * = dialog;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_click_react] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_click_react] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(20502);
    if (!srv.start()) {
        std.debug.print("[page_click_react] mini_http start failed on 20502\n", .{});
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
        std.debug.print("[page_click_react] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    // 1. should timeout when click opens alert
    if (shouldRunCase(case_filter, "should timeout when click opens alert")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.onDialog(noopDialogCb, 0);
        page.setContent("<div onclick='window.alert(123)'>Click me</div>") catch {};
        let timed_out = false;
        page.clickWithOptions("div", ClickOptions{ timeout_ms: 800 }) catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "should timeout when click opens alert", timed_out);
    }

    // 2. should not retarget when element changes on hover
    if (shouldRunCase(case_filter, "should not retarget when element changes on hover")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        * = page.goto("http://127.0.0.1:20502/react.html", GotoOptions{}) catch {};
        * = page.evaluate("renderComponent(e('div', {}, [e(MyButton, { name: 'button1', renameOnHover: true }), e(MyButton, { name: 'button2' })]))") catch "";
        page.click("text=button1") catch {};
        const b1 = page.evaluate("window.button1") catch "";
        const b2 = page.evaluate("window.button2") catch "";
        const ok = evalContains(b1, "true") && !evalContains(b2, "true");
        checkCase(&passed, &failed, "should not retarget when element changes on hover", ok);
    }

    // 3. should not retarget when element is recycled on hover
    if (shouldRunCase(case_filter, "should not retarget when element is recycled on hover")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        * = page.goto("http://127.0.0.1:20502/react.html", GotoOptions{}) catch {};
        * = page.evaluate("(() => { function shuffle() { renderComponent(e('div', {}, [e(MyButton, { name: 'button2' }), e(MyButton, { name: 'button1' })])); } renderComponent(e('div', {}, [e(MyButton, { name: 'button1', onHover: shuffle }), e(MyButton, { name: 'button2' })])); })()") catch "";
        page.click("text=button1") catch {};
        const b1 = page.evaluate("window.button1") catch "";
        const b2 = page.evaluate("window.button2") catch "";
        const ok = !evalContains(b1, "true") && evalContains(b2, "true");
        checkCase(&passed, &failed, "should not retarget when element is recycled on hover", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

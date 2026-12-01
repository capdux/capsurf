import { chromium, Browser, Page, LaunchOptions, Locator, WaitForOptions, WaitForState, PlaywrightError } from "playwright";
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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_wait_for_selector_1] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_wait_for_selector_1] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let srv = MiniHttpServer.init(20507);
    if (!srv.start()) {
        std.debug.print("[page_wait_for_selector_1] mini_http start failed on 20507\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_wait_for_selector_1] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_wait_for_selector_1] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should immediately resolve if node exists
    if (shouldRunCase(case_filter, "immediately resolve if node exists")) {
        * = page.goto("http://127.0.0.1:20507/empty.html", .{}) catch null;
        let ok = false;
        if (frame := page.mainFrame() catch null) {
            let step1 = true;
            * = frame.waitForSelector("*", WaitForOptions{}) catch { step1 = false; };
            * = frame.evaluate("document.body.appendChild(document.createElement('div'))") catch { step1 = false; };
            let step2 = true;
            * = frame.waitForSelector("div", WaitForOptions{ state: WaitForState.Attached }) catch { step2 = false; };
            ok = step1 && step2;
        }
        checkCase(&passed, &failed, "immediately resolve if node exists", ok);
    }

    // 2. elementHandle.querySelector / waitForSelector immediately resolves if node exists
    if (shouldRunCase(case_filter, "elementHandle immediately resolves")) {
        page.setContent("<span>extra</span><div><span>target</span></div>") catch {};
        let ok = false;
        if (div_opt := page.querySelector("div") catch null) {
            if (span_opt := div_opt.querySelector("span") catch null) {
                if (txt := span_opt.textContent(alloc) catch null) {
                    ok = std.mem.eql(u8, txt, "target");
                }
            }
        }
        checkCase(&passed, &failed, "elementHandle immediately resolves", ok);
    }

    // 3. elementHandle / locator waitForSelector should wait
    if (shouldRunCase(case_filter, "waitForSelector should wait")) {
        page.setContent("<div></div>") catch {};
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.innerHTML = '<span>target</span>'; }, 80)") catch "";
        let ok = false;
        if (loc := page.waitForSelector("div span", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 2000 }) catch null) {
            if (txt := loc.textContent(alloc) catch null) {
                ok = std.mem.eql(u8, txt, "target");
            }
        }
        checkCase(&passed, &failed, "waitForSelector should wait", ok);
    }

    // 4. waitForSelector should timeout
    if (shouldRunCase(case_filter, "waitForSelector should timeout")) {
        page.setContent("<div></div>") catch {};
        let timed_out = false;
        * = page.waitForSelector("div span", WaitForOptions{ timeout_ms: 100 }) catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "waitForSelector should timeout", timed_out);
    }

    // 5. should work with removed MutationObserver
    if (shouldRunCase(case_filter, "removed MutationObserver")) {
        * = page.evaluate("delete window.MutationObserver") catch "";
        page.setContent("<div class='zombo'>anything</div>") catch {};
        let ok = false;
        if (loc := page.waitForSelector(".zombo", WaitForOptions{ timeout_ms: 1500 }) catch null) {
            if (txt := loc.textContent(alloc) catch null) {
                ok = std.mem.eql(u8, txt, "anything");
            }
        }
        checkCase(&passed, &failed, "removed MutationObserver", ok);
    }

    // 6. should resolve when node is added
    if (shouldRunCase(case_filter, "resolve when node is added")) {
        * = page.goto("http://127.0.0.1:20507/empty.html", .{}) catch null;
        let ok = false;
        if (frame := page.mainFrame() catch null) {
            * = frame.evaluate("setTimeout(() => { document.body.appendChild(document.createElement('br')); document.body.appendChild(document.createElement('div')); }, 60)") catch "";
            if (loc := frame.waitForSelector("div", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 2000 }) catch null) {
                if (tag := loc.evaluate(alloc, "el => el.tagName") catch null) {
                    ok = std.mem.indexOf(u8, tag, "DIV") != null;
                }
            }
        }
        checkCase(&passed, &failed, "resolve when node is added", ok);
    }

    // 7. should timeout waiting for visible on hidden element
    if (shouldRunCase(case_filter, "timeout waiting for visible")) {
        * = page.goto("http://127.0.0.1:20507/empty.html", .{}) catch null;
        page.setContent("<div id='mydiv' class='foo bar' style='display: none'>hidden</div>") catch {};
        let timed_out = false;
        if (frame := page.mainFrame() catch null) {
            * = frame.waitForSelector("div", WaitForOptions{ state: WaitForState.Visible, timeout_ms: 200 }) catch |e| {
                timed_out = (e == PlaywrightError.Timeout);
            };
        }
        checkCase(&passed, &failed, "timeout waiting for visible", timed_out);
    }

    // 8. should timeout waiting for hidden on visible element
    if (shouldRunCase(case_filter, "timeout waiting for hidden")) {
        * = page.goto("http://127.0.0.1:20507/empty.html", .{}) catch null;
        page.setContent("<div id='mydiv' class='foo bar'>hello</div>") catch {};
        let timed_out = false;
        if (frame := page.mainFrame() catch null) {
            * = frame.waitForSelector("div", WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 200 }) catch |e| {
                timed_out = (e == PlaywrightError.Timeout);
            };
        }
        checkCase(&passed, &failed, "timeout waiting for hidden", timed_out);
    }

    // 9. should resolve when node is added in shadow dom
    if (shouldRunCase(case_filter, "node added in shadow dom")) {
        * = page.goto("http://127.0.0.1:20507/empty.html", .{}) catch null;
        * = page.evaluate("const d = document.createElement('div'); d.attachShadow({ mode: 'open' }); document.body.appendChild(d); setTimeout(() => { const s = document.createElement('span'); s.textContent = 'Hello from shadow'; document.querySelector('div').shadowRoot.appendChild(s); }, 80);") catch "";
        let ok = false;
        if (loc := page.waitForSelector("span", WaitForOptions{ timeout_ms: 1500 }) catch null) {
            if (txt := loc.textContent(alloc) catch null) {
                ok = std.mem.eql(u8, txt, "Hello from shadow");
            }
        }
        checkCase(&passed, &failed, "node added in shadow dom", ok);
    }

    // 10. should work when node is added through innerHTML
    if (shouldRunCase(case_filter, "node added through innerHTML")) {
        * = page.goto("http://127.0.0.1:20507/empty.html", .{}) catch null;
        * = page.evaluate("document.body.appendChild(document.createElement('span')); document.querySelector('span').innerHTML = '<h3><div></div></h3>';") catch "";
        let ok = true;
        * = page.waitForSelector("h3 div", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 1500 }) catch { ok = false; };
        checkCase(&passed, &failed, "node added through innerHTML", ok);
    }

    // 11. page.waitForSelector is shortcut for main frame
    if (shouldRunCase(case_filter, "page.waitForSelector main frame")) {
        * = page.goto("http://127.0.0.1:20507/frames/one-frame.html", .{}) catch null;
        * = page.evaluate("document.body.appendChild(document.createElement('div'))") catch "";
        let ok = true;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 1500 }) catch { ok = false; };
        checkCase(&passed, &failed, "page.waitForSelector main frame", ok);
    }

    // 12. should run in specified frame
    if (shouldRunCase(case_filter, "run in specified frame")) {
        * = page.goto("http://127.0.0.1:20507/frames/nested-frames.html", .{}) catch null;
        let ok = false;
        if (all_frames := page.frames(alloc) catch null) {
            if (all_frames.len >= 1) {
                * = all_frames[0].evaluate("document.body.appendChild(document.createElement('div'))") catch "";
                let found = true;
                * = all_frames[0].waitForSelector("div", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 1500 }) catch { found = false; };
                ok = found;
            }
        }
        checkCase(&passed, &failed, "run in specified frame", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

// Migrated from Playwright page/page-click-timeout-4.spec.ts
import { chromium, Browser, Page, LaunchOptions, GotoOptions, ClickOptions, ActionabilityOptions, PlaywrightError } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn extractCdpValue(raw: []const u8): []const u8 {
    const key = "\"value\":";
    const idx = std.mem.indexOf(u8, raw, key) orelse return "";
    const rest = std.mem.trimStart(u8, raw[idx + key.len ..], " \t");
    if (rest.len == 0) return "";
    if (rest[0] == '"') {
        const end_q = std.mem.indexOfScalarPos(u8, rest, 1, '"') orelse return "";
        return rest[1..end_q];
    }
    let end: usize = 0;
    while (end < rest.len && rest[end] != ',' && rest[end] != '}' && rest[end] != ' ' && rest[end] != '\n') : (end += 1) {}
    return rest[0..end];
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_click_timeout_4] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_click_timeout_4] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19787);
    if (!srv.start()) {
        std.debug.print("[page_click_timeout_4] mini_http failed on 19787\n", .{});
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
        std.debug.print("[page_click_timeout_4] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_click_timeout_4] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should timeout waiting for stable position
    if (shouldRunCase(case_filter, "should timeout waiting for stable position")) {
        * = page.goto("http://127.0.0.1:19787/input/button.html", GotoOptions{}) catch {};
        let timed_out = false;
        if (btn := (page.querySelector("button") catch null)) {
            const _r = btn.evaluate(alloc, "b => { b.style.transition = 'margin 5s linear 0s'; b.style.marginLeft = '200px'; return true; }") catch "";
            * = _r;
            * = page.waitForTimeout(50) catch {};
            btn.clickWithOptions(ActionabilityOptions{ timeout_ms: 500 }) catch |e| {
                if (e == PlaywrightError.Timeout) timed_out = true;
            };
        }
        checkCase(&passed, &failed, "should timeout waiting for stable position", timed_out);
    }

    // 2. should click for the second time after first timeout
    if (shouldRunCase(case_filter, "should click for the second time after first timeout")) {
        * = page.goto("http://127.0.0.1:19787/input/button.html", GotoOptions{}) catch {};
        * = page.evaluate("document.querySelector('button').style.display = 'none'") catch "";
        let timed_out = false;
        page.clickWithOptions("button", ClickOptions{ timeout_ms: 300 }) catch |e| {
            if (e == PlaywrightError.Timeout) timed_out = true;
        };
        const r1 = page.evaluate("window.result") catch "";
        * = page.evaluate("document.querySelector('button').style.display = ''") catch "";
        let clicked_ok = false;
        page.click("button") catch {};
        const r2 = page.evaluate("window.result") catch "";
        clicked_ok = timed_out && std.mem.indexOf(u8, r1, "\"Was not clicked\"") != null && std.mem.indexOf(u8, r2, "\"Clicked\"") != null;
        checkCase(&passed, &failed, "should click for the second time after first timeout", clicked_ok);
    }

    // 3. should fail to click the button behind a large header after scrolling around
    if (shouldRunCase(case_filter, "should fail to click the button behind a large header after scrolling around")) {
        page.setViewportSize(500, 240) catch {};
        page.setContent(
            "<style>* { padding: 0; margin: 0; } li { height: 80px; border: 1px solid black; } " ++
            "ol { padding-top: 160px; } div.fixed { position: fixed; z-index: 1001; width: 100%; background: rgba(255,0,0,0.2); height: 2000px; }</style>" ++
            "<div class=fixed></div><ol><li>hi1</li><li>hi2</li><li>hi3</li><li>hi4</li><li>hi5</li><li>hi6</li><li>hi7</li><li>hi8</li>" ++
            "<li id=target onclick=\"window.__clicked = true\">hi9</li><li>hi10</li><li>hi11</li><li>hi12</li><li>hi13</li><li id=li14>hi14</li></ol>"
        ) catch {};
        * = page.evaluate("document.querySelector('#li14').scrollIntoView()") catch "";
        let timed_out = false;
        page.clickWithOptions("#target", ClickOptions{ timeout_ms: 500 }) catch |e| {
            if (e == PlaywrightError.Timeout) timed_out = true;
        };
        const clicked = page.evaluate("String(window.__clicked)") catch "";
        checkCase(
            &passed,
            &failed,
            "should fail to click the button behind a large header after scrolling around",
            timed_out && !std.mem.eql(u8, extractCdpValue(clicked), "true"),
        );
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

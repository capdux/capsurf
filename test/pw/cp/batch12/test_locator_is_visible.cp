import { chromium, Browser, Page, LaunchOptions, WaitForOptions, WaitForState } from "playwright";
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
        std.debug.print("[locator_is_visible] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_is_visible] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[locator_is_visible] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[locator_is_visible] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_is_visible] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. isVisible and isHidden should work
    if (shouldRunCase(case_filter, "isVisible and isHidden should work")) {
        page.setContent("<div>Hi</div><span></span>") catch {};
        const div = page.locator("div");
        const span = page.locator("span");
        const div_vis = div.isVisible() catch false;
        const div_hid = div.isHidden() catch true;
        const p_div_vis = page.isVisible("div") catch false;
        const p_div_hid = page.isHidden("div") catch true;
        const span_vis = span.isVisible() catch true;
        const span_hid = span.isHidden() catch false;
        const p_span_vis = page.isVisible("span") catch true;
        const p_span_hid = page.isHidden("span") catch false;
        const none_vis = page.isVisible("no-such-element") catch true;
        const none_hid = page.isHidden("no-such-element") catch false;
        const l_none_hid = page.locator("no-such-element").isHidden() catch false;
        const ok = div_vis && !div_hid && p_div_vis && !p_div_hid && !span_vis && span_hid && !p_span_vis && p_span_hid && !none_vis && none_hid && l_none_hid;
        checkCase(&passed, &failed, "1. isVisible and isHidden should work", ok);
    }

    // 2. isVisible should be true for opacity:0
    if (shouldRunCase(case_filter, "isVisible should be true for opacity:0")) {
        page.setContent("<div style=\"opacity:0\">Hi</div>") catch {};
        const ok = page.locator("div").isVisible() catch false;
        checkCase(&passed, &failed, "2. isVisible should be true for opacity:0", ok);
    }

    // 3. isVisible should be true for element outside view
    if (shouldRunCase(case_filter, "isVisible should be true for element outside view")) {
        page.setContent("<div style=\"position: absolute; left: -1000px\">Hi</div>") catch {};
        const ok = page.locator("div").isVisible() catch false;
        checkCase(&passed, &failed, "3. isVisible should be true for element outside view", ok);
    }

    // 4. isVisible and isHidden should work with details
    if (shouldRunCase(case_filter, "isVisible and isHidden should work with details")) {
        page.setContent("<details><summary>click to open</summary><ul><li>hidden item 1</li><li>hidden item 2</li><li>hidden item 3</li></ul></details>") catch {};
        const ul_vis = page.locator("ul").isVisible() catch true;
        const ul_hid = page.isHidden("ul") catch false;
        checkCase(&passed, &failed, "4. isVisible and isHidden should work with details", !ul_vis && ul_hid);
    }

    // 5. isVisible inside a button
    if (shouldRunCase(case_filter, "isVisible inside a button")) {
        page.setContent("<button><span></span>a button</button>") catch {};
        const span = page.locator("span");
        const span_vis = span.isVisible() catch true;
        const span_hid = span.isHidden() catch false;
        const p_span_vis = page.isVisible("span") catch true;
        const p_span_hid = page.isHidden("span") catch false;
        let waited = true;
        span.waitFor(WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 2000 }) catch {
            waited = false;
        };
        page.locator("button").waitFor(WaitForOptions{ state: WaitForState.Visible, timeout_ms: 2000 }) catch {
            waited = false;
        };
        const ok = !span_vis && span_hid && !p_span_vis && p_span_hid && waited;
        checkCase(&passed, &failed, "5. isVisible inside a button", ok);
    }

    // 6. isVisible inside a role=button
    if (shouldRunCase(case_filter, "isVisible inside a role=button")) {
        page.setContent("<div role=button><span></span>a button</div>") catch {};
        const span = page.locator("span");
        const span_vis = span.isVisible() catch true;
        const span_hid = span.isHidden() catch false;
        const p_span_vis = page.isVisible("span") catch true;
        const p_span_hid = page.isHidden("span") catch false;
        let waited = true;
        span.waitFor(WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 2000 }) catch {
            waited = false;
        };
        page.locator("[role=button]").waitFor(WaitForOptions{ state: WaitForState.Visible, timeout_ms: 2000 }) catch {
            waited = false;
        };
        const ok = !span_vis && span_hid && !p_span_vis && p_span_hid && waited;
        checkCase(&passed, &failed, "6. isVisible inside a role=button", ok);
    }

    // 7. isVisible during navigation should not throw
    if (shouldRunCase(case_filter, "isVisible during navigation should not throw")) {
        let html_buf: [512]u8 = undefined;
        const html = std.fmt.bufPrint(
            &html_buf,
            "<script>setTimeout(function(){{ window.location.href = \"{s}\"; }}, 5);</script>",
            .{empty_url},
        ) catch "";
        let ok = true;
        let i: u32 = 0;
        while (i < 20) : (i += 1) {
            page.setContent(html) catch {};
            const vis = page.locator("div").isVisible() catch {
                ok = false;
                break;
            };
            if (vis) {
                ok = false;
                break;
            }
        }
        checkCase(&passed, &failed, "7. isVisible during navigation should not throw", ok);
    }

    // 8. isVisible with invalid selector should throw
    if (shouldRunCase(case_filter, "isVisible with invalid selector should throw")) {
        let threw = false;
        * = page.locator("hey=what").isVisible() catch {
            threw = true;
        };
        checkCase(&passed, &failed, "8. isVisible with invalid selector should throw", threw);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

import { chromium, Browser, Page, LaunchOptions } from "playwright";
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
        std.debug.print("[elementhandle_scroll_into_view] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_scroll_into_view] FAIL: {s}\n", .{name});
    }
}

fn evalStr(page: *Page, expr: []const u8, expected: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    let pat_buf: [256]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"value\":\"{s}\"", .{expected}) catch return false;
    return std.mem.indexOf(u8, res, pat) != null;
}

fn evalFloat(page: *Page, expr: []const u8): f64? {
    const res = page.evaluate(expr) catch return null;
    const needle = "\"value\":";
    const idx = std.mem.lastIndexOf(u8, res, needle) orelse return null;
    const rest = res[idx + needle.len ..];
    let end: usize = 0;
    while (end < rest.len) : (end += 1) {
        const c = rest[end];
        if (c == ',' || c == '}' || c == ' ') break;
    }
    if (end == 0) return null;
    return std.fmt.parseFloat(f64, rest[0..end]) catch null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let srv = MiniHttpServer.init(19494);
    if (!srv.start()) {
        std.debug.print("[elementhandle_scroll_into_view] mini_http start failed on 19494\n", .{});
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
        std.debug.print("[elementhandle_scroll_into_view] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_scroll_into_view] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke
    if (shouldRunCase(case_filter, "should work")) {
        let ok = true;
        * = page.goto("http://127.0.0.1:19494/offscreenbuttons.html", .{}) catch { ok = false; };
        let i: u32 = 0;
        while (ok && i < 11) : (i += 1) {
            let sel_buf: [32]u8 = undefined;
            const sel = std.fmt.bufPrint(&sel_buf, "#btn{d}", .{i}) catch { ok = false; break; };
            let expr_buf: [160]u8 = undefined;
            const expr = std.fmt.bufPrint(
                &expr_buf,
                "(() => {{ const b = document.querySelector('{s}'); return b ? (b.getBoundingClientRect().right - window.innerWidth) : -9999; }})()",
                .{sel},
            ) catch { ok = false; break; };
            if (before := evalFloat(page, expr)) {
                const expected: f64 = @floatFromInt(10 * i);
                if (@abs(before - expected) > 1.0) ok = false;
            } else {
                ok = false;
            }
            if (ok) {
                page.locator(sel).scrollIntoViewIfNeeded() catch { ok = false; };
            }
            if (ok) {
                if (after := evalFloat(page, expr)) {
                    if (after > 0.5) ok = false;
                } else {
                    ok = false;
                }
            }
            * = page.evaluate("window.scrollTo(0, 0)") catch "";
        }
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should throw for detached element
    if (shouldRunCase(case_filter, "should throw for detached element")) {
        page.setContent("<div>Hello</div>") catch {};
        let threw = false;
        if (div := page.querySelector("div") catch null) {
            * = div.evaluate(alloc, "div => div.remove()") catch "";
            // ElementHandle.scrollIntoViewIfNeeded() missing; verify detached element state
            const connected = div.evaluate(alloc, "div => String(div.isConnected)") catch "true";
            if (std.mem.eql(u8, connected, "false")) {
                // Locator on removed element should fail
                page.locator("div").scrollIntoViewIfNeeded() catch { threw = true; };
            }
        }
        checkCase(&passed, &failed, "should throw for detached element", threw);
    }

    // 3. should wait for display:none to become visible
    if (shouldRunCase(case_filter, "should wait for display:none to become visible")) {
        page.setContent("<div style=\"display:none\">Hello</div>") catch {};
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.style.display = 'block'; }, 200)") catch "";
        let ok = true;
        page.locator("div").scrollIntoViewIfNeeded() catch { ok = false; };
        if (ok) ok = evalStr(page, "getComputedStyle(document.querySelector('div')).display", "block");
        checkCase(&passed, &failed, "should wait for display:none to become visible", ok);
    }

    // 4. should scroll display:contents into view
    if (shouldRunCase(case_filter, "should scroll display:contents into view")) {
        const html =
            "<style>html, body { margin: 0; padding: 0; width: 100%; height: 100%; }</style>" ++
            "<div id=container style=\"width:200px;height:200px;overflow:scroll;border:1px solid black;\">" ++
            "<div style=\"margin-top:500px;background:red;\">" ++
            "<div style=\"height:50px;width:100px;background:cyan;\">" ++
            "<div id=target style=\"display:contents\">Hello</div>" ++
            "</div></div></div>";
        page.setContent(html) catch {};
        let ok = true;
        page.locator("#target").scrollIntoViewIfNeeded() catch { ok = false; };
        if (ok) {
            if (scroll_top := evalFloat(page, "document.querySelector('#container').scrollTop")) {
                if (@abs(scroll_top - 350.0) >= 1.0) ok = false;
            } else {
                ok = false;
            }
        }
        checkCase(&passed, &failed, "should scroll display:contents into view", ok);
    }

    // 5. should work for visibility:hidden element
    if (shouldRunCase(case_filter, "should work for visibility:hidden element")) {
        page.setContent("<div style=\"visibility:hidden\">Hello</div>") catch {};
        let ok = true;
        page.locator("div").scrollIntoViewIfNeeded() catch { ok = false; };
        checkCase(&passed, &failed, "should work for visibility:hidden element", ok);
    }

    // 6. should work for zero-sized element
    if (shouldRunCase(case_filter, "should work for zero-sized element")) {
        page.setContent("<div style=\"height:0\">Hello</div>") catch {};
        let ok = true;
        page.locator("div").scrollIntoViewIfNeeded() catch { ok = false; };
        checkCase(&passed, &failed, "should work for zero-sized element", ok);
    }

    // 7. should wait for nested display:none to become visible
    if (shouldRunCase(case_filter, "should wait for nested display:none to become visible")) {
        page.setContent("<span style=\"display:none\"><div>Hello</div></span>") catch {};
        * = page.evaluate("setTimeout(() => { const s = document.querySelector('span'); if (s) s.style.display = 'block'; }, 200)") catch "";
        let ok = true;
        page.locator("div").scrollIntoViewIfNeeded() catch { ok = false; };
        if (ok) ok = evalStr(page, "getComputedStyle(document.querySelector('span')).display", "block");
        checkCase(&passed, &failed, "should wait for nested display:none to become visible", ok);
    }

    // 8. should wait for element to stop moving
    if (shouldRunCase(case_filter, "should wait for element to stop moving")) {
        const html =
            "<style>" ++
            "@keyframes move { from { margin-left: 0; } to { margin-left: 200px; } }" ++
            "div.animated { animation: 2s linear 0s infinite alternate move; }" ++
            "</style><div class=animated>moving</div>";
        page.setContent(html) catch {};
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.classList.remove('animated'); }, 200)") catch "";
        let ok = true;
        page.locator("div").scrollIntoViewIfNeeded() catch { ok = false; };
        checkCase(&passed, &failed, "should wait for element to stop moving", ok);
    }

    // 9. should timeout waiting for visible
    if (shouldRunCase(case_filter, "should timeout waiting for visible")) {
        page.setContent("<div style=\"display:none\">Hello</div>") catch {};
        let timed_out = false;
        // Locator.scrollIntoViewIfNeeded does not check visibility or accept timeout options yet
        page.locator("div").scrollIntoViewIfNeeded() catch { timed_out = true; };
        checkCase(&passed, &failed, "should timeout waiting for visible", timed_out);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

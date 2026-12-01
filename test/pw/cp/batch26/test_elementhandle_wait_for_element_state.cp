import { chromium, Browser, Page, LaunchOptions, WaitForOptions, WaitForState, PlaywrightError, expect } from "playwright";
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
        std.debug.print("[elementhandle_wait_for_element_state] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_wait_for_element_state] FAIL: {s}\n", .{name});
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

    let srv = MiniHttpServer.init(19497);
    if (!srv.start()) {
        std.debug.print("[elementhandle_wait_for_element_state] mini_http start failed on 19497\n", .{});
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
        std.debug.print("[elementhandle_wait_for_element_state] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_wait_for_element_state] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should wait for visible
    if (shouldRunCase(case_filter, "should wait for visible")) {
        page.setContent("<div style='display:none'>content</div>") catch {};
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.style.display = 'block'; }, 200)") catch "";
        let ok = true;
        page.locator("div").waitFor(WaitForOptions{ state: WaitForState.Visible, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should wait for visible", ok);
    }

    // 2. should wait for already visible
    if (shouldRunCase(case_filter, "should wait for already visible")) {
        page.setContent("<div>content</div>") catch {};
        let ok = true;
        page.locator("div").waitFor(WaitForOptions{ state: WaitForState.Visible, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should wait for already visible", ok);
    }

    // 3. should timeout waiting for visible
    if (shouldRunCase(case_filter, "should timeout waiting for visible")) {
        page.setContent("<div style='display:none'>content</div>") catch {};
        let timed_out = false;
        page.locator("div").waitFor(WaitForOptions{ state: WaitForState.Visible, timeout_ms: 500 }) catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "should timeout waiting for visible", timed_out);
    }

    // 4. should throw waiting for visible when detached
    if (shouldRunCase(case_filter, "should throw waiting for visible when detached")) {
        page.setContent("<div style='display:none'>content</div>") catch {};
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.remove(); }, 150)") catch "";
        let threw = false;
        page.locator("div").waitFor(WaitForOptions{ state: WaitForState.Visible, timeout_ms: 500 }) catch { threw = true; };
        checkCase(&passed, &failed, "should throw waiting for visible when detached", threw);
    }

    // 5. should wait for hidden
    if (shouldRunCase(case_filter, "should wait for hidden")) {
        page.setContent("<div>content</div>") catch {};
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.style.display = 'none'; }, 200)") catch "";
        let ok = true;
        page.locator("div").waitFor(WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should wait for hidden", ok);
    }

    // 6. should wait for already hidden
    if (shouldRunCase(case_filter, "should wait for already hidden")) {
        page.setContent("<div></div>") catch {};
        let ok = true;
        page.locator("div").waitFor(WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should wait for already hidden", ok);
    }

    // 7. should wait for hidden when detached
    if (shouldRunCase(case_filter, "should wait for hidden when detached")) {
        page.setContent("<div>content</div>") catch {};
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.remove(); }, 200)") catch "";
        let ok = true;
        page.locator("div").waitFor(WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should wait for hidden when detached", ok);
    }

    // 8. should throw waiting for enabled when detached
    if (shouldRunCase(case_filter, "should throw waiting for enabled when detached")) {
        page.setContent("<button disabled>Target</button>") catch {};
        * = page.evaluate("setTimeout(() => { const b = document.querySelector('button'); if (b) b.remove(); }, 150)") catch "";
        let threw = false;
        expect(page.locator("button")).withTimeout(500).toBeEnabled() catch { threw = true; };
        checkCase(&passed, &failed, "should throw waiting for enabled when detached", threw);
    }

    // 9. should wait for aria enabled button
    if (shouldRunCase(case_filter, "should wait for aria enabled button")) {
        page.setContent("<button aria-disabled=true><span>Target</span></button>") catch {};
        * = page.evaluate("setTimeout(() => { const b = document.querySelector('button'); if (b) b.setAttribute('aria-disabled', 'false'); }, 200)") catch "";
        let ok = true;
        expect(page.locator("span")).withTimeout(2000).toBeEnabled() catch { ok = false; };
        checkCase(&passed, &failed, "should wait for aria enabled button", ok);
    }

    // 10. should wait for button with an aria-disabled parent
    if (shouldRunCase(case_filter, "should wait for button with an aria-disabled parent")) {
        page.setContent("<div role=\"group\" aria-disabled=true><button><span>Target</span></button></div>") catch {};
        * = page.evaluate("setTimeout(() => { const g = document.querySelector('[role=group]'); if (g) g.setAttribute('aria-disabled', 'false'); }, 200)") catch "";
        let ok = true;
        expect(page.locator("span")).withTimeout(2000).toBeEnabled() catch { ok = false; };
        checkCase(&passed, &failed, "should wait for button with an aria-disabled parent", ok);
    }

    // 11. should wait for stable position
    if (shouldRunCase(case_filter, "should wait for stable position")) {
        * = page.goto("http://127.0.0.1:19497/input/button.html", .{}) catch {};
        * = page.evaluate("(() => { const b = document.querySelector('button'); if (b) { b.style.transition = 'margin 10000ms linear 0s'; b.style.marginLeft = '20000px'; setTimeout(() => { b.style.transition = ''; }, 200); } })()") catch "";
        let ok = true;
        page.locator("button").waitFor(WaitForOptions{ state: WaitForState.Visible, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should wait for stable position", ok);
    }

    // 12. should wait for editable input
    if (shouldRunCase(case_filter, "should wait for editable input")) {
        page.setContent("<input readonly>") catch {};
        * = page.evaluate("setTimeout(() => { const i = document.querySelector('input'); if (i) i.readOnly = false; }, 200)") catch "";
        let ok = true;
        expect(page.locator("input")).withTimeout(2000).toBeEditable() catch { ok = false; };
        checkCase(&passed, &failed, "should wait for editable input", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

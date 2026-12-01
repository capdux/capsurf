import { chromium, Browser, Page, LaunchOptions, Locator, GotoOptions, WaitForOptions } from "playwright";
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
        std.debug.print("[selectors_frame] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[selectors_frame] FAIL: {s}\n", .{name});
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

    let srv = MiniHttpServer.init(19755);
    if (!srv.start()) {
        std.debug.print("[selectors_frame] http server start failed on 19755\n", .{});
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
        std.debug.print("[selectors_frame] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[selectors_frame] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    const empty_url = "http://127.0.0.1:19755/empty.html";
    const bare_empty_url = "http://127.0.0.1:19755/bare-empty.html";
    const iframe_url = "http://127.0.0.1:19755/iframe.html";

    // 1. should work for iframe @smoke
    if (shouldRunCase(case_filter, "should work for iframe @smoke")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const button: Locator = page.locator("iframe >> internal:control=enter-frame >> button");
        let ok = true;
        button.waitFor(WaitForOptions{ timeout_ms: 3000 }) catch { ok = false; };
        const txt = button.innerText(alloc) catch "";
        if (!std.mem.eql(u8, txt, "Hello iframe")) ok = false;
        button.click() catch { ok = false; };
        checkCase(&passed, &failed, "should work for iframe @smoke", ok);
    }

    // 2. should work for nested iframe
    if (shouldRunCase(case_filter, "should work for nested iframe")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const button: Locator = page.locator("iframe >> internal:control=enter-frame >> iframe >> internal:control=enter-frame >> button");
        let ok = true;
        button.waitFor(WaitForOptions{ timeout_ms: 3000 }) catch { ok = false; };
        const txt = button.innerText(alloc) catch "";
        if (!std.mem.eql(u8, txt, "Hello nested iframe")) ok = false;
        button.click() catch { ok = false; };
        checkCase(&passed, &failed, "should work for nested iframe", ok);
    }

    // 3. should work for $ and $$
    if (shouldRunCase(case_filter, "should work for $ and $$")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = true;
        if (el := page.querySelector("iframe >> internal:control=enter-frame >> button") catch null) {
            const tc = el.textContent(alloc) catch "";
            if (!std.mem.eql(u8, tc, "Hello iframe")) ok = false;
        } else {
            ok = false;
        }
        if (els := page.querySelectorAll(alloc, "iframe >> internal:control=enter-frame >> span") catch null) {
            if (els.len != 2) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should work for $ and $$", ok);
    }

    // 4. $ should not wait for frame
    if (shouldRunCase(case_filter, "$ should not wait for frame")) {
        * = page.goto(bare_empty_url, GotoOptions{}) catch {};
        const el = page.querySelector("iframe >> internal:control=enter-frame >> canvas") catch null;
        checkCase(&passed, &failed, "$ should not wait for frame", el == null);
    }

    // 5. $$ should not wait for frame
    if (shouldRunCase(case_filter, "$$ should not wait for frame")) {
        * = page.goto(bare_empty_url, GotoOptions{}) catch {};
        let ok = false;
        if (els := page.querySelectorAll(alloc, "iframe >> internal:control=enter-frame >> canvas") catch null) {
            ok = els.len == 0;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "$$ should not wait for frame", ok);
    }

    // 6. should capture after the enter-frame
    if (shouldRunCase(case_filter, "should capture after the enter-frame")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const div_loc: Locator = page.locator("iframe >> internal:control=enter-frame >> *css=div >> button");
        const html = div_loc.innerHTML(alloc) catch "";
        checkCase(&passed, &failed, "should capture after the enter-frame", std.mem.indexOf(u8, html, "<button>") != null);
    }

    // 7. should not allow dangling enter-frame
    if (shouldRunCase(case_filter, "should not allow dangling enter-frame")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const button: Locator = page.locator("iframe >> internal:control=enter-frame");
        let got_err = false;
        button.click() catch { got_err = true; };
        checkCase(&passed, &failed, "should not allow dangling enter-frame", got_err);
    }

    // 8. should not allow leading enter-frame
    if (shouldRunCase(case_filter, "should not allow leading enter-frame")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let got_err = false;
        * = page.waitForSelector("internal:control=enter-frame >> button", WaitForOptions{ timeout_ms: 1000 }) catch { got_err = true; };
        checkCase(&passed, &failed, "should not allow leading enter-frame", got_err);
    }

    // 9. should not allow capturing before enter-frame
    if (shouldRunCase(case_filter, "should not allow capturing before enter-frame")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const button: Locator = page.locator("*css=iframe >> internal:control=enter-frame >> div");
        let got_err = false;
        button.click() catch { got_err = true; };
        checkCase(&passed, &failed, "should not allow capturing before enter-frame", got_err);
    }

    // 10. should not work for non-frame
    if (shouldRunCase(case_filter, "should not work for non-frame")) {
        page.setContent("<div></div>") catch {};
        const button: Locator = page.locator("div >> internal:control=enter-frame >> button");
        let got_err = false;
        button.waitFor(WaitForOptions{ timeout_ms: 800 }) catch { got_err = true; };
        checkCase(&passed, &failed, "should not work for non-frame", got_err);
    }

    // 11. click should work on iframe.html directly
    if (shouldRunCase(case_filter, "click on iframe.html")) {
        * = page.goto(iframe_url, GotoOptions{}) catch {};
        let ok = true;
        page.click("button:has-text(\"Hello iframe\")") catch { ok = false; };
        checkCase(&passed, &failed, "click on iframe.html", ok);
    }

    // 12. $eval should throw for missing frame
    if (shouldRunCase(case_filter, "$eval should throw for missing frame")) {
        * = page.goto(bare_empty_url, GotoOptions{}) catch {};
        let err_page = false;
        * = page.evalOnSelector(alloc, "iframe >> internal:control=enter-frame >> canvas", "e => 1") catch { err_page = true; };
        let err_handle = false;
        if (body := page.querySelector("body") catch null) {
            * = body.evalOnSelector(alloc, "iframe >> internal:control=enter-frame >> canvas", "e => 1") catch { err_handle = true; };
        }
        checkCase(&passed, &failed, "$eval should throw for missing frame", err_page && err_handle);
    }

    // 13. $$eval should not throw for missing frame
    if (shouldRunCase(case_filter, "$$eval should not throw for missing frame")) {
        * = page.goto(bare_empty_url, GotoOptions{}) catch {};
        const r1 = page.evalOnSelectorAll(alloc, "iframe >> internal:control=enter-frame >> canvas", "e => e.length") catch "";
        let ok = std.mem.eql(u8, r1, "0");
        if (body := page.querySelector("body") catch null) {
            const r2 = body.evalOnSelectorAll(alloc, "iframe >> internal:control=enter-frame >> canvas", "e => e.length") catch "";
            if (!std.mem.eql(u8, r2, "0")) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "$$eval should not throw for missing frame", ok);
    }

    // 14. should work for $eval
    if (shouldRunCase(case_filter, "should work for $eval")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const v1 = page.evalOnSelector(alloc, "iframe >> internal:control=enter-frame >> button", "b => b.nodeName") catch "";
        let ok = std.mem.eql(u8, v1, "BUTTON");
        if (body := page.querySelector("body") catch null) {
            const v2 = body.evalOnSelector(alloc, "iframe >> internal:control=enter-frame >> button", "b => b.nodeName") catch "";
            if (!std.mem.eql(u8, v2, "BUTTON")) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should work for $eval", ok);
    }

    // 15. should work for $$eval
    if (shouldRunCase(case_filter, "should work for $$eval")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const v1 = page.evalOnSelectorAll(alloc, "iframe >> internal:control=enter-frame >> span", "ss => ss.map(s => s.textContent)") catch "";
        let ok = std.mem.indexOf(u8, v1, "1") != null && std.mem.indexOf(u8, v1, "2") != null;
        if (body := page.querySelector("body") catch null) {
            const v2 = body.evalOnSelectorAll(alloc, "iframe >> internal:control=enter-frame >> span", "ss => ss.map(s => s.textContent)") catch "";
            if (std.mem.indexOf(u8, v2, "1") == null || std.mem.indexOf(u8, v2, "2") == null) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should work for $$eval", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

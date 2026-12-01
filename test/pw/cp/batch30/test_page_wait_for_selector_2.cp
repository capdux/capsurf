import { chromium, Browser, Page, LaunchOptions, Locator, WaitForOptions, WaitForState, expect, PlaywrightError } from "playwright";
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
        std.debug.print("[page_wait_for_selector_2] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_wait_for_selector_2] FAIL: {s}\n", .{name});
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

    let srv = MiniHttpServer.init(20508);
    if (!srv.start()) {
        std.debug.print("[page_wait_for_selector_2] mini_http start failed on 20508\n", .{});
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
        std.debug.print("[page_wait_for_selector_2] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_wait_for_selector_2] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should wait for visible
    if (shouldRunCase(case_filter, "should wait for visible")) {
        page.setContent("<div style='display: none; visibility: hidden;'>1</div>") catch {};
        let t1 = false;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Visible, timeout_ms: 100 }) catch |e| {
            t1 = (e == PlaywrightError.Timeout);
        };
        * = page.evaluate("document.querySelector('div').style.removeProperty('display')") catch "";
        let t2 = false;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Visible, timeout_ms: 100 }) catch |e| {
            t2 = (e == PlaywrightError.Timeout);
        };
        * = page.evaluate("setTimeout(() => { document.querySelector('div').style.removeProperty('visibility'); }, 80)") catch "";
        let ok = true;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Visible, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should wait for visible", t1 && t2 && ok);
    }

    // 2. should not consider visible when zero-sized
    if (shouldRunCase(case_filter, "not visible when zero-sized")) {
        page.setContent("<div style='width: 0; height: 0;'>1</div>") catch {};
        let t1 = false;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Visible, timeout_ms: 150 }) catch |e| {
            t1 = (e == PlaywrightError.Timeout);
        };
        * = page.evaluate("document.querySelector('div').style.width = '10px'") catch "";
        let t2 = false;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Visible, timeout_ms: 150 }) catch |e| {
            t2 = (e == PlaywrightError.Timeout);
        };
        * = page.evaluate("document.querySelector('div').style.height = '10px'") catch "";
        let ok = true;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Visible, timeout_ms: 1000 }) catch { ok = false; };
        checkCase(&passed, &failed, "not visible when zero-sized", t1 && t2 && ok);
    }

    // 3. should wait for visible recursively
    if (shouldRunCase(case_filter, "wait for visible recursively")) {
        page.setContent("<div style='display: none; visibility: hidden;'><div id='inner'>hi</div></div>") catch {};
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); d.style.removeProperty('display'); d.style.removeProperty('visibility'); }, 80)") catch "";
        let ok = true;
        * = page.waitForSelector("div#inner", WaitForOptions{ state: WaitForState.Visible, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "wait for visible recursively", ok);
    }

    // 4. should consider outside of viewport visible
    if (shouldRunCase(case_filter, "outside of viewport visible")) {
        page.setContent("<style>.cover { position: fixed; left: 0; top: 0; width: 100px; height: 100px; background-color: red; transform: translateX(-200px); }</style><div class='cover'>cover</div>") catch {};
        const cover = page.locator(".cover");
        let ok = true;
        cover.waitFor(WaitForOptions{ state: WaitForState.Visible, timeout_ms: 1000 }) catch { ok = false; };
        expect(cover).withTimeout(1000).toBeVisible() catch { ok = false; };
        checkCase(&passed, &failed, "outside of viewport visible", ok);
    }

    // 5. hidden should wait for hidden
    if (shouldRunCase(case_filter, "hidden wait for visibility hidden")) {
        page.setContent("<div style='display: block;'>content</div>") catch {};
        * = page.evaluate("setTimeout(() => { document.querySelector('div').style.setProperty('visibility', 'hidden'); }, 80)") catch "";
        let ok = true;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "hidden wait for visibility hidden", ok);
    }

    // 6. hidden should wait for display: none
    if (shouldRunCase(case_filter, "hidden wait for display none")) {
        page.setContent("<div style='display: block;'>content</div>") catch {};
        * = page.evaluate("setTimeout(() => { document.querySelector('div').style.setProperty('display', 'none'); }, 80)") catch "";
        let ok = true;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "hidden wait for display none", ok);
    }

    // 7. hidden should wait for removal
    if (shouldRunCase(case_filter, "hidden wait for removal")) {
        page.setContent("<div>content</div>") catch {};
        * = page.evaluate("setTimeout(() => { document.querySelector('div').remove(); }, 80)") catch "";
        let ok = true;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "hidden wait for removal", ok);
    }

    // 8. should succeed immediately if waiting to hide non-existing element
    if (shouldRunCase(case_filter, "hide non-existing element")) {
        page.setContent("<p>hello</p>") catch {};
        let ok = true;
        * = page.waitForSelector("non-existing", WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 500 }) catch { ok = false; };
        checkCase(&passed, &failed, "hide non-existing element", ok);
    }

    // 9. should respect timeout
    if (shouldRunCase(case_filter, "should respect timeout")) {
        page.setContent("<p>empty</p>") catch {};
        let timed_out = false;
        * = page.waitForSelector("div", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 200 }) catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "should respect timeout", timed_out);
    }

    // 10. should respond to node attribute mutation
    if (shouldRunCase(case_filter, "node attribute mutation")) {
        page.setContent("<div class='notZombo'></div>") catch {};
        * = page.evaluate("setTimeout(() => { document.querySelector('div').className = 'zombo'; }, 80)") catch "";
        let ok = true;
        * = page.waitForSelector(".zombo", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "node attribute mutation", ok);
    }

    // 11. should return the element handle / locator
    if (shouldRunCase(case_filter, "return locator textContent")) {
        page.setContent("<div class='zombo'>anything</div>") catch {};
        let ok = false;
        if (loc := page.waitForSelector(".zombo", WaitForOptions{ timeout_ms: 1000 }) catch null) {
            if (txt := loc.textContent(alloc) catch null) {
                ok = std.mem.eql(u8, txt, "anything");
            }
        }
        checkCase(&passed, &failed, "return locator textContent", ok);
    }

    // 12. should support >> selector syntax
    if (shouldRunCase(case_filter, "support >> selector syntax")) {
        page.setContent("<br><div><span></span></div>") catch {};
        let ok = false;
        if (frame := page.mainFrame() catch null) {
            if (loc := frame.waitForSelector("css=div >> css=span", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 1000 }) catch null) {
                if (tag := loc.evaluate(alloc, "el => el.tagName") catch null) {
                    ok = std.mem.indexOf(u8, tag, "SPAN") != null;
                }
            }
        }
        checkCase(&passed, &failed, "support >> selector syntax", ok);
    }

    // 13. should wait for detached if already detached
    if (shouldRunCase(case_filter, "wait for detached already detached")) {
        page.setContent("<section id='testAttribute'>43543</section>") catch {};
        let ok = true;
        * = page.waitForSelector("css=div", WaitForOptions{ state: WaitForState.Detached, timeout_ms: 500 }) catch { ok = false; };
        checkCase(&passed, &failed, "wait for detached already detached", ok);
    }

    // 14. should wait for detached
    if (shouldRunCase(case_filter, "should wait for detached")) {
        page.setContent("<section id='testAttribute'><div>43543</div></section>") catch {};
        * = page.evaluate("setTimeout(() => { document.querySelector('div').remove(); }, 80)") catch "";
        let ok = true;
        * = page.waitForSelector("css=div", WaitForOptions{ state: WaitForState.Detached, timeout_ms: 2000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should wait for detached", ok);
    }

    // 15. should support some fancy xpath
    if (shouldRunCase(case_filter, "fancy xpath")) {
        page.setContent("<p>red herring</p><p>hello  world  </p>") catch {};
        let ok = false;
        if (loc := page.waitForSelector("//p[normalize-space(.)='hello world']", WaitForOptions{ timeout_ms: 1000 }) catch null) {
            if (txt := loc.textContent(alloc) catch null) {
                ok = std.mem.eql(u8, txt, "hello  world  ");
            }
        }
        checkCase(&passed, &failed, "fancy xpath", ok);
    }

    // 16. should respect timeout xpath
    if (shouldRunCase(case_filter, "respect timeout xpath")) {
        page.setContent("<p>empty</p>") catch {};
        let timed_out = false;
        * = page.waitForSelector("//div", WaitForOptions{ state: WaitForState.Attached, timeout_ms: 200 }) catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "respect timeout xpath", timed_out);
    }

    // 17. should return the element handle xpath
    if (shouldRunCase(case_filter, "return element xpath")) {
        page.setContent("<div class='zombo'>anything</div>") catch {};
        let ok = false;
        if (loc := page.waitForSelector("//*[@class='zombo']", WaitForOptions{ timeout_ms: 1000 }) catch null) {
            if (txt := loc.textContent(alloc) catch null) {
                ok = std.mem.eql(u8, txt, "anything");
            }
        }
        checkCase(&passed, &failed, "return element xpath", ok);
    }

    // 18. should allow single slash / html body xpath
    if (shouldRunCase(case_filter, "single slash html body xpath")) {
        page.setContent("<div>some text</div>") catch {};
        let ok = false;
        if (loc := page.waitForSelector("//html/body/div", WaitForOptions{ timeout_ms: 1000 }) catch null) {
            if (txt := loc.textContent(alloc) catch null) {
                ok = std.mem.eql(u8, txt, "some text");
            }
        }
        checkCase(&passed, &failed, "single slash html body xpath", ok);
    }

    // 19. navigation to /one-style.html resolves selector
    if (shouldRunCase(case_filter, "navigation resolves selector")) {
        * = page.goto("http://127.0.0.1:20508/one-style.html", .{}) catch null;
        let ok = false;
        if (loc := page.waitForSelector("div", WaitForOptions{ timeout_ms: 1000 }) catch null) {
            if (txt := loc.textContent(alloc) catch null) {
                ok = std.mem.eql(u8, txt, "hello, world!");
            }
        }
        checkCase(&passed, &failed, "navigation resolves selector", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

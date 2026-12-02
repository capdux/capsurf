import { chromium, Browser, Page, LaunchOptions, GotoOptions, ClickOptions, Frame, PlaywrightError } from "playwright";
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
        std.debug.print("[page_click] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_click] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(20503);
    if (!srv.start()) {
        std.debug.print("[page_click] mini_http start failed on 20503\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    const button_url = "http://127.0.0.1:20503/input/button.html";
    const cross_button_url = "http://localhost:20503/input/button.html";
    const checkbox_url = "http://127.0.0.1:20503/input/checkbox.html";
    const scrollable_url = "http://127.0.0.1:20503/input/scrollable.html";
    const rotated_url = "http://127.0.0.1:20503/input/rotatedButton.html";
    const wrapped_url = "http://127.0.0.1:20503/wrappedlink.html";
    const offscreen_url = "http://127.0.0.1:20503/offscreenbuttons.html";
    const empty_url = "http://127.0.0.1:20503/empty.html";
    const one_frame_url = "http://127.0.0.1:20503/frames/one-frame.html";

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_click] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_click] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should click the button @smoke
    if (shouldRunCase(case_filter, "should click the button")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        page.click("button") catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should click the button", evalContains(res, "Clicked"));
    }

    // 2. should click svg
    if (shouldRunCase(case_filter, "should click svg")) {
        page.setContent("<svg height=\"100\" width=\"100\"><circle onclick=\"window.__CLICKED=42\" cx=\"50\" cy=\"50\" r=\"40\" stroke=\"black\" stroke-width=\"3\" fill=\"red\" /></svg>") catch {};
        page.click("circle") catch {};
        const res = page.evaluate("window.__CLICKED") catch "";
        checkCase(&passed, &failed, "should click svg", evalContains(res, "42"));
    }

    // 3. should click the button if window.Node is removed
    if (shouldRunCase(case_filter, "should click the button if window.Node is removed")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        * = page.evaluate("delete window.Node") catch "";
        page.click("button") catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should click the button if window.Node is removed", evalContains(res, "Clicked"));
    }

    // 4. should click on a span with an inline element inside
    if (shouldRunCase(case_filter, "should click on a span with an inline element inside")) {
        page.setContent("<style>span::before { content: 'q'; }</style><span onclick='window.CLICKED=42'></span>") catch {};
        page.click("span") catch {};
        const res = page.evaluate("window.CLICKED") catch "";
        checkCase(&passed, &failed, "should click on a span with an inline element inside", evalContains(res, "42"));
    }

    // 5. should click the aligned 1x1 div
    if (shouldRunCase(case_filter, "should click the aligned 1x1 div")) {
        page.setContent("<div style=\"width: 1px; height: 1px;\" onclick=\"window.__clicked = true\"></div>") catch {};
        page.click("div") catch {};
        const res = page.evaluate("window.__clicked") catch "";
        checkCase(&passed, &failed, "should click the aligned 1x1 div", evalContains(res, "true"));
    }

    // 6. should click the half-aligned 1x1 div
    if (shouldRunCase(case_filter, "should click the half-aligned 1x1 div")) {
        page.setContent("<div style=\"margin-left: 20.5px; margin-top: 11.5px; width: 1px; height: 1px;\" onclick=\"window.__clicked = true\"></div>") catch {};
        page.click("div") catch {};
        const res = page.evaluate("window.__clicked") catch "";
        checkCase(&passed, &failed, "should click the half-aligned 1x1 div", evalContains(res, "true"));
    }

    // 7. should click the unaligned 1x1 div v1..v4
    if (shouldRunCase(case_filter, "should click the unaligned 1x1 div")) {
        let ok = true;
        page.setContent("<div style=\"margin-left: 20.23px; margin-top: 11.65px; width: 1px; height: 1px;\" onclick=\"window.__clicked = true\"></div>") catch {};
        page.click("div") catch {};
        if (!evalContains(page.evaluate("window.__clicked") catch "", "true")) ok = false;

        page.setContent("<div style=\"margin-left: 20.68px; margin-top: 11.13px; width: 1px; height: 1px;\" onclick=\"window.__clicked = true\"></div>") catch {};
        page.click("div") catch {};
        if (!evalContains(page.evaluate("window.__clicked") catch "", "true")) ok = false;

        page.setContent("<div style=\"margin-left: 20.68px; margin-top: 11.52px; width: 1px; height: 1px;\" onclick=\"window.__clicked = true\"></div>") catch {};
        page.click("div") catch {};
        if (!evalContains(page.evaluate("window.__clicked") catch "", "true")) ok = false;

        page.setContent("<div style=\"margin-left: 20.15px; margin-top: 11.24px; width: 1px; height: 1px;\" onclick=\"window.__clicked = true\"></div>") catch {};
        page.click("div") catch {};
        if (!evalContains(page.evaluate("window.__clicked") catch "", "true")) ok = false;

        checkCase(&passed, &failed, "should click the unaligned 1x1 div", ok);
    }

    // 8. should click the button after navigation
    if (shouldRunCase(case_filter, "should click the button after navigation")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        page.click("button") catch {};
        * = page.goto(button_url, GotoOptions{}) catch {};
        page.click("button") catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should click the button after navigation", evalContains(res, "Clicked"));
    }

    // 9. should click the button after a cross origin navigation
    if (shouldRunCase(case_filter, "should click the button after a cross origin navigation")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        page.click("button") catch {};
        * = page.goto(cross_button_url, GotoOptions{}) catch {};
        page.click("button") catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should click the button after a cross origin navigation", evalContains(res, "Clicked"));
    }

    // 10. should click when one of inline box children is outside of viewport
    if (shouldRunCase(case_filter, "should click when one of inline box children is outside of viewport")) {
        page.setContent("<style>i { position: absolute; top: -1000px; }</style><span onclick='window.CLICKED = 42;'><i>woof</i><b>doggo</b></span>") catch {};
        page.click("span") catch {};
        const res = page.evaluate("window.CLICKED") catch "";
        checkCase(&passed, &failed, "should click when one of inline box children is outside of viewport", evalContains(res, "42"));
    }

    // 11. should click offscreen buttons
    if (shouldRunCase(case_filter, "should click offscreen buttons")) {
        * = page.goto(offscreen_url, GotoOptions{}) catch {};
        * = page.evaluate("window.__offscreen_logs = []; const __origLog = console.log; console.log = (...a) => { window.__offscreen_logs.push(a.join(' ')); if (__origLog) __origLog(...a); };") catch "";
        let i: u32 = 0;
        while (i < 11) : (i += 1) {
            let sel_buf: [32]u8 = undefined;
            const sel = std.fmt.bufPrint(&sel_buf, "#btn{d}", .{i}) catch "#btn0";
            page.clickWithOptions(sel, ClickOptions{ timeout_ms: 500 }) catch {};
        }
        const res = page.evaluate("window.__offscreen_logs.join('\\n')") catch "";
        checkCase(&passed, &failed, "should click offscreen buttons", evalContains(res, "button #10 clicked"));
    }

    // 12. should waitFor visible when already visible
    if (shouldRunCase(case_filter, "should waitFor visible when already visible")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        page.click("button") catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should waitFor visible when already visible", evalContains(res, "Clicked"));
    }

    // 13. should not wait with force
    if (shouldRunCase(case_filter, "should not wait with force")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        * = page.evaluate("document.querySelector('button').style.display = 'none'") catch "";
        let ok = true;
        page.clickWithOptions("button", ClickOptions{ force: true }) catch { ok = false; };
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should not wait with force", ok && !evalContains(res, "Clicked"));
    }

    // 14. should waitFor display:none to be gone
    if (shouldRunCase(case_filter, "should waitFor display:none to be gone")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        * = page.evaluate("document.querySelector('button').style.display = 'none'") catch "";
        * = page.evaluate("setTimeout(() => { document.querySelector('button').style.display = 'block'; }, 150)") catch "";
        page.clickWithOptions("button", ClickOptions{ timeout_ms: 2000 }) catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should waitFor display:none to be gone", evalContains(res, "Clicked"));
    }

    // 15. should waitFor visibility:hidden to be gone
    if (shouldRunCase(case_filter, "should waitFor visibility:hidden to be gone")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        * = page.evaluate("document.querySelector('button').style.visibility = 'hidden'") catch "";
        * = page.evaluate("setTimeout(() => { document.querySelector('button').style.visibility = 'visible'; }, 150)") catch "";
        page.clickWithOptions("button", ClickOptions{ timeout_ms: 2000 }) catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should waitFor visibility:hidden to be gone", evalContains(res, "Clicked"));
    }

    // 16. should click wrapped links
    if (shouldRunCase(case_filter, "should click wrapped links")) {
        * = page.goto(wrapped_url, GotoOptions{}) catch {};
        page.click("a") catch {};
        const res = page.evaluate("window.__clicked") catch "";
        checkCase(&passed, &failed, "should click wrapped links", evalContains(res, "true"));
    }

    // 17. should click on checkbox input and toggle
    if (shouldRunCase(case_filter, "should click on checkbox input and toggle")) {
        * = page.goto(checkbox_url, GotoOptions{}) catch {};
        const r0 = page.evaluate("result.check") catch "";
        page.click("input#agree") catch {};
        const r1 = page.evaluate("result.check") catch "";
        page.click("input#agree") catch {};
        const r2 = page.evaluate("result.check") catch "";
        checkCase(&passed, &failed, "should click on checkbox input and toggle", evalContains(r0, "null") && evalContains(r1, "true") && evalContains(r2, "false"));
    }

    // 18. should click on checkbox label and toggle
    if (shouldRunCase(case_filter, "should click on checkbox label and toggle")) {
        * = page.goto(checkbox_url, GotoOptions{}) catch {};
        page.click("label[for=\"agree\"]") catch {};
        const r1 = page.evaluate("result.check") catch "";
        page.click("label[for=\"agree\"]") catch {};
        const r2 = page.evaluate("result.check") catch "";
        checkCase(&passed, &failed, "should click on checkbox label and toggle", evalContains(r1, "true") && evalContains(r2, "false"));
    }

    // 19. should scroll and click the button
    if (shouldRunCase(case_filter, "should scroll and click the button")) {
        * = page.goto(scrollable_url, GotoOptions{}) catch {};
        page.clickWithOptions("#button-5", ClickOptions{ timeout_ms: 1000 }) catch {};
        const r1 = page.evaluate("document.querySelector('#button-5').textContent") catch "";
        page.clickWithOptions("#button-80", ClickOptions{ timeout_ms: 1000 }) catch {};
        const r2 = page.evaluate("document.querySelector('#button-80').textContent") catch "";
        checkCase(&passed, &failed, "should scroll and click the button", evalContains(r1, "clicked") && evalContains(r2, "clicked"));
    }

    // 20. should double click the button
    if (shouldRunCase(case_filter, "should double click the button")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        * = page.evaluate("window.double = false; document.querySelector('button').addEventListener('dblclick', () => { window.double = true; });") catch "";
        page.dblclick("button") catch {};
        const r1 = page.evaluate("window.double") catch "";
        const r2 = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should double click the button", evalContains(r1, "true") && evalContains(r2, "Clicked"));
    }

    // 21. should click a partially obscured button
    if (shouldRunCase(case_filter, "should click a partially obscured button")) {
        * = page.goto(button_url, GotoOptions{}) catch {};
        * = page.evaluate("const d = document.createElement('div'); d.style.position = 'fixed'; d.style.left = '0'; d.style.top = '0'; d.style.width = '5px'; d.style.height = '5px'; document.body.appendChild(d);") catch "";
        page.click("button") catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should click a partially obscured button", evalContains(res, "Clicked"));
    }

    // 22. should click a rotated button
    if (shouldRunCase(case_filter, "should click a rotated button")) {
        * = page.goto(rotated_url, GotoOptions{}) catch {};
        page.click("button") catch {};
        const res = page.evaluate("result") catch "";
        checkCase(&passed, &failed, "should click a rotated button", evalContains(res, "Clicked"));
    }

    // 23. should click links which cause navigation
    if (shouldRunCase(case_filter, "should click links which cause navigation")) {
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<a href=\"{s}\">empty.html</a>", .{empty_url}) catch "";
        page.setContent(html) catch {};
        page.click("a") catch {};
        page.waitForTimeout(100) catch {};
        checkCase(&passed, &failed, "should click links which cause navigation", std.mem.eql(u8, page.url(), empty_url));
    }

    // 24. should click the button inside an iframe
    if (shouldRunCase(case_filter, "should click the button inside an iframe")) {
        * = page.goto(one_frame_url, GotoOptions{}) catch {};
        let ok = false;
        if (frames := page.frames(alloc) catch null) {
            if (frames.len >= 2) {
                const fr: *Frame = frames[1];
                * = fr.goto(button_url, "") catch {};
                fr.click("button") catch {};
                const res = fr.evaluate("result") catch "";
                ok = evalContains(res, "Clicked");
            }
        }
        checkCase(&passed, &failed, "should click the button inside an iframe", ok);
    }

    // 25. should wait for button to be enabled
    if (shouldRunCase(case_filter, "should wait for button to be enabled")) {
        page.setContent("<button onclick=\"window.__CLICKED=true\" disabled><span>Click target</span></button>") catch {};
        * = page.evaluate("setTimeout(() => { document.querySelector('button').disabled = false; }, 150)") catch "";
        page.clickWithOptions("text=Click target", ClickOptions{ timeout_ms: 2000 }) catch {};
        const res = page.evaluate("window.__CLICKED") catch "";
        checkCase(&passed, &failed, "should wait for button to be enabled", evalContains(res, "true"));
    }

    // 26. should click disabled div
    if (shouldRunCase(case_filter, "should click disabled div")) {
        page.setContent("<div onclick=\"window.__clickCount = (window.__clickCount || 0) + 1\" disabled>Click me</div>") catch {};
        page.click("div") catch {};
        const res = page.evaluate("window.__clickCount") catch "";
        checkCase(&passed, &failed, "should click disabled div", evalContains(res, "1"));
    }

    // 27. should click zero-sized input by label
    if (shouldRunCase(case_filter, "should click zero-sized input by label")) {
        page.setContent("<label for=\"chk\">Click me</label><input id=\"chk\" type=\"checkbox\" style=\"width:0;height:0;opacity:0\">") catch {};
        page.click("label") catch {};
        const res = page.evaluate("document.getElementById('chk').checked") catch "";
        checkCase(&passed, &failed, "should click zero-sized input by label", evalContains(res, "true"));
    }

    // 28. should climb dom for inner label with pointer-events:none
    if (shouldRunCase(case_filter, "should climb dom for inner label with pointer-events:none")) {
        page.setContent("<button onclick=\"window.__CLICKED=true\"><label style=\"pointer-events:none\">Click me</label></button>") catch {};
        page.click("label") catch {};
        const res = page.evaluate("window.__CLICKED") catch "";
        checkCase(&passed, &failed, "should climb dom for inner label with pointer-events:none", evalContains(res, "true"));
    }

    // 29. should climb up to [role=button]
    if (shouldRunCase(case_filter, "should climb up to [role=button]")) {
        page.setContent("<div role=\"button\" onclick=\"window.__CLICKED=true\"><span style=\"pointer-events:none\">Click me</span></div>") catch {};
        page.click("span") catch {};
        const res = page.evaluate("window.__CLICKED") catch "";
        checkCase(&passed, &failed, "should climb up to [role=button]", evalContains(res, "true"));
    }

    // 30. should climb up to a anchor
    if (shouldRunCase(case_filter, "should climb up to a anchor")) {
        page.setContent("<a href=\"#clicked\" onclick=\"window.__CLICKED=true\"><span style=\"pointer-events:none\">Click me</span></a>") catch {};
        page.click("span") catch {};
        const res = page.evaluate("window.__CLICKED") catch "";
        checkCase(&passed, &failed, "should climb up to a anchor", evalContains(res, "true"));
    }

    // 31. should climb up to a [role=link]
    if (shouldRunCase(case_filter, "should climb up to a [role=link]")) {
        page.setContent("<div role=\"link\" onclick=\"window.__CLICKED=true\"><span style=\"pointer-events:none\">Click me</span></div>") catch {};
        page.click("span") catch {};
        const res = page.evaluate("window.__CLICKED") catch "";
        checkCase(&passed, &failed, "should climb up to a [role=link]", evalContains(res, "true"));
    }

    // 32. should click into shadow root with slotted div
    if (shouldRunCase(case_filter, "should click into shadow root with slotted div")) {
        page.setContent("<div id=\"host\"><div id=\"slotted\" onclick=\"window.__CLICKED=true\">Slotted</div></div><script>const sr = document.getElementById('host').attachShadow({mode:'open'}); sr.innerHTML = '<slot></slot>';</script>") catch {};
        page.clickWithOptions("#slotted", ClickOptions{ timeout_ms: 1500 }) catch {};
        const res = page.evaluate("window.__CLICKED") catch "";
        checkCase(&passed, &failed, "should click into shadow root with slotted div", evalContains(res, "true"));
    }

    // 33. should click shadow root button
    if (shouldRunCase(case_filter, "should click shadow root button")) {
        page.setContent("<div id=\"host\"></div><script>const sr = document.getElementById('host').attachShadow({mode:'open'}); sr.innerHTML = '<button onclick=\"window.__SR_CLICKED=true\">Shadow</button>';</script>") catch {};
        page.clickWithOptions("button", ClickOptions{ timeout_ms: 1500 }) catch {};
        const res = page.evaluate("window.__SR_CLICKED") catch "";
        checkCase(&passed, &failed, "should click shadow root button", evalContains(res, "true"));
    }

    // 34. should fail when obscured and short timeout
    if (shouldRunCase(case_filter, "should fail when obscured")) {
        page.setContent("<button id=\"b\" onclick=\"window.__OBS=true\">Click</button><div style=\"position:fixed;inset:0;background:rgba(0,0,0,0.5)\"></div>") catch {};
        let timed_out = false;
        page.clickWithOptions("#b", ClickOptions{ timeout_ms: 250 }) catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "should fail when obscured", timed_out);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

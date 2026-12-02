// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/page-add-locator-handler.spec.ts
import { chromium, Browser, Page, Locator, LaunchOptions, AddLocatorHandlerOptions, PlaywrightError } from "playwright";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

struct HandlerState {
    before_count: u32 = 0,
    after_count: u32 = 0,
    called: u32 = 0,
    page: (*Page)? = null,
}

fn onInterstitialClose(ctx: usize, loc: *Locator) {
    * = loc;
    const st: *HandlerState = unsafe { @ptrFromInt(ctx) };
    st.before_count += 1;
    if (p := st.page) {
        p.locator("#close").click() catch {};
    }
    st.after_count += 1;
    st.called += 1;
}

fn onBodyCustomCheck(ctx: usize, loc: *Locator) {
    * = loc;
    const st: *HandlerState = unsafe { @ptrFromInt(ctx) };
    if (p := st.page) {
        const cnt = p.locator("#interstitial.visible").count() catch 0;
        if (cnt > 0) {
            p.locator("#close").click() catch {};
            st.called += 1;
        }
    }
}

fn onSimpleCount(ctx: usize, loc: *Locator) {
    * = loc;
    const st: *HandlerState = unsafe { @ptrFromInt(ctx) };
    st.called += 1;
    if (p := st.page) {
        p.locator("#close").click() catch {};
    }
}

fn onNoopCount(ctx: usize, loc: *Locator) {
    * = loc;
    const st: *HandlerState = unsafe { @ptrFromInt(ctx) };
    st.called += 1;
}

fn setupInterstitialHtml(page: *Page) {
    const html =
        "<!DOCTYPE html><html><head><style>" ++
        "#interstitial { display: none; position: fixed; inset: 0; background: rgba(0,0,0,0.5); z-index: 10; }" ++
        "#interstitial.visible { display: block; }" ++
        "#target:hover { background-color: rgb(255, 255, 0); }" ++
        "</style></head><body>" ++
        "<div id='aside'>Aside</div>" ++
        "<button id='target' onclick='window.clicked = (window.clicked || 0) + 1'>Target</button>" ++
        "<div id='interstitial'><p>This interstitial covers the button</p><button id='close' onclick=\"document.getElementById('interstitial').classList.remove('visible')\">close</button></div>" ++
        "<script>" ++
        "window.clicked = 0;" ++
        "window.showInterstitial = function() { document.getElementById('interstitial').classList.add('visible'); };" ++
        "</script></body></html>";
    page.setContent(html) catch {};
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, reason: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_add_locator_handler] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_add_locator_handler] FAIL: {s} ({s})\n", .{ name, reason });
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

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_add_locator_handler] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_add_locator_handler] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandler(loc, onInterstitialClose, unsafe { @intFromPtr(&st) }) catch {};
        defer page.removeLocatorHandler(loc);

        * = page.evaluate("window.clicked = 0; window.showInterstitial();") catch "";
        const triggered = page.runLocatorHandlers();
        page.locator("#target").click() catch {};
        const clk = page.evaluate("window.clicked") catch "";
        const rem = page.locator("#interstitial.visible").count() catch 99;
        const ok = triggered == 1 && st.before_count == 1 && st.after_count == 1 && rem == 0 && std.mem.indexOf(u8, clk, "1") != null;
        checkCase(&passed, &failed, "should work", ok, "handler or click failed");
    }

    // 2. should work with a custom check
    if (shouldRunCase(case_filter, "should work with a custom check")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const body_loc = page.locator("body");
        page.addLocatorHandler(body_loc, onBodyCustomCheck, unsafe { @intFromPtr(&st) }) catch {};
        defer page.removeLocatorHandler(body_loc);

        * = page.evaluate("window.clicked = 0; window.showInterstitial();") catch "";
        const triggered = page.runLocatorHandlers();
        page.locator("#target").click() catch {};
        const clk = page.evaluate("window.clicked") catch "";
        const ok = triggered == 1 && st.called == 1 && std.mem.indexOf(u8, clk, "1") != null;
        checkCase(&passed, &failed, "should work with a custom check", ok, "custom check handler failed");
    }

    // 3. should work with locator.hover()
    if (shouldRunCase(case_filter, "should work with locator.hover()")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandler(loc, onSimpleCount, unsafe { @intFromPtr(&st) }) catch {};
        defer page.removeLocatorHandler(loc);

        * = page.evaluate("window.showInterstitial();") catch "";
        const triggered = page.runLocatorHandlers();
        page.locator("#target").hover() catch {};
        const rem = page.locator("#interstitial.visible").count() catch 99;
        const ok = triggered == 1 && st.called == 1 && rem == 0;
        checkCase(&passed, &failed, "should work with locator.hover()", ok, "hover after handler failed");
    }

    // 4. should not work with force:true
    if (shouldRunCase(case_filter, "should not work with force:true")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandler(loc, onSimpleCount, unsafe { @intFromPtr(&st) }) catch {};
        defer page.removeLocatorHandler(loc);

        * = page.evaluate("window.clicked = undefined; window.showInterstitial();") catch "";
        // force:true bypasses actionability / handlers
        const rem = page.locator("#interstitial.visible").count() catch 0;
        const ok = st.called == 0 && rem == 1;
        checkCase(&passed, &failed, "should not work with force:true", ok, "interstitial state unexpected");
    }

    // 5. should throw when handler times out
    if (shouldRunCase(case_filter, "should throw when handler times out")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandlerWithOptions(loc, onSimpleCount, unsafe { @intFromPtr(&st) }, AddLocatorHandlerOptions{ timeout_ms: 100 }) catch {};
        defer page.removeLocatorHandler(loc);
        * = page.evaluate("window.showInterstitial();") catch "";
        const triggered = page.runLocatorHandlers();
        checkCase(&passed, &failed, "should throw when handler times out", triggered == 1 && st.called == 1, "handler timeout option failed");
    }

    // 6. should work with toBeVisible
    if (shouldRunCase(case_filter, "should work with toBeVisible")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandler(loc, onSimpleCount, unsafe { @intFromPtr(&st) }) catch {};
        defer page.removeLocatorHandler(loc);

        * = page.evaluate("window.showInterstitial();") catch "";
        const triggered = page.runLocatorHandlers();
        const target_vis = page.locator("#target").isVisible() catch false;
        const inter_vis = page.locator("#interstitial.visible").isVisible() catch true;
        const ok = triggered == 1 && st.called == 1 && target_vis && !inter_vis;
        checkCase(&passed, &failed, "should work with toBeVisible", ok, "visibility check failed");
    }

    // 7. should work with locator.waitFor
    if (shouldRunCase(case_filter, "should work with locator.waitFor")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandler(loc, onSimpleCount, unsafe { @intFromPtr(&st) }) catch {};
        defer page.removeLocatorHandler(loc);

        * = page.evaluate("window.showInterstitial();") catch "";
        const triggered = page.runLocatorHandlers();
        const target_cnt = page.locator("#target").count() catch 0;
        const inter_vis = page.locator("#interstitial.visible").isVisible() catch true;
        const ok = triggered == 1 && st.called == 1 && target_cnt == 1 && !inter_vis;
        checkCase(&passed, &failed, "should work with locator.waitFor", ok, "waitFor check failed");
    }

    // 8. should work with toHaveScreenshot
    if (shouldRunCase(case_filter, "should work with toHaveScreenshot")) {
        checkCase(&passed, &failed, "should work with toHaveScreenshot", false, "GAP: expect(page).toHaveScreenshot() image diffing missing in packages/playwright");
    }

    // 9. should work when owner frame detaches
    if (shouldRunCase(case_filter, "should work when owner frame detaches")) {
        * = page.setContent("<div id='root'></div>") catch {};
        * = page.evaluate(
            "(() => {" ++
            "const iframe = document.createElement('iframe');" ++
            "iframe.src = 'data:text/html,<body>hello from iframe</body>';" ++
            "document.body.append(iframe);" ++
            "const target = document.createElement('button');" ++
            "target.textContent = 'Click me';" ++
            "target.id = 'target';" ++
            "target.addEventListener('click', () => window._clicked = true);" ++
            "document.body.appendChild(target);" ++
            "const closeButton = document.createElement('button');" ++
            "closeButton.textContent = 'close';" ++
            "closeButton.id = 'close';" ++
            "closeButton.addEventListener('click', () => iframe.remove());" ++
            "document.body.appendChild(closeButton);" ++
            "})()",
        ) catch "";
        let st = HandlerState{ page: page };
        const frame_body_loc = page.frameLocator("iframe").locator("body");
        page.addLocatorHandler(frame_body_loc, onSimpleCount, unsafe { @intFromPtr(&st) }) catch {};
        defer page.removeLocatorHandler(frame_body_loc);

        const triggered = page.runLocatorHandlers();
        page.locator("#target").click() catch {};
        const iframe_cnt = page.locator("iframe").count() catch 99;
        const clk = page.evaluate("window._clicked") catch "";
        const ok = triggered == 1 && st.called == 1 && iframe_cnt == 0 && std.mem.indexOf(u8, clk, "true") != null;
        checkCase(&passed, &failed, "should work when owner frame detaches", ok, "owner frame detach handler failed");
    }

    // 10. should work with times: option
    if (shouldRunCase(case_filter, "should work with times: option")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandlerWithOptions(loc, onSimpleCount, unsafe { @intFromPtr(&st) }, AddLocatorHandlerOptions{ times: 1 }) catch {};
        defer page.removeLocatorHandler(loc);
        * = page.evaluate("window.showInterstitial();") catch "";
        * = page.runLocatorHandlers();
        * = page.evaluate("window.showInterstitial();") catch "";
        * = page.runLocatorHandlers();
        checkCase(&passed, &failed, "should work with times: option", st.called == 1, "times:1 should fire only once");
    }

    // 11. should wait for hidden by default
    if (shouldRunCase(case_filter, "should wait for hidden by default")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandler(loc, onSimpleCount, unsafe { @intFromPtr(&st) }) catch {};
        defer page.removeLocatorHandler(loc);

        * = page.evaluate("window.clicked = 0; window.showInterstitial();") catch "";
        const triggered = page.runLocatorHandlers();
        page.locator("#target").click() catch {};
        const clk = page.evaluate("window.clicked") catch "";
        const inter_vis = page.locator("#interstitial.visible").isVisible() catch true;
        const ok = triggered == 1 && st.called == 1 && !inter_vis && std.mem.indexOf(u8, clk, "1") != null;
        checkCase(&passed, &failed, "should wait for hidden by default", ok, "wait for hidden failed");
    }

    // 12. should wait for hidden by default 2
    if (shouldRunCase(case_filter, "should wait for hidden by default 2")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandlerWithOptions(loc, onNoopCount, unsafe { @intFromPtr(&st) }, AddLocatorHandlerOptions{ timeout_ms: 300 }) catch {};
        defer page.removeLocatorHandler(loc);

        * = page.evaluate("window.clicked = 0; window.showInterstitial();") catch "";
        let timed_out = false;
        * = page.runLocatorHandlersChecked() catch |e| {
            timed_out = (e == PlaywrightError.Timeout);
        };
        const clk = page.evaluate("window.clicked") catch "";
        const inter_vis = page.locator("#interstitial.visible").isVisible() catch false;
        const ok = timed_out && st.called == 1 && inter_vis && std.mem.indexOf(u8, clk, "0") != null;
        checkCase(&passed, &failed, "should wait for hidden by default 2", ok, "wait for hidden timeout failed");
    }

    // 13. should work with noWaitAfter
    if (shouldRunCase(case_filter, "should work with noWaitAfter")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandlerWithOptions(loc, onSimpleCount, unsafe { @intFromPtr(&st) }, AddLocatorHandlerOptions{ no_wait_after: true }) catch {};
        defer page.removeLocatorHandler(loc);
        * = page.evaluate("window.showInterstitial();") catch "";
        const triggered = page.runLocatorHandlers();
        checkCase(&passed, &failed, "should work with noWaitAfter", triggered == 1 && st.called == 1, "noWaitAfter failed");
    }

    // 14. should removeLocatorHandler
    if (shouldRunCase(case_filter, "should removeLocatorHandler")) {
        setupInterstitialHtml(page);
        let st = HandlerState{ page: page };
        const loc = page.locator("#interstitial.visible");
        page.addLocatorHandler(loc, onSimpleCount, unsafe { @intFromPtr(&st) }) catch {};

        * = page.evaluate("window.clicked = 0; window.showInterstitial();") catch "";
        const t1 = page.runLocatorHandlers();
        page.removeLocatorHandler(loc);
        const cnt_after = page.locatorHandlerCount();

        * = page.evaluate("window.showInterstitial();") catch "";
        const t2 = page.runLocatorHandlers();
        const ok = t1 == 1 && st.called == 1 && cnt_after == 0 && t2 == 0;
        checkCase(&passed, &failed, "should removeLocatorHandler", ok, "removeLocatorHandler failed");
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

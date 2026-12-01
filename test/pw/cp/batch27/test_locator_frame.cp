import { chromium, Browser, Page, LaunchOptions, GotoOptions, Locator, FrameLocator, expect, WaitForOptions, WaitForState, ActionabilityOptions } from "playwright";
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
        std.debug.print("[locator_frame] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_frame] FAIL: {s}\n", .{name});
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

    const http_port: u16 = port + 100;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[locator_frame] http server start failed on {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let f_empty_buf: [128]u8 = undefined;
    const frame_empty_url = std.fmt.bufPrint(&f_empty_buf, "http://127.0.0.1:{d}/frame/empty.html", .{http_port}) catch return SuiteResult{};
    let a_empty_buf: [128]u8 = undefined;
    const ambig_empty_url = std.fmt.bufPrint(&a_empty_buf, "http://127.0.0.1:{d}/ambig/empty.html", .{http_port}) catch return SuiteResult{};
    let c_empty_buf: [128]u8 = undefined;
    const coep_empty_url = std.fmt.bufPrint(&c_empty_buf, "http://127.0.0.1:{d}/coep/empty.html", .{http_port}) catch return SuiteResult{};

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[locator_frame] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_frame] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();
    page.default_timeout_ms = 5000;

    // 1. should work for iframe @smoke
    if (shouldRunCase(case_filter, "should work for iframe @smoke")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        const button: Locator = page.frameLocator("iframe").locator("button");
        let ok = true;
        button.waitFor(WaitForOptions{ timeout_ms: 3000 }) catch { ok = false; };
        const txt = button.innerText(alloc) catch "";
        if (!std.mem.eql(u8, txt, "Hello iframe")) ok = false;
        expect(button).withTimeout(2000).toHaveText("Hello iframe") catch { ok = false; };
        button.click() catch { ok = false; };
        checkCase(&passed, &failed, "should work for iframe @smoke", ok);
    }

    // 2. should work for nested iframe
    if (shouldRunCase(case_filter, "should work for nested iframe")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        const button: Locator = page.frameLocator("iframe").frameLocator("iframe").locator("button");
        let ok = true;
        button.waitFor(WaitForOptions{ timeout_ms: 3000 }) catch { ok = false; };
        const txt = button.innerText(alloc) catch "";
        if (!std.mem.eql(u8, txt, "Hello nested iframe")) ok = false;
        expect(button).withTimeout(2000).toHaveText("Hello nested iframe") catch { ok = false; };
        button.click() catch { ok = false; };
        checkCase(&passed, &failed, "should work for nested iframe", ok);
    }

    // 3. should work for $ and $$
    if (shouldRunCase(case_filter, "should work for $ and $$")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        let ok = true;
        const button: Locator = page.frameLocator("iframe").locator("button");
        expect(button).withTimeout(2000).toHaveText("Hello iframe") catch { ok = false; };
        const spans: Locator = page.frameLocator("iframe").locator("span");
        expect(spans).withTimeout(2000).toHaveCount(2) catch { ok = false; };
        checkCase(&passed, &failed, "should work for $ and $$", ok);
    }

    // 4. should wait for frame
    if (shouldRunCase(case_filter, "should wait for frame")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let threw = false;
        * = page.locator("body").frameLocator("iframe").locator("span").clickWithOptions(ActionabilityOptions{ timeout_ms: 500 }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should wait for frame", threw);
    }

    // 5. should wait for frame 2
    if (shouldRunCase(case_filter, "should wait for frame 2")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { window.location.href = '/frame/empty.html'; }, 200)") catch "";
        let ok = true;
        page.frameLocator("iframe").locator("button").click() catch { ok = false; };
        checkCase(&passed, &failed, "should wait for frame 2", ok);
    }

    // 6. should wait for frame to go
    if (shouldRunCase(case_filter, "should wait for frame to go")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { const f = document.querySelector('iframe'); if (f) f.remove(); }, 200)") catch "";
        let ok = true;
        expect(page.frameLocator("iframe").locator("button")).withTimeout(3000).toBeHidden() catch { ok = false; };
        checkCase(&passed, &failed, "should wait for frame to go", ok);
    }

    // 7. should not wait for frame
    if (shouldRunCase(case_filter, "should not wait for frame")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = true;
        expect(page.frameLocator("iframe").locator("span")).withTimeout(1000).toBeHidden() catch { ok = false; };
        checkCase(&passed, &failed, "should not wait for frame", ok);
    }

    // 8. should not wait for frame 2
    if (shouldRunCase(case_filter, "should not wait for frame 2")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = true;
        expect(page.frameLocator("iframe").locator("span")).not().withTimeout(1000).toBeVisible() catch { ok = false; };
        checkCase(&passed, &failed, "should not wait for frame 2", ok);
    }

    // 9. should not wait for frame 3
    if (shouldRunCase(case_filter, "should not wait for frame 3")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = true;
        expect(page.frameLocator("iframe").locator("span")).withTimeout(1000).toHaveCount(0) catch { ok = false; };
        checkCase(&passed, &failed, "should not wait for frame 3", ok);
    }

    // 10. should click in lazy iframe
    if (shouldRunCase(case_filter, "should click in lazy iframe")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { const iframe = document.createElement('iframe'); document.body.appendChild(iframe); setTimeout(() => { iframe.src = '/frame/iframe.html'; }, 200); }, 200)") catch "";
        const button: Locator = page.frameLocator("iframe").locator("button");
        let ok = true;
        button.click() catch { ok = false; };
        const txt = button.innerText(alloc) catch "";
        if (!std.mem.eql(u8, txt, "Hello iframe")) ok = false;
        expect(button).withTimeout(2000).toHaveText("Hello iframe") catch { ok = false; };
        checkCase(&passed, &failed, "should click in lazy iframe", ok);
    }

    // 11. waitFor should survive frame reattach
    if (shouldRunCase(case_filter, "waitFor should survive frame reattach")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { const old = document.querySelector('iframe'); if (old) old.remove(); const f = document.createElement('iframe'); f.src = '/frame/iframe-2.html'; document.body.appendChild(f); }, 200)") catch "";
        const button: Locator = page.frameLocator("iframe").locator("button:has-text(\"Hello nested iframe\")");
        let ok = true;
        button.waitFor(WaitForOptions{ timeout_ms: 3000 }) catch { ok = false; };
        checkCase(&passed, &failed, "waitFor should survive frame reattach", ok);
    }

    // 12. click should survive frame reattach
    if (shouldRunCase(case_filter, "click should survive frame reattach")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { const old = document.querySelector('iframe'); if (old) old.remove(); const f = document.createElement('iframe'); f.src = '/frame/iframe-2.html'; document.body.appendChild(f); }, 200)") catch "";
        const button: Locator = page.frameLocator("iframe").locator("button:has-text(\"Hello nested iframe\")");
        let ok = true;
        button.click() catch { ok = false; };
        checkCase(&passed, &failed, "click should survive frame reattach", ok);
    }

    // 13. click should survive iframe navigation
    if (shouldRunCase(case_filter, "click should survive iframe navigation")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        * = page.evaluate("setTimeout(() => { const f = document.querySelector('iframe'); if (f) f.src = '/frame/iframe-2.html'; }, 200)") catch "";
        const button: Locator = page.frameLocator("iframe").locator("button:has-text(\"Hello nested iframe\")");
        let ok = true;
        button.click() catch { ok = false; };
        checkCase(&passed, &failed, "click should survive iframe navigation", ok);
    }

    // 14. should non work for non-frame
    if (shouldRunCase(case_filter, "should non work for non-frame")) {
        page.setContent("<div></div>") catch {};
        const button: Locator = page.frameLocator("div").locator("button");
        let threw = false;
        button.waitFor(WaitForOptions{ timeout_ms: 500 }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should non work for non-frame", threw);
    }

    // 15. locator.frameLocator should work for iframe
    if (shouldRunCase(case_filter, "locator.frameLocator should work for iframe")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        const button: Locator = page.locator("body").frameLocator("iframe").locator("button");
        let ok = true;
        button.waitFor(WaitForOptions{ timeout_ms: 3000 }) catch { ok = false; };
        const txt = button.innerText(alloc) catch "";
        if (!std.mem.eql(u8, txt, "Hello iframe")) ok = false;
        expect(button).withTimeout(2000).toHaveText("Hello iframe") catch { ok = false; };
        button.click() catch { ok = false; };
        checkCase(&passed, &failed, "locator.frameLocator should work for iframe", ok);
    }

    // 16. locator.frameLocator should throw on ambiguity
    if (shouldRunCase(case_filter, "locator.frameLocator should throw on ambiguity")) {
        * = page.goto(ambig_empty_url, GotoOptions{}) catch {};
        const button: Locator = page.locator("body").frameLocator("iframe").locator("button");
        let threw = false;
        button.waitFor(WaitForOptions{ timeout_ms: 500 }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "locator.frameLocator should throw on ambiguity", threw);
    }

    // 17. locator.frameLocator should not throw on first/last/nth
    if (shouldRunCase(case_filter, "locator.frameLocator should not throw on first/last/nth")) {
        * = page.goto(ambig_empty_url, GotoOptions{}) catch {};
        let ok = true;
        const b1: Locator = page.locator("body").frameLocator("iframe").first().locator("button");
        expect(b1).withTimeout(2000).toHaveText("Hello from iframe-1.html") catch { ok = false; };
        const b2: Locator = page.locator("body").frameLocator("iframe").nth(1).locator("button");
        expect(b2).withTimeout(2000).toHaveText("Hello from iframe-2.html") catch { ok = false; };
        const b3: Locator = page.locator("body").frameLocator("iframe").last().locator("button");
        expect(b3).withTimeout(2000).toHaveText("Hello from iframe-3.html") catch { ok = false; };
        checkCase(&passed, &failed, "locator.frameLocator should not throw on first/last/nth", ok);
    }

    // 18. getBy coverage
    if (shouldRunCase(case_filter, "getBy coverage")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        const fl: FrameLocator = page.frameLocator("iframe");
        const button1: Locator = fl.getByRole("button", .{});
        const button2: Locator = fl.getByText("Hello", false);
        const button3: Locator = fl.getByTestId("buttonId");
        let ok = true;
        expect(button1).withTimeout(2000).toHaveText("Hello iframe") catch { ok = false; };
        expect(button2).withTimeout(2000).toHaveText("Hello iframe") catch { ok = false; };
        expect(button3).withTimeout(2000).toHaveText("Hello iframe") catch { ok = false; };
        const input1: Locator = fl.getByLabel("Name", false);
        expect(input1).withTimeout(2000).toHaveValue("") catch { ok = false; };
        const input2: Locator = fl.getByPlaceholder("Placeholder", false);
        expect(input2).withTimeout(2000).toHaveValue("") catch { ok = false; };
        const input3: Locator = fl.getByAltText("Alternative", false);
        expect(input3).withTimeout(2000).toHaveValue("") catch { ok = false; };
        const input4: Locator = fl.getByTitle("Title", false);
        expect(input4).withTimeout(2000).toHaveValue("") catch { ok = false; };
        checkCase(&passed, &failed, "getBy coverage", ok);
    }

    // 19. wait for hidden should succeed when frame is not in dom
    if (shouldRunCase(case_filter, "wait for hidden should succeed when frame is not in dom")) {
        * = page.goto("about:blank", GotoOptions{}) catch {};
        const button: Locator = page.frameLocator("iframe1").locator("button");
        let ok = true;
        const hidden = button.isHidden() catch false;
        if (!hidden) ok = false;
        button.waitFor(WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 1000 }) catch { ok = false; };
        button.waitFor(WaitForOptions{ state: WaitForState.Detached, timeout_ms: 1000 }) catch { ok = false; };
        let attached_threw = false;
        button.waitFor(WaitForOptions{ state: WaitForState.Attached, timeout_ms: 500 }) catch {
            attached_threw = true;
        };
        if (!attached_threw) ok = false;
        checkCase(&passed, &failed, "wait for hidden should succeed when frame is not in dom", ok);
    }

    // 20. should work with COEP/COOP/CORP isolated iframe
    if (shouldRunCase(case_filter, "should work with COEP/COOP/CORP isolated iframe")) {
        * = page.goto(coep_empty_url, GotoOptions{}) catch {};
        let ok = true;
        page.frameLocator("iframe").getByRole("button", .{}).click() catch { ok = false; };
        checkCase(&passed, &failed, "should work with COEP/COOP/CORP isolated iframe", ok);
    }

    // 21. locator.contentFrame should work
    if (shouldRunCase(case_filter, "locator.contentFrame should work")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        const loc: Locator = page.locator("iframe");
        const frame_loc: Locator = loc.contentFrame();
        const button: Locator = frame_loc.locator("button");
        let ok = true;
        const txt = button.innerText(alloc) catch "";
        if (!std.mem.eql(u8, txt, "Hello iframe")) ok = false;
        expect(button).withTimeout(2000).toHaveText("Hello iframe") catch { ok = false; };
        button.click() catch { ok = false; };
        checkCase(&passed, &failed, "locator.contentFrame should work", ok);
    }

    // 22. frameLocator.owner should work
    if (shouldRunCase(case_filter, "frameLocator.owner should work")) {
        * = page.goto(frame_empty_url, GotoOptions{}) catch {};
        const fl: FrameLocator = page.frameLocator("iframe");
        const owner_loc: Locator = fl.owner();
        let ok = true;
        expect(owner_loc).withTimeout(2000).toHaveAttribute("name", "frame1") catch { ok = false; };
        checkCase(&passed, &failed, "frameLocator.owner should work", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

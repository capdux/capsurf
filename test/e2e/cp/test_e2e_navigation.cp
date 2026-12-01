import { chromium, Browser, BrowserContext, BrowserContextOptions, Page, LaunchOptions, GotoOptions, CDPSession } from "playwright";
import { evalTrue, evalStr, checkCase } from "./e2e_helpers";

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[e2e_navigation] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();
    defer browser.close();

    const ctx: *BrowserContext = browser.newContext(BrowserContextOptions{}) catch |e| {
        std.debug.print("[e2e_navigation] newContext error: {any}\n", .{e});
        return false;
    };
    const page: *Page = ctx.newPage() catch |e| {
        std.debug.print("[e2e_navigation] newPage error: {any}\n", .{e});
        return false;
    };
    let cdp: CDPSession = ctx.newCDPSession(page) catch |e| {
        std.debug.print("[e2e_navigation] newCDPSession error: {any}\n", .{e});
        return false;
    };

    // Case 1: window-navigation feature check (no partial window.navigation stub)
    let ok1: bool = false;
    let nav1_ok = true;
    page.setContent("<script>window.__checked='skipped';if('navigation' in window && window.navigation){window.navigation.addEventListener('navigate',function(){});window.__checked='listened';}</script>") catch {
        nav1_ok = false;
    };
    if (nav1_ok) {
        ok1 = evalStr(page, "window.__checked", "skipped");
    }
    checkCase("e2e_navigation", *passed, *failed, "window-navigation-no-partial-stub", ok1);

    // Case 2: data URL navigation + title + url()
    let ok2: bool = false;
    let got_resp = true;
    const resp = page.goto("data:text/html,<title>NavOne</title><h1>One</h1>", GotoOptions{}) catch blk: {
        got_resp = false;
        break :blk undefined;
    };
    if (got_resp) {
        const u = page.url();
        const t = page.title();
        ok2 = (resp.status == 200 || resp.status == 0) && std.mem.startsWith(u8, u, "data:") && std.mem.eql(u8, t, "NavOne");
    }
    checkCase("e2e_navigation", *passed, *failed, "data-url-navigation-title-and-url", ok2);

    // Case 3: eval across navigation resets JS execution context
    let ok3: bool = false;
    let nav3a_ok = true;
    page.setContent("<title>one</title><script>window.__navMark = 42;</script>") catch {
        nav3a_ok = false;
    };
    if (nav3a_ok && evalTrue(page, "window.__navMark === 42")) {
        let nav3b_ok = true;
        page.setContent("<title>two</title>") catch {
            nav3b_ok = false;
        };
        if (nav3b_ok) {
            ok3 = evalTrue(page, "document.title === 'two' && window.__navMark === undefined");
        }
    }
    checkCase("e2e_navigation", *passed, *failed, "eval-across-navigation-resets-context", ok3);

    // Case 4: invalid URL Page.navigate returns protocol error
    let ok4: bool = false;
    const nav_res = cdp.send("Page.navigate", "{\"url\":\"asdfasdf\"}") catch "";
    if (nav_res.len == 0 || std.mem.indexOf(u8, nav_res, "error") != null || std.mem.indexOf(u8, nav_res, "Cannot navigate") != null) {
        ok4 = true;
    }
    checkCase("e2e_navigation", *passed, *failed, "invalid-url-rejects", ok4);

    // Case 5: history.pushState updates location.hash without reload
    let ok5: bool = false;
    let nav5_ok = true;
    page.setContent("<script>window.__stay = 1;</script>") catch {
        nav5_ok = false;
    };
    if (nav5_ok) {
        ok5 = evalTrue(page, "(() => { history.pushState({}, '', '#frag'); return location.hash === '#frag' && window.__stay === 1; })()");
    }
    checkCase("e2e_navigation", *passed, *failed, "history-pushstate-updates-hash", ok5);

    std.debug.print("[e2e_navigation] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}

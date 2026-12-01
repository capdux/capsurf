import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    EvaluateResult,
    LocatorScrollOptions,
    PuppeteerLocator,
    ElementHandle,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct ScrollMiscSuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn syncDom(page: *Page) {
    let d = page.querySelector("body") catch return;
    d.dispose() catch {};
}

fn tryWait(loc: *PuppeteerLocator): ElementHandle? {
    return loc.wait() catch return null;
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[locator_scroll_misc] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runLocatorScrollMiscSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): ScrollMiscSuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return ScrollMiscSuiteResult{ passed: 0, failed: 5 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return ScrollMiscSuiteResult{ passed: 0, failed: 5 };
    defer browser.deinit();

    let page = browser.newPage() catch return ScrollMiscSuiteResult{ passed: 0, failed: 5 };
    let ebuf: [256]u8 = undefined;

    // 1. Locator.scroll should work (500, 500)
    if (matchCase(case_filter, "scroll 500")) {
        let ok = false;
        page.setContent(
            "<html><body>" ++
            "<div style=\"height:500px;width:500px;overflow:scroll;\">" ++
            "<div style=\"height:1000px;width:1000px;\">test</div>" ++
            "</div></body></html>",
        ) catch {};
        syncDom(page);
        let loc = page.locator("div");
        loc.scroll(LocatorScrollOptions{ scroll_top: 500.0, scroll_left: 500.0 }) catch {};
        const r = page.evaluate("document.querySelector('div').scrollTop + ' ' + document.querySelector('div').scrollLeft", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "500 500")) ok = true;
        checkCase(ok, "1. Locator.scroll should work (500 500)", *passed, *failed);
    }

    // 2. Locator.scroll custom offsets (50, 20)
    if (matchCase(case_filter, "scroll 50")) {
        let ok = false;
        page.setContent(
            "<html><body>" ++
            "<div id=\"scr\" style=\"height:100px;width:100px;overflow:scroll;\">" ++
            "<div style=\"height:500px;width:500px;\">scroll</div>" ++
            "</div></body></html>",
        ) catch {};
        syncDom(page);
        let loc = page.locator("#scr");
        loc.scroll(LocatorScrollOptions{ scroll_top: 50.0, scroll_left: 20.0 }) catch {};
        const r = page.evaluate("document.getElementById('scr').scrollTop + ',' + document.getElementById('scr').scrollLeft", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "50,20")) ok = true;
        checkCase(ok, "2. Locator.scroll custom offsets (50, 20)", *passed, *failed);
    }

    // 3. Locator value-copy isolation (clone semantics)
    if (matchCase(case_filter, "clone semantics")) {
        const loc = page.locator("div");
        const cloned = loc.setTimeout(500);
        const ok = loc.timeout() == 30000 && cloned.timeout() == 500;
        checkCase(ok, "3. Locator value-copy isolation (clone semantics)", *passed, *failed);
    }

    // 4. Locator.wait returns valid ElementHandle
    if (matchCase(case_filter, "wait returns handle")) {
        let ok = false;
        page.setContent("<html><body><div id=\"wh\">hello</div></body></html>") catch {};
        syncDom(page);
        let loc = page.locator("#wh");
        let h_opt = tryWait(*loc);
        if (*h := h_opt) {
            if (h.nodeId() > 0) ok = true;
            h.dispose() catch {};
        }
        checkCase(ok, "4. Locator.wait returns valid ElementHandle", *passed, *failed);
    }

    // 5. Locator.wait with multiple selectors
    if (matchCase(case_filter, "multiple selectors")) {
        let ok = false;
        page.setContent("<html><body><span id=\"target\">ok</span></body></html>") catch {};
        syncDom(page);
        let loc = page.locator("#nonexistent, #target");
        let h_opt = tryWait(*loc);
        if (*h := h_opt) {
            if (h.nodeId() > 0) ok = true;
            h.dispose() catch {};
        }
        checkCase(ok, "5. Locator.wait with multiple selectors", *passed, *failed);
    }

    browser.close() catch {};
    return ScrollMiscSuiteResult{ passed: passed, failed: failed };
}

import { chromium, Browser, Page, LaunchOptions, GotoOptions, Locator, LocatorOptions, ScreenshotOptions, WaitForOptions, WaitForState, ByRoleOptions, expect } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn extractCdpValue(raw: []const u8): []const u8 {
    const key = "\"value\":";
    const idx = std.mem.indexOf(u8, raw, key) orelse return "";
    const rest = std.mem.trimStart(u8, raw[idx + key.len ..], " \t");
    if (rest.len == 0) return "";
    if (rest[0] == '"') {
        const end_q = std.mem.indexOfScalarPos(u8, rest, 1, '"') orelse return "";
        return rest[1..end_q];
    }
    let end: usize = 0;
    while (end < rest.len && rest[end] != ',' && rest[end] != '}' && rest[end] != ' ' && rest[end] != '\n') : (end += 1) {}
    return rest[0..end];
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[locator_misc_2] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_misc_2] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    const http_port: u16 = port + 4;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[locator_misc_2] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[locator_misc_2] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_misc_2] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should press @smoke
    if (shouldRunCase(case_filter, "should press")) {
        let ok = false;
        page.setContent("<input type='text' />") catch {};
        page.locator("input").press("h") catch {};
        const v = page.locator("input").inputValue(alloc) catch "";
        ok = std.mem.eql(u8, v, "h");
        checkCase(&passed, &failed, "should press @smoke", ok);
    }

    // 2. should scroll into view
    if (shouldRunCase(case_filter, "should scroll into view")) {
        let ok = false;
        let url_buf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/offscreenbuttons.html", .{http_port}) catch "";
        if (resp := (page.goto(url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                ok = true;
                let i: i32 = 0;
                while (i < 11) : (i += 1) {
                    let sel_buf: [32]u8 = undefined;
                    const sel = std.fmt.bufPrint(&sel_buf, "#btn{d}", .{i}) catch "";
                    const button = page.locator(sel);
                    const before_str = button.evaluate(alloc, "b => b.getBoundingClientRect().right - window.innerWidth") catch "";
                    const before = std.fmt.parseFloat(f64, before_str) catch -9999.0;
                    const expected: f64 = @as(f64, @floatFromInt(10 * i));
                    if (@abs(before - expected) > 1.0) {
                        ok = false;
                    }
                    button.scrollIntoViewIfNeeded() catch { ok = false; };
                    const after_str = button.evaluate(alloc, "b => b.getBoundingClientRect().right - window.innerWidth") catch "";
                    const after = std.fmt.parseFloat(f64, after_str) catch 9999.0;
                    if (after > 0.0) {
                        ok = false;
                    }
                    * = page.evaluate("window.scrollTo(0, 0)") catch "";
                }
            }
        }
        checkCase(&passed, &failed, "should scroll into view", ok);
    }

    // 3. should scroll zero-sized element into view
    if (shouldRunCase(case_filter, "should scroll zero-sized element into view")) {
        page.setContent("<div style='height:1000px'></div><div id=z style='width:0;height:0'></div>") catch {};
        const z = page.locator("#z");
        z.scrollIntoViewIfNeeded() catch {};
        const box = (z.boundingBox() catch null);
        checkCase(&passed, &failed, "should scroll zero-sized element into view", box != null);
    }

    // 4. should select textarea
    if (shouldRunCase(case_filter, "should select textarea")) {
        let ok = false;
        let url_buf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/input/textarea.html", .{http_port}) catch "";
        if (resp := (page.goto(url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                const textarea = page.locator("textarea");
                * = textarea.evaluate(alloc, "t => t.value = 'some value'") catch "";
                textarea.selectText() catch {};
                const sel_str = page.evaluate("window.getSelection().toString()") catch "";
                ok = std.mem.eql(u8, extractCdpValue(sel_str), "some value");
            }
        }
        checkCase(&passed, &failed, "should select textarea", ok);
    }

    // 5. should type
    if (shouldRunCase(case_filter, "should type")) {
        page.setContent("<input id=in>") catch {};
        page.locator("#in").typeText("hello") catch {};
        const v = page.locator("#in").inputValue(alloc) catch "";
        checkCase(&passed, &failed, "should type", std.mem.eql(u8, v, "hello"));
    }

    // 6. should pressSequentially
    if (shouldRunCase(case_filter, "should pressSequentially")) {
        page.setContent("<input id=in>") catch {};
        page.locator("#in").pressSequentially("world") catch {};
        const v = page.locator("#in").inputValue(alloc) catch "";
        checkCase(&passed, &failed, "should pressSequentially", std.mem.eql(u8, v, "world"));
    }

    // 7. should take screenshot
    if (shouldRunCase(case_filter, "should take screenshot")) {
        page.setContent("<div id=box style='width:40px;height:40px;background:red'></div>") catch {};
        const png = page.locator("#box").screenshot(ScreenshotOptions{}) catch "";
        checkCase(&passed, &failed, "should take screenshot", png.len > 0);
    }

    // 8. should return bounding box
    if (shouldRunCase(case_filter, "should return bounding box")) {
        page.setContent("<div id=box style='position:absolute;left:10px;top:20px;width:50px;height:30px'></div>") catch {};
        let ok = false;
        if (b := (page.locator("#box").boundingBox() catch null)) {
            ok = b.width == 50 && b.height == 30;
        }
        checkCase(&passed, &failed, "should return bounding box", ok);
    }

    // 9. should waitFor
    if (shouldRunCase(case_filter, "should waitFor")) {
        let ok = false;
        page.setContent("<div></div>") catch {};
        const locator = page.locator("span");
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.innerHTML = '<span>target</span>'; }, 50)") catch "";
        let waited = true;
        locator.waitFor(WaitForOptions{ timeout_ms: 3000 }) catch { waited = false; };
        if (waited) {
            let has_text = true;
            expect(locator).withTimeout(2000).toHaveText("target") catch { has_text = false; };
            ok = has_text;
        }
        checkCase(&passed, &failed, "should waitFor", ok);
    }

    // 10. should waitFor hidden
    if (shouldRunCase(case_filter, "should waitFor hidden")) {
        let ok = true;
        page.setContent("<div><span>target</span></div>") catch {};
        const locator = page.locator("span");
        * = page.evaluate("setTimeout(() => { const d = document.querySelector('div'); if (d) d.innerHTML = ''; }, 50)") catch "";
        locator.waitFor(WaitForOptions{ state: WaitForState.Hidden, timeout_ms: 3000 }) catch { ok = false; };
        checkCase(&passed, &failed, "should waitFor hidden", ok);
    }

    // 11. should combine visible with other selectors
    if (shouldRunCase(case_filter, "should combine visible with other selectors")) {
        let ok = true;
        page.setContent("<div><div class=\"item\" style=\"display: none\">Hidden data0</div><div class=\"item\">visible data1</div><div class=\"item\" style=\"display: none\">Hidden data1</div><div class=\"item\">visible data2</div><div class=\"item\" style=\"display: none\">Hidden data1</div><div class=\"item\">visible data3</div></div>") catch {};
        const locator = page.locator(".item >> visible=true").nth(1);
        expect(locator).withTimeout(2000).toHaveText("visible data2") catch { ok = false; };
        expect(page.locator(".item >> visible=true >> text=data3")).withTimeout(2000).toHaveText("visible data3") catch { ok = false; };
        checkCase(&passed, &failed, "should combine visible with other selectors", ok);
    }

    // 12. should support filter(visible)
    if (shouldRunCase(case_filter, "should support filter(visible)")) {
        page.setContent("<div><span style='display:none'>a</span><span>b</span></div>") catch {};
        const cnt = page.locator("span").filter(LocatorOptions{ visible: true }).count() catch 0;
        checkCase(&passed, &failed, "should support filter(visible)", cnt == 1);
    }

    // 13. locator.count should work with deleted Map in main world
    if (shouldRunCase(case_filter, "locator.count should work with deleted Map in main world")) {
        let ok = true;
        page.setContent("<div>empty</div>") catch {};
        * = page.evaluate("Map = 1") catch "";
        const c = page.locator("#searchResultTableDiv .x-grid3-row").count() catch 99;
        if (c != 0) ok = false;
        expect(page.locator("#searchResultTableDiv .x-grid3-row")).withTimeout(2000).toHaveCount(0) catch { ok = false; };
        checkCase(&passed, &failed, "locator.count should work with deleted Map in main world", ok);
    }

    // 14. Locator.locator() and FrameLocator.locator() should accept locator
    if (shouldRunCase(case_filter, "Locator.locator() and FrameLocator.locator() should accept locator")) {
        page.setContent("<div id=p><span class=c>ok</span></div>") catch {};
        const cnt = page.locator("#p").locatorFrom(page.locator(".c")).count() catch 0;
        checkCase(&passed, &failed, "Locator.locator() and FrameLocator.locator() should accept locator", cnt == 1);
    }

    // 15. should fill programmatically enabled textarea
    if (shouldRunCase(case_filter, "should fill programmatically enabled textarea")) {
        let ok = true;
        page.setContent("<button>Enable</button><form><textarea id=\"text\" disabled></textarea></form><script>document.querySelector('button').addEventListener('click', () => { document.querySelector('#text').disabled = false; });</script>") catch {};
        page.locator("button").click() catch { ok = false; };
        page.locator("#text").fill("Hello") catch { ok = false; };
        expect(page.locator("#text")).withTimeout(2000).toHaveValue("Hello") catch { ok = false; };
        checkCase(&passed, &failed, "should fill programmatically enabled textarea", ok);
    }

    // 16. press should throw on unknown keys
    if (shouldRunCase(case_filter, "press should throw on unknown keys")) {
        let ok = true;
        page.setContent("<input type='text' value='hello' />") catch {};
        const locator = page.getByRole("textbox", ByRoleOptions{});
        let threw1 = false;
        locator.press("NotARealKey") catch { threw1 = true; };
        if (!threw1) ok = false;
        let threw2 = false;
        locator.press("ё") catch { threw2 = true; };
        if (!threw2) ok = false;
        let threw3 = false;
        locator.press("😊") catch { threw3 = true; };
        if (!threw3) ok = false;
        checkCase(&passed, &failed, "press should throw on unknown keys", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

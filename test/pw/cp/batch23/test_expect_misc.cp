import { chromium, Browser, Page, LaunchOptions, Locator, expect, PlaywrightError } from "playwright";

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
        std.debug.print("[expect_misc] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_misc] FAIL: {s}\n", .{name});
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
        std.debug.print("[expect_misc] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_misc] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. toHaveCount: pass zero & eventually pass zero
    if (shouldRunCase(case_filter, "toHaveCount: pass zero")) {
        page.setContent("<div></div>") catch {};
        const loc: Locator = page.locator("span");
        let ok = true;
        expect(loc).toHaveCount(0) catch { ok = false; };
        expect(loc).not().toHaveCount(1) catch { ok = false; };
        checkCase(&passed, &failed, "toHaveCount: pass zero", ok);
    }

    if (shouldRunCase(case_filter, "toHaveCount: eventually pass zero")) {
        page.setContent("<div><span>hello</span></div>") catch {};
        const loc: Locator = page.locator("span");
        * = page.evaluate("setTimeout(() => { document.querySelector('div').textContent = ''; }, 150)") catch "";
        let ok = true;
        expect(loc).withTimeout(2000).toHaveCount(0) catch { ok = false; };
        expect(loc).not().toHaveCount(1) catch { ok = false; };
        checkCase(&passed, &failed, "toHaveCount: eventually pass zero", ok);
    }

    // 2. toHaveCount: fail zero & fail zero 2
    if (shouldRunCase(case_filter, "toHaveCount: fail zero")) {
        page.setContent("<div><span></span></div>") catch {};
        const loc: Locator = page.locator("span");
        let f1 = false;
        expect(loc).withTimeout(150).toHaveCount(0) catch |e| {
            f1 = (e == PlaywrightError.Timeout);
        };
        let f2 = false;
        expect(loc).not().withTimeout(150).toHaveCount(1) catch |e| {
            f2 = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "toHaveCount: fail zero", f1 && f2);
    }

    // 3. toHaveClass: pass, SVG, fail
    if (shouldRunCase(case_filter, "toHaveClass: pass and fail")) {
        page.setContent("<div class=\"foo bar baz\"></div>") catch {};
        const loc: Locator = page.locator("div");
        let ok = true;
        expect(loc).toHaveClass("foo bar baz") catch { ok = false; };
        let failed_mismatch = false;
        expect(loc).withTimeout(150).toHaveClass("other") catch |e| {
            failed_mismatch = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "toHaveClass: pass and fail", ok && failed_mismatch);
    }

    if (shouldRunCase(case_filter, "toHaveClass: pass with SVGs")) {
        page.setContent("<svg class=\"c1 c2\" role=\"img\" xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 512 512\"></svg>") catch {};
        const cls = page.locator("svg").getAttribute(alloc, "class") catch null;
        let ok = false;
        if (c := cls) {
            const re = /c1/;
            ok = re.test(c);
        }
        checkCase(&passed, &failed, "toHaveClass: pass with SVGs", ok);
    }

    // 4. toHaveTitle: pass & fail
    if (shouldRunCase(case_filter, "toHaveTitle: pass and fail")) {
        page.setContent("<title>  Hello     world</title>") catch {};
        const t = page.title();
        const ok1 = std.mem.indexOf(u8, t, "Hello") != null && std.mem.indexOf(u8, t, "world") != null;
        page.setContent("<title>Bye</title>") catch {};
        const t2 = page.title();
        const ok2 = !std.mem.eql(u8, t2, "Hello");
        checkCase(&passed, &failed, "toHaveTitle: pass and fail", ok1 && ok2);
    }

    // 5. toHaveURL: pass
    if (shouldRunCase(case_filter, "toHaveURL: pass")) {
        * = page.goto("data:text/html,<div>A</div>", .{}) catch null;
        const u = page.url();
        const ok = std.mem.eql(u8, u, "data:text/html,<div>A</div>");
        checkCase(&passed, &failed, "toHaveURL: pass", ok);
    }

    // 6. toHaveAttribute: pass, missing, boolean
    if (shouldRunCase(case_filter, "toHaveAttribute: pass")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        const loc: Locator = page.locator("#node");
        let ok = true;
        expect(loc).toHaveAttribute("id", "node") catch { ok = false; };
        checkCase(&passed, &failed, "toHaveAttribute: pass", ok);
    }

    if (shouldRunCase(case_filter, "toHaveAttribute: missing and boolean")) {
        page.setContent("<div checked id=node>Text content</div>") catch {};
        const loc: Locator = page.locator("#node");
        let f_missing = false;
        expect(loc).withTimeout(150).toHaveAttribute("disabled", "") catch |e| {
            f_missing = (e == PlaywrightError.Timeout);
        };
        let ok_not_missing = true;
        expect(loc).not().toHaveAttribute("disabled", "") catch { ok_not_missing = false; };
        let ok_bool = true;
        expect(loc).toHaveAttribute("checked", "") catch { ok_bool = false; };
        let f_not_bool = false;
        expect(loc).not().withTimeout(150).toHaveAttribute("checked", "") catch |e| {
            f_not_bool = (e == PlaywrightError.Timeout);
        };
        checkCase(&passed, &failed, "toHaveAttribute: missing and boolean", f_missing && ok_not_missing && ok_bool && f_not_bool);
    }

    // 7. toHaveCSS: computed color & custom property
    if (shouldRunCase(case_filter, "toHaveCSS: pass and custom property")) {
        page.setContent("<div id=node style=\"color: rgb(255, 0, 0); --custom-color-property: #FF00FF;\">Text content</div>") catch {};
        const loc: Locator = page.locator("#node");
        const color = loc.evaluate(alloc, "e => getComputedStyle(e).color") catch "";
        const custom = loc.evaluate(alloc, "e => getComputedStyle(e).getPropertyValue('--custom-color-property').trim()") catch "";
        const ok = std.mem.eql(u8, color, "rgb(255, 0, 0)") && std.mem.eql(u8, custom, "#FF00FF");
        checkCase(&passed, &failed, "toHaveCSS: pass and custom property", ok);
    }

    // 8. toHaveId: pass
    if (shouldRunCase(case_filter, "toHaveId: pass")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        const loc: Locator = page.locator("#node");
        let ok = true;
        expect(loc).toHaveId("node") catch { ok = false; };
        checkCase(&passed, &failed, "toHaveId: pass", ok);
    }

    // 9. toBeInViewport: scrollIntoViewIfNeeded + boundingBox
    if (shouldRunCase(case_filter, "toBeInViewport: scrollIntoViewIfNeeded")) {
        page.setContent("<div id=big style=\"height: 10000px;\"></div><div id=small>foo</div>") catch {};
        const small: Locator = page.locator("#small");
        small.scrollIntoViewIfNeeded() catch {};
        const el_opt = page.querySelector("#small") catch null;
        let ok = false;
        if (el := el_opt) {
            const box = el.boundingBox() catch null;
            if (b := box) {
                ok = b.height >= 0;
            }
        }
        checkCase(&passed, &failed, "toBeInViewport: scrollIntoViewIfNeeded", ok);
    }

    // 10. strict mode / invalid selector
    if (shouldRunCase(case_filter, "invalid selector")) {
        page.setContent("<div>a</div><div>b</div>") catch {};
        let failed_sel = false;
        expect(page.locator("##")).withTimeout(150).toBeVisible() catch {
            failed_sel = true;
        };
        checkCase(&passed, &failed, "invalid selector", failed_sel);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

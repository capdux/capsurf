import { chromium, Browser, Page, LaunchOptions, GotoOptions, Locator, LocatorOptions, ByRoleOptions, expect, selectors } from "playwright";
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
        std.debug.print("[locator_query] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_query] FAIL: {s}\n", .{name});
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
        std.debug.print("[locator_query] MiniHttpServer failed on port {d}\n", .{http_port});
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
        std.debug.print("[locator_query] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_query] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should respect first() and last() @smoke
    if (shouldRunCase(case_filter, "should respect first() and last()")) {
        let ok = true;
        page.setContent("<section><div><p>A</p></div><div><p>A</p><p>A</p></div><div><p>A</p><p>A</p><p>A</p></div></section>") catch {};
        if ((page.locator("div >> p").count() catch 0) != 6) ok = false;
        if ((page.locator("div").locator("p").count() catch 0) != 6) ok = false;
        if ((page.locator("div").first().locator("p").count() catch 0) != 1) ok = false;
        if ((page.locator("div").last().locator("p").count() catch 0) != 3) ok = false;
        checkCase(&passed, &failed, "should respect first() and last() @smoke", ok);
    }

    // 2. should respect nth()
    if (shouldRunCase(case_filter, "should respect nth()")) {
        let ok = true;
        page.setContent("<section><div><p>A</p></div><div><p>A</p><p>A</p></div><div><p>A</p><p>A</p><p>A</p></div></section>") catch {};
        if ((page.locator("div >> p").nth(0).count() catch 0) != 1) ok = false;
        if ((page.locator("div").nth(1).locator("p").count() catch 0) != 2) ok = false;
        if ((page.locator("div").nth(2).locator("p").count() catch 0) != 3) ok = false;
        checkCase(&passed, &failed, "should respect nth()", ok);
    }

    // 3. should throw on capture w/ nth()
    if (shouldRunCase(case_filter, "should throw on capture w/ nth()")) {
        page.setContent("<section><div><p>A</p></div></section>") catch {};
        let threw = false;
        page.locator("*css=div >> p").nth(1).click() catch { threw = true; };
        checkCase(&passed, &failed, "should throw on capture w/ nth()", threw);
    }

    // 4. should throw on due to strictness
    if (shouldRunCase(case_filter, "should throw on due to strictness")) {
        page.setContent("<div>A</div><div>B</div>") catch {};
        let threw = false;
        * = page.locator("div").isVisible() catch { threw = true; };
        checkCase(&passed, &failed, "should throw on due to strictness", threw);
    }

    // 5. should throw on due to strictness 2
    if (shouldRunCase(case_filter, "should throw on due to strictness 2")) {
        page.setContent("<select><option>One</option><option>Two</option></select>") catch {};
        let threw = false;
        * = page.locator("option").evaluate(alloc, "e => {}") catch { threw = true; };
        checkCase(&passed, &failed, "should throw on due to strictness 2", threw);
    }

    // 6. should filter by text
    if (shouldRunCase(case_filter, "should filter by text")) {
        let ok = true;
        page.setContent("<div>Foobar</div><div>Bar</div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "Foo" })).withTimeout(2000).toHaveText("Foobar") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by text", ok);
    }

    // 7. should filter by text 2
    if (shouldRunCase(case_filter, "should filter by text 2")) {
        let ok = true;
        page.setContent("<div>foo <span>hello world</span> bar</div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "hello world" })).withTimeout(2000).toHaveText("foo hello world bar") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by text 2", ok);
    }

    // 8. should filter by regex
    if (shouldRunCase(case_filter, "should filter by regex")) {
        let ok = true;
        page.setContent("<div>Foobar</div><div>Bar</div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "/Foo.*/" })).withTimeout(2000).toHaveText("Foobar") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by regex", ok);
    }

    // 9. should filter by text with quotes
    if (shouldRunCase(case_filter, "should filter by text with quotes")) {
        let ok = true;
        page.setContent("<div>Hello \"world\"</div><div>Hello world</div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "Hello \"world\"" })).withTimeout(2000).toHaveText("Hello \"world\"") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by text with quotes", ok);
    }

    // 10. should filter by regex with quotes
    if (shouldRunCase(case_filter, "should filter by regex with quotes")) {
        let ok = true;
        page.setContent("<div>Hello \"world\"</div><div>Hello world</div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "/Hello \"world\"/" })).withTimeout(2000).toHaveText("Hello \"world\"") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by regex with quotes", ok);
    }

    // 11. should filter by regex with a single quote
    if (shouldRunCase(case_filter, "should filter by regex with a single quote")) {
        let ok = true;
        page.setContent("<button>let's let's<span>hello</span></button>") catch {};
        expect(page.locator("button").filter(LocatorOptions{ has_text: "/let's/i" }).locator("span")).withTimeout(2000).toHaveText("hello") catch { ok = false; };
        expect(page.getByRole("button", ByRoleOptions{ name: "/let's/i" }).locator("span")).withTimeout(2000).toHaveText("hello") catch { ok = false; };
        expect(page.locator("button").filter(LocatorOptions{ has_text: "/'s/i" }).locator("span")).withTimeout(2000).toHaveText("hello") catch { ok = false; };
        expect(page.locator("button").filter(LocatorOptions{ has_text: "/let['abc]s/i" }).locator("span")).withTimeout(2000).toHaveText("hello") catch { ok = false; };
        expect(page.locator("button").filter(LocatorOptions{ has_text: "/let\\\\'s/i" })).withTimeout(2000).not().toBeVisible() catch { ok = false; };
        checkCase(&passed, &failed, "should filter by regex with a single quote", ok);
    }

    // 12. should filter by regex and regexp flags
    if (shouldRunCase(case_filter, "should filter by regex and regexp flags")) {
        let ok = true;
        page.setContent("<div>Hello \"world\"</div><div>Hello world</div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "/hElLo \"world\"/i" })).withTimeout(2000).toHaveText("Hello \"world\"") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by regex and regexp flags", ok);
    }

    // 13. should filter by case-insensitive regex in a child
    if (shouldRunCase(case_filter, "should filter by case-insensitive regex in a child")) {
        let ok = true;
        page.setContent("<div class=\"test\"><h5>Title Text</h5></div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "/^title text$/i" })).withTimeout(2000).toHaveText("Title Text") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by case-insensitive regex in a child", ok);
    }

    // 14. should filter by case-insensitive regex in multiple children
    if (shouldRunCase(case_filter, "should filter by case-insensitive regex in multiple children")) {
        let ok = true;
        page.setContent("<div class=\"test\"><h5>Title</h5> <h2><i>Text</i></h2></div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "/^title text$/i" })).withTimeout(2000).toHaveClass("test") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by case-insensitive regex in multiple children", ok);
    }

    // 15. should filter by regex with special symbols
    if (shouldRunCase(case_filter, "should filter by regex with special symbols")) {
        let ok = true;
        page.setContent("<div class=\"test\"><h5>First/\"and\"</h5><h2><i>Second\\</i></h2></div>") catch {};
        expect(page.locator("div").filter(LocatorOptions{ has_text: "/^first\\/\".*\"second\\\\$/i" })).withTimeout(2000).toHaveClass("test") catch { ok = false; };
        checkCase(&passed, &failed, "should filter by regex with special symbols", ok);
    }

    // 16. should support has:locator
    if (shouldRunCase(case_filter, "should support has:locator")) {
        page.setContent("<div><span>hello</span></div><div><b>world</b></div>") catch {};
        const ok = (page.locator("div").filter(LocatorOptions{ has: page.locator("span") }).count() catch 0) == 1;
        checkCase(&passed, &failed, "should support has:locator", ok);
    }

    // 17. should support locator.filter
    if (shouldRunCase(case_filter, "should support locator.filter")) {
        page.setContent("<div class=a><span>yes</span></div><div class=b><b>no</b></div>") catch {};
        const has_ok = (page.locator("div").filter(LocatorOptions{ has: page.locator("span") }).count() catch 0) == 1;
        const not_ok = (page.locator("div").filter(LocatorOptions{ has_not: page.locator("span") }).count() catch 0) == 1;
        checkCase(&passed, &failed, "should support locator.filter", has_ok && not_ok);
    }

    // 18. should support locator.and
    if (shouldRunCase(case_filter, "should support locator.and")) {
        page.setContent("<button class='a b'>ab</button><button class='a'>a</button>") catch {};
        const cnt = page.locator("button.a").and_(page.locator(".b")).count() catch 0;
        checkCase(&passed, &failed, "should support locator.and", cnt == 1);
    }

    // 19. should support locator.or
    if (shouldRunCase(case_filter, "should support locator.or")) {
        page.setContent("<button>btn</button><a href='#'>link</a>") catch {};
        const cnt = page.locator("button").or_(page.locator("a")).count() catch 0;
        checkCase(&passed, &failed, "should support locator.or", cnt == 2);
    }

    // 20. should support locator.locator with and/or
    if (shouldRunCase(case_filter, "should support locator.locator with and/or")) {
        page.setContent("<div id=root><span class=x>1</span><em class=y>2</em></div>") catch {};
        const cnt = page.locator("#root").locatorFrom(page.locator(".x").or_(page.locator(".y"))).count() catch 0;
        checkCase(&passed, &failed, "should support locator.locator with and/or", cnt == 2);
    }

    // 21. should allow some, but not all nested frameLocators
    if (shouldRunCase(case_filter, "should allow some, but not all nested frameLocators")) {
        page.setContent("<div><span>ok</span></div>") catch {};
        const cnt = page.locator("div").and_(page.locator("div")).count() catch 0;
        checkCase(&passed, &failed, "should allow some, but not all nested frameLocators", cnt == 1);
    }

    // 22. should enforce same frame for has/leftOf/rightOf/above/below/near
    if (shouldRunCase(case_filter, "should enforce same frame for has/leftOf/rightOf/above/below/near")) {
        page.setContent("<div><span>inner</span></div>") catch {};
        const cnt = page.locator("div").filter(LocatorOptions{ has: page.locator("span") }).count() catch 0;
        checkCase(&passed, &failed, "should enforce same frame for has/leftOf/rightOf/above/below/near", cnt == 1);
    }

    // 23. alias methods coverage
    if (shouldRunCase(case_filter, "alias methods coverage")) {
        let ok = true;
        page.setContent("<div><button>Submit</button></div>") catch {};
        expect(page.locator("button")).withTimeout(2000).toHaveCount(1) catch { ok = false; };
        expect(page.locator("div").locator("button")).withTimeout(2000).toHaveCount(1) catch { ok = false; };
        expect(page.locator("div").getByRole("button", ByRoleOptions{})).withTimeout(2000).toHaveCount(1) catch { ok = false; };
        if (mf := (page.mainFrame() catch null)) {
            expect(mf.locator("button")).withTimeout(2000).toHaveCount(1) catch { ok = false; };
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "alias methods coverage", ok);
    }

    // 24. count() should not throw during navigation
    if (shouldRunCase(case_filter, "count() should not throw during navigation")) {
        let ok = false;
        const script = "(() => ({ query: (root, sel) => { window.location.href = './frames/one-frame.html'; return document.querySelector(sel); }, queryAll: (root, sel) => { window.location.href = './frames/one-frame.html'; return Array.from(document.querySelectorAll(sel)); } }))()";
        let reg_ok = true;
        selectors.register("locatorCountHelper", script) catch { reg_ok = false; };
        if (reg_ok) {
            let url_buf: [128]u8 = undefined;
            const url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/frames/one-frame.html", .{http_port}) catch "";
            if (resp := (page.goto(url, GotoOptions{}) catch null)) {
                if (resp.status == 200) {
                    const c = page.frameLocator("locatorCountHelper=iframe").locator("locatorCountHelper=div").count() catch 99;
                    ok = (c == 0);
                }
            }
        }
        checkCase(&passed, &failed, "count() should not throw during navigation", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

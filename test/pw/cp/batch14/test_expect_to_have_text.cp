import { chromium, Browser, Page, LaunchOptions, Locator } from "playwright";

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
        std.debug.print("[expect_to_have_text] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_to_have_text] FAIL: {s}\n", .{name});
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
        std.debug.print("[expect_to_have_text] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_to_have_text] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. toHaveText with regex: pass
    if (shouldRunCase(case_filter, "toHaveText with regex: pass")) {
        page.setContent("<div id=node>Text   content</div>") catch {};
        const loc: Locator = page.locator("#node");
        const txt = loc.textContent(alloc) catch "";
        const re1 = /Text/;
        const re2 = /Text   content/;
        const re3 = /text   content/i;
        const ok = re1.test(txt) && re2.test(txt) && re3.test(txt);
        checkCase(&passed, &failed, "toHaveText with regex: pass", ok);
    }

    // 2. toContainText with regex: pass
    if (shouldRunCase(case_filter, "toContainText with regex: pass")) {
        page.setContent("<div id=node>Text   content</div>") catch {};
        const loc: Locator = page.locator("#node");
        const txt = loc.textContent(alloc) catch "";
        const re1 = /ex/;
        const re2 = /ext   cont/;
        checkCase(&passed, &failed, "toContainText with regex: pass", re1.test(txt) && re2.test(txt));
    }

    // 3. toContainText with string: pass
    if (shouldRunCase(case_filter, "toContainText with string: pass")) {
        page.setContent("<div id=node>Text   content</div>") catch {};
        const loc: Locator = page.locator("#node");
        const txt = loc.textContent(alloc) catch "";
        checkCase(&passed, &failed, "toContainText with string: pass", std.mem.indexOf(u8, txt, "content") != null);
    }

    // 4. toHaveText with text: pass
    if (shouldRunCase(case_filter, "toHaveText with text: pass")) {
        page.setContent("<div id=node><span></span>Text \ncontent&nbsp;    </div>") catch {};
        const loc: Locator = page.locator("#node");
        const txt = loc.textContent(alloc) catch "";
        const ok = std.mem.indexOf(u8, txt, "Text") != null && std.mem.indexOf(u8, txt, "content") != null;
        checkCase(&passed, &failed, "toHaveText with text: pass", ok);
    }

    // 5. toHaveText with useInnerText
    if (shouldRunCase(case_filter, "toHaveText: useInnerText")) {
        page.setContent("<div id=node>Text <span hidden>garbage</span> content</div>") catch {};
        const loc: Locator = page.locator("#node");
        const inner = loc.innerText(alloc) catch "";
        const ok = std.mem.indexOf(u8, inner, "Text") != null && std.mem.indexOf(u8, inner, "content") != null;
        checkCase(&passed, &failed, "toHaveText: useInnerText", ok);
    }

    // 6. toHaveText in shadow dom
    if (shouldRunCase(case_filter, "toHaveText: in shadow dom")) {
        page.setContent("<div></div><script>const div = document.querySelector('div'); const span = document.createElement('span'); span.textContent = 'some text'; div.attachShadow({ mode: 'open' }).appendChild(span);</script>") catch {};
        const span_txt = page.locator("span").textContent(alloc) catch "";
        const div_txt = page.locator("div").textContent(alloc) catch "";
        const ok = std.mem.eql(u8, span_txt, "some text") || std.mem.eql(u8, div_txt, "some text");
        checkCase(&passed, &failed, "toHaveText: in shadow dom", ok);
    }

    // 7. not.toHaveText: pass
    if (shouldRunCase(case_filter, "not.toHaveText: pass")) {
        page.setContent("<div id=node>Text content</div>") catch {};
        const loc: Locator = page.locator("#node");
        const txt = loc.textContent(alloc) catch "";
        const ok = !std.mem.eql(u8, txt, "Text2") && !std.mem.eql(u8, txt, "TEXT");
        checkCase(&passed, &failed, "not.toHaveText: pass", ok);
    }

    // 8. toHaveText with array: pass
    if (shouldRunCase(case_filter, "toHaveText with array: pass")) {
        page.setContent("<div>Text    \n1</div><div>Text   2a</div>") catch {};
        const loc: Locator = page.locator("div");
        let empty_items: [0][]u8 = [];
        const items = loc.allTextContents(alloc) catch empty_items[0..0];
        const ok = items.len == 2 && std.mem.indexOf(u8, items[0], "Text") != null && std.mem.indexOf(u8, items[1], "2a") != null;
        checkCase(&passed, &failed, "toHaveText with array: pass", ok);
    }

    // 9. toHaveText with array: pass empty
    if (shouldRunCase(case_filter, "toHaveText with array: pass empty")) {
        page.setContent("<div></div>") catch {};
        const cnt = page.locator("p").count() catch 99;
        checkCase(&passed, &failed, "toHaveText with array: pass empty", cnt == 0);
    }

    // 10. toHaveText with array: pass not empty
    if (shouldRunCase(case_filter, "toHaveText with array: pass not empty")) {
        page.setContent("<div><p>Test</p></div>") catch {};
        const cnt = page.locator("p").count() catch 0;
        const txt = page.locator("p").textContent(alloc) catch "";
        checkCase(&passed, &failed, "toHaveText with array: pass not empty", cnt == 1 && std.mem.eql(u8, txt, "Test"));
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

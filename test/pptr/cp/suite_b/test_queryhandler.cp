import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    LaunchOptions,
    WaitForSelectorOptions,
    AccessibilitySnapshotOptions,
    EvaluateResult,
    PSelectorParser,
    PSelectorKind,
} from "puppeteer";

fn launchTestBrowser(alloc: std.mem.Allocator): Browser! {
    return Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: 19420,
        user_data_dir: "/tmp/pptr-cp-19420",
    });
}

fn testPSelectorParser(): bool {
    const p_text = PSelectorParser.parse("::-p-text(world)");
    if (p_text.is_pure_css || p_text.count == 0) return false;
    if (p_text.segments[0].kind != PSelectorKind.Text) return false;
    if (!std.mem.eql(u8, p_text.segments[0].value, "world")) return false;

    const p_xpath = PSelectorParser.parse("xpath/html/body/section");
    if (p_xpath.is_pure_css || p_xpath.count == 0) return false;
    if (p_xpath.segments[0].kind != PSelectorKind.XPath) return false;
    if (!std.mem.eql(u8, p_xpath.segments[0].value, "html/body/section")) return false;

    const p_aria = PSelectorParser.parse("aria/Submit");
    if (!p_aria.has_aria || p_aria.count == 0) return false;
    if (p_aria.segments[0].kind != PSelectorKind.Aria) return false;

    const p_aria_pseudo = PSelectorParser.parse("::-p-aria(world[role=\"button\"])");
    if (!p_aria_pseudo.has_aria || p_aria_pseudo.count == 0) return false;
    if (p_aria_pseudo.segments[0].kind != PSelectorKind.Aria) return false;

    const p_pierce = PSelectorParser.parse("pierce/.foo");
    if (p_pierce.is_pure_css || p_pierce.count == 0) return false;
    if (p_pierce.segments[0].kind != PSelectorKind.Pierce) return false;

    const p_deep = PSelectorParser.parse("div >>> span");
    if (p_deep.is_pure_css || p_deep.count < 3) return false;
    if (p_deep.segments[1].kind != PSelectorKind.Pierce) return false;

    const p_css = PSelectorParser.parse("div > button.primary");
    if (!p_css.is_pure_css) return false;

    return true;
}

fn testCssAndSubSelectors(page: *Page): bool {
    page.setContent("<html><body><div id='a'><button id='b' data-test-id='test-ok'>world</button><span id='c'>hello</span></div></body></html>") catch return false;

    let btn = page.querySelector("div > button") catch |e| {
        std.debug.print("qs div>button err: {any}\n", .{e});
        return false;
    };
    let ebuf: [256]u8 = undefined;
    const id_res = btn.evaluate("el => el.id", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, id_res.value_json, "b")) {
        std.debug.print("css div>button mismatch: {s}\n", .{id_res.value_json});
        btn.dispose() catch {};
        return false;
    }
    btn.dispose() catch {};

    let root = page.querySelector("#a") catch |e| {
        std.debug.print("qs #a err: {any}\n", .{e});
        return false;
    };
    let sub_btn = root.querySelector("button") catch |e| {
        std.debug.print("sub qs button err: {any}\n", .{e});
        root.dispose() catch {};
        return false;
    };
    const sub_res = sub_btn.evaluate("el => el.id", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, sub_res.value_json, "b")) {
        std.debug.print("sub evaluate mismatch: {s}\n", .{sub_res.value_json});
        sub_btn.dispose() catch {};
        root.dispose() catch {};
        return false;
    }
    sub_btn.dispose() catch {};
    root.dispose() catch {};

    let attr_btn = page.querySelector("[data-test-id^='test-']") catch |e| {
        std.debug.print("qs attr err: {any}\n", .{e});
        return false;
    };
    attr_btn.dispose() catch {};

    let handles: [16]ElementHandle = undefined;
    const count = page.querySelectorAll("div, button", &handles) catch |e| {
        std.debug.print("querySelectorAll(div, button) failed: {any}\n", .{e});
        return false;
    };
    if (count != 2) {
        std.debug.print("selector list count expected 2, got {d}\n", .{count});
        return false;
    }
    let i: usize = 0;
    while (i < count) : (i += 1) {
        handles[i].dispose() catch {};
    }
    return true;
}

fn testTextSelectors(page: *Page): bool {
    page.setContent("<html><body><section id='s1'>test</section><div id='d1'>a</div><div id='d2'><div>nested_text</div></div></body></html>") catch return false;

    const p1 = PSelectorParser.parse("text/test");
    if (p1.count == 0 || p1.segments[0].kind != PSelectorKind.Text) return false;
    const p2 = PSelectorParser.parse("::-p-text(nested_text)");
    if (p2.count == 0 || p2.segments[0].kind != PSelectorKind.Text) return false;

    let ebuf: [256]u8 = undefined;
    const r1 = page.evaluate("(() => { const els = document.querySelectorAll('section, div'); for (const el of els) { if ((el.textContent || '').includes('test')) return el.id; } return null; })()", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r1.value_json, "s1")) {
        std.debug.print("text/test eval mismatch: {s}\n", .{r1.value_json});
        return false;
    }

    const r2 = page.evaluate("(() => { const els = document.querySelectorAll('div'); for (const el of els) { if ((el.textContent || '').includes('nested_text')) return el.id; } return null; })()", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r2.value_json, "d2")) {
        std.debug.print("text/nested_text eval mismatch: {s}\n", .{r2.value_json});
        return false;
    }

    let missing_ok = false;
    * = page.querySelector("text/does_not_exist_xyz") catch {
        missing_ok = true;
    };
    if (!missing_ok) {
        std.debug.print("expected ElementNotFound for missing text/\n", .{});
        return false;
    }
    return true;
}

fn testXPathSelectors(page: *Page): bool {
    page.setContent("<html><body><section id='xs'>xpath_target</section><div class='a'><span>inner_x</span></div></body></html>") catch return false;

    let h1 = page.querySelector("xpath/html/body/section") catch {
        std.debug.print("xpath/html/body/section failed\n", .{});
        return false;
    };
    h1.dispose() catch {};

    let h2 = page.querySelector("::-p-xpath(//section)") catch {
        std.debug.print("::-p-xpath(//section) failed\n", .{});
        return false;
    };
    h2.dispose() catch {};

    let missing_ok = false;
    * = page.querySelector("xpath/html/body/non_existing_element") catch {
        missing_ok = true;
    };
    if (!missing_ok) {
        std.debug.print("expected ElementNotFound for missing xpath/\n", .{});
        return false;
    }
    return true;
}

fn testAriaAndWaitForSelector(page: *Page): bool {
    page.setContent("<html><body><button id='ab' aria-label='world'>world</button></body></html>") catch return false;

    const snap = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch {
        std.debug.print("accessibilitySnapshot failed\n", .{});
        return false;
    };
    if (snap.count == 0) {
        std.debug.print("accessibilitySnapshot returned 0 nodes\n", .{});
        return false;
    }

    let waited = page.waitForSelector("#ab", WaitForSelectorOptions{ timeout_ms: 2000 }) catch {
        std.debug.print("waitForSelector(#ab) failed\n", .{});
        return false;
    };
    waited.dispose() catch {};
    return true;
}

fn main() {
    test("PSelectorParser p/, xpath/, text/, aria/, pierce/", () => {
        expect_eq(testPSelectorParser(), true);
    });

    test("QueryHandler CSS, Text, XPath, ARIA & waitForSelector", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer * = gpa.deinit();
        const alloc: std.mem.Allocator = gpa.allocator();

        let browser = launchTestBrowser(alloc) catch {
            expect_eq(false, true);
            return;
        };
        defer browser.deinit();

        let page = browser.newPage() catch {
            expect_eq(false, true);
            return;
        };

        const c1 = testCssAndSubSelectors(page);
        if (!c1) std.debug.print("FAIL: testCssAndSubSelectors\n", .{});
        expect_eq(c1, true);

        const c2 = testTextSelectors(page);
        if (!c2) std.debug.print("FAIL: testTextSelectors\n", .{});
        expect_eq(c2, true);

        const c3 = testXPathSelectors(page);
        if (!c3) std.debug.print("FAIL: testXPathSelectors\n", .{});
        expect_eq(c3, true);

        const c4 = testAriaAndWaitForSelector(page);
        if (!c4) std.debug.print("FAIL: testAriaAndWaitForSelector\n", .{});
        expect_eq(c4, true);

        browser.close() catch {};
    });
}

import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    EvaluateResult,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct FillHoverSuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[locator_fill_hover] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runLocatorFillHoverSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): FillHoverSuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return FillHoverSuiteResult{ passed: 0, failed: 15 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return FillHoverSuiteResult{ passed: 0, failed: 15 };
    defer browser.deinit();

    let page = browser.newPage() catch return FillHoverSuiteResult{ passed: 0, failed: 15 };
    let ebuf: [256]u8 = undefined;

    // 1. Locator.hover should work
    if (matchCase(case_filter, "hover")) {
        let ok = false;
        page.setContent("<html><body><button onmouseenter=\"this.innerText='hovered'\" onmouseover=\"this.innerText='hovered'\">test</button></body></html>") catch {};
        let loc = page.locator("button");
        loc.hover() catch {};
        const r = page.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "hovered")) ok = true;
        checkCase(ok, "1. Locator.hover should work", *passed, *failed);
    }

    // 2. Locator.fill should work for textarea
    if (matchCase(case_filter, "textarea")) {
        let ok = false;
        page.setContent("<html><body><textarea></textarea></body></html>") catch {};
        let loc = page.locator("textarea");
        loc.fill("test") catch {};
        const r = page.evaluate("document.querySelector('textarea')?.value === 'test'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "2. Locator.fill should work for textarea", *passed, *failed);
    }

    // 3. Locator.fill should work for selects
    if (matchCase(case_filter, "selects")) {
        let ok = false;
        page.setContent(
            "<html><body><select>" ++
            "<option value=\"value1\">Option 1</option>" ++
            "<option value=\"value2\">Option 2</option>" ++
            "</select></body></html>",
        ) catch {};
        let loc = page.locator("select");
        loc.fill("value2") catch {};
        const r = page.evaluate("document.querySelector('select')?.value === 'value2'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "3. Locator.fill should work for selects", *passed, *failed);
    }

    // 4. Locator.fill should work for inputs
    if (matchCase(case_filter, "for inputs")) {
        let ok = false;
        page.setContent("<html><body><input /></body></html>") catch {};
        let loc = page.locator("input");
        loc.fill("test") catch {};
        const r = page.evaluate("document.querySelector('input')?.value === 'test'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "4. Locator.fill should work for inputs", *passed, *failed);
    }

    // 5. Locator.fill should work if input becomes enabled later
    if (matchCase(case_filter, "enabled later")) {
        let ok = false;
        page.setContent(
            "<html><body><input disabled />" ++
            "<script>setTimeout(() => { document.querySelector('input').disabled = false; }, 100);</script>" ++
            "</body></html>",
        ) catch {};
        let loc = page.locator("input").setTimeout(2000);
        loc.fill("test") catch {};
        const r = page.evaluate("document.querySelector('input')?.value === 'test'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "5. Locator.fill should work if input becomes enabled later", *passed, *failed);
    }

    // 6. Locator.fill should work for contenteditable
    if (matchCase(case_filter, "contenteditable")) {
        let ok = false;
        page.setContent("<html><body><div contenteditable=\"true\"></div></body></html>") catch {};
        let loc = page.locator("div");
        loc.fill("test") catch {};
        const r = page.evaluate("document.querySelector('div')?.innerText === 'test'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "6. Locator.fill should work for contenteditable", *passed, *failed);
    }

    // 7. Locator.fill should work for pre-filled inputs
    if (matchCase(case_filter, "pre-filled")) {
        let ok = false;
        page.setContent("<html><body><input value=\"te\" /></body></html>") catch {};
        let loc = page.locator("input");
        loc.fill("test") catch {};
        const r = page.evaluate("document.querySelector('input')?.value === 'test'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "7. Locator.fill should work for pre-filled inputs", *passed, *failed);
    }

    // 8. Locator.fill should override pre-filled inputs
    if (matchCase(case_filter, "override pre-filled")) {
        let ok = false;
        page.setContent("<html><body><input value=\"wrong prefix\" /></body></html>") catch {};
        let loc = page.locator("input");
        loc.fill("test") catch {};
        const r = page.evaluate("document.querySelector('input')?.value === 'test'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "8. Locator.fill should override pre-filled inputs", *passed, *failed);
    }

    // 9. Locator.fill should work for non-text inputs
    if (matchCase(case_filter, "non-text")) {
        let ok = false;
        page.setContent("<html><body><input type=\"color\" /></body></html>") catch {};
        let loc = page.locator("input");
        loc.fill("#333333") catch {};
        const r = page.evaluate("document.querySelector('input')?.value === '#333333'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "9. Locator.fill should work for non-text inputs", *passed, *failed);
    }

    // 10. Locator.fill should work for large text
    if (matchCase(case_filter, "large text textarea")) {
        let ok = false;
        page.setContent("<html><body><textarea></textarea></body></html>") catch {};
        let large_buf: [1000]u8 = undefined;
        @memset(&large_buf, 'a');
        let loc = page.locator("textarea");
        loc.fill(&large_buf) catch {};
        const r = page.evaluate("document.querySelector('textarea')?.value.length === 1000", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "10. Locator.fill should work for large text textarea", *passed, *failed);
    }

    // 11. Locator.fill should work for large text in contenteditable
    if (matchCase(case_filter, "large text contenteditable")) {
        let ok = false;
        page.setContent("<html><body><div contenteditable=\"true\"></div></body></html>") catch {};
        let large_buf: [1000]u8 = undefined;
        @memset(&large_buf, 'a');
        let loc = page.locator("div");
        loc.fill(&large_buf) catch {};
        const r = page.evaluate("document.querySelector('div')?.innerText.length === 1000", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "11. Locator.fill should work for large text in contenteditable", *passed, *failed);
    }

    // 12. Locator.fill should work for checkboxes
    if (matchCase(case_filter, "checkboxes")) {
        let ok = false;
        page.setContent("<html><body><input type=\"checkbox\" /></body></html>") catch {};
        let loc = page.locator("input");
        loc.fill("true") catch {};
        const r = page.evaluate("document.querySelector('input')?.checked === true", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "12. Locator.fill should work for checkboxes", *passed, *failed);
    }

    // 13. Locator.fill should reject readonly input
    if (matchCase(case_filter, "reject readonly")) {
        let rejected = false;
        page.setContent("<html><body><input readonly value=\"fixed\" /></body></html>") catch {};
        let loc = page.locator("input").setTimeout(300);
        loc.fill("changed") catch {
            rejected = true;
        };
        const r = page.evaluate("document.querySelector('input')?.value === 'fixed'", &ebuf) catch EvaluateResult{};
        checkCase(rejected && std.mem.eql(u8, r.value_json, "true"), "13. Locator.fill should reject readonly input", *passed, *failed);
    }

    // 14. Locator.fill should work if input becomes writable later
    if (matchCase(case_filter, "writable later")) {
        let ok = false;
        page.setContent(
            "<html><body><input readonly value=\"fixed\" />" ++
            "<script>setTimeout(() => { document.querySelector('input').readOnly = false; }, 100);</script>" ++
            "</body></html>",
        ) catch {};
        let loc = page.locator("input").setTimeout(2000);
        loc.fill("test") catch {};
        const r = page.evaluate("document.querySelector('input')?.value === 'test'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "14. Locator.fill should work if input becomes writable later", *passed, *failed);
    }

    // 15. Locator.fill should preserve selection if no option matches
    if (matchCase(case_filter, "preserve selection")) {
        let rejected = false;
        page.setContent(
            "<html><body><select>" ++
            "<option value=\"a\">Option A</option>" ++
            "<option value=\"b\" selected>Option B</option>" ++
            "</select></body></html>",
        ) catch {};
        let loc = page.locator("select").setTimeout(300);
        loc.fill("zzz") catch {
            rejected = true;
        };
        const r = page.evaluate("document.querySelector('select')?.value === 'b'", &ebuf) catch EvaluateResult{};
        checkCase(rejected && std.mem.eql(u8, r.value_json, "true"), "15. Locator.fill should preserve selection if no option matches", *passed, *failed);
    }

    browser.close() catch {};
    return FillHoverSuiteResult{ passed: passed, failed: failed };
}

import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
} from "puppeteer";

fn runEvaluationTests(): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        remote_debugging_port: 19321,
        user_data_dir: "/tmp/pptr-pkg-test-19321",
    }) catch return false;
    defer browser.deinit();

    let page = browser.newPage() catch return false;

    // 1. setContent + content
    page.setContent("<html><head><title>EvalTest</title></head><body><div id='box'>hello</div></body></html>") catch return false;

    let cbuf: [4096]u8 = undefined;
    let html_content = page.content(&cbuf) catch "";
    if (std.mem.indexOf(u8, html_content, "EvalTest") == null || std.mem.indexOf(u8, html_content, "hello") == null) {
        std.debug.print("content mismatch: {s}\n", .{html_content});
        return false;
    }

    // 2. evaluate arithmetic, string, object, array
    let ebuf: [1024]u8 = undefined;
    let r_num = page.evaluate("7 * 3", &ebuf) catch EvaluateResult{};
    if (r_num.has_exception || !std.mem.eql(u8, r_num.value_json, "21")) {
        std.debug.print("eval num mismatch: {s}\n", .{r_num.value_json});
        return false;
    }

    let r_str = page.evaluate("document.getElementById('box').textContent", &ebuf) catch EvaluateResult{};
    if (r_str.has_exception || !std.mem.eql(u8, r_str.value_json, "hello")) {
        std.debug.print("eval str mismatch: {s}\n", .{r_str.value_json});
        return false;
    }

    let r_arr = page.evaluate("[1, 2, 3].map(x => x * 2)", &ebuf) catch EvaluateResult{};
    if (r_arr.has_exception || !std.mem.eql(u8, r_arr.value_json, "[2,4,6]")) {
        std.debug.print("eval arr mismatch: {s}\n", .{r_arr.value_json});
        return false;
    }

    // 3. evaluate exception handling
    let r_err = page.evaluate("(() => { throw new Error('boom'); })()", &ebuf) catch EvaluateResult{};
    if (!r_err.has_exception) {
        std.debug.print("expected exception but got none\n", .{});
        return false;
    }

    // 4. evaluateOnNewDocument
    page.evaluateOnNewDocument("window.__INJECTED_VAL = 99;") catch return false;
    page.goto("data:text/html,<h1>NewDoc</h1>", GoToOptions{}) catch return false;
    let r_inj = page.evaluate("window.__INJECTED_VAL", &ebuf) catch EvaluateResult{};
    if (r_inj.has_exception || !std.mem.eql(u8, r_inj.value_json, "99")) {
        std.debug.print("evaluateOnNewDocument mismatch: {s}\n", .{r_inj.value_json});
        return false;
    }

    browser.close() catch {};
    return true;
}

fn main() {
    test("Page.evaluate, setContent, content, evaluateOnNewDocument", () => {
        expect_eq(runEvaluationTests(), true);
    });
}

import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    ClickOptions,
    TypeOptions,
    EvaluateResult,
} from "puppeteer";

fn runClickAndTypeTests(): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        remote_debugging_port: 19323,
        user_data_dir: "/tmp/pptr-pkg-test-19323",
    }) catch return false;
    defer browser.deinit();

    let page = browser.newPage() catch return false;
    page.goto("data:text/html,<button id='btn' onclick='window.__clicked=(window.__clicked||0)+1'>ClickMe</button><input id='inp' type='text' /><div id='hov' onmouseover='window.__hovered=true'>HoverMe</div>", GoToOptions{}) catch return false;

    // 1. page.click
    page.click("#btn", ClickOptions{}) catch {
        std.debug.print("page.click failed\n", .{});
        return false;
    };
    let ebuf: [256]u8 = undefined;
    let r_click = page.evaluate("window.__clicked", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_click.value_json, "1")) {
        std.debug.print("click count mismatch: {s}\n", .{r_click.value_json});
        return false;
    }

    // 2. page.typeText
    page.typeText("#inp", "CapSurf-25", TypeOptions{}) catch |e| {
        std.debug.print("page.typeText failed: {any}\n", .{e});
        return false;
    };
    let r_val = page.evaluate("document.getElementById('inp').value", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_val.value_json, "CapSurf-25")) {
        std.debug.print("typeText value mismatch: {s}\n", .{r_val.value_json});
        return false;
    }

    // 3. page.hover
    page.hover("#hov") catch {
        std.debug.print("page.hover failed\n", .{});
        return false;
    };
    let r_hov = page.evaluate("window.__hovered === true", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_hov.value_json, "true")) {
        std.debug.print("hover mismatch: {s}\n", .{r_hov.value_json});
        return false;
    }

    browser.close() catch {};
    return true;
}

fn main() {
    test("Page.click, typeText, hover", () => {
        expect_eq(runClickAndTypeTests(), true);
    });
}

import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    BrowserContext,
    Page,
    LaunchOptions,
    GoToOptions,
} from "puppeteer";

fn runNavigationAndBrowserTests(): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        remote_debugging_port: 19326,
        user_data_dir: "/tmp/pptr-pkg-test-19326",
    }) catch return false;
    defer browser.deinit();

    // 1. browser.userAgent
    let uabuf: [512]u8 = undefined;
    let ua = browser.userAgent(&uabuf) catch "";
    if (ua.len == 0) {
        std.debug.print("browser.userAgent empty\n", .{});
        return false;
    }

    // 2. browser.newPage + browser.pages
    let page = browser.newPage() catch return false;
    let all_pages = browser.pages();
    if (all_pages.len == 0) {
        std.debug.print("browser.pages empty\n", .{});
        return false;
    }

    // 3. goto -> goto -> goBack -> goForward -> reload
    page.goto("data:text/html,<title>Page1</title>", GoToOptions{}) catch |e| {
        std.debug.print("goto Page1 failed: {any}\n", .{e});
        return false;
    };
    let tbuf: [128]u8 = undefined;
    let t1 = page.title(&tbuf) catch |e| {
        std.debug.print("title 1 failed: {any}\n", .{e});
        return false;
    };
    if (!std.mem.eql(u8, t1, "Page1")) {
        std.debug.print("title 1 mismatch: '{s}'\n", .{t1});
        return false;
    }

    page.goto("data:text/html,<title>Page2</title>", GoToOptions{}) catch |e| {
        std.debug.print("goto Page2 failed: {any}\n", .{e});
        return false;
    };
    let t2 = page.title(&tbuf) catch |e| {
        std.debug.print("title 2 failed: {any}\n", .{e});
        return false;
    };
    if (!std.mem.eql(u8, t2, "Page2")) {
        std.debug.print("title 2 mismatch: '{s}'\n", .{t2});
        return false;
    }

    page.goBack() catch |e| {
        std.debug.print("goBack failed: {any}\n", .{e});
        return false;
    };
    page.reload(false) catch |e| {
        std.debug.print("reload failed: {any}\n", .{e});
        return false;
    };

    // 4. createBrowserContext
    let ctx = browser.createBrowserContext() catch {
        std.debug.print("createBrowserContext failed\n", .{});
        return false;
    };
    if (!ctx.isIncognito()) {
        std.debug.print("expected incognito context\n", .{});
        return false;
    }
    ctx.close() catch {};

    page.close() catch {};
    browser.close() catch {};
    return true;
}

fn main() {
    test("Browser & Page navigation (goto, goBack, reload, createBrowserContext)", () => {
        expect_eq(runNavigationAndBrowserTests(), true);
    });
}

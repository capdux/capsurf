import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    HttpHeader,
    CookieParam,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
} from "puppeteer";

fn runInterceptionAndNetTests(): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        remote_debugging_port: 19325,
        user_data_dir: "/tmp/pptr-pkg-test-19325",
    }) catch return false;
    defer browser.deinit();

    let page = browser.newPage() catch return false;

    // 1. setUserAgent
    page.setUserAgent("CapSurf-Puppeteer-Test/25.19") catch {
        std.debug.print("setUserAgent failed\n", .{});
        return false;
    };
    let ebuf: [256]u8 = undefined;
    let r_ua = page.evaluate("navigator.userAgent", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_ua.value_json, "CapSurf-Puppeteer-Test/25.19")) {
        std.debug.print("userAgent mismatch: {s}\n", .{r_ua.value_json});
        return false;
    }

    // 2. setExtraHttpHeaders
    let headers: [1]HttpHeader = [ HttpHeader{ name: "X-CapSurf-Test", value: "ok" } ];
    page.setExtraHttpHeaders(&headers) catch {
        std.debug.print("setExtraHttpHeaders failed\n", .{});
        return false;
    };

    // 3. setRequestInterception(true) & disable
    page.setRequestInterception(true) catch {
        std.debug.print("setRequestInterception(true) failed\n", .{});
        return false;
    };
    page.setRequestInterception(false) catch {
        std.debug.print("setRequestInterception(false) failed\n", .{});
        return false;
    };

    // 4. goto after disabling interception
    page.goto("data:text/html,<h1>InterceptionOK</h1>", GoToOptions{}) catch {
        std.debug.print("goto after interception disable failed\n", .{});
        return false;
    };

    browser.close() catch {};
    return true;
}

fn main() {
    test("Page.setUserAgent, setExtraHttpHeaders, setRequestInterception", () => {
        expect_eq(runInterceptionAndNetTests(), true);
    });
}

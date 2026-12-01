import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
} from "puppeteer";

fn runSmoke(): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        remote_debugging_port: 19320,
        user_data_dir: "/tmp/pptr-pkg-test-19320",
    }) catch {
        std.debug.print("Puppeteer.launch failed\n", .{});
        return false;
    };
    defer browser.deinit();

    if (!browser.isConnected()) return false;

    let vbuf: [256]u8 = undefined;
    let ver = browser.version(&vbuf) catch "";
    std.debug.print("Browser.version: {s}\n", .{ver});
    if (ver.len == 0) return false;

    let page = browser.newPage() catch {
        std.debug.print("newPage failed\n", .{});
        return false;
    };

    page.goto("data:text/html,<title>CapSurf-Pptr-Smoke</title><h1>Hello</h1>", GoToOptions{}) catch {
        std.debug.print("goto failed\n", .{});
        return false;
    };

    let tbuf: [256]u8 = undefined;
    let page_title = page.title(&tbuf) catch "";
    if (!std.mem.eql(u8, page_title, "CapSurf-Pptr-Smoke")) {
        std.debug.print("title mismatch: {s}\n", .{page_title});
        return false;
    }

    let ebuf: [512]u8 = undefined;
    let res = page.evaluate("1 + 2 * 3", &ebuf) catch EvaluateResult{};
    if (res.has_exception) return false;
    if (!std.mem.eql(u8, res.value_json, "7")) {
        std.debug.print("eval mismatch: {s}\n", .{res.value_json});
        return false;
    }

    browser.close() catch {};
    return true;
}

fn main() {
    test("Puppeteer.launch and basic navigation + evaluate", () => {
        expect_eq(runSmoke(), true);
    });
}

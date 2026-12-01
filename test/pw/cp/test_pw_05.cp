import { test, expect_true } from "cap:test";
import { chromium, Browser, Page, LaunchOptions, ScreenshotOptions } from "playwright";

fn main() {
    test("PW-05 page.screenshot captures PNG data", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer std.debug.assert(gpa.deinit() == .ok);
        const alloc: std.mem.Allocator = gpa.allocator();
        let browser: Browser = chromium.launch(alloc, LaunchOptions{
            headless: true,
            executable_path: "/usr/local/bin/chromium",
            remote_debugging_port: 19314,
            user_data_dir: "/tmp/pw-pkg-test-19314",
        }) catch {
            expect_true(false);
            return;
        };
        defer browser.deinit();
        defer browser.close();

        const page: *Page = browser.newPage() catch {
            expect_true(false);
            return;
        };
        * = page.goto("data:text/html,<body style='background:#123456'><h1>Screenshot</h1></body>", .{}) catch {
            expect_true(false);
            return;
        };

        const shot = page.screenshot(ScreenshotOptions{
            format: "png",
            full_page: false,
        }) catch {
            expect_true(false);
            return;
        };
        expect_true(shot.len > 64);
        expect_true(std.mem.startsWith(u8, shot, "iVBORw0KGgo"));
    });
}

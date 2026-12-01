import { test, expect_eq, expect_true } from "cap:test";
import { chromium, Browser, BrowserContext, Cookie, LaunchOptions } from "playwright";

fn main() {
    test("PW-07 context cookies addCookies + cookies + clearCookies", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer std.debug.assert(gpa.deinit() == .ok);
        const alloc: std.mem.Allocator = gpa.allocator();
        let browser: Browser = chromium.launch(alloc, LaunchOptions{
            headless: true,
            executable_path: "/usr/local/bin/chromium",
            remote_debugging_port: 19316,
            user_data_dir: "/tmp/pw-pkg-test-19316",
        }) catch {
            expect_true(false);
            return;
        };
        defer browser.deinit();
        defer browser.close();

        const ctx: *BrowserContext = browser.newContext(.{}) catch {
            expect_true(false);
            return;
        };
        const new_cookies: [1]Cookie = [
            Cookie{
                name: "session_id",
                value: "abc123",
                domain: "example.com",
                path: "/",
            },
        ];
        ctx.addCookies(&new_cookies) catch {
            expect_true(false);
            return;
        };
        expect_eq(ctx.cookies().len, 1);
        expect_eq(ctx.cookies()[0].name, "session_id");
        expect_eq(ctx.cookies()[0].value, "abc123");

        ctx.clearCookies();
        expect_eq(ctx.cookies().len, 0);
    });
}

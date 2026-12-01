import { test, expect_eq, expect_true } from "cap:test";
import { chromium, Browser, Page, Locator, LaunchOptions } from "playwright";

fn main() {
    test("PW-03 locator.click + locator.textContent", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer std.debug.assert(gpa.deinit() == .ok);
        const alloc: std.mem.Allocator = gpa.allocator();
        std.debug.print("[PW-03] launching...\n", .{});
        let browser: Browser = chromium.launch(alloc, LaunchOptions{
            headless: true,
            executable_path: "/usr/local/bin/chromium",
            remote_debugging_port: 19312,
            user_data_dir: "/tmp/pw-pkg-test-19312",
        }) catch {
            expect_true(false);
            return;
        };
        defer browser.deinit();
        defer browser.close();

        std.debug.print("[PW-03] newPage...\n", .{});
        const page: *Page = browser.newPage() catch {
            expect_true(false);
            return;
        };
        std.debug.print("[PW-03] goto...\n", .{});
        * = page.goto(
            "data:text/html,<button id='btn' onclick=\"window.clicked='yes';document.getElementById('out').textContent='Clicked!';\">Go</button><span id='out'>Idle</span>",
            .{},
        ) catch {
            expect_true(false);
            return;
        };

        std.debug.print("[PW-03] locator...\n", .{});
        const btn: Locator = page.locator("#btn");
        std.debug.print("[PW-03] isVisible...\n", .{});
        const vis = btn.isVisible() catch false;
        std.debug.print("[PW-03] isVisible={}\n", .{vis});
        expect_true(vis);
        std.debug.print("[PW-03] click...\n", .{});
        btn.click() catch {
            expect_true(false);
            return;
        };

        std.debug.print("[PW-03] evaluate...\n", .{});
        const clicked = page.evaluate("window.clicked") catch "";
        expect_true(std.mem.indexOf(u8, clicked, "yes") != null);

        std.debug.print("[PW-03] textContent...\n", .{});
        const out_loc: Locator = page.locator("#out");
        const txt = out_loc.textContent(alloc) catch {
            expect_true(false);
            return;
        };
        defer alloc.free(txt);
        expect_eq(txt, "Clicked!");
    });
}

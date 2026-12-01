import { test, expect_eq, expect_true } from "cap:test";
import { chromium, Browser, Page, Locator, LaunchOptions } from "playwright";

fn main() {
    test("PW-04 locator.fill + locator.getAttribute + locator.count", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer std.debug.assert(gpa.deinit() == .ok);
        const alloc: std.mem.Allocator = gpa.allocator();
        let browser: Browser = chromium.launch(alloc, LaunchOptions{
            headless: true,
            executable_path: "/usr/local/bin/chromium",
            remote_debugging_port: 19313,
            user_data_dir: "/tmp/pw-pkg-test-19313",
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
        * = page.goto(
            "data:text/html,<input id='name' type='text' placeholder='Enter name' /><div class='item'>A</div><div class='item'>B</div>",
            .{},
        ) catch {
            expect_true(false);
            return;
        };

        const input: Locator = page.locator("#name");
        input.fill("CapSurfPW") catch {
            expect_true(false);
            return;
        };

        const val_json = page.evaluate("document.getElementById('name').value") catch "";
        expect_true(std.mem.indexOf(u8, val_json, "CapSurfPW") != null);

        const ph = input.getAttribute(alloc, "placeholder") catch null;
        if (ph_val := ph) {
            defer alloc.free(ph_val);
            expect_eq(ph_val, "Enter name");
        } else {
            expect_true(false);
        }

        const items: Locator = page.locator(".item");
        const cnt = items.count() catch 0;
        expect_eq(cnt, 2);
    });
}

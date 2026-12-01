import { test, expect_eq, expect_true } from "cap:test";
import { chromium, Browser, Page, Route, Request, LaunchOptions, FulfillOptions } from "playwright";

fn testRouteFulfillHandler(ctx: usize, route: *Route) {
    let hit_count: *usize! = unsafe { @ptrFromInt(ctx) };
    unsafe { hit_count.* += 1; }
    route.fulfill(FulfillOptions{
        status: 200,
        content_type: "application/json",
        body: "{\"intercepted\":true}",
    }) catch {};
}

fn testRouteAbortHandler(ctx: usize, route: *Route) {
    let hit_count: *usize! = unsafe { @ptrFromInt(ctx) };
    unsafe { hit_count.* += 1; }
    route.abort("blockedbyclient") catch {};
}

fn main() {
    test("PW-06 page.route + fulfill + abort + unroute", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer std.debug.assert(gpa.deinit() == .ok);
        const alloc: std.mem.Allocator = gpa.allocator();
        let browser: Browser = chromium.launch(alloc, LaunchOptions{
            headless: true,
            executable_path: "/usr/local/bin/chromium",
            remote_debugging_port: 19315,
            user_data_dir: "/tmp/pw-pkg-test-19315",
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

        let fulfill_hits: usize = 0;
        let abort_hits: usize = 0;

        page.route("**/api/data", testRouteFulfillHandler, unsafe { @intFromPtr(&fulfill_hits) }) catch {
            expect_true(false);
            return;
        };
        page.route("**/blocked.js", testRouteAbortHandler, unsafe { @intFromPtr(&abort_hits) }) catch {
            expect_true(false);
            return;
        };

        let r1 = Route{
            request: Request{ url: "https://example.com/api/data", method: "GET" },
        };
        expect_true(page.dispatchRoute(&r1));
        expect_eq(fulfill_hits, 1);
        expect_eq(r1.fulfill_status, 200);
        expect_eq(r1.fulfill_body, "{\"intercepted\":true}");

        let r2 = Route{
            request: Request{ url: "https://example.com/blocked.js", method: "GET" },
        };
        expect_true(page.dispatchRoute(&r2));
        expect_eq(abort_hits, 1);
        expect_eq(r2.abort_error_code, "blockedbyclient");

        page.unroute("**/api/data");
        let r3 = Route{
            request: Request{ url: "https://example.com/api/data", method: "GET" },
        };
        expect_true(!page.dispatchRoute(&r3));
    });
}

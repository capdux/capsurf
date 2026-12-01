import { test, expect_eq, expect_true } from "cap:test";
import {
    chromium,
    Browser,
    BrowserContext,
    Page,
    Locator,
    Route,
    Request,
    Response,
    Cookie,
    LaunchOptions,
    ScreenshotOptions,
    FulfillOptions,
    PlaywrightError,
} from "playwright";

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
    test("PW-01 chromium.launch + page.goto + page.evaluate", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer std.debug.assert(gpa.deinit() == .ok);
        const alloc: std.mem.Allocator = gpa.allocator();
        let browser: Browser = chromium.launch(alloc, LaunchOptions{
            headless: true,
            executable_path: "/usr/local/bin/chromium",
            remote_debugging_port: 19310,
            user_data_dir: "/tmp/pw-pkg-test-19310",
        }) catch {
            expect_true(false);
            return;
        };
        defer browser.deinit();
        defer browser.close();

        expect_true(browser.isConnected());
        expect_true(browser.version().len > 0);

        const page: *Page = browser.newPage() catch {
            expect_true(false);
            return;
        };
        const resp = page.goto("data:text/html,<title>PW-Pkg-Test</title><h1>Hello Playwright</h1>", .{}) catch {
            expect_true(false);
            return;
        };
        expect_true(resp.isOk());
        expect_eq(resp.status, 200);

        const title_json = page.evaluate("document.title") catch {
            expect_true(false);
            return;
        };
        expect_true(std.mem.indexOf(u8, title_json, "PW-Pkg-Test") != null);
    });

    test("PW-02 multi-context and multi-page isolation", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer std.debug.assert(gpa.deinit() == .ok);
        const alloc: std.mem.Allocator = gpa.allocator();
        let browser: Browser = chromium.launch(alloc, LaunchOptions{
            headless: true,
            executable_path: "/usr/local/bin/chromium",
            remote_debugging_port: 19311,
            user_data_dir: "/tmp/pw-pkg-test-19311",
        }) catch {
            expect_true(false);
            return;
        };
        defer browser.deinit();
        defer browser.close();

        const ctx1: *BrowserContext = browser.newContext(.{}) catch {
            expect_true(false);
            return;
        };
        const ctx2: *BrowserContext = browser.newContext(.{}) catch {
            expect_true(false);
            return;
        };
        expect_eq(browser.contexts().len, 2);

        const p1: *Page = ctx1.newPage() catch {
            expect_true(false);
            return;
        };
        const p2: *Page = ctx1.newPage() catch {
            expect_true(false);
            return;
        };
        const p3: *Page = ctx2.newPage() catch {
            expect_true(false);
            return;
        };
        expect_eq(ctx1.pages().len, 2);
        expect_eq(ctx2.pages().len, 1);

        * = p1.goto("data:text/html,<title>Page1</title>", .{}) catch {};
        * = p2.goto("data:text/html,<title>Page2</title>", .{}) catch {};
        * = p3.goto("data:text/html,<title>Page3</title>", .{}) catch {};

        const t1 = p1.evaluate("document.title") catch "";
        const t2 = p2.evaluate("document.title") catch "";
        const t3 = p3.evaluate("document.title") catch "";
        expect_true(std.mem.indexOf(u8, t1, "Page1") != null);
        expect_true(std.mem.indexOf(u8, t2, "Page2") != null);
        expect_true(std.mem.indexOf(u8, t3, "Page3") != null);

        ctx2.close();
        expect_true(ctx2.closed);
    });

    test("PW-03 locator.click + locator.textContent", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer std.debug.assert(gpa.deinit() == .ok);
        const alloc: std.mem.Allocator = gpa.allocator();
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

        const page: *Page = browser.newPage() catch {
            expect_true(false);
            return;
        };
        * = page.goto(
            "data:text/html,<button id='btn' onclick=\"window.clicked='yes';document.getElementById('out').textContent='Clicked!';\">Go</button><span id='out'>Idle</span>",
            .{},
        ) catch {
            expect_true(false);
            return;
        };

        const btn: Locator = page.locator("#btn");
        expect_true(btn.isVisible() catch false);
        btn.click() catch {
            expect_true(false);
            return;
        };

        const clicked = page.evaluate("window.clicked") catch "";
        expect_true(std.mem.indexOf(u8, clicked, "yes") != null);

        const out_loc: Locator = page.locator("#out");
        const txt = out_loc.textContent(alloc) catch {
            expect_true(false);
            return;
        };
        defer alloc.free(txt);
        expect_eq(txt, "Clicked!");
    });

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

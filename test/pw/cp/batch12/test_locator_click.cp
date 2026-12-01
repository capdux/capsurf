import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[locator_click] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_click] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[locator_click] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let btn_buf: [128]u8 = undefined;
    const button_url = std.fmt.bufPrint(&btn_buf, "http://127.0.0.1:{d}/input/button.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[locator_click] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_click] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke
    if (shouldRunCase(case_filter, "should work @smoke")) {
        let ok = false;
        if (resp := (page.goto(button_url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                const button = page.locator("button");
                button.click() catch {
                    checkCase(&passed, &failed, "1. should work @smoke", false);
                    ok = false;
                };
                const res = page.evaluate("window['result']") catch "";
                ok = std.mem.indexOf(u8, res, "Clicked") != null;
            }
        }
        checkCase(&passed, &failed, "1. should work @smoke", ok);
    }

    // 2. should work with Node removed
    if (shouldRunCase(case_filter, "should work with Node removed")) {
        let ok = false;
        if (resp := (page.goto(button_url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                * = page.evaluate("delete window['Node']") catch "";
                const button = page.locator("button");
                let clicked = true;
                button.click() catch {
                    clicked = false;
                };
                if (clicked) {
                    const res = page.evaluate("window['result']") catch "";
                    ok = std.mem.indexOf(u8, res, "Clicked") != null;
                }
            }
        }
        checkCase(&passed, &failed, "2. should work with Node removed", ok);
    }

    // 3. should double click the button
    if (shouldRunCase(case_filter, "should double click the button")) {
        let ok = false;
        if (resp := (page.goto(button_url, GotoOptions{}) catch null)) {
            if (resp.status == 200) {
                * = page.evaluate("window['result'] = 'Was not double clicked'; document.querySelector('button').addEventListener('dblclick', function() { window['result'] = 'Double clicked'; }, false)") catch "";
                const button = page.locator("button");
                let dblclicked = true;
                button.dblclick() catch {
                    dblclicked = false;
                };
                if (dblclicked) {
                    const res = page.evaluate("window['result']") catch "";
                    ok = std.mem.indexOf(u8, res, "Double clicked") != null;
                }
            }
        }
        checkCase(&passed, &failed, "3. should double click the button", ok);
    }

    // 4. should click if the target element is removed in pointerup event
    if (shouldRunCase(case_filter, "should click if the target element is removed in pointerup event")) {
        let ok = false;
        page.setContent("<button id=clickme>Clickable</button>") catch {};
        * = page.evaluate("document.querySelector('#clickme').addEventListener('pointerup', function() { this.remove(); }, false)") catch "";
        let clicked = true;
        page.locator("#clickme").click() catch {
            clicked = false;
        };
        if (clicked) {
            const rem = page.evaluate("document.querySelector('#clickme') === null") catch "";
            ok = std.mem.indexOf(u8, rem, "\"value\":true") != null;
        }
        checkCase(&passed, &failed, "4. should click if the target element is removed in pointerup event", ok);
    }

    // 5. should click if the target element is removed in pointerdown event
    if (shouldRunCase(case_filter, "should click if the target element is removed in pointerdown event")) {
        let ok = false;
        page.setContent("<button id=clickme>Clickable</button>") catch {};
        * = page.evaluate("document.querySelector('#clickme').addEventListener('pointerdown', function() { this.remove(); }, false)") catch "";
        let clicked = true;
        page.locator("#clickme").click() catch {
            clicked = false;
        };
        if (clicked) {
            const rem = page.evaluate("document.querySelector('#clickme') === null") catch "";
            ok = std.mem.indexOf(u8, rem, "\"value\":true") != null;
        }
        checkCase(&passed, &failed, "5. should click if the target element is removed in pointerdown event", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

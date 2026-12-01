import { chromium, Browser, Page, LaunchOptions, GotoOptions, expect, PlaywrightError } from "playwright";
import { MiniHttpServer } from "./mini_http";

@c {
    fn usleep(usec: u32): i32;
}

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
        std.debug.print("[matchers_misc] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[matchers_misc] FAIL: {s}\n", .{name});
    }
}

struct NavArgs {
    page: *Page,
    grid_url: []const u8,
}

fn delayedNavWorker(args: *NavArgs) {
    * = usleep(300000);
    * = args.page.goto(args.grid_url, GotoOptions{}) catch {};
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19876);
    if (!srv.start()) {
        std.debug.print("[matchers_misc] failed to start MiniHttpServer on 19876\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[matchers_misc] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[matchers_misc] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should outlive frame navigation
    if (shouldRunCase(case_filter, "should outlive frame navigation")) {
        * = page.goto("http://127.0.0.1:19876/empty.html", GotoOptions{}) catch {};
        let nav_args = NavArgs{
            page: page,
            grid_url: "http://127.0.0.1:19876/grid.html",
        };
        const th = std.Thread.spawn(.{}, delayedNavWorker, .{&nav_args}) catch null;
        // GAP: LocatorAssertions.toBeEmpty() not implemented; verify toBeAttached() + toHaveText("") outlives navigation.
        let ok = true;
        expect(page.locator(".box").first()).withTimeout(4000).toBeAttached() catch {
            ok = false;
        };
        if (ok) {
            expect(page.locator(".box").first()).withTimeout(2000).toHaveText("") catch {
                ok = false;
            };
        }
        if (t := th) t.join();
        checkCase(&passed, &failed, "should outlive frame navigation", ok);
    }

    // 2. should print no-locator-resolved error when locator matcher did not resolve to any element
    if (shouldRunCase(case_filter, "should print no-locator-resolved error")) {
        const my_loc = page.locator(".nonexisting");
        const exp = expect(my_loc).withTimeout(20);

        let all_timed_out = true;
        exp.toBeAttached() catch |e| {
            if (e != PlaywrightError.Timeout) all_timed_out = false;
        };
        // Note: toHaveJSProperty is missing in LocatorAssertions; test toHaveText / toContainText.
        exp.not().toHaveText("abc") catch {
            all_timed_out = false;
        };
        exp.toContainText("abc") catch |e| {
            if (e != PlaywrightError.Timeout) all_timed_out = false;
        };

        // GAP: PlaywrightError.Timeout carries no descriptive error message string ("waiting for locator(...)" / "Error: element(s) not found").
        checkCase(&passed, &failed, "should print no-locator-resolved error", all_timed_out);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

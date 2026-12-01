import { chromium, Browser, Page, LaunchOptions, Locator } from "playwright";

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
        std.debug.print("[locator_wait_for_function] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_wait_for_function] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[locator_wait_for_function] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_wait_for_function] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should wait for an attribute to appear
    if (shouldRunCase(case_filter, "should wait for an attribute to appear")) {
        page.setContent("<button id=toggle>Menu</button>") catch {};
        const loc: Locator = page.locator("#toggle");
        * = loc;
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should wait for an attribute to appear", false);
    }

    // 2. should return immediately when already truthy
    if (shouldRunCase(case_filter, "should return immediately when already truthy")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should return immediately when already truthy", false);
    }

    // 3. should accept ElementHandle arguments
    if (shouldRunCase(case_filter, "should accept ElementHandle arguments")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should accept ElementHandle arguments", false);
    }

    // 4. should accept string expression
    if (shouldRunCase(case_filter, "should accept string expression")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should accept string expression", false);
    }

    // 5. should resolve a promise returned by the predicate
    if (shouldRunCase(case_filter, "should resolve a promise returned by the predicate")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should resolve a promise returned by the predicate", false);
    }

    // 6. should wait for element to appear and survive rerender
    if (shouldRunCase(case_filter, "should wait for element to appear and survive rerender")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should wait for element to appear and survive rerender", false);
    }

    // 7. should throw when predicate throws
    if (shouldRunCase(case_filter, "should throw when predicate throws")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should throw when predicate throws", false);
    }

    // 8. should throw on strict mode violation
    if (shouldRunCase(case_filter, "should throw on strict mode violation")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should throw on strict mode violation", false);
    }

    // 9. should abort via signal
    if (shouldRunCase(case_filter, "should abort via signal")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() & AbortSignal missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should abort via signal", false);
    }

    // 10. should abort via already-aborted signal
    if (shouldRunCase(case_filter, "should abort via already-aborted signal")) {
        std.debug.print("[locator_wait_for_function] GAP: Locator.waitForFunction() & AbortSignal missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should abort via already-aborted signal", false);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

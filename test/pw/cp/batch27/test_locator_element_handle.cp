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
        std.debug.print("[locator_element_handle] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_element_handle] FAIL: {s}\n", .{name});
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
        std.debug.print("[locator_element_handle] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_element_handle] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should query existing element @smoke
    if (shouldRunCase(case_filter, "should query existing element @smoke")) {
        const html_loc: Locator = page.locator("html");
        const second: Locator = html_loc.locator(".second");
        const inner: Locator = second.locator(".inner");
        * = inner;
        std.debug.print("[locator_element_handle] GAP: Locator.elementHandle() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should query existing element @smoke", false);
    }

    // 2. should query existing elements
    if (shouldRunCase(case_filter, "should query existing elements")) {
        std.debug.print("[locator_element_handle] GAP: Locator.elementHandles() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should query existing elements", false);
    }

    // 3. should return empty array for non-existing elements
    if (shouldRunCase(case_filter, "should return empty array for non-existing elements")) {
        std.debug.print("[locator_element_handle] GAP: Locator.elementHandles() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "should return empty array for non-existing elements", false);
    }

    // 4. xpath should query existing element
    if (shouldRunCase(case_filter, "xpath should query existing element")) {
        std.debug.print("[locator_element_handle] GAP: Locator.elementHandle() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "xpath should query existing element", false);
    }

    // 5. xpath should return null for non-existing element
    if (shouldRunCase(case_filter, "xpath should return null for non-existing element")) {
        std.debug.print("[locator_element_handle] GAP: Locator.elementHandles() missing in packages/playwright/src/locator.cp\n", .{});
        checkCase(&passed, &failed, "xpath should return null for non-existing element", false);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

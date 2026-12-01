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
        std.debug.print("[locator_list] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_list] FAIL: {s}\n", .{name});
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
        std.debug.print("[locator_list] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_list] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. locator.all should work
    if (shouldRunCase(case_filter, "locator.all should work")) {
        page.setContent("<div><p>A</p><p>B</p><p>C</p></div>") catch {};
        const loc: Locator = page.locator("div >> p");
        let ok = false;
        if (all_locs := (loc.all(alloc) catch null)) {
            if (all_locs.len == 3) {
                const t0 = all_locs[0].textContent(alloc) catch "";
                const t1 = all_locs[1].textContent(alloc) catch "";
                const t2 = all_locs[2].textContent(alloc) catch "";
                ok = std.mem.eql(u8, t0, "A") && std.mem.eql(u8, t1, "B") && std.mem.eql(u8, t2, "C");
            }
        }
        checkCase(&passed, &failed, "locator.all should work", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

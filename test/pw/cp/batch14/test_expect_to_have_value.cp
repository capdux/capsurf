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
        std.debug.print("[expect_to_have_value] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_to_have_value] FAIL: {s}\n", .{name});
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
        std.debug.print("[expect_to_have_value] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_to_have_value] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        page.setContent("<input id=node></input>") catch {};
        const loc: Locator = page.locator("#node");
        loc.fill("Text content") catch {};
        const val = loc.inputValue(alloc) catch "";
        checkCase(&passed, &failed, "should work", std.mem.eql(u8, val, "Text content"));
    }

    // 2. should work with label
    if (shouldRunCase(case_filter, "should work with label")) {
        page.setContent("<label><input></input></label>") catch {};
        page.locator("label input").fill("Text content") catch {};
        const val = page.locator("label input").inputValue(alloc) catch "";
        checkCase(&passed, &failed, "should work with label", std.mem.eql(u8, val, "Text content"));
    }

    // 3. should work with regex
    if (shouldRunCase(case_filter, "should work with regex")) {
        page.setContent("<input id=node></input>") catch {};
        const loc: Locator = page.locator("#node");
        loc.fill("Text content") catch {};
        const val = loc.inputValue(alloc) catch "";
        const re = /Text/;
        checkCase(&passed, &failed, "should work with regex", re.test(val));
    }

    // 4. single selectOption
    if (shouldRunCase(case_filter, "selectOption single")) {
        page.setContent("<select><option value=\"R\">Red</option><option value=\"G\">Green</option><option value=\"B\">Blue</option></select>") catch {};
        const loc: Locator = page.locator("select");
        loc.selectOption("G") catch {};
        const val = loc.inputValue(alloc) catch "";
        checkCase(&passed, &failed, "selectOption single", std.mem.eql(u8, val, "G"));
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

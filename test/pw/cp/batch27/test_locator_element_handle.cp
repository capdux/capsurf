import { chromium, Browser, Page, LaunchOptions, Locator, ElementHandle } from "playwright";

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
        page.setContent("<html><body><div class=\"first\"></div><div class=\"second\"><div class=\"inner\">A</div></div></body></html>") catch {};
        const html_loc: Locator = page.locator("html");
        const second: Locator = html_loc.locator(".second");
        const inner: Locator = second.locator(".inner");
        let ok = false;
        if (eh := inner.elementHandle() catch null) {
            let mut_eh = eh;
            defer mut_eh.dispose() catch {};
            const txt = mut_eh.textContent(alloc) catch "";
            ok = std.mem.eql(u8, txt, "A");
        }
        checkCase(&passed, &failed, "should query existing element @smoke", ok);
    }

    // 2. should query existing elements
    if (shouldRunCase(case_filter, "should query existing elements")) {
        page.setContent("<html><body><span>A</span><br/><span>B</span></body></html>") catch {};
        const html_loc: Locator = page.locator("html");
        let ok = false;
        if (handles := html_loc.locator("span").elementHandles(alloc) catch null) {
            if (handles.len == 2) {
                let h0 = handles[0];
                let h1 = handles[1];
                defer h0.dispose() catch {};
                defer h1.dispose() catch {};
                const t0 = h0.textContent(alloc) catch "";
                const t1 = h1.textContent(alloc) catch "";
                ok = std.mem.eql(u8, t0, "A") && std.mem.eql(u8, t1, "B");
            }
        }
        checkCase(&passed, &failed, "should query existing elements", ok);
    }

    // 3. should return empty array for non-existing elements
    if (shouldRunCase(case_filter, "should return empty array for non-existing elements")) {
        page.setContent("<html><body><span>A</span><br/><span>B</span></body></html>") catch {};
        const html_loc: Locator = page.locator("html");
        let ok = false;
        if (handles := html_loc.locator("div").elementHandles(alloc) catch null) {
            ok = handles.len == 0;
        }
        checkCase(&passed, &failed, "should return empty array for non-existing elements", ok);
    }

    // 4. xpath should query existing element
    if (shouldRunCase(case_filter, "xpath should query existing element")) {
        page.setContent("<html><body><div class=\"second\"><div class=\"inner\">A</div></div></body></html>") catch {};
        const html_loc: Locator = page.locator("html");
        const second: Locator = html_loc.locator("xpath=/body/div[contains(@class, 'second')]");
        const inner: Locator = second.locator("xpath=./div[contains(@class, 'inner')]");
        let ok = false;
        if (eh := inner.elementHandle() catch null) {
            let mut_eh = eh;
            defer mut_eh.dispose() catch {};
            const txt = mut_eh.textContent(alloc) catch "";
            ok = std.mem.eql(u8, txt, "A");
        }
        checkCase(&passed, &failed, "xpath should query existing element", ok);
    }

    // 5. xpath should return null for non-existing element
    if (shouldRunCase(case_filter, "xpath should return null for non-existing element")) {
        page.setContent("<html><body></body></html>") catch {};
        const html_loc: Locator = page.locator("html");
        let ok = false;
        if (handles := html_loc.locator("xpath=/div/span").elementHandles(alloc) catch null) {
            ok = handles.len == 0;
        }
        checkCase(&passed, &failed, "xpath should return null for non-existing element", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

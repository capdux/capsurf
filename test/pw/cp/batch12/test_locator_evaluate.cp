import { chromium, Browser, Page, LaunchOptions } from "playwright";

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
        std.debug.print("[locator_evaluate] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[locator_evaluate] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[locator_evaluate] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_evaluate] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke
    if (shouldRunCase(case_filter, "should work @smoke")) {
        let ok = false;
        page.setContent("<html><body><div class=\"tweet\"><div class=\"like\">100</div><div class=\"retweets\">10</div></div></body></html>") catch {};
        const tweet = page.locator(".tweet .like");
        if (res := (tweet.evaluate(alloc, "node => node.innerText") catch null)) {
            defer alloc.free(res);
            ok = std.mem.eql(u8, res, "100");
        }
        checkCase(&passed, &failed, "1. should work @smoke", ok);
    }

    // 2. should retrieve content from subtree
    if (shouldRunCase(case_filter, "should retrieve content from subtree")) {
        let ok = false;
        page.setContent("<div class=\"a\">not-a-child-div</div><div id=\"myId\"><div class=\"a\">a-child-div</div></div>") catch {};
        const loc = page.locator("#myId .a");
        if (res := (loc.evaluate(alloc, "node => node.innerText") catch null)) {
            defer alloc.free(res);
            ok = std.mem.eql(u8, res, "a-child-div");
        }
        checkCase(&passed, &failed, "2. should retrieve content from subtree", ok);
    }

    // 3. should work for all
    if (shouldRunCase(case_filter, "should work for all")) {
        let ok = false;
        page.setContent("<html><body><div class=\"tweet\"><div class=\"like\">100</div><div class=\"like\">10</div></div></body></html>") catch {};
        const tweet = page.locator(".tweet .like");
        if (res := (tweet.evaluateAll(alloc, "nodes => nodes.map(n => n.innerText)") catch null)) {
            defer alloc.free(res);
            ok = std.mem.eql(u8, res, "[\"100\",\"10\"]");
        }
        checkCase(&passed, &failed, "3. should work for all", ok);
    }

    // 4. should retrieve content from subtree for all
    if (shouldRunCase(case_filter, "should retrieve content from subtree for all")) {
        let ok = false;
        page.setContent("<div class=\"a\">not-a-child-div</div><div id=\"myId\"><div class=\"a\">a1-child-div</div><div class=\"a\">a2-child-div</div></div>") catch {};
        const loc = page.locator("#myId .a");
        if (res := (loc.evaluateAll(alloc, "nodes => nodes.map(n => n.innerText)") catch null)) {
            defer alloc.free(res);
            ok = std.mem.eql(u8, res, "[\"a1-child-div\",\"a2-child-div\"]");
        }
        checkCase(&passed, &failed, "4. should retrieve content from subtree for all", ok);
    }

    // 5. should not throw in case of missing selector for all
    if (shouldRunCase(case_filter, "should not throw in case of missing selector for all")) {
        let ok = false;
        page.setContent("<div class=\"a\">not-a-child-div</div><div id=\"myId\"></div>") catch {};
        const loc = page.locator("#myId .a");
        if (res := (loc.evaluateAll(alloc, "nodes => nodes.length") catch null)) {
            defer alloc.free(res);
            ok = std.mem.eql(u8, res, "0");
        }
        checkCase(&passed, &failed, "5. should not throw in case of missing selector for all", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

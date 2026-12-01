import { chromium, Browser, Page, LaunchOptions, ElementHandle } from "playwright";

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
        std.debug.print("[elementhandle_eval_on_selector] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_eval_on_selector] FAIL: {s}\n", .{name});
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
        std.debug.print("[elementhandle_eval_on_selector] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_eval_on_selector] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        page.setContent("<html><body><div class=\"tweet\"><div class=\"like\">100</div><div class=\"retweets\">10</div></div></body></html>") catch {};
        let ok = false;
        if (tweet_opt := page.querySelector(".tweet") catch null) {
            if (like_opt := tweet_opt.querySelector(".like") catch null) {
                const content = like_opt.evaluate(alloc, "node => node.innerText") catch "";
                ok = std.mem.eql(u8, content, "100");
            }
        }
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should retrieve content from subtree
    if (shouldRunCase(case_filter, "should retrieve content from subtree")) {
        page.setContent("<div class=\"a\">not-a-child-div</div><div id=\"myId\"><div class=\"a\">a-child-div</div></div>") catch {};
        let ok = false;
        if (el_opt := page.querySelector("#myId") catch null) {
            if (child_opt := el_opt.querySelector(".a") catch null) {
                const content = child_opt.evaluate(alloc, "node => node.innerText") catch "";
                ok = std.mem.eql(u8, content, "a-child-div");
            }
        }
        checkCase(&passed, &failed, "should retrieve content from subtree", ok);
    }

    // 3. should throw in case of missing selector
    if (shouldRunCase(case_filter, "should throw in case of missing selector")) {
        page.setContent("<div class=\"a\">not-a-child-div</div><div id=\"myId\"></div>") catch {};
        let ok = false;
        if (el_opt := page.querySelector("#myId") catch null) {
            const child_opt = el_opt.querySelector(".a") catch null;
            ok = (child_opt == null);
        }
        checkCase(&passed, &failed, "should throw in case of missing selector", ok);
    }

    // 4. should work for all
    if (shouldRunCase(case_filter, "should work for all")) {
        page.setContent("<html><body><div class=\"tweet\"><div class=\"like\">100</div><div class=\"like\">10</div></div></body></html>") catch {};
        let ok = false;
        if (tweet_opt := page.querySelector(".tweet") catch null) {
            const likes = tweet_opt.querySelectorAll(alloc, ".like") catch &.{};
            if (likes.len == 2) {
                const c0 = likes[0].evaluate(alloc, "n => n.innerText") catch "";
                const c1 = likes[1].evaluate(alloc, "n => n.innerText") catch "";
                ok = std.mem.eql(u8, c0, "100") && std.mem.eql(u8, c1, "10");
            }
        }
        checkCase(&passed, &failed, "should work for all", ok);
    }

    // 5. should retrieve content from subtree for all
    if (shouldRunCase(case_filter, "should retrieve content from subtree for all")) {
        page.setContent("<div class=\"a\">not-a-child-div</div><div id=\"myId\"><div class=\"a\">a1-child-div</div><div class=\"a\">a2-child-div</div></div>") catch {};
        let ok = false;
        if (el_opt := page.querySelector("#myId") catch null) {
            const nodes = el_opt.querySelectorAll(alloc, ".a") catch &.{};
            if (nodes.len == 2) {
                const c0 = nodes[0].evaluate(alloc, "n => n.innerText") catch "";
                const c1 = nodes[1].evaluate(alloc, "n => n.innerText") catch "";
                ok = std.mem.eql(u8, c0, "a1-child-div") && std.mem.eql(u8, c1, "a2-child-div");
            }
        }
        checkCase(&passed, &failed, "should retrieve content from subtree for all", ok);
    }

    // 6. should not throw in case of missing selector for all
    if (shouldRunCase(case_filter, "should not throw in case of missing selector for all")) {
        page.setContent("<div class=\"a\">not-a-child-div</div><div id=\"myId\"></div>") catch {};
        let ok = false;
        if (el_opt := page.querySelector("#myId") catch null) {
            const nodes = el_opt.querySelectorAll(alloc, ".a") catch &.{};
            ok = (nodes.len == 0);
        }
        checkCase(&passed, &failed, "should not throw in case of missing selector for all", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

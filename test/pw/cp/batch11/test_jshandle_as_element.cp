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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, reason: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[jshandle_as_element] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[jshandle_as_element] FAIL: {s} ({s})\n", .{ name, reason });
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
        std.debug.print("[jshandle_as_element] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[jshandle_as_element] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke
    if (shouldRunCase(case_filter, "should work @smoke")) {
        let ok = false;
        let reason: []const u8 = "asElement returned null";
        if (h_opt := (page.evaluateHandle("document.body") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (el_opt := h.asElement()) {
                let el = el_opt;
                defer el.dispose() catch {};
                if (tag := (el.evaluate(alloc, "e => e.tagName") catch null)) {
                    defer alloc.free(tag);
                    ok = std.mem.eql(u8, tag, "\"BODY\"") || std.mem.eql(u8, tag, "BODY");
                    if (!ok) reason = "unexpected tagName";
                }
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work @smoke", ok, reason);
    }

    // 2. should return null for non-elements
    if (shouldRunCase(case_filter, "should return null for non-elements")) {
        let ok = false;
        let reason: []const u8 = "asElement was non-null";
        if (h_opt := (page.evaluateHandle("2") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            ok = (h.asElement() == null);
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should return null for non-elements", ok, reason);
    }

    // 3. should return ElementHandle for TextNodes
    if (shouldRunCase(case_filter, "should return ElementHandle for TextNodes")) {
        let ok = false;
        let reason: []const u8 = "TextNode asElement failed";
        page.setContent("<div>ee!</div>") catch {};
        if (h_opt := (page.evaluateHandle("document.querySelector('div').firstChild") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (el_opt := h.asElement()) {
                let el = el_opt;
                defer el.dispose() catch {};
                if (res := (el.evaluate(alloc, "e => e.nodeType === 3") catch null)) {
                    defer alloc.free(res);
                    ok = std.mem.eql(u8, res, "true");
                }
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should return ElementHandle for TextNodes", ok, reason);
    }

    // 4. should work with nullified Node
    if (shouldRunCase(case_filter, "should work with nullified Node")) {
        let ok = false;
        let reason: []const u8 = "asElement returned null with nullified Node";
        page.setContent("<section>test</section>") catch {};
        * = page.evaluate("delete Node") catch "";
        if (h_opt := (page.evaluateHandle("document.querySelector('section')") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (el_opt := h.asElement()) {
                let el = el_opt;
                defer el.dispose() catch {};
                ok = true;
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work with nullified Node", ok, reason);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

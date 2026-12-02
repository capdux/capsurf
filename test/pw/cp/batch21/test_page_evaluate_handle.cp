// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/page-evaluate-handle.spec.ts
import { chromium, Browser, Page, LaunchOptions, JSHandle } from "playwright";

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
        std.debug.print("[page_evaluate_handle] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_evaluate_handle] FAIL: {s} ({s})\n", .{ name, reason });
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
        std.debug.print("[page_evaluate_handle] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_evaluate_handle] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("window") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            ok = h.objectId().len > 0;
            if (!ok) reason = "empty objectId";
        }
        checkCase(&passed, &failed, "should work", ok, reason);
    }

    // 2. should accept object handle as an argument
    if (shouldRunCase(case_filter, "should accept object handle as an argument")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("navigator") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (page.evaluateWithHandle("e => e.userAgent", h) catch null)) {
                ok = std.mem.indexOf(u8, res, "Mozilla") != null;
                if (!ok) reason = res;
            } else {
                reason = "page.evaluateWithHandle failed";
            }
        }
        checkCase(&passed, &failed, "should accept object handle as an argument", ok, reason);
    }

    // 3. should accept object handle to primitive types
    if (shouldRunCase(case_filter, "should accept object handle to primitive types")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("5") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (h.evaluate(alloc, "e => Object.is(e, 5)") catch null)) {
                defer alloc.free(res);
                const res2 = page.evaluateWithHandle("e => Object.is(e, 5)", h) catch "";
                ok = std.mem.eql(u8, res, "true") && std.mem.indexOf(u8, res2, "true") != null;
                if (!ok) reason = res;
            } else {
                reason = "JSHandle.evaluate failed on primitive handle";
            }
        }
        checkCase(&passed, &failed, "should accept object handle to primitive types", ok, reason);
    }

    // 4. should accept nested handle
    if (shouldRunCase(case_filter, "should accept nested handle")) {
        let ok = false;
        if (h_opt := (page.evaluateHandle("document") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            const hs: [1]JSHandle = [h];
            if (res := (page.evaluateWithHandles(alloc, "(d) => d.nodeType", &hs) catch null)) {
                defer alloc.free(res);
                ok = std.mem.eql(u8, res, "9");
            }
        }
        checkCase(&passed, &failed, "should accept nested handle", ok, "evaluateWithHandles nested handle failed");
    }

    // 5. should accept nested window handle
    if (shouldRunCase(case_filter, "should accept nested window handle")) {
        let ok = false;
        if (h_opt := (page.evaluateHandle("window") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            const hs: [1]JSHandle = [h];
            if (res := (page.evaluateWithHandles(alloc, "(w) => w === window", &hs) catch null)) {
                defer alloc.free(res);
                ok = std.mem.eql(u8, res, "true");
            }
        }
        checkCase(&passed, &failed, "should accept nested window handle", ok, "evaluateWithHandles window handle failed");
    }

    // 6. should accept multiple nested handles
    if (shouldRunCase(case_filter, "should accept multiple nested handles")) {
        let ok = false;
        if (h1_opt := (page.evaluateHandle("10") catch null)) {
            let h1 = h1_opt;
            defer h1.dispose() catch {};
            if (h2_opt := (page.evaluateHandle("32") catch null)) {
                let h2 = h2_opt;
                defer h2.dispose() catch {};
                const hs: [2]JSHandle = [h1, h2];
                if (res := (page.evaluateWithHandles(alloc, "(a, b) => a + b", &hs) catch null)) {
                    defer alloc.free(res);
                    ok = std.mem.eql(u8, res, "42");
                }
            }
        }
        checkCase(&passed, &failed, "should accept multiple nested handles", ok, "evaluateWithHandles multiple handles failed");
    }

    // 7. should accept same handle multiple times
    if (shouldRunCase(case_filter, "should accept same handle multiple times")) {
        let ok = false;
        if (h_opt := (page.evaluateHandle("7") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            const hs: [2]JSHandle = [h, h];
            if (res := (page.evaluateWithHandles(alloc, "(a, b) => a * b", &hs) catch null)) {
                defer alloc.free(res);
                ok = std.mem.eql(u8, res, "49");
            }
        }
        checkCase(&passed, &failed, "should accept same handle multiple times", ok, "evaluateWithHandles same handle failed");
    }

    // 8. should accept same nested object multiple times
    if (shouldRunCase(case_filter, "should accept same nested object multiple times")) {
        let ok = false;
        if (res := (page.evaluateWithJsonArg(alloc, "x => JSON.stringify(x)", "{\"foo\":{\"x\":1},\"bar\":[{\"x\":1}],\"baz\":{\"foo\":{\"x\":1}}}") catch null)) {
            defer alloc.free(res);
            ok = std.mem.eql(u8, res, "{\"foo\":{\"x\":1},\"bar\":[{\"x\":1}],\"baz\":{\"foo\":{\"x\":1}}}");
        }
        checkCase(&passed, &failed, "should accept same nested object multiple times", ok, "evaluateWithJsonArg nested object failed");
    }

    // 10. should pass configurable args
    if (shouldRunCase(case_filter, "should pass configurable args")) {
        let ok = false;
        if (res := (page.evaluateWithJsonArg(alloc, "arg => { if (arg.foo !== 42) throw new Error('Not a 42'); arg.foo = 17; if (arg.foo !== 17) throw new Error('Not 17'); delete arg.foo; if (arg.foo === 17) throw new Error('Still 17'); return JSON.stringify(arg); }", "{\"foo\":42}") catch null)) {
            defer alloc.free(res);
            ok = std.mem.eql(u8, res, "{}");
        }
        checkCase(&passed, &failed, "should pass configurable args", ok, "evaluateWithJsonArg configurable args failed");
    }

    // 9. should accept object handle to unserializable value
    if (shouldRunCase(case_filter, "should accept object handle to unserializable value")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("Infinity") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (h.evaluate(alloc, "e => Object.is(e, Infinity)") catch null)) {
                defer alloc.free(res);
                const res2 = page.evaluateWithHandle("e => Object.is(e, Infinity)", h) catch "";
                ok = std.mem.eql(u8, res, "true") && std.mem.indexOf(u8, res2, "true") != null;
                if (!ok) reason = res;
            } else {
                reason = "JSHandle.evaluate failed on unserializable handle";
            }
        }
        checkCase(&passed, &failed, "should accept object handle to unserializable value", ok, reason);
    }

    // 11. should work with primitives
    if (shouldRunCase(case_filter, "should work with primitives")) {
        let ok = false;
        let reason: []const u8 = "evaluateHandle failed";
        if (h_opt := (page.evaluateHandle("(() => { window['FOO'] = 123; return window; })()") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (res := (h.evaluate(alloc, "e => e['FOO']") catch null)) {
                defer alloc.free(res);
                ok = std.mem.eql(u8, res, "123");
                if (!ok) reason = res;
            } else {
                reason = "h.evaluate failed";
            }
        }
        checkCase(&passed, &failed, "should work with primitives", ok, reason);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}

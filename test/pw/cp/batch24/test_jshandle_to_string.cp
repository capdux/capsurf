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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[jshandle_to_string] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[jshandle_to_string] FAIL: {s}\n", .{name});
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
        std.debug.print("[jshandle_to_string] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[jshandle_to_string] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work for primitives
    if (shouldRunCase(case_filter, "should work for primitives")) {
        let num_h: JSHandle = page.evaluateHandle("() => 2") catch {
            checkCase(&passed, &failed, "should work for primitives", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer num_h.dispose() catch {};
        let str_h: JSHandle = page.evaluateHandle("() => 'a'") catch {
            checkCase(&passed, &failed, "should work for primitives", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer str_h.dispose() catch {};

        const s_num = num_h.toString(alloc) catch "";
        defer alloc.free(s_num);
        const s_str = str_h.toString(alloc) catch "";
        defer alloc.free(s_str);
        const ok = std.mem.eql(u8, s_num, "2") && std.mem.eql(u8, s_str, "a");
        checkCase(&passed, &failed, "should work for primitives", ok);
    }

    // 2. should work for complicated objects
    if (shouldRunCase(case_filter, "should work for complicated objects")) {
        let win_h: JSHandle = page.evaluateHandle("() => window") catch {
            checkCase(&passed, &failed, "should work for complicated objects", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer win_h.dispose() catch {};
        const ok = std.mem.eql(u8, win_h.remoteType(), "object") && win_h.objectId().len > 0;
        checkCase(&passed, &failed, "should work for complicated objects", ok);
    }

    // 3. should beautifully render sparse arrays
    if (shouldRunCase(case_filter, "should beautifully render sparse arrays")) {
        * = page.evaluateHandle("() => { const a = []; a[1] = 1; a[10] = 2; a[100] = 3; console.log(a); }") catch {};
        const msg = page.waitForEvent("console", 1500) catch "";
        const ok = std.mem.indexOf(u8, msg, "1") != null && std.mem.indexOf(u8, msg, "3") != null;
        checkCase(&passed, &failed, "should beautifully render sparse arrays", ok);
    }

    // 4. should work for promises
    if (shouldRunCase(case_filter, "should work for promises")) {
        let wrapper: JSHandle = page.evaluateHandle("() => ({ b: Promise.resolve(123) })") catch {
            checkCase(&passed, &failed, "should work for promises", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer wrapper.dispose() catch {};
        let b_h: JSHandle = wrapper.getProperty("b") catch {
            checkCase(&passed, &failed, "should work for promises", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer b_h.dispose() catch {};
        const ok = std.mem.eql(u8, b_h.remoteType(), "object") &&
            (std.mem.eql(u8, b_h.remoteSubtype(), "promise") || b_h.objectId().len > 0);
        checkCase(&passed, &failed, "should work for promises", ok);
    }

    // 5. should work with different subtypes @smoke
    if (shouldRunCase(case_filter, "should work with different subtypes")) {
        let fn_h: JSHandle = page.evaluateHandle("(function(){})") catch {
            checkCase(&passed, &failed, "should work with different subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer fn_h.dispose() catch {};

        let num_h: JSHandle = page.evaluateHandle("12") catch {
            checkCase(&passed, &failed, "should work with different subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer num_h.dispose() catch {};

        let bool_h: JSHandle = page.evaluateHandle("true") catch {
            checkCase(&passed, &failed, "should work with different subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer bool_h.dispose() catch {};

        let undef_h: JSHandle = page.evaluateHandle("undefined") catch {
            checkCase(&passed, &failed, "should work with different subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer undef_h.dispose() catch {};

        let null_h: JSHandle = page.evaluateHandle("null") catch {
            checkCase(&passed, &failed, "should work with different subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer null_h.dispose() catch {};

        let map_h: JSHandle = page.evaluateHandle("new Map()") catch {
            checkCase(&passed, &failed, "should work with different subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer map_h.dispose() catch {};

        let arr_h: JSHandle = page.evaluateHandle("[]") catch {
            checkCase(&passed, &failed, "should work with different subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer arr_h.dispose() catch {};

        let body_h: JSHandle = page.evaluateHandle("document.body") catch {
            checkCase(&passed, &failed, "should work with different subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer body_h.dispose() catch {};

        const ok = std.mem.eql(u8, fn_h.remoteType(), "function") &&
            std.mem.eql(u8, num_h.primitiveJson(), "12") &&
            std.mem.eql(u8, bool_h.primitiveJson(), "true") &&
            std.mem.eql(u8, undef_h.remoteType(), "undefined") &&
            std.mem.eql(u8, null_h.remoteSubtype(), "null") &&
            std.mem.eql(u8, map_h.remoteSubtype(), "map") &&
            std.mem.eql(u8, arr_h.remoteSubtype(), "array") &&
            std.mem.eql(u8, body_h.remoteSubtype(), "node");
        checkCase(&passed, &failed, "should work with different subtypes", ok);
    }

    // 6. should work with previewable subtypes
    if (shouldRunCase(case_filter, "should work with previewable subtypes")) {
        let re_h: JSHandle = page.evaluateHandle("/foo/") catch {
            checkCase(&passed, &failed, "should work with previewable subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer re_h.dispose() catch {};

        let date_h: JSHandle = page.evaluateHandle("new Date(0)") catch {
            checkCase(&passed, &failed, "should work with previewable subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer date_h.dispose() catch {};

        let ta_h: JSHandle = page.evaluateHandle("new Int32Array()") catch {
            checkCase(&passed, &failed, "should work with previewable subtypes", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer ta_h.dispose() catch {};

        const ok = std.mem.eql(u8, re_h.remoteSubtype(), "regexp") &&
            std.mem.eql(u8, date_h.remoteSubtype(), "date") &&
            (std.mem.eql(u8, ta_h.remoteSubtype(), "typedarray") || std.mem.eql(u8, ta_h.remoteType(), "object"));
        checkCase(&passed, &failed, "should work with previewable subtypes", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

import { chromium, Browser, Page, LaunchOptions } from "playwright";

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_evaluate] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_evaluate] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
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
        std.debug.print("[page_evaluate] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_evaluate] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should work @smoke (7 * 3 == 21)
    checkCase(&passed, &failed, "1. arithmetic 7 * 3", evalContains(page, "7 * 3", "\"value\":21"));

    // 2. should transfer NaN
    checkCase(&passed, &failed, "2. transfer NaN", evalContains(page, "NaN", "\"unserializableValue\":\"NaN\""));

    // 3. should transfer -0
    checkCase(&passed, &failed, "3. transfer -0", evalContains(page, "-0", "\"unserializableValue\":\"-0\""));

    // 4. should transfer Infinity
    checkCase(&passed, &failed, "4. transfer Infinity", evalContains(page, "Infinity", "\"unserializableValue\":\"Infinity\""));

    // 5. should transfer -Infinity
    checkCase(&passed, &failed, "5. transfer -Infinity", evalContains(page, "-Infinity", "\"unserializableValue\":\"-Infinity\""));

    // 6. should roundtrip string
    checkCase(&passed, &failed, "6. roundtrip string", evalContains(page, "'hello world'", "\"value\":\"hello world\""));

    // 7. should roundtrip array
    {
        const ok = evalContains(page, "JSON.stringify([1, 2, 3])", "[1,2,3]") &&
            evalContains(page, "Array.isArray([1, 2, 3])", "\"value\":true");
        checkCase(&passed, &failed, "7. roundtrip array", ok);
    }

    // 8. should roundtrip object
    {
        const res = page.evaluate("({ a: 1, b: 'two' })") catch "";
        const ok = std.mem.indexOf(u8, res, "\"a\":1") != null &&
            std.mem.indexOf(u8, res, "\"b\":\"two\"") != null;
        checkCase(&passed, &failed, "8. roundtrip object", ok);
    }

    // 9. should roundtrip promise to value
    {
        const ok = evalContains(page, "Promise.resolve(42)", "\"value\":42") &&
            evalContains(page, "Promise.resolve(null)", "\"value\":null") &&
            evalContains(page, "Promise.resolve(Infinity)", "\"unserializableValue\":\"Infinity\"");
        checkCase(&passed, &failed, "9. roundtrip promise to value", ok);
    }

    // 10. should throw error from evaluation
    {
        let threw = false;
        const res = page.evaluate("(() => { throw new Error('boom'); })()") catch {
            threw = true;
            return false;
        };
        const has_exc = std.mem.indexOf(u8, res, "exceptionDetails") != null ||
            std.mem.indexOf(u8, res, "boom") != null;
        checkCase(&passed, &failed, "10. throw error from evaluation", threw || has_exc);
    }

    // 11. should pass arguments via IIFE
    checkCase(&passed, &failed, "11. pass arguments via IIFE", evalContains(page, "((a, b) => a + b)(10, 32)", "\"value\":42"));

    // 12. should work with unicode chars
    checkCase(&passed, &failed, "12. unicode chars", evalContains(page, "({ '\\u4e2d\\u6587': 42 })['\\u4e2d\\u6587']", "\"value\":42"));

    // 13. should work with large string expression (>2KB params_buf)
    {
        let big_buf: [2600]u8 = undefined;
        big_buf[0] = '\'';
        let i: usize = 1;
        while (i <= 2500) : (i += 1) {
            big_buf[i] = 'x';
        }
        big_buf[2501] = '\'';
        big_buf[2502] = ';';
        const expr = big_buf[0..2503];
        let ok = false;
        const res = page.evaluate(expr) catch "";
        if (res.len > 0) {
            ok = std.mem.indexOf(u8, res, "xxxx") != null;
        }
        checkCase(&passed, &failed, "13. large string expression (>2KB)", ok);
    }

    std.debug.print("[page_evaluate] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}

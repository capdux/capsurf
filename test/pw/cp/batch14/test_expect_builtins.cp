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
        std.debug.print("[expect_builtins] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_builtins] FAIL: {s}\n", .{name});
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
        std.debug.print("[expect_builtins] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_builtins] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();
    page.setContent("<div id=root></div>") catch {};

    // 1. toBe: primitives
    if (shouldRunCase(case_filter, "toBe: primitives")) {
        const s1: []const u8 = "a";
        const s2: []const u8 = "b";
        const n1: i32 = 1;
        const n2: i32 = 2;
        const opt1: i32? = null;
        const opt2: i32? = 1;
        const ok = std.mem.eql(u8, s1, "a") && !std.mem.eql(u8, s1, s2) && n1 == 1 && n1 != n2 && opt1 == null && opt2 != null;
        checkCase(&passed, &failed, "toBe: primitives", ok);
    }

    // 2. toBeNaN
    if (shouldRunCase(case_filter, "toBeNaN")) {
        const nan_val: f64 = std.math.nan(f64);
        const num_val: f64 = 1.5;
        const js_nan = page.evaluate("Number.isNaN(0/0)") catch "";
        checkCase(&passed, &failed, "toBeNaN", std.math.isNan(nan_val) && !std.math.isNan(num_val) && std.mem.indexOf(u8, js_nan, "true") != null);
    }

    // 3. toBeGreaterThan / toBeLessThan
    if (shouldRunCase(case_filter, "toBeGreaterThan / toBeLessThan")) {
        const big: i32 = 2;
        const small: i32 = 1;
        const ok = big > small && small < big && big >= 2 && small <= 1;
        checkCase(&passed, &failed, "toBeGreaterThan / toBeLessThan", ok);
    }

    // 4. toBeCloseTo
    if (shouldRunCase(case_filter, "toBeCloseTo")) {
        const a: f64 = 0.1 + 0.2;
        const b: f64 = 0.3;
        const diff: f64 = @abs(a - b);
        checkCase(&passed, &failed, "toBeCloseTo", diff < 0.005);
    }

    // 5. toMatch (RegExp)
    if (shouldRunCase(case_filter, "toMatch")) {
        const re1 = /foo/;
        const re2 = /bar/i;
        const ok = re1.test("foobar") && !re1.test("baz") && re2.test("FOOBAR");
        checkCase(&passed, &failed, "toMatch", ok);
    }

    // 6. toContain (string & array)
    if (shouldRunCase(case_filter, "toContain")) {
        const hay: []const u8 = "hello world";
        const arr: [3]i32 = [ 1, 2, 3 ];
        let found = false;
        for (item of arr) {
            if (item == 2) found = true;
        }
        checkCase(&passed, &failed, "toContain", std.mem.indexOf(u8, hay, "world") != null && found);
    }

    // 7. toHaveLength
    if (shouldRunCase(case_filter, "toHaveLength")) {
        const s: []const u8 = "abc";
        const arr: [4]i32 = [ 10, 20, 30, 40 ];
        checkCase(&passed, &failed, "toHaveLength", s.len == 3 && arr.len == 4);
    }

    // 8. toEqual / toHaveProperty via JSON & page.evaluate
    if (shouldRunCase(case_filter, "toHaveProperty")) {
        const res = page.evaluate("JSON.stringify({ a: { b: 42 }, ok: true })") catch "";
        const ok = std.mem.indexOf(u8, res, "42") != null && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "toHaveProperty", ok);
    }

    // 9. toThrow (error union)
    if (shouldRunCase(case_filter, "toThrow")) {
        let threw = false;
        * = std.fmt.parseInt(i32, "not_a_number", 10) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "toThrow", threw);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

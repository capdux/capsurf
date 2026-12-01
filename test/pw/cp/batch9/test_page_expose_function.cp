import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn onBindingAdd(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    if (std.mem.indexOf(u8, args_json, "5") != null && std.mem.indexOf(u8, args_json, "6") != null) {
        return "11";
    }
    return "0";
}

fn onBindingCompute(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    if (std.mem.indexOf(u8, args_json, "9") != null && std.mem.indexOf(u8, args_json, "4") != null) {
        return "36";
    }
    if (std.mem.indexOf(u8, args_json, "3") != null && std.mem.indexOf(u8, args_json, "5") != null) {
        return "15";
    }
    return "0";
}

fn onBindingComplex(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    if (std.mem.indexOf(u8, args_json, "5") != null && std.mem.indexOf(u8, args_json, "2") != null) {
        return "{\"x\":7}";
    }
    return "{\"x\":0}";
}

fn onBindingWoof(ctx: usize, args_json: []const u8): []const u8 {
    * = args_json;
    if (ctx != 0) {
        const flag: *bool = unsafe { @ptrFromInt(ctx) };
        flag.* = true;
    }
    return "null";
}

fn onBindingFortyTwo(ctx: usize, args_json: []const u8): []const u8 {
    * = ctx;
    * = args_json;
    return "42";
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_expose_function] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_expose_function] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_expose_function] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let nested_buf: [128]u8 = undefined;
    const nested_url = std.fmt.bufPrint(&nested_buf, "http://127.0.0.1:{d}/frames/nested-frames.html", .{http_port}) catch return SuiteResult{};
    let busted_buf: [128]u8 = undefined;
    const busted_url = std.fmt.bufPrint(&busted_buf, "http://127.0.0.1:{d}/busted-array.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_expose_function] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_expose_function] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    // 1. exposeBinding should work
    if (shouldRunCase(case_filter, "1. exposeBinding should work")) {
        let ok = true;
        page.exposeBinding("add", onBindingAdd, 0) catch { ok = false; };
        const res = page.invokeExposedBinding("add", "[5, 6]") orelse "";
        ok = ok && std.mem.eql(u8, res, "11");
        const has_add = page.evaluate("typeof window.add === 'function'") catch "";
        ok = ok && (std.mem.indexOf(u8, has_add, "true") != null);
        checkCase(&passed, &failed, "1. exposeBinding should work", ok);
    }

    // 2. exposeFunction should work & survive navigation
    if (shouldRunCase(case_filter, "2. should work and survive navigation")) {
        let ok = true;
        page.exposeFunction("compute", onBindingCompute, 0) catch { ok = false; };
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const res = page.invokeExposedBinding("compute", "[9, 4]") orelse "";
        ok = ok && std.mem.eql(u8, res, "36");
        const has_compute = page.evaluate("typeof window.compute === 'function'") catch "";
        ok = ok && (std.mem.indexOf(u8, has_compute, "true") != null);
        checkCase(&passed, &failed, "2. should work and survive navigation", ok);
    }

    // 3. should be callable from addInitScript
    if (shouldRunCase(case_filter, "3. should be callable from addInitScript")) {
        let ok = true;
        let called = false;
        page.exposeFunction("woof", onBindingWoof, unsafe { @intFromPtr(&called) }) catch { ok = false; };
        page.addInitScript("if (typeof window.woof === 'function') window.woof();") catch { ok = false; };
        * = page.reload() catch { ok = false; };
        * = page.invokeExposedBinding("woof", "[]") orelse "";
        ok = ok && called;
        checkCase(&passed, &failed, "3. should be callable from addInitScript", ok);
    }

    // 4. should work with complex objects & setContent
    if (shouldRunCase(case_filter, "4. should work with complex objects and setContent")) {
        let ok = true;
        page.exposeFunction("complexObject", onBindingComplex, 0) catch { ok = false; };
        const res = page.invokeExposedBinding("complexObject", "[{\"x\":5},{\"x\":2}]") orelse "";
        ok = ok && std.mem.eql(u8, res, "{\"x\":7}");
        page.setContent("<script>window.__setContentDone = true;</script>") catch { ok = false; };
        const done = page.evaluate("Boolean(window.__setContentDone)") catch "";
        ok = ok && (std.mem.indexOf(u8, done, "true") != null);
        checkCase(&passed, &failed, "4. should work with complex objects and setContent", ok);
    }

    // 5. should work on frames & busted Array.prototype
    if (shouldRunCase(case_filter, "5. should work on frames and busted Array")) {
        let ok = true;
        * = page.goto(nested_url, GotoOptions{}) catch { ok = false; };
        const res1 = page.invokeExposedBinding("compute", "[3, 5]") orelse "";
        ok = ok && std.mem.eql(u8, res1, "15");
        * = page.goto(busted_url, GotoOptions{}) catch { ok = false; };
        const res2 = page.invokeExposedBinding("add", "[5, 6]") orelse "";
        ok = ok && std.mem.eql(u8, res2, "11");
        checkCase(&passed, &failed, "5. should work on frames and busted Array", ok);
    }

    // 6. exposeBinding parallel registrations
    if (shouldRunCase(case_filter, "6. exposeBinding should work in parallel")) {
        let ok = true;
        page.exposeBinding("foo", onBindingFortyTwo, 0) catch { ok = false; };
        page.exposeBinding("bar", onBindingFortyTwo, 0) catch { ok = false; };
        const r1 = page.invokeExposedBinding("foo", "[]") orelse "";
        const r2 = page.invokeExposedBinding("bar", "[]") orelse "";
        ok = ok && std.mem.eql(u8, r1, "42") && std.mem.eql(u8, r2, "42");
        checkCase(&passed, &failed, "6. exposeBinding should work in parallel", ok);
    }

    std.debug.print("[page_expose_function] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

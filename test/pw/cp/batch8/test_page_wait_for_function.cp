import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
}

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_wait_for_function] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_wait_for_function] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_wait_for_function] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let csp_buf: [128]u8 = undefined;
    const csp_url = std.fmt.bufPrint(&csp_buf, "http://127.0.0.1:{d}/csp.html", .{http_port}) catch return SuiteResult{};
    let console_buf: [128]u8 = undefined;
    const console_url = std.fmt.bufPrint(&console_buf, "http://127.0.0.1:{d}/consolelog.html", .{http_port}) catch return SuiteResult{};
    let frame_buf: [128]u8 = undefined;
    const one_frame_url = std.fmt.bufPrint(&frame_buf, "http://127.0.0.1:{d}/frames/one-frame.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_wait_for_function] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_wait_for_function] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    // 1. should timeout
    if (shouldRunCase(case_filter, "1. should timeout")) {
        let ok = true;
        const t0 = nowMs();
        page.waitForTimeout(42) catch { ok = false; };
        const elapsed = nowMs() - t0;
        ok = ok && (elapsed >= 21);
        checkCase(&passed, &failed, "1. should timeout", ok);
    }

    // 2. should accept a string
    if (shouldRunCase(case_filter, "2. should accept a string")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window.__FOO = 1") catch { ok = false; };
        const res = page.waitForFunction("window.__FOO === 1", 2000) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "2. should accept a string", ok);
    }

    // 3. should work when resolved right before execution context disposal
    if (shouldRunCase(case_filter, "3. should work when resolved right before execution context disposal")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        page.addInitScript("window.__RELOADED = true") catch { ok = false; };
        const res = page.waitForFunction("(() => { if (!window.__RELOADED) window.location.reload(); return true; })()", 2000) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "3. should work when resolved right before execution context disposal", ok);
    }

    // 4. should return the success value
    if (shouldRunCase(case_filter, "4. should return the success value")) {
        let ok = true;
        const res = page.waitForFunction("(() => 5)()", 2000) catch "";
        ok = ok && std.mem.indexOf(u8, res, "5") != null;
        checkCase(&passed, &failed, "4. should return the success value", ok);
    }

    // 5. should return the window as a success value
    if (shouldRunCase(case_filter, "5. should return the window as a success value")) {
        let ok = true;
        const res = page.waitForFunction("(() => window)()", 2000) catch "";
        ok = ok && res.len > 0;
        checkCase(&passed, &failed, "5. should return the window as a success value", ok);
    }

    // 6. should work with multiline body
    if (shouldRunCase(case_filter, "6. should work with multiline body")) {
        let ok = true;
        const res = page.waitForFunction("\n  (() => true)()\n", 2000) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "6. should work with multiline body", ok);
    }

    // 7. should respect timeout
    if (shouldRunCase(case_filter, "7. should respect timeout")) {
        let timed_out = false;
        * = page.waitForFunction("false", 10) catch {
            timed_out = true;
        };
        checkCase(&passed, &failed, "7. should respect timeout", timed_out);
    }

    // 8. should fail with predicate throwing on first call
    if (shouldRunCase(case_filter, "8. should fail with predicate throwing on first call")) {
        let threw = false;
        * = page.waitForFunction("(() => { throw new Error('oh my'); })()", 1000) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "8. should fail with predicate throwing on first call", threw);
    }

    // 9. should fail with ReferenceError on wrong page
    if (shouldRunCase(case_filter, "9. should fail with ReferenceError on wrong page")) {
        let threw = false;
        * = page.waitForFunction("(() => globalVar === 123)()", 1000) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "9. should fail with ReferenceError on wrong page", threw);
    }

    // 10. should work with strict CSP policy
    if (shouldRunCase(case_filter, "10. should work with strict CSP policy")) {
        let ok = true;
        * = page.goto(csp_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window.__FOO = 'hit'") catch { ok = false; };
        const res = page.waitForFunction("window.__FOO === 'hit'", 2000) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "10. should work with strict CSP policy", ok);
    }

    // 11. should survive navigations
    if (shouldRunCase(case_filter, "11. should survive navigations")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.goto(console_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window.__done = true") catch { ok = false; };
        const res = page.waitForFunction("window.__done === true", 2000) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "11. should survive navigations", ok);
    }

    // 12. should not be called after finishing successfully
    if (shouldRunCase(case_filter, "12. should not be called after finishing successfully")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.waitForFunction("(() => { window.__c = (window.__c || 0) + 1; return true; })()", 2000) catch { ok = false; };
        const c_val = page.evaluate("window.__c") catch "";
        ok = ok && std.mem.indexOf(u8, c_val, "1") != null;
        checkCase(&passed, &failed, "12. should not be called after finishing successfully", ok);
    }

    // 13. should poll asynchronously until condition becomes true
    if (shouldRunCase(case_filter, "13. should poll asynchronously until condition becomes true")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window.__asyncOk = false; setTimeout(() => { window.__asyncOk = true; }, 80);") catch { ok = false; };
        const res = page.waitForFunction("window.__asyncOk === true", 2000) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "13. should poll asynchronously until condition becomes true", ok);
    }

    // 14. should work on frame
    if (shouldRunCase(case_filter, "14. should work on frame")) {
        let ok = true;
        * = page.goto(one_frame_url, GotoOptions{}) catch { ok = false; };
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "14. should work on frame", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer alloc.free(frames);
        if (frames.len >= 2) {
            const res = frames[1].waitForFunction("(() => true)()", 2000) catch "";
            ok = ok && std.mem.indexOf(u8, res, "true") != null;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "14. should work on frame", ok);
    }

    std.debug.print("[page_wait_for_function] Summary: {d} passed, {d} failed\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

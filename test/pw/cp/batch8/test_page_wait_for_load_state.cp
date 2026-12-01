import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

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
        std.debug.print("[page_wait_for_load_state] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_wait_for_load_state] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_wait_for_load_state] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let style_buf: [128]u8 = undefined;
    const one_style_url = std.fmt.bufPrint(&style_buf, "http://127.0.0.1:{d}/one-style.html", .{http_port}) catch return SuiteResult{};
    let slow_buf: [128]u8 = undefined;
    const slow_style_url = std.fmt.bufPrint(&slow_buf, "http://127.0.0.1:{d}/slow-style.html", .{http_port}) catch return SuiteResult{};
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
        std.debug.print("[page_wait_for_load_state] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_wait_for_load_state] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };

    // 1. should resolve immediately if loaded
    if (shouldRunCase(case_filter, "1. should resolve immediately if loaded")) {
        let ok = true;
        * = page.goto(one_style_url, GotoOptions{}) catch { ok = false; };
        page.waitForLoadState("load") catch { ok = false; };
        checkCase(&passed, &failed, "1. should resolve immediately if loaded", ok);
    }

    // 2. should throw for bad state
    if (shouldRunCase(case_filter, "2. should throw for bad state")) {
        let threw = false;
        * = page.goto(one_style_url, GotoOptions{}) catch {};
        page.waitForLoadState("bad") catch {
            threw = true;
        };
        checkCase(&passed, &failed, "2. should throw for bad state", threw);
    }

    // 3. should resolve immediately if load state matches
    if (shouldRunCase(case_filter, "3. should resolve immediately if load state matches")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.goto(one_style_url, GotoOptions{ wait_until: "domcontentloaded" }) catch { ok = false; };
        page.waitForLoadState("domcontentloaded") catch { ok = false; };
        checkCase(&passed, &failed, "3. should resolve immediately if load state matches", ok);
    }

    // 4. should work with slow resource load
    if (shouldRunCase(case_filter, "4. should work with slow resource load")) {
        let ok = true;
        * = page.goto(slow_style_url, GotoOptions{}) catch { ok = false; };
        page.waitForLoadState("load") catch { ok = false; };
        const rs = page.evaluate("document.readyState") catch "";
        ok = ok && std.mem.indexOf(u8, rs, "complete") != null;
        checkCase(&passed, &failed, "4. should work with slow resource load", ok);
    }

    // 5. should wait for load state of newPage
    if (shouldRunCase(case_filter, "5. should wait for load state of newPage")) {
        let ok = true;
        if (p2 := browser.newPage() catch null) {
            p2.waitForLoadState("load") catch { ok = false; };
            const rs = p2.evaluate("document.readyState") catch "";
            ok = ok && std.mem.indexOf(u8, rs, "complete") != null;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "5. should wait for load state of newPage", ok);
    }

    // 6. should work for frame
    if (shouldRunCase(case_filter, "6. should work for frame")) {
        let ok = true;
        * = page.goto(one_frame_url, GotoOptions{}) catch { ok = false; };
        const frames = page.frames(alloc) catch {
            checkCase(&passed, &failed, "6. should work for frame", false);
            return SuiteResult{ ok: false, passed: passed, failed: failed };
        };
        defer alloc.free(frames);
        if (frames.len >= 2) {
            frames[1].waitForLoadState("load") catch { ok = false; };
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "6. should work for frame", ok);
    }

    // 7. should work with javascript: iframe
    if (shouldRunCase(case_filter, "7. should work with javascript: iframe")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        page.setContent("<iframe src=\"javascript:false\"></iframe>") catch { ok = false; };
        page.waitForLoadState("domcontentloaded") catch { ok = false; };
        page.waitForLoadState("load") catch { ok = false; };
        page.waitForLoadState("networkidle") catch { ok = false; };
        checkCase(&passed, &failed, "7. should work with javascript: iframe", ok);
    }

    // 8. should work with broken data-url iframe
    if (shouldRunCase(case_filter, "8. should work with broken data-url iframe")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        page.setContent("<iframe src=\"data:text/html\"></iframe>") catch { ok = false; };
        page.waitForLoadState("domcontentloaded") catch { ok = false; };
        page.waitForLoadState("load") catch { ok = false; };
        page.waitForLoadState("networkidle") catch { ok = false; };
        checkCase(&passed, &failed, "8. should work with broken data-url iframe", ok);
    }

    // 9. should work with broken blob-url iframe
    if (shouldRunCase(case_filter, "9. should work with broken blob-url iframe")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        page.setContent("<iframe src=\"blob:\"></iframe>") catch { ok = false; };
        page.waitForLoadState("domcontentloaded") catch { ok = false; };
        page.waitForLoadState("load") catch { ok = false; };
        page.waitForLoadState("networkidle") catch { ok = false; };
        checkCase(&passed, &failed, "9. should work with broken blob-url iframe", ok);
    }

    std.debug.print("[page_wait_for_load_state] Summary: {d} passed, {d} failed\n", .{ passed, failed });
    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}

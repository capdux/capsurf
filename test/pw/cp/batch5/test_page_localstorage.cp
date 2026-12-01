import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_localstorage] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_localstorage] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_localstorage] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let origin1_buf: [128]u8 = undefined;
    const origin1_url = std.fmt.bufPrint(&origin1_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let origin2_buf: [128]u8 = undefined;
    const origin2_url = std.fmt.bufPrint(&origin2_buf, "http://localhost:{d}/empty.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_localstorage] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_localstorage] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. localStorage is empty on fresh origin & getItem returns null for missing key
    {
        let ok = true;
        * = page.goto(origin1_url, GotoOptions{}) catch { ok = false; };
        const res = page.evaluate("localStorage.length === 0 && localStorage.getItem('absent') === null") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "1. localStorage empty & absent key returns null", ok);
    }

    // 2. localStorage.setItem persists and surfaces in getItem / keys
    {
        let ok = true;
        const res = page.evaluate(
            "(() => {" ++
            "  localStorage.setItem('alpha', '1');" ++
            "  localStorage.setItem('beta', '2');" ++
            "  return localStorage.length === 2 && localStorage.getItem('alpha') === '1' && localStorage.getItem('beta') === '2';" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "2. localStorage.setItem & getItem", ok);
    }

    // 3. localStorage.setItem overwrites existing value
    {
        let ok = true;
        const res = page.evaluate(
            "(() => {" ++
            "  localStorage.setItem('k', 'first');" ++
            "  localStorage.setItem('k', 'second');" ++
            "  return localStorage.getItem('k') === 'second';" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "3. localStorage.setItem overwrites existing value", ok);
    }

    // 4. localStorage.removeItem and clear
    {
        let ok = true;
        const res = page.evaluate(
            "(() => {" ++
            "  localStorage.clear();" ++
            "  localStorage.setItem('a', '1');" ++
            "  localStorage.setItem('b', '2');" ++
            "  localStorage.removeItem('a');" ++
            "  const afterRemove = localStorage.getItem('a') === null && localStorage.getItem('b') === '2' && localStorage.length === 1;" ++
            "  localStorage.clear();" ++
            "  return afterRemove && localStorage.length === 0;" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "4. localStorage.removeItem & clear", ok);
    }

    // 5. sessionStorage round-trip
    {
        let ok = true;
        const res = page.evaluate(
            "(() => {" ++
            "  sessionStorage.clear();" ++
            "  sessionStorage.setItem('s1', 'v1');" ++
            "  sessionStorage.setItem('s2', 'v2');" ++
            "  const step1 = sessionStorage.getItem('s1') === 'v1' && sessionStorage.length === 2;" ++
            "  sessionStorage.removeItem('s1');" ++
            "  const step2 = sessionStorage.getItem('s1') === null && sessionStorage.getItem('s2') === 'v2';" ++
            "  sessionStorage.clear();" ++
            "  return step1 && step2 && sessionStorage.length === 0;" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "5. sessionStorage round-trip", ok);
    }

    // 6. localStorage and sessionStorage are independent
    {
        let ok = true;
        const res = page.evaluate(
            "(() => {" ++
            "  localStorage.setItem('shared', 'local');" ++
            "  sessionStorage.setItem('shared', 'session');" ++
            "  const both = localStorage.getItem('shared') === 'local' && sessionStorage.getItem('shared') === 'session';" ++
            "  localStorage.clear();" ++
            "  return both && localStorage.length === 0 && sessionStorage.getItem('shared') === 'session';" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "6. localStorage and sessionStorage independence", ok);
    }

    // 7. storage is scoped to current origin
    {
        let ok = true;
        * = page.goto(origin1_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("localStorage.setItem('k', 'origin-1')") catch { ok = false; };

        * = page.goto(origin2_url, GotoOptions{}) catch { ok = false; };
        const o2_empty = page.evaluate("localStorage.getItem('k') === null") catch "";
        * = page.evaluate("localStorage.setItem('k', 'origin-2')") catch { ok = false; };

        * = page.goto(origin1_url, GotoOptions{}) catch { ok = false; };
        const o1_val = page.evaluate("localStorage.getItem('k') === 'origin-1'") catch "";

        ok = ok && std.mem.indexOf(u8, o2_empty, "true") != null && std.mem.indexOf(u8, o1_val, "true") != null;
        checkCase(&passed, &failed, "7. storage scoped to current origin", ok);
    }

    std.debug.print("[page_localstorage] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}

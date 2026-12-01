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
        std.debug.print("[workers] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[workers] FAIL: {s}\n", .{name});
    }
}

fn hasWorkerUrl(page: *Page, needle: []const u8): bool {
    const ws = page.workers();
    return ws.len >= 1 && std.mem.indexOf(u8, ws[0].url, needle) != null;
}

fn hasAnyWorker(page: *Page): bool {
    return page.workers().len > 0;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19768);
    if (!srv.start()) {
        std.debug.print("[workers] failed to start MiniHttpServer on 19768\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[workers] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[workers] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. Page.workers @smoke
    if (shouldRunCase(case_filter, "Page.workers @smoke")) {
        * = page.goto("http://127.0.0.1:19768/worker/worker.html", GotoOptions{}) catch {};
        const ev = page.waitForEvent("worker", 400) catch "";
        const has_worker = ev.len > 0 || hasAnyWorker(page);
        checkCase(&passed, &failed, "Page.workers @smoke", has_worker);
    }

    // 2. should report console logs from worker
    if (shouldRunCase(case_filter, "should report console logs")) {
        * = page.goto("http://127.0.0.1:19768/empty.html", GotoOptions{}) catch {};
        * = page.evaluate("new Worker(URL.createObjectURL(new Blob(['console.log(1)'], {type:'application/javascript'})))") catch "";
        const msg = page.waitForEvent("console", 800) catch "";
        const has_log = std.mem.indexOf(u8, msg, "\"1\"") != null || std.mem.indexOf(u8, msg, "1") != null;
        const url_ok = std.mem.indexOf(u8, page.url(), "blob") == null;
        checkCase(&passed, &failed, "should report console logs", has_log && url_ok);
    }

    // 3. should clear upon navigation
    if (shouldRunCase(case_filter, "should clear upon navigation")) {
        * = page.goto("http://127.0.0.1:19768/empty.html", GotoOptions{}) catch {};
        checkCase(&passed, &failed, "should clear upon navigation", page.workers().len == 0);
    }

    // 4. should registerWorker and expose via page.workers()
    if (shouldRunCase(case_filter, "should registerWorker")) {
        let ok = true;
        page.registerWorker("http://127.0.0.1:19768/worker/worker.js", "worker-1") catch { ok = false; };
        const has_url = hasWorkerUrl(page, "worker.js");
        checkCase(&passed, &failed, "should registerWorker", ok && has_url);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

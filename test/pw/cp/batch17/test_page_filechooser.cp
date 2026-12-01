import { chromium, Browser, Page, LaunchOptions, GotoOptions, FileChooser } from "playwright";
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
        std.debug.print("[page_filechooser] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_filechooser] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19767);
    if (!srv.start()) {
        std.debug.print("[page_filechooser] failed to start MiniHttpServer on 19767\n", .{});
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
        std.debug.print("[page_filechooser] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_filechooser] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work when file input is attached to DOM
    if (shouldRunCase(case_filter, "should work when file input is attached to DOM")) {
        page.setContent("<input type=file>") catch {};
        page.click("input") catch {};
        let got_event = false;
        const ev = page.waitForEvent("filechooser", 400) catch "";
        if (ev.len > 0) got_event = true;
        checkCase(&passed, &failed, "should work when file input is attached to DOM", got_event);
    }

    // 2. should work for multiple
    if (shouldRunCase(case_filter, "should work for multiple")) {
        page.setContent("<input type=file multiple>") catch {};
        let fc = FileChooser.init(alloc, "input", true, null, "");
        const is_mult = fc.isMultiple();
        const attr = page.getAttribute(alloc, "input", "multiple") catch null;
        checkCase(&passed, &failed, "should work for multiple", is_mult && attr != null);
    }

    // 3. should accept single file via FileChooser.setFiles
    if (shouldRunCase(case_filter, "should accept single file")) {
        let fc = FileChooser.init(alloc, "input", false, null, "");
        const paths: [1][]const u8 = [ "/tmp/pw_batch17_sample.txt" ];
        let ok = true;
        fc.setFiles(&paths) catch { ok = false; };
        checkCase(&passed, &failed, "should accept single file", ok && fc.files.items.len == 1);
    }

    // 4. should reject multiple files on non-multiple FileChooser
    if (shouldRunCase(case_filter, "should reject multiple on single")) {
        let fc = FileChooser.init(alloc, "input", false, null, "");
        const paths: [2][]const u8 = [ "/tmp/a.txt", "/tmp/b.txt" ];
        let rejected = false;
        fc.setFiles(&paths) catch { rejected = true; };
        checkCase(&passed, &failed, "should reject multiple on single", rejected);
    }

    // 5. should emit event after navigation
    if (shouldRunCase(case_filter, "should emit event after navigation")) {
        * = page.goto("http://127.0.0.1:19767/input/fileupload.html", GotoOptions{}) catch {};
        page.click("input") catch {};
        let got_event = false;
        const ev = page.waitForEvent("filechooser", 400) catch "";
        if (ev.len > 0) got_event = true;
        checkCase(&passed, &failed, "should emit event after navigation", got_event);
    }

    // 6. should respect timeout
    if (shouldRunCase(case_filter, "should respect timeout")) {
        page.setContent("<input type=file>") catch {};
        let timed_out = false;
        * = page.waitForEvent("filechooser", 100) catch { timed_out = true; };
        checkCase(&passed, &failed, "should respect timeout", timed_out);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}

import { chromium, Browser, Page, LaunchOptions, DropOptions } from "playwright";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, detail: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_drop] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_drop] FAIL: {s} ({s})\n", .{ name, detail });
    }
}

const DROPZONE_HTML: []const u8 =
    "<style>#dropzone { width: 300px; height: 200px; border: 2px dashed #888; }</style>" ++
    "<div id=\"dropzone\"></div>" ++
    "<script>" ++
    "window.__dropInfo = null;" ++
    "const zone = document.getElementById('dropzone');" ++
    "zone.addEventListener('dragenter', e => e.preventDefault());" ++
    "zone.addEventListener('dragover', e => e.preventDefault());" ++
    "zone.addEventListener('drop', async e => {" ++
    "  e.preventDefault();" ++
    "  const files = [];" ++
    "  if (e.dataTransfer && e.dataTransfer.files) {" ++
    "    for (const file of e.dataTransfer.files) files.push({ name: file.name, type: file.type, size: file.size });" ++
    "  }" ++
    "  window.__dropInfo = { files: files };" ++
    "});" ++
    "</script>";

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
        std.debug.print("[page_drop] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_drop] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    if (shouldRunCase(case_filter, "should drop a file payload")) {
        page.setContent(DROPZONE_HTML) catch {};
        const files: [1][]const u8 = ["/tmp/drop1.txt"];
        let ok = true;
        const dz = page.locator("#dropzone");
        dz.dropWithOptions(dz, DropOptions{ files: &files }) catch { ok = false; };
        const info = page.evaluate("JSON.stringify(window.__dropInfo)") catch "";
        checkCase(&passed, &failed, "should drop a file payload", ok && std.mem.indexOf(u8, info, "drop1.txt") != null, info);
    }
    if (shouldRunCase(case_filter, "should drop multiple file payloads")) {
        page.setContent(DROPZONE_HTML) catch {};
        const files: [2][]const u8 = ["/tmp/drop1.txt", "/tmp/drop2.txt"];
        let ok = true;
        const dz = page.locator("#dropzone");
        dz.dropWithOptions(dz, DropOptions{ files: &files }) catch { ok = false; };
        const info = page.evaluate("JSON.stringify(window.__dropInfo)") catch "";
        checkCase(&passed, &failed, "should drop multiple file payloads", ok && std.mem.indexOf(u8, info, "drop2.txt") != null, info);
    }
    if (shouldRunCase(case_filter, "should drop clipboard-like data")) {
        page.setContent(DROPZONE_HTML) catch {};
        let ok = true;
        const dz = page.locator("#dropzone");
        dz.dropWithOptions(dz, DropOptions{ data: "hello drop" }) catch { ok = false; };
        const info = page.evaluate("JSON.stringify(window.__dropInfo)") catch "";
        checkCase(&passed, &failed, "should drop clipboard-like data", ok && std.mem.indexOf(u8, info, "files") != null, info);
    }
    if (shouldRunCase(case_filter, "should drop files and data together")) {
        page.setContent(DROPZONE_HTML) catch {};
        const files: [1][]const u8 = ["/tmp/drop1.txt"];
        let ok = true;
        const dz = page.locator("#dropzone");
        dz.dropWithOptions(dz, DropOptions{ files: &files, data: "combo" }) catch { ok = false; };
        const info = page.evaluate("JSON.stringify(window.__dropInfo)") catch "";
        checkCase(&passed, &failed, "should drop files and data together", ok && std.mem.indexOf(u8, info, "drop1.txt") != null, info);
    }
    if (shouldRunCase(case_filter, "should throw when target does not accept drop")) {
        page.setContent("<div id=\"dropzone\" style=\"width:200px;height:100px;\"></div>") catch {};
        const files: [1][]const u8 = ["/tmp/drop1.txt"];
        let threw = false;
        const dz = page.locator("#dropzone");
        dz.dropWithOptions(dz, DropOptions{ files: &files }) catch { threw = true; };
        checkCase(&passed, &failed, "should throw when target does not accept drop", threw, "expected drop error when target does not cancel dragover/drop");
    }
    if (shouldRunCase(case_filter, "should throw when neither files nor data provided")) {
        page.setContent(DROPZONE_HTML) catch {};
        let threw = false;
        const dz = page.locator("#dropzone");
        dz.dropWithOptions(dz, DropOptions{}) catch { threw = true; };
        checkCase(&passed, &failed, "should throw when neither files nor data provided", threw, "expected error when neither files nor data provided");
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}
